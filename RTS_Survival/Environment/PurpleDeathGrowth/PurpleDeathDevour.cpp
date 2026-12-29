// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevour.h"

#include "Components/SplineMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathMeshes.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathDevour, Log, All);

namespace PurpleDeathDevourFacade
{
	// A tick above this is written down with its parts; the whole growth may take 5 ms in one frame.
	constexpr double SlowTickMs = 1.5;

	const TCHAR* const Bodies[] = {
		TEXT("SM_PD_NestBud"), TEXT("SM_PD_NestBody"), TEXT("SM_PD_NestFlap"), TEXT("SM_PD_NestHusk"),
		TEXT("SM_PD_HeartBody"), TEXT("SM_PD_HeartCore"), TEXT("SM_PD_HeartShell"), TEXT("SM_PD_HeartHusk"),
		TEXT("SM_PD_ArteryWeakSpot"), TEXT("SM_PD_ArteryStump"), TEXT("SM_PD_Boil"),
	};
	// Bent along the streets, so shown by another kind of component.
	const TCHAR* const Arteries[] = {TEXT("SM_PD_ArterySegment"), TEXT("SM_PD_ArterySegment_B")};

	/** @return What the slots of a body will wear in the danger: its wet copies when they are on, else its own. */
	TArray<UMaterialInterface*> GetMaterials(const UStaticMesh& Mesh)
	{
		TArray<UMaterialInterface*> Worn;
		for (const FStaticMaterial& Slot : Mesh.GetStaticMaterials())
		{
			const bool bIsWet = UPurpleDeathGrowthSettings::Get().bWearsWetBodies && IsValid(Slot.MaterialInterface);
			Worn.Add(bIsWet ? FPurpleDeathMeshes::FindMaterial(*FString::Printf(TEXT("Organisms/%sWet"), *Slot.MaterialInterface->GetName()))
			                : nullptr);
		}
		return Worn;
	}

	/** @return Milliseconds since the last call, or since this was made. */
	struct FLap
	{
		double Last = FPlatformTime::Seconds();

		double Next()
		{
			constexpr double MsPerSecond = 1000.0;
			const double Now = FPlatformTime::Seconds();
			const double Ms = (Now - Last) * MsPerSecond;
			Last = Now;
			return Ms;
		}
	};
}

void FPurpleDeathDevour::TickHost(UPurpleDeathGrowthSubsystem& Growth)
{
	PurpleDeathDevourFacade::FLap Lap;
	FPurpleDeathDevourNews News;
	M_Houses.TickHost(Growth, News);
	const double HousesMs = Lap.Next();
	M_Streets.TickHost(Growth);
	const double StreetsMs = Lap.Next();
	M_Vehicles.TickHost(Growth, News);
	const double VehiclesMs = Lap.Next();
	// Sent only now: a row is applied here at once and changes the lists that were walked above.
	while (not News.GetIsEmpty())
	{
		FPurpleDeathDevourNews Row;
		Row.TakeRowFrom(News);
		TArray<uint8> Bytes;
		Row.Encode(Bytes, Growth.GetGrowthTime());
		Growth.SendDevourRow(Bytes);
	}
	NoteTick(TEXT("host houses,streets,vehicles,rows"), Growth.GetGrowthTime(), {HousesMs, StreetsMs, VehiclesMs, Lap.Next()});
}

void FPurpleDeathDevour::TickShared(UPurpleDeathGrowthSubsystem& Growth)
{
	PurpleDeathDevourFacade::FLap Lap;
	LoadLooks();
	const double LooksMs = Lap.Next();
	M_Houses.TickShared(Growth);
	const double HousesMs = Lap.Next();
	M_Vehicles.TickShared(Growth);
	const double VehiclesMs = Lap.Next();
	M_Mounds.Tick(Growth);
	const double MoundsMs = Lap.Next();
	M_Rubble.Tick(Growth);
	NoteTick(TEXT("shared looks,houses,vehicles,mounds,rubble"), Growth.GetGrowthTime(),
	         {LooksMs, HousesMs, VehiclesMs, MoundsMs, Lap.Next()});
}

void FPurpleDeathDevour::LoadLooks()
{
	if (M_Looks.IsValid() || not FApp::CanEverRender())
	{
		return;
	}
	const FString Folder = TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/");
	TArray<FSoftObjectPath> Paths;
	for (const TCHAR* const Name : {TEXT("Materials/M_PD_VehicleCoat"), TEXT("Materials/M_PD_RubbleCoat"),
	                                TEXT("Meshes/SM_PD_Swallowed_Light"),
	                                TEXT("Meshes/SM_PD_Swallowed_Medium"), TEXT("Meshes/SM_PD_Swallowed_Heavy")})
	{
		Paths.Add(FSoftObjectPath(Folder + Name + TEXT(".") + FPaths::GetBaseFilename(Name)));
	}
	M_Looks = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
}

bool FPurpleDeathDevour::PrepareNextLook(const UWorld& World)
{
	if (not FApp::CanEverRender())
	{
		return false;
	}
	LoadLooks();
	if (M_Looks.IsValid() && M_Looks->IsLoadingInProgress())
	{
		return true;
	}
	// One after the other, so that no tick pays for two.
	return M_Rubble.PrepareNext(World) || M_Vehicles.PrepareNext(World) || PrepareBodies();
}

