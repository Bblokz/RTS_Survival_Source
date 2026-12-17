// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HostVisibilityReadsValidateSubsystem.generated.h"

class AActor;
class AFowManager;

enum class EHostVisibilityReadsValidateStage : uint8
{
	WaitingForStart,
	// The three tanks join the fog after their start delay; the grid then needs a rebuild to hold them.
	WaitingForSources,
	// The grid was stopped and started again; it has no picture until its next rebuild.
	WaitingForRebuildAfterRestart,
	// The AI tank was moved next to the second human's tank; the grid follows within two rebuilds.
	WaitingForMove,
	ExitPending,
	Finished
};

/**
 * @brief Headless check of what reads the host's visibility grid once a second person plays
 * (FRTSHostVisibilityReads): launch RTS_ToCopySmall with -HostVisibilityReadsValidate (-game; no renderer needed).
 * It spawns a tank of player 2 (made human by the test), a tank of AI player 3 far away and a tank of player 1
 * next to the AI tank. First, with the reads off, the three target visibility functions must answer as the rule
 * without a grid does. Then player 2 becomes human: the AI tank is seen by player 2 only inside player 2's vision
 * or, once players 1 and 2 share a team, inside player 1's; the AI sees player 2's tank only inside its own vision.
 * A tank outside the map square, a grid that was just restarted and an unset owner are checked on the way, as is
 * an AI player on the second human's team, whose vision must not show that human's tank to the other AI players.
 * Last the body-contact rule of knockdown and vehicle crush and the switch through player registration are checked.
 * Logs RTS_HOST_VIS_READS_TEST CHECK PASS/FAIL lines, SETUP FAIL lines when a check could not be made, and one
 * RESULT line, then quits.
 */
UCLASS()
class UHostVisibilityReadsValidateSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	// ---- Bookkeeping ----
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	/** @brief Logs SETUP FAIL: a check could not be made at all. Counts as a failed check. */
	void FailSetup(const FString& Reason, const FString& Details = FString());
	void LogNote(const FString& Text) const;
	void EnterStage(const EHostVisibilityReadsValidateStage NewStage);
	void Finish();
	void TickExitPending();
	/** @return Whether the local controller exists; starts and unpauses the game as the player's start button does. */
	bool KeepGameRunning() const;

	// ---- Stages ----
	void TickWaitingForStart();
	/** @return False when a tank could not be spawned; the reason is logged as a setup failure. */
	bool SpawnTanks(const AFowManager& FowManager);
	void TickWaitingForSources();
	void TickWaitingForRebuildAfterRestart();
	void TickWaitingForMove();

	// ---- Checks ----
	/** @brief The AI tank stands far from the second human's tank: reads off, then on, then with a shared team. */
	void RunFarChecks();
	/** @brief Player 2 is human now and its tank is far from the AI tank. */
	void RunFarChecksWithSecondHuman(AActor& HumanTank, AActor& AITank, AActor& PlayerOneTank);
	/** @brief Players 1 and 2 share a team for the length of this call. */
	void RunSharedTeamChecks(AActor& AITank, AActor& PlayerOneTank);
	/**
	 * @brief The AI tank stands outside the map square for the length of this call: the grid has no answer there.
	 * @param AITank Stands outside the second human's vision on the way in and again on the way out.
	 */
	void RunOffMapChecks(AActor& AITank, const AFowManager& FowManager);
	/** @brief An unset owner (222) is judged as the first AI player, for every viewer. */
	void RunUnsetOwnerChecks(AActor& HumanTank, AActor& PlayerOneTank);
	/** @brief Stops and starts the grid: until its next rebuild the readers answer as without a grid. */
	void RunRestartChecks();
	/** @brief The restarted grid was rebuilt: the readers go by it again. */
	void RunAfterRestartChecks();
	/**
	 * @brief The AI player of the AI tank is on the second human's team for the length of this call.
	 * @param HumanTank Stands inside the vision of the AI tank.
	 */
	void RunAlliedAIChecks(AActor& HumanTank, const AFowManager& FowManager);
	/** @return False when no ground next to the second human's tank was found; logged as a setup failure. */
	bool MoveAITankNextToHumanTank();
	/** @brief The AI tank stands inside the vision of the second human's tank. */
	void RunNearChecks();
	/** @brief The rule knockdown and vehicle crush use for "hidden"; ends with the reads turned off. */
	void RunBodyContactChecks();
	/** @brief Registering a controller for slot 2 turns the reads on, unregistering turns them off. */
	void RunRegistrationChecks();
	/**
	 * @brief Checks that the three visibility functions answer for all three tanks as the rule without a grid does.
	 * @param Name Prefix of the check names: which moment of the test this is.
	 */
	void CheckTanksMatchRuleWithoutGrid(const TCHAR* Name);

	/** @brief Tells the grid whether a person drives the second human slot, the way player registration does. */
	void SetSecondSlotIsHuman(const bool bIsHuman) const;

	EHostVisibilityReadsValidateStage M_Stage = EHostVisibilityReadsValidateStage::WaitingForStart;
	double M_StageStartRealSeconds = 0.0;
	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;

	// Tank of the slot the test makes human.
	TWeakObjectPtr<AActor> M_HumanTank;
	TWeakObjectPtr<AActor> M_AITank;
	TWeakObjectPtr<AActor> M_PlayerOneTank;
	// Rebuild count of the grid when the tanks joined the fog or the AI tank was moved.
	int32 M_RebuildCountAtChange = INDEX_NONE;
};
