// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDUnitsDuels.generated.h"

/**
 * @brief -PDUnitsDuels: lets creatures of the Purple Death and the ordinary units near them fight, for films. Something
 * else spawns them, such as a growth script: a creature and one ordinary unit at the same time. Whoever has nothing to do
 * attacks the other. The console command PDUnits.ClearDuel takes the pair away. Logs PD_DUELS; not in shipping.
 */
UCLASS()
class UPDUnitsDuels : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void ClearDuel();

private:
	double M_NextLook = 0.0;

	/** The newest creature, or null when there is none. */
	AActor* FindCreature() const;
	/** The nearest ordinary unit that was spawned together with the creature, or null. */
	AActor* FindOpponent(const AActor& Creature) const;
	/** @brief The units and guns the map itself has near this place would join in. */
	void ClearBystanders(const AActor& Creature) const;
	static void AttackWhenIdle(AActor& Unit, AActor& Enemy);
};
