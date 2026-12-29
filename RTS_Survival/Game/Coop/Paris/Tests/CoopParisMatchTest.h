// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisBots.h"
#include "CoopParisGroundWatch.h"
#include "CoopParisStuckTest.h"
#include "CoopParisMatchHelp.h"
#include "CoopParisNestTimes.h"
#include "CoopParisShaftTest.h"
#include "Subsystems/WorldSubsystem.h"

#include "CoopParisMatchTest.generated.h"

class UCoopParisDirector;
struct FCoopParisSnapshot;

/** The checks of a two-window match, in order. Every case uses a few of them. */
enum class ECoopParisTestStep : uint8
{
	Arrive,
	TakeCrowns,
	FirstNest,
	Growth,
	Metro,
	GuestLeaves,
	GuestReturns,
	Break,
	MotherNest,
	Win,
	Lose,
	HostQuits,
	PlayLong,
	ShootNest,
	TimeNest,
	WalkShaft,
	AttackMove,
	ShootArteries,
	Swallow,
	FreeCrown
};

/**
 * @brief Plays a whole match on Coop_Paris in two windows, started with -RTSParisTest=Win, Loss, Return, Quit, Long, Nest, NestTimes, Shaft, Held, Artery or Swallow beside the
 * switches of the Berlin co-op launcher (Tools/ParisMap/mission/run_case.sh). The host pushes the match on; both PCs
 * check what they see. Logs RTS_PARIS_TEST RESULT PASS or FAIL on each side.
 */
UCLASS()
class UCoopParisMatchTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	bool GetIsHost() const;
	/** @return Whether this is the world that the guest came back to. */
	bool GetHasReturned() const;
	void ChooseSteps();
	/** Host: gives the push that the step waits for. */
	void Act(ECoopParisTestStep Step);
	bool GetIsDone(ECoopParisTestStep Step) const;
	void Verify(ECoopParisTestStep Step);
	void VerifyArrival();
	void VerifyCrowns();
	void VerifyGrowth();
	void VerifyMetro();
	/** Moves this player's camera off the map once and notes where the match brings it back to, on both screens. */
	void StepCameraCheck(double Now);
	void VerifyCamera();
	/** Runs in every case on both PCs; only the case Shaft gives orders. */
	void StepShaft(ECoopParisTestStep Step, double Now);
	/** One squad alone does not beat the guards at the station, and this case is not about that fight. */
	void KillMetroGuards() const;
	void SendSquadToMetro() const;
	void KillArteries() const;
	/** With -RTSParisShowsEnd a long match that hangs is helped on to its win, so that one run shows the nests and the finale. */
	void HelpToTheEnd(double Now);
	/** @brief Lowers the hold to the share that belongs to this time, once for each step. @param Seconds Since the long match began. */
	void HelpAgainstHold(double Seconds);
	void DestroyGuestHeadquarters() const;
	void Leave() const;
	void Check(bool bCondition, const TCHAR* Name, const FString& Details = FString());
	void Finish(const FString& Reason);
	/** With -RTSParisShots and a drawn window: one picture every few seconds in Saved/Paris/mission/shots. */
	void TakePicture(double Now);
	/** From the battlefield to the tactical map and back, as the player's key does. */
	void ChangeView();
	void LookAtStep();
	bool GetHasGuestSeen(ECoopParisTestStep Step, double Now);

	const FCoopParisSnapshot& GetSnapshot() const;

	UPROPERTY()
	TObjectPtr<UCoopParisDirector> M_Director = nullptr;

	TArray<ECoopParisTestStep> M_Steps;
	int32 M_Step = INDEX_NONE;
	double M_StepSeconds = 0.0;
	float M_LastCeiling = 1.f;
	bool bM_HasHelpedHeart = false;
	double M_CameraPushedAt = 0.0;
	// Where the camera stood after the push.
	TOptional<double> M_CameraY;
	uint8 M_ArteriesSeen = 0;
	double M_ExitSeconds = 0.0;
	int32 M_FailedChecks = 0;
	double M_NextPictureSeconds = 0.0;
	int32 M_Pictures = 0;
	bool bM_IsPictureTurn = false;
	bool bM_ShowsMap = false;
	double M_ArrivedSeconds = 0.0;
#if RTS_WITH_MAP_TESTS
	FCoopParisBots M_Bots;
	FCoopParisMatchHelp M_Help;
	FCoopParisNestTimes M_NestTimes;
	FCoopParisShaftTest M_ShaftTest;
	FCoopParisStuckTest M_StuckTest;
	FCoopParisJumpWatch M_JumpWatch;
	FCoopParisGroundWatch M_GroundWatch;
#endif
};
