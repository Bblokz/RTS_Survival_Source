// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderPlayTestSubsystem.generated.h"

class ANavigationData;
class UNavigationSystemV1;
struct FWorldBuilderDocument;
struct FWorldBuilderGroup;

/**
 * @brief Plays the map that the builder test saved, started with -RTSWorldBuilderPlayTest on any level: starts a skirmish
 * on it as the lobby does and checks the ground, objects, navmesh and the AI. Pictures go to
 * -RTSWorldBuilderShots=<folder>; logs RTS_WORLDBUILDER_PLAY_TEST RESULT PASS or FAIL.
 */
UCLASS()
class UWorldBuilderPlayTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void Launch();
	/** Presses the button of the start screen, once it is there. */
	void StartGame() const;
	void BeginMatchChecks();
	void CheckGround();
	void CheckNavmesh();
	void CheckView();
	void CheckPath(UNavigationSystemV1& Navigation, const ANavigationData& NavData, const FVector& From, const FVector& To);
	void CheckObjects();
	void FinishMatchChecks();
	/** Mission maps, chosen with -RTSWorldBuilderMission. */
	/** Remembers how far patrols and waves have been from their place. */
	void WatchMarches();
	/** Looks for the message and the revealed region of the first trigger. */
	void WatchTriggers();
	void CheckForces();
	/** The triggers that happen without the player, and what followed from them. */
	void CheckTriggers();
	void CheckForce(const FWorldBuilderGroup& Group);
	/** The starting resources, the units that cannot be trained, the marks of the regions and whose the buildings are. */
	void CheckPlayerRules();
	/** Destroys what the enemy must lose, or with -RTSWorldBuilderLose what the player must protect. */
	void DestroyTargets();
	/** Keeps a unit of the player in the regions of the objectives, so they are reached and held. */
	void KeepPlayerAlive();
	void VisitRegions();
	void CheckEnd();
	TSharedPtr<FWorldBuilderDocument> LoadTestMap() const;
	void Check(bool bCondition, const FString& Name, const FString& Details = FString());
	void TakePicture(const FString& Name) const;
	void Finish();

	bool bM_IsFinished = false;
	bool bM_ChecksStarted = false;
	bool bM_HasPictureOfBase = false;
	int32 M_FailedChecks = 0;
	// By key of the group.
	TMap<int32, double> M_FarthestCm;
	TSharedPtr<FWorldBuilderDocument> M_WatchedMap;
	int32 M_AIActorsAtStart = 0;
	double M_FirstTickSeconds = 0.0;
	double M_MatchStartSeconds = 0.0;
	double M_MatchSeconds = 0.0;
	// Mission maps: when the targets were destroyed.
	double M_TargetsDestroyedSeconds = 0.0;
	TWeakObjectPtr<AActor> M_Visitor;
	bool bM_HasSeenMessage = false;
	bool bM_HasSeenReveal = false;
	// Set once the result is logged; the process exits when it is reached, so the last picture is written.
	double M_ExitSeconds = 0.0;
};