bool FPurpleDeathDevour::PrepareBodies()
{
	bool bIsBusy = false;
	const auto Ask = [this, &bIsBusy](const TCHAR* const Name, const TSubclassOf<UStaticMeshComponent> Kind)
	{
		UStaticMesh* const Mesh = FPurpleDeathMeshes::Find(Name);
		if (IsValid(Mesh) && not M_Warmup.GetIsReady(*Mesh, Kind, PurpleDeathDevourFacade::GetMaterials(*Mesh)))
		{
			bIsBusy = true;
		}
	};
	for (const TCHAR* const Name : PurpleDeathDevourFacade::Bodies)
	{
		Ask(Name, UStaticMeshComponent::StaticClass());
	}
	for (const TCHAR* const Name : PurpleDeathDevourFacade::Arteries)
	{
		Ask(Name, USplineMeshComponent::StaticClass());
	}
	return bIsBusy;
}

TArray<FString> FPurpleDeathDevour::GetBodyNames()
{
	TArray<FString> Names;
	for (const TCHAR* const Name : PurpleDeathDevourFacade::Bodies)
	{
		Names.Emplace(Name);
	}
	for (const TCHAR* const Name : PurpleDeathDevourFacade::Arteries)
	{
		Names.Emplace(Name);
	}
	return Names;
}

void FPurpleDeathDevour::NoteTick(const TCHAR* const What, const float Time, const TConstArrayView<double> PartMs)
{
	double Sum = 0.0;
	for (const double Ms : PartMs)
	{
		Sum += Ms;
	}
	M_Stats.NoteTick(Sum);
	if (Sum > PurpleDeathDevourFacade::SlowTickMs)
	{
		UE_LOG(LogPurpleDeathDevour, Log, TEXT("RTS_PD_OWN slow time=%.1f ms=%.2f %s=%s"), Time, Sum, What,
		       *FString::JoinBy(PartMs, TEXT(","), [](const double Ms) { return FString::Printf(TEXT("%.2f"), Ms); }));
	}
}

void FPurpleDeathDevour::ApplyRow(UPurpleDeathGrowthSubsystem& Growth, const TConstArrayView<uint8> Payload, const float Time)
{
	FPurpleDeathDevourNews News;
	if (not FPurpleDeathDevourNews::Decode(Payload, Time, News))
	{
		UE_LOG(LogPurpleDeathDevour, Warning, TEXT("A row of %d bytes about houses and vehicles is not readable."), Payload.Num());
		return;
	}
	M_Houses.Apply(Growth, News);
	M_Mounds.Apply(Growth, News);
	M_Vehicles.Apply(Growth, News);
}

void FPurpleDeathDevour::Capture(TArray<uint8>& Out, const float Time) const
{
	FPurpleDeathDevourNews News;
	M_Houses.Capture(News);
	M_Vehicles.Capture(News);
	M_Mounds.Capture(News);
	News.Encode(Out, Time);
}

void FPurpleDeathDevour::Restore(UPurpleDeathGrowthSubsystem& Growth, const TConstArrayView<uint8> State, const float Time)
{
	FPurpleDeathDevourNews News;
	if (State.IsEmpty() || not FPurpleDeathDevourNews::Decode(State, Time, News))
	{
		return;
	}
	M_Houses.Apply(Growth, News);
	M_Mounds.Apply(Growth, News);
	M_Vehicles.Restore(Growth, News);
}

void FPurpleDeathDevour::Sleep()
{
	M_Vehicles.Release();
	M_Rubble.Sleep();
}

void FPurpleDeathDevour::Reset()
{
	M_Vehicles.Release();
	M_Houses.Reset();
	M_Streets.Reset();
	M_Mounds.Reset();
	M_Rubble.Reset();
	M_Warmup.Reset();
}

void FPurpleDeathDevour::AppendGrips(TArray<FPurpleDeathGrip>& Out, const float Time) const
{
	M_Houses.AppendGrips(Out, Time);
	M_Vehicles.AppendGrips(Out, Time);
}

float FPurpleDeathDevour::GetClockShare(const AActor& Unit)
{
	if (GetIsTaken(Unit))
	{
		return 1.f;
	}
	const UWorld* const World = Unit.GetWorld();
	const UPurpleDeathGrowthSubsystem* const Growth = IsValid(World) ? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
	return IsValid(Growth) ? Growth->GetDevour().M_Vehicles.GetShareInCover(Unit, Growth->GetGrowthTime()) : 0.f;
}

float FPurpleDeathDevour::LimitSpineDamage(const AActor& Unit, const float Damage)
{
	const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
	const UWorld* const World = Unit.GetWorld();
	const UPurpleDeathGrowthSubsystem* const Growth = IsValid(World) ? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
	if (not IsValid(Health) || not IsValid(Growth))
	{
		return Damage;
	}
	return PurpleDeathDevour::LimitSpineDamage(Health->GetCurrentHealth(), Health->GetMaxHealth(), Damage, GetClockShare(Unit),
	                                           Growth->GetBalance().Swallow.SlowedShare);
}

float FPurpleDeathDevour::LimitDamage(const AActor& Vehicle, const float Damage)
{
	const UHealthComponent* const Health = Vehicle.FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health) || not FPurpleDeathDevourVehicles::GetSize(Vehicle).IsSet())
	{
		return Damage;
	}
	return PurpleDeathDevour::LimitDamage(Health->GetCurrentHealth(), Health->GetMaxHealth(), Damage,
	                                      FPurpleDeathDevourVehicles::GetIsDriving(Vehicle));
}
