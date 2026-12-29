// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourMounds.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathMeshes.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathMounds, Log, All);

namespace PurpleDeathDevourMounds
{
	constexpr float LookSeconds = 0.5f;
	constexpr float FlatShare = 0.05f;
	constexpr float Overshoot = 0.05f;
	// Lies flat until most of the vehicle is under it.
	constexpr float RisesFromShare = 0.4f;
	// Tight over the hull at first, slack when what is under it gives way.
	constexpr float SagSeconds = 20.f;
	const FName WitherName(TEXT("Wither"));
	const FName GrowInName(TEXT("GrowIn"));
	const FName MorphName(TEXT("Morph"));

	const TCHAR* GetMeshName(const EPurpleDeathVehicleSize Size)
	{
		return Size == EPurpleDeathVehicleSize::Heavy ? TEXT("SM_PD_Swallowed_Heavy")
			: Size == EPurpleDeathVehicleSize::Medium ? TEXT("SM_PD_Swallowed_Medium") : TEXT("SM_PD_Swallowed_Light");
	}

	FVector GetHalfSize(const EPurpleDeathVehicleSize Size)
	{
		const FVector Light(250.f, 130.f, 140.f);
		const FVector Medium(325.f, 160.f, 190.f);
		const FVector Heavy(400.f, 190.f, 230.f);
		return Size == EPurpleDeathVehicleSize::Heavy ? Heavy : Size == EPurpleDeathVehicleSize::Medium ? Medium : Light;
	}
}

void FPurpleDeathDevourMounds::Reset()
{
	for (const FMound& Mound : M_Mounds)
	{
		if (Mound.Actor.IsValid())
		{
			Mound.Actor->Destroy();
		}
	}
	M_Mounds.Empty();
	M_NextLookTime = 0.f;
}

void FPurpleDeathDevourMounds::Apply(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News)
{
	for (const FPurpleDeathTakenEntry& Entry : News.Taken)
	{
		const bool bIsKnown = M_Mounds.ContainsByPredicate([&Entry](const FMound& Mound) { return Mound.Entry.Key == Entry.Key; });
		if (bIsKnown)
		{
			continue;
		}
		if (M_Mounds.Num() >= PurpleDeathDevour::MaxMounds)
		{
			if (M_Mounds[0].Actor.IsValid())
			{
				M_Mounds[0].Actor->Destroy();
			}
			M_Mounds.RemoveAt(0);
		}
		FMound& Mound = M_Mounds.AddDefaulted_GetRef();
		Mound.Entry = Entry;
		Spawn(Growth, Mound);
		Pose(Mound, Growth.GetGrowthTime());
		UE_LOG(LogPurpleDeathMounds, Log, TEXT("RTS_PD_MOUND time=%.1f key=%d size=%d at %s shown=%d"), Growth.GetGrowthTime(), Entry.Key,
		       int32(Entry.Size), *Entry.Location.ToCompactString(), Mound.Actor.IsValid() ? 1 : 0);
	}
}

void FPurpleDeathDevourMounds::Spawn(UPurpleDeathGrowthSubsystem& Growth, FMound& Mound)
{
	using namespace PurpleDeathDevourMounds;
	if (not FApp::CanEverRender())
	{
		return;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	const FTransform Place(Mound.Entry.Rotation, Mound.Entry.Location);
	Mound.Actor = Growth.GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Place, Parameters);
	if (not Mound.Actor.IsValid())
	{
		return;
	}
	UStaticMeshComponent& Mesh = *Mound.Actor->GetStaticMeshComponent();
	Mesh.SetMobility(EComponentMobility::Movable);
	Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh.SetCanEverAffectNavigation(false);
	(void)FPurpleDeathMeshes::Apply(Mesh, GetMeshName(Mound.Entry.Size), GetHalfSize(Mound.Entry.Size));
	Mound.FullScale = Mesh.GetRelativeScale3D();
	Mound.Material = Mesh.CreateDynamicMaterialInstance(0);
}

void FPurpleDeathDevourMounds::Pose(FMound& Mound, const float Time)
{
	using namespace PurpleDeathDevourMounds;
	if (not Mound.Actor.IsValid())
	{
		return;
	}
	const float Age = Time - Mound.Entry.Time;
	const float Risen = FMath::Clamp((Age / PurpleDeathDevour::SinkSeconds - RisesFromShare) / (1.f - RisesFromShare), 0.f, 1.f);
	const float Height = FMath::Lerp(FlatShare, 1.f, FMath::SmoothStep(0.f, 1.f, Risen)) + Overshoot * FMath::Sin(Risen * UE_PI);
	Mound.Actor->SetActorScale3D(Mound.FullScale * FVector(1.f, 1.f, Height));
	if (Mound.Material.IsValid())
	{
		const float Sagged = FMath::Clamp((Age - PurpleDeathDevour::SinkSeconds) / SagSeconds, 0.f, 1.f);
		Mound.Material->SetScalarParameterValue(MorphName, 1.f - Sagged);
		Mound.Material->SetScalarParameterValue(GrowInName, 1.f);
		Mound.Material->SetScalarParameterValue(WitherName,
		                                        FMath::Clamp((Time - Mound.DrySince) / PurpleDeathDevour::DrySeconds, 0.f, 1.f));
	}
}

void FPurpleDeathDevourMounds::Tick(UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathDevourMounds;
	const float Time = Growth.GetGrowthTime();
	const bool bLook = Time >= M_NextLookTime || M_NextLookTime > Time + LookSeconds;
	M_NextLookTime = bLook ? Time + LookSeconds : M_NextLookTime;
	for (FMound& Mound : M_Mounds)
	{
		const float Age = Time - Mound.Entry.Time;
		if (bLook)
		{
			const bool bIsWet = Growth.IsCovered(Mound.Entry.Location);
			Mound.DrySince = bIsWet ? PurpleDeath::Never : FMath::Min(Mound.DrySince, Time);
		}
		const bool bMoves = Age < PurpleDeathDevour::SinkSeconds;
		if (bMoves || bLook)
		{
			Pose(Mound, Time);
		}
	}
}

void FPurpleDeathDevourMounds::Capture(FPurpleDeathDevourNews& Out) const
{
	for (const FMound& Mound : M_Mounds)
	{
		Out.Taken.Add(Mound.Entry);
	}
}
