// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GrenadeComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "FlashbangComponent.generated.h"

/** Four seconds from falling to standing, independent of shell knockdown duration. */
UCLASS()
class UBehSquadConcussed : public UBehSquadKnockedDown
{
	GENERATED_BODY()

public:
	UBehSquadConcussed();

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

private:
	FAbilitySuppressionHandle M_InstantAbilityHold;
};

/** One thrown flashbang with a separate command card and cooldown from the squad's other grenades. */
UCLASS()
class UFlashbangComponent : public UGrenadeComponent
{
	GENERATED_BODY()

public:
	UFlashbangComponent();
	static void AddToEligibleSquad(ASquadController& Squad);

	/** @brief Shock each hostile squad reached by the burst once. The grenade actor handles normal splash damage. */
	/** @brief The flash of light alone, for the grenade a client is shown. */
	static void NetCopy_Flash(UWorld& World, const FVector& Location, float Radius);
	static void Detonate(UWorld& World, const FVector& Location, float Radius, int32 ThrowingPlayer);

private:
	static void Concuss(ASquadController& Squad, const FVector& Location);
};
