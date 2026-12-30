// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the heart without a base around it: PDHeart.Rate 90, PDHeart.HardBeat, PDHeart.Eggs 2,
// PDHeart.Damage 0.5 (share of its health): these work on every heart of the map. PDHeart.Spawn [player x y yaw] puts one
// there, or without a place on the ground in the middle of the screen.

#if !UE_BUILD_SHIPPING

#include "Engine/DamageEvents.h"
#include "HAL/IConsoleManager.h"
#include "PDHeartComponent.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace PDHeartCommandsPrivate
{
	void ForEachHeart(const UWorld* const World, const TFunctionRef<void(UPDHeartComponent&)> Do)
	{
		for (TObjectIterator<UPDHeartComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && IsValid(It->GetOwner()))
			{
				Do(**It);
			}
		}
	}

	float GetNumber(const TArray<FString>& Words, const float Default)
	{
		return Words.IsEmpty() ? Default : FCString::Atof(*Words[0]);
	}

	void Damage(UPDHeartComponent& Heart, const float Share)
	{
		const UHealthComponent* const Health = Heart.GetOwner()->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Heart.GetOwner()->TakeDamage(Share * Health->GetMaxHealth(), FDamageEvent(), nullptr, nullptr);
		}
	}

	/** @return False when nothing solid is below the place, or in front of the camera. */
	bool TryFindGround(const UWorld& World, const TArray<FString>& Words, FVector& OutPlace)
	{
		constexpr float FarCm = 50000.f;
		FVector Start;
		FVector Direction = FVector::DownVector;
		constexpr int32 WordsWithPlace = 3;
		if (Words.Num() >= WordsWithPlace)
		{
			Start = FVector(FCString::Atof(*Words[1]), FCString::Atof(*Words[2]), FarCm / 2.f);
		}
		else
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
		if (not World.LineTraceSingleByObjectType(Hit, Start, Start + Direction * FarCm, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			return false;
		}
		OutPlace = Hit.ImpactPoint;
		return true;
	}

	void Spawn(UWorld* const World, const TArray<FString>& Words)
	{
		UClass* const HeartClass = LoadClass<AActor>(nullptr, TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Heart/BP_PD_Heart.BP_PD_Heart_C"));
		FVector Place;
		if (not IsValid(World) || HeartClass == nullptr || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDHeart.Spawn: no ground or no Blueprint"));
			return;
		}
		constexpr int32 YawWord = 3;
		const float Yaw = Words.IsValidIndex(YawWord) ? FCString::Atof(*Words[YawWord]) : 0.f;
		const uint8 Player = static_cast<uint8>(FMath::RoundToInt(GetNumber(Words, 1.f)));
		const AActor* const Heart = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, HeartClass, FTransform(FRotator(0.f, Yaw, 0.f), Place), Player);
		UE_LOG(LogTemp, Display, TEXT("PDHEART spawned %s at %s"), *GetNameSafe(Heart), *Place.ToCompactString());
	}

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDHeart.Spawn"), TEXT("Puts a heart on the ground: [player x y yaw], or nothing for the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words);
		}));

	FAutoConsoleCommandWithWorldAndArgs RateCommand(
		TEXT("PDHeart.Rate"), TEXT("Beats a minute of every heart; 0 = health and attacks decide."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			ForEachHeart(World, [&Words](UPDHeartComponent& Heart) { Heart.SetBeatRate(GetNumber(Words, 0.f)); });
		}));

	FAutoConsoleCommandWithWorldAndArgs HardBeatCommand(
		TEXT("PDHeart.HardBeat"), TEXT("One extra hard beat of every heart."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ForEachHeart(World, [](UPDHeartComponent& Heart) { Heart.PlayHardBeat(); });
		}));

	FAutoConsoleCommandWithWorldAndArgs EggsCommand(
		TEXT("PDHeart.Eggs"), TEXT("Shows 0 to 3 eggs on every heart."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			ForEachHeart(World, [&Words](UPDHeartComponent& Heart) { Heart.SetEggCount(FMath::RoundToInt(GetNumber(Words, 3.f))); });
		}));

	FAutoConsoleCommandWithWorldAndArgs DamageCommand(
		TEXT("PDHeart.Damage"), TEXT("Takes this share of its full health from every heart; 1 kills it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			ForEachHeart(World, [&Words](UPDHeartComponent& Heart) { Damage(Heart, GetNumber(Words, 0.1f)); });
		}));
}

#endif
