// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the knot without a base around it: PDKnot.Enemy 90 (direction in degrees), PDKnot.Research 1 or 0,
// PDKnot.Sleep 1 or 0, PDKnot.Damage 0.5 (share of its health) work on every knot of the map. PDKnot.Spawn [player x y yaw] puts
// one there, or without a place on the ground in the middle of the screen.

#if !UE_BUILD_SHIPPING

#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PDNerveKnotComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "UObject/UObjectIterator.h"

namespace PDKnotCommandsPrivate
{
	void ForEachKnot(const UWorld* const World, const TFunctionRef<void(UPDNerveKnotComponent&)> Do)
	{
		for (TObjectIterator<UPDNerveKnotComponent> It; It; ++It)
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

	void Damage(const UPDNerveKnotComponent& Knot, const float Share)
	{
		const UHealthComponent* const Health = Knot.GetOwner()->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Knot.GetOwner()->TakeDamage(Share * Health->GetMaxHealth(), FDamageEvent(), nullptr, nullptr);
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
		UClass* const KnotClass = LoadClass<AActor>(
			nullptr, TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/NerveKnot/BP_PD_NerveKnot.BP_PD_NerveKnot_C"));
		FVector Place;
		if (not IsValid(World) || KnotClass == nullptr || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDKnot.Spawn: no ground or no Blueprint"));
			return;
		}
		const uint8 Player = static_cast<uint8>(FMath::RoundToInt(GetNumber(Words, 0, 1.f)));
		const FTransform Where(FRotator(0.f, GetNumber(Words, 3, 0.f), 0.f), Place);
		const AActor* const Knot = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, KnotClass, Where, Player);
		UE_LOG(LogTemp, Display, TEXT("PDKNOT spawned %s at %s"), *GetNameSafe(Knot), *Place.ToCompactString());
	}

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDKnot.Spawn"), TEXT("Puts a Nerve Knot on the ground: [player x y yaw], or nothing for the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words);
		}));

	FAutoConsoleCommandWithWorldAndArgs EnemyCommand(
		TEXT("PDKnot.Enemy"), TEXT("Every Nerve Knot feels an enemy in this direction of the map, in degrees."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			constexpr float DistanceCm = 800.f;
			const FVector Way = FRotator(0.f, GetNumber(Words, 0, 0.f), 0.f).Vector() * DistanceCm;
			ForEachKnot(World, [&Way](UPDNerveKnotComponent& Knot) { Knot.FeelEnemy(Knot.GetOwner()->GetActorLocation() + Way); });
		}));

	FAutoConsoleCommandWithWorldAndArgs ResearchCommand(
		TEXT("PDKnot.Research"), TEXT("1 = every Nerve Knot researches, 0 = it listens again."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const bool bResearches = GetNumber(Words, 0, 1.f) > 0.f;
			ForEachKnot(World, [bResearches](UPDNerveKnotComponent& Knot) { Knot.SetResearching(bResearches); });
		}));

	FAutoConsoleCommandWithWorldAndArgs SleepCommand(
		TEXT("PDKnot.Sleep"), TEXT("1 = every Nerve Knot falls asleep, 0 = it wakes."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const bool bAsleep = GetNumber(Words, 0, 1.f) > 0.f;
			ForEachKnot(World, [bAsleep](UPDNerveKnotComponent& Knot) { Knot.SetAsleep(bAsleep); });
		}));

	FAutoConsoleCommandWithWorldAndArgs DamageCommand(
		TEXT("PDKnot.Damage"), TEXT("Takes this share of its full health from every Nerve Knot; 1 kills it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const float Share = GetNumber(Words, 0, 0.1f);
			ForEachKnot(World, [Share](const UPDNerveKnotComponent& Knot) { Damage(Knot, Share); });
		}));
}

#endif
