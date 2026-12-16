// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlayerStatesTestSubsystem.generated.h"

/**
 * @brief Headless check of the per-player lookups (FRTSPlayerStates, URTSPlayerStatesSubsystem): launch a map with
 * -PlayerStatesValidate (-game). It checks that player 1 resolves to the first controller and its managers, that
 * every other owner has no state, and that a registered slot resolves to its own controller.
 * Logs RTS_PLAYER_STATES_TEST CHECK PASS/FAIL lines and one RESULT line, then quits.
 */
UCLASS()
class UPlayerStatesTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void RunChecks();
	void CheckPlayerOneIsTheFirstController();
	void CheckOwnersWithoutState();
	void CheckRegisteredSlot();
	void CheckRemoteViews();
	void Finish();

	double M_FirstTickRealSeconds = 0.0;
	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;
	bool bM_HasRun = false;
	bool bM_HasRequestedExit = false;
};
