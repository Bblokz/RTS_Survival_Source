// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the well without a base around it: PDWell.Sleep 1 or 0, PDWell.Damage 0.5
// (share of its health) work on every well of the map. PDWell.Spawn [player x y yaw] puts one there, or without a place on
// the ground in the middle of the screen.

#if !UE_BUILD_SHIPPING

#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PDWormWellComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "UObject/UObjectIterator.h"

namespace PDWormWellCommandsPrivate
{
	void ForEachWell(const UWorld* const World, const TFunctionRef<void(UPDWormWellComponent&)> Do)
	{
		for (TObjectIterator<UPDWormWellComponent> It; It; ++It)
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

	void Damage(const UPDWormWellComponent& Well, const float Share)
	{
		const UHealthComponent* const Health = Well.GetOwner()->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Well.GetOwner()->TakeDamage(Share * Health->GetMaxHealth(), FDamageEvent(), nullptr, nullptr);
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

	void Spawn(UWorld* const World, const TArray<FString>& Words)
	{
		UClass* const WellClass = LoadClass<AActor>(
			nullptr, TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/WormWell/BP_PD_WormWell.BP_PD_WormWell_C"));
		FVector Place;
		if (not IsValid(World) || WellClass == nullptr || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDWell.Spawn: no ground or no Blueprint"));
			return;
		}
		const uint8 Player = static_cast<uint8>(FMath::RoundToInt(GetNumber(Words, 0, 1.f)));
		const FTransform Where(FRotator(0.f, GetNumber(Words, 3, 0.f), 0.f), Place);
		const AActor* const Well = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, WellClass, Where, Player);
		UE_LOG(LogTemp, Display, TEXT("PDWELL spawned %s at %s"), *GetNameSafe(Well), *Place.ToCompactString());
	}

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDWell.Spawn"), TEXT("Puts a Worm Well on the ground: [player x y yaw], or nothing for the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words);
		}));

	FAutoConsoleCommandWithWorldAndArgs SleepCommand(
		TEXT("PDWell.Sleep"), TEXT("1 = every Worm Well falls asleep, 0 = it wakes."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const bool bAsleep = GetNumber(Words, 0, 1.f) > 0.f;
			ForEachWell(World, [bAsleep](UPDWormWellComponent& Well) { Well.SetAsleep(bAsleep); });
		}));

	FAutoConsoleCommandWithWorldAndArgs DamageCommand(
		TEXT("PDWell.Damage"), TEXT("Takes this share of its full health from every Worm Well; 1 kills it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const float Share = GetNumber(Words, 0, 0.1f);
			ForEachWell(World, [Share](const UPDWormWellComponent& Well) { Damage(Well, Share); });
		}));
}

#endif
