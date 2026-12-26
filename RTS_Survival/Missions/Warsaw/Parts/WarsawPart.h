// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

#include "WarsawPart.generated.h"

class AWarsawDirector;

/**
 * @brief One job of the Warsaw director (sites, trucks, convoys, enemies, screen). The director calls the functions in
 * this order: Begin once, Match with the starting state (instant for a checkpoint), then Step, Hear and Match in play.
 * @note Match must be idempotent: it makes the world look like the state, whatever it looked like before. Keep no
 * mission time in a part; ask the state.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API UWarsawPart : public UActorComponent
{
	GENERATED_BODY()

public:
	UWarsawPart();

	/** @brief Before any part begins: while they begin, parts already ask each other. */
	void JoinDirector(AWarsawDirector& Director);
	void BeginPart();

	/** @brief Makes the world look like the state. Called at the start and after every batch of events. */
	virtual void Match(const FWarsawState& State, bool bInstant) {}

	/** @brief One event of play; never called for what a checkpoint skipped. */
	virtual void Hear(const FWarsawEvent& Event) {}

	/** @param Seconds World seconds since the last step (about 0.25), not multiplied by the time-lapse. */
	virtual void Step(float Seconds) {}

	/** @brief A checkpoint was applied; spawn what the player and the enemy would have by now. */
	virtual void ApplyCheckpoint(const struct FWarsawCheckpoint& Checkpoint) {}

protected:
	// Data and controllers are ready.
	virtual void OnBegin() {}

	/** @return The director; valid from JoinDirector to the end of the map. */
	AWarsawDirector* GetDirector() const;

private:
	UPROPERTY()
	TWeakObjectPtr<AWarsawDirector> M_Director;
};
