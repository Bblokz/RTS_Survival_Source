// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the Kiln without a base around it: PDKiln.Sleep 1 or 0, PDKiln.Damage 0.5
// (share of its health) work on every Kiln of the map. PDKiln.Spawn [player x y yaw] puts one there, or without a place on
// the ground in the middle of the screen. PDKiln.Target puts a tank there in the same way.

#if !UE_BUILD_SHIPPING

#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PDGlassKilnComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "UObject/UObjectIterator.h"

namespace PDGlassKilnCommandsPrivate
{
	void ForEachKiln(const UWorld* const World, const TFunctionRef<void(UPDGlassKilnComponent&)> Do)
	{
		for (TObjectIterator<UPDGlassKilnComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && IsValid(It->GetOwner()))
			{
				Do(**It);
			}
		}
	}

	float GetNumber(const TArray<FString>& Words, const int32 Index, const float Default)
	{
		return Words.IsValidIndex(Index) ? FCString::Atof(*Words[Index]) : Default;
	}

	void Damage(const UPDGlassKilnComponent& Kiln, const float Share)
	{
		const UHealthComponent* const Health = Kiln.GetOwner()->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Kiln.GetOwner()->TakeDamage(Share * Health->GetMaxHealth(), FDamageEvent(), nullptr, nullptr);
		}
	}

	/** @return False when nothing solid is below the place, or in front of the camera. */
	bool TryFindGround(const UWorld& World, const TArray<FString>& Words, FVector& OutPlace)
	{
		constexpr float FarCm = 50000.f;
		constexpr int32 WordsWithPlace = 3;
		FVector Start(GetNumber(Words, 1, 0.f), GetNumber(Words, 2, 0.f), FarCm / 2.f);
		FVector Direction = FVector::DownVector;
		if (Words.Num() < WordsWithPlace)
		{
			const APlayerController* const Player = World.GetFirstPlayerController();
			if (not IsValid(Player))
			{
				return false;
			}
			FRotator View;
			Player->GetPlayerViewPoint(Start, View);
			Direction = View.Vector();
		}
		FHitResult Hit;
		const bool bHit = World.LineTraceSingleByObjectType(Hit, Start, Start + Direction * FarCm,
		                                                    FCollisionObjectQueryParams(ECC_WorldStatic));
		OutPlace = Hit.ImpactPoint;
		return bHit;
	}

	const TCHAR* const KilnPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/GlassKiln/BP_PD_GlassKiln.BP_PD_GlassKiln_C");
	const TCHAR* const TargetPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");

	void Spawn(UWorld* const World, const TArray<FString>& Words, const TCHAR* const ClassPath)
	{
		UClass* const KilnClass = LoadClass<AActor>(nullptr, ClassPath);
		FVector Place;
		if (not IsValid(World) || KilnClass == nullptr || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDKiln.Spawn: no ground or no Blueprint"));
			return;
		}
		const uint8 Player = static_cast<uint8>(FMath::RoundToInt(GetNumber(Words, 0, 1.f)));
		const FTransform Where(FRotator(0.f, GetNumber(Words, 3, 0.f), 0.f), Place);
		const AActor* const Kiln = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, KilnClass, Where, Player);
		UE_LOG(LogTemp, Display, TEXT("PDKILN spawned %s at %s"), *GetNameSafe(Kiln), *Place.ToCompactString());
	}

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDKiln.Spawn"), TEXT("Puts a Glass Kiln on the ground: [player x y yaw], or nothing for the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words, KilnPath);
		}));

	FAutoConsoleCommandWithWorldAndArgs TargetCommand(
		TEXT("PDKiln.Target"), TEXT("Puts a T-34 on the ground for the bow to shoot at: [player x y yaw]."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words, TargetPath);
		}));

	FAutoConsoleCommandWithWorldAndArgs SleepCommand(
		TEXT("PDKiln.Sleep"), TEXT("1 = every Glass Kiln falls asleep, 0 = it wakes."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const bool bAsleep = GetNumber(Words, 0, 1.f) > 0.f;
			ForEachKiln(World, [bAsleep](UPDGlassKilnComponent& Kiln) { Kiln.SetAsleep(bAsleep); });
		}));

	FAutoConsoleCommandWithWorldAndArgs DamageCommand(
		TEXT("PDKiln.Damage"), TEXT("Takes this share of its full health from every Glass Kiln; 1 kills it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const float Share = GetNumber(Words, 0, 0.1f);
			ForEachKiln(World, [Share](const UPDGlassKilnComponent& Kiln) { Damage(Kiln, Share); });
		}));
}

#endif
