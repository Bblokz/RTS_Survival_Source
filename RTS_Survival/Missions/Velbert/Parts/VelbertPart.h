// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

#include "VelbertPart.generated.h"

class AVelbertDirector;

/**
 * @brief One job of the Velbert director (sites, guns, enemies, column, screen). The director calls the functions in
 * this order: Begin once, Match with the starting state (instant for a checkpoint), then Step, Hear and Match in play.
 * @note Match must be idempotent: it makes the world look like the state, whatever it looked like before. Keep no
 * mission time in a part; ask the state.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API UVelbertPart : public UActorComponent
{
	GENERATED_BODY()

public:
	UVelbertPart();

	/** @brief Before any part begins: while they begin, parts already ask each other. */
	void JoinDirector(AVelbertDirector& Director);
	void BeginPart();

	/** @brief Makes the world look like the state. Called at the start and after every batch of events. */
	virtual void Match(const FVelbertState& State, bool bInstant) {}

	/** @brief One event of play; never called for what a checkpoint skipped. */
	virtual void Hear(const FVelbertEvent& Event) {}

	/** @param Seconds World seconds since the last step (about 0.25), not multiplied by the time-lapse. */
	virtual void Step(float Seconds) {}

	/** @brief A checkpoint was applied; spawn what the player and the enemy would have by now. */
	virtual void ApplyCheckpoint(const struct FVelbertCheckpoint& Checkpoint) {}

protected:
	// Data and controllers are ready.
	virtual void OnBegin() {}

	/** @return The director; valid from JoinDirector to the end of the map. */
	AVelbertDirector* GetDirector() const;

private:
	UPROPERTY()
	TWeakObjectPtr<AVelbertDirector> M_Director;
};
