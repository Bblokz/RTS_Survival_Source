// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the chimney without a base around it: PDChimney.Release, PDChimney.Sleep 1 or 0, PDChimney.Damage 0.5
// (share of its health) work on every chimney of the map. PDChimney.Spawn [player x y yaw] puts one there, or without a place on
// the ground in the middle of the screen.

#if !UE_BUILD_SHIPPING

#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PDCloudChimneyComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "UObject/UObjectIterator.h"

namespace PDChimneyCommandsPrivate
{
	void ForEachChimney(const UWorld* const World, const TFunctionRef<void(UPDCloudChimneyComponent&)> Do)
	{
		for (TObjectIterator<UPDCloudChimneyComponent> It; It; ++It)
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

	void Damage(const UPDCloudChimneyComponent& Chimney, const float Share)
	{
		const UHealthComponent* const Health = Chimney.GetOwner()->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Chimney.GetOwner()->TakeDamage(Share * Health->GetMaxHealth(), FDamageEvent(), nullptr, nullptr);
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
		UClass* const ChimneyClass = LoadClass<AActor>(
			nullptr, TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/CloudChimney/BP_PD_CloudChimney.BP_PD_CloudChimney_C"));
		FVector Place;
		if (not IsValid(World) || ChimneyClass == nullptr || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDChimney.Spawn: no ground or no Blueprint"));
			return;
		}
		const uint8 Player = static_cast<uint8>(FMath::RoundToInt(GetNumber(Words, 0, 1.f)));
		const FTransform Where(FRotator(0.f, GetNumber(Words, 3, 0.f), 0.f), Place);
		const AActor* const Chimney = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, ChimneyClass, Where, Player);
		UE_LOG(LogTemp, Display, TEXT("PDCHIMNEY spawned %s at %s"), *GetNameSafe(Chimney), *Place.ToCompactString());
	}

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDChimney.Spawn"), TEXT("Puts a Cloud Chimney on the ground: [player x y yaw], or nothing for the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words);
		}));

	FAutoConsoleCommandWithWorldAndArgs ReleaseCommand(
		TEXT("PDChimney.Release"), TEXT("Every Cloud Chimney blows its large cloud."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ForEachChimney(World, [](UPDCloudChimneyComponent& Chimney) { Chimney.Release(); });
		}));

	FAutoConsoleCommandWithWorldAndArgs SleepCommand(
		TEXT("PDChimney.Sleep"), TEXT("1 = every Cloud Chimney falls asleep, 0 = it wakes."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const bool bAsleep = GetNumber(Words, 0, 1.f) > 0.f;
			ForEachChimney(World, [bAsleep](UPDCloudChimneyComponent& Chimney) { Chimney.SetAsleep(bAsleep); });
		}));

	FAutoConsoleCommandWithWorldAndArgs DamageCommand(
		TEXT("PDChimney.Damage"), TEXT("Takes this share of its full health from every Cloud Chimney; 1 kills it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const float Share = GetNumber(Words, 0, 0.1f);
			ForEachChimney(World, [Share](const UPDCloudChimneyComponent& Chimney) { Damage(Chimney, Share); });
		}));
}

#endif
