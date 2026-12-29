// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathSpineTestVictim.generated.h"

/** @brief Stands still and writes down when a spine hurts it. Only for the tests of the spines. */
UCLASS(NotBlueprintable, NotPlaceable)
class APurpleDeathSpineTestVictim final : public AActor
{
	GENERATED_BODY()

public:
	APurpleDeathSpineTestVictim()
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	}

	virtual float TakeDamage(const float Damage, const FDamageEvent&, AController*, AActor*) override
	{
		const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
		Hits.Add({Growth != nullptr ? Growth->GetGrowthTime() : 0.f, Damage});
		return Damage;
	}

	struct FHit
	{
		float Time = 0.f;
		float Damage = 0.f;
	};
	TArray<FHit> Hits;
};
