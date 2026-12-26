// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderCoopTestSubsystem.generated.h"

class AWorldBuilderCoopStatus;

/**
 * @brief Checks both sides of a co-op match on the map that the builder test saved, started with -RTSWorldBuilderCoopTest
 * beside the switches of the Berlin co-op launcher, which hosts and joins (see wb_coop_test.sh). The host ends the match
 * with -RTSWorldBuilderCoopEnd=victory or defeat. On a skirmish map defeat takes the base of the host's team and victory
 * the bases of all others. Logs RTS_WORLDBUILDER_COOP_TEST RESULT PASS or FAIL on each side.
 */
UCLASS()
class UWorldBuilderCoopTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	bool GetIsHost() const;
	/** Pictures of the lobby; with -RTSWorldBuilderCoopEnd=lobby the host picks the map alone and leaves. */
	void WatchLobby(double Now);
	void PickMapAlone() const;
	/** The map itself: ground and objects must be the same on both PCs. */
	void CheckMap();
	void KeepCameraStill() const;
	/** Each person must look at their own headquarters. */
	void CheckView();
	/** Both headquarters, the enemy and the objectives, as this side sees them. */
	void CheckForces();
	void CheckCoopForces(const AWorldBuilderCoopStatus* Status);
	/** Its base, its units and what lands belong to the army that the map chose. */
	void CheckGermanEnemy();
	/** Remembers whether this side has seen units at the place of the air drop. */
	void WatchGermanDrop();
	/** Remembers whether this side has read the message of the first trigger. */
	void WatchMessage();
	/** Remembers which films this side has seen, and whether the objectives waited for the intro. */
	void WatchFilms();
	/** The intro, the flight and the title have played on this PC and have given the screen back. */
	void CheckFilms();
	/** Every player stands at its start, and exactly the other teams are hostile. */
	void CheckSkirmishForces();
	void CheckPlacedUnits();
	/** Skirmish: destroys everything that lets the losing teams build. */
	/** Destroys what the losing side can produce with. @return How many. */
	int32 DestroyBases() const;
	/** @return Everything that can still produce, by player. */
	FString ListProduction() const;
	/** Only on the host: destroys every target, or the guest's headquarters. */
	void EndMatch();
	void CheckEnd();
	void Check(bool bCondition, const FString& Name, const FString& Details = FString());
	void TakePicture(const FString& Name) const;
	void Finish();

	// Seconds since both PCs started the match together.
	double M_MatchStartSeconds = 0.0;
	double M_ExitSeconds = 0.0;
	bool bM_DestroysBases = false;
	// Since this side sees the custom map in the lobby.
	double M_LobbySeconds = 0.0;
	bool bM_HasLobbyPicture = false;
	int32 M_NextStage = 0;
	TSharedPtr<struct FWorldBuilderDocument> M_WatchedMap;
	bool bM_HasSeenMessage = false;
	bool bM_HasSeenGermanDrop = false;
	bool bM_HasSeenIntro = false;
	bool bM_HasIntroWaited = true;
	bool bM_HasSeenFilmLight = false;
	bool bM_HasHeardOwnSound = false;
	bool bM_HasSeenFlight = false;
	bool bM_HasSeenTitle = false;
	int32 M_FailedChecks = 0;
};
