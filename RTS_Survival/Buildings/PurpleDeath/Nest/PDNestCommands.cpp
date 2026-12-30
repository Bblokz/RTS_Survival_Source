// Copyright (C) Bas Blokzijl - All rights reserved.
// Console commands to try the nest without a base around it: PDNest.Cut 1 or 0, PDNest.Hatch, PDNest.Damage 0.5
// (share of its health) work on every nest of the map. PDNest.Spawn [player x y yaw] puts one there, or without a place on
// the ground in the middle of the screen.

#if !UE_BUILD_SHIPPING

#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PDNestComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "UObject/UObjectIterator.h"

namespace PDNestCommandsPrivate
{
	void ForEachNest(const UWorld* const World, const TFunctionRef<void(UPDNestComponent&)> Do)
	{
		for (TObjectIterator<UPDNestComponent> It; It; ++It)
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

	void Damage(const UPDNestComponent& Nest, const float Share)
	{
		const UHealthComponent* const Health = Nest.GetOwner()->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Nest.GetOwner()->TakeDamage(Share * Health->GetMaxHealth(), FDamageEvent(), nullptr, nullptr);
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
		UClass* const NestClass = LoadClass<AActor>(
			nullptr, TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Nest/BP_PD_Nest.BP_PD_Nest_C"));
		FVector Place;
		if (not IsValid(World) || NestClass == nullptr || not TryFindGround(*World, Words, Place))
		{
			UE_LOG(LogTemp, Error, TEXT("PDNest.Spawn: no ground or no Blueprint"));
			return;
		}
		const uint8 Player = static_cast<uint8>(FMath::RoundToInt(GetNumber(Words, 0, 1.f)));
		const FTransform Where(FRotator(0.f, GetNumber(Words, 3, 0.f), 0.f), Place);
		const AActor* const Nest = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, NestClass, Where, Player);
		UE_LOG(LogTemp, Display, TEXT("PDNEST spawned %s at %s"), *GetNameSafe(Nest), *Place.ToCompactString());
	}

	FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("PDNest.Spawn"), TEXT("Puts a Nest on the ground: [player x y yaw], or nothing for the middle of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			Spawn(World, Words);
		}));

	FAutoConsoleCommandWithWorldAndArgs CutCommand(
		TEXT("PDNest.Cut"), TEXT("1 = every Nest loses its living ground, 0 = it has it again."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const bool bIsConnected = GetNumber(Words, 0, 1.f) <= 0.f;
			ForEachNest(World, [bIsConnected](UPDNestComponent& Nest) { Nest.SetConnected(bIsConnected); });
		}));

	FAutoConsoleCommandWithWorldAndArgs HatchCommand(
		TEXT("PDNest.Hatch"), TEXT("Every Nest opens one ripe egg. PDEgg.Grow 5 fills all cups first."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			ForEachNest(World, [](UPDNestComponent& Nest) { Nest.HatchEgg(); });
		}));

	FAutoConsoleCommandWithWorldAndArgs DamageCommand(
		TEXT("PDNest.Damage"), TEXT("Takes this share of its full health from every Nest; 1 kills it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
		{
			const float Share = GetNumber(Words, 0, 0.1f);
			ForEachNest(World, [Share](const UPDNestComponent& Nest) { Damage(Nest, Share); });
		}));
}

#endif
