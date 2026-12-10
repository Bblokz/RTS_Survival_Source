// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishHarvesterEscortTestSubsystem.generated.h"

class ASkirmishEnemyController;
class USkirmishHarvesterEscortComponent;

/**
 * @brief -SkirmishHarvesterEscort on RTS_ToCopySmall: a Soviet skirmish AI gets a T-34 harvester; a transport drops
 * one escort of the difficulty's list next to it; the escort follows the harvester along a route; once killed it is
 * replaced by a new drop; once the harvester is killed the escort loses its tag and joins the AI's army. Every
 * vehicle of every difficulty list must have an async spawner row.
 */
UCLASS()
class USkirmishHarvesterEscortTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	UPROPERTY()
	TWeakObjectPtr<ASkirmishEnemyController> M_Controller;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Harvester;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_FirstEscort;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_LastEscort;

#if RTS_WITH_MAP_TESTS
	enum class EPhase : uint8
	{
		WaitHarvester,
		WaitEscort,
		Follow,
		WaitReplacement,
		WaitRelease
	};

	bool StartScenario();
	bool CheckSpawnerRows() const;
	void TickWaitHarvester(double Now);
	void TickWaitEscort(double Now);
	void TickFollow(double Now);
	void TickWaitReplacement(double Now);
	void TickWaitRelease(double Now);
	USkirmishHarvesterEscortComponent* GetEscortComponent() const;
	bool GetIsEscortVehicleAllowed(const AActor& Escort) const;
	void OrderHarvesterToRoutePoint(int32 Index);
	void Kill(AActor* Actor) const;
	void SetPhase(EPhase Phase, double Now);
	void Finish(bool bPassed, const TCHAR* Reason);

	EPhase M_Phase = EPhase::WaitHarvester;
	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_PhaseStartTime = 0.0;
	double M_NextStatusTime = 0.0;
	bool bM_Finished = false;
	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;

	FVector M_BaseAnchor = FVector::ZeroVector;
	TArray<FVector> M_Route;
	int32 M_RouteIndex = 0;
	double M_RoutePointOrderedTime = 0.0;
	float M_MaxFollowDistance = 0.f;
	float M_MaxSettledDistance = 0.f;
	int32 M_SettledSamples = 0;
#endif
};
