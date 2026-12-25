// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownTimer.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"

#include "WorldBuilderCoopStatus.generated.h"

/** How a match of two people on a custom map stands for one of them. */
UENUM()
enum class EWorldBuilderCoopResult : uint8
{
	Running,
	Victory,
	Defeat,
	// Something of the map could not start, so nobody can win.
	Stopped,
	// The host left a skirmish before it was decided.
	HostLeft
};

/**
 * @brief Tells the second player how the objectives or players of a custom map stand and how the match ended. Both PCs
 * make this actor under the same name while the map is applied; only the host writes it.
 */
UCLASS(NotPlaceable)
class AWorldBuilderCoopStatus : public AInfo
{
	GENERATED_BODY()

public:
	AWorldBuilderCoopStatus();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The host calls this before anything can happen, so the second player's PC knows its own empty copy from the real one. */
	void SetIsFromHost();
	/** Both PCs play the intro when this arrives. */
	void SetHasBegunIntro();
	void SetObjectivesLeft(const TArray<int32>& ObjectivesLeft);
	/** @param Triggers How many triggers of the map have run. */
	void SetHappenedTriggers(uint32 Triggers);
	/** @param Actions FWorldBuilderShownActions::GetAll. */
	void SetShownActions(const TArray<FWorldBuilderShownAction>& Actions);
	/** @param Timers The clocks of triggers that both players see. */
	void SetShownTimers(const TArray<FWorldBuilderShownTimer>& Timers);
	/** The match is over for both. */
	void SetResult(EWorldBuilderCoopResult Result);
	/**
	 * @brief The match is decided for one of the two; the other may play on.
	 * @param Human Player 1 or 2.
	 * @param Result How it ended for that player.
	 */
	void SetResultOf(int32 Human, EWorldBuilderCoopResult Result);
	/** @param Players A bit for each player that is out of a skirmish. */
	void SetPlayersOut(uint8 Players);

	/** @return FWorldBuilderObjectiveProgress::Left of each objective of the map; empty until the enemy has arrived. */
	const TArray<int32>& GetObjectivesLeft() const { return M_ObjectivesLeft; }
	EWorldBuilderCoopResult GetResultOf(const int32 Human) const { return Human == 1 ? M_HostResult : M_GuestResult; }
	/** @return Whether the match is decided for both. */
	bool GetIsOver() const;
	uint8 GetPlayersOut() const { return M_PlayersOut; }
	uint32 GetHappenedTriggers() const { return M_HappenedTriggers; }
	const TArray<FWorldBuilderShownAction>& GetShownActions() const { return M_ShownActions; }
	const TArray<FWorldBuilderShownTimer>& GetShownTimers() const { return M_ShownTimers; }
	/** @return Whether this holds what the host knows; false until its first message has arrived. */
	bool GetIsFromHost() const { return bM_IsFromHost; }
	bool GetHasBegunIntro() const { return bM_HasBegunIntro; }

private:
	UPROPERTY(Replicated)
	bool bM_IsFromHost = false;

	UPROPERTY(Replicated)
	bool bM_HasBegunIntro = false;

	UPROPERTY(Replicated)
	TArray<int32> M_ObjectivesLeft;

	UPROPERTY(Replicated)
	EWorldBuilderCoopResult M_HostResult = EWorldBuilderCoopResult::Running;

	UPROPERTY(Replicated)
	EWorldBuilderCoopResult M_GuestResult = EWorldBuilderCoopResult::Running;

	UPROPERTY(Replicated)
	uint8 M_PlayersOut = 0;

	UPROPERTY(Replicated)
	uint32 M_HappenedTriggers = 0;

	UPROPERTY(Replicated)
	TArray<FWorldBuilderShownAction> M_ShownActions;

	UPROPERTY(Replicated)
	TArray<FWorldBuilderShownTimer> M_ShownTimers;
};
