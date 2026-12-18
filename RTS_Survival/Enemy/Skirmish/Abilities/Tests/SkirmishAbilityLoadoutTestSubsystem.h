// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "SkirmishAbilityLoadoutTestSubsystem.generated.h"

class AAircraftMaster;
class ASkirmishEnemyController;
class USkirmishAbilityLoadoutComponent;
class USkirmishPerceptionComponent;

/**
 * @brief -SkirmishAbilities on RTS_ToCopySmall (run with -SkirmishDifficulty=Normal): a Soviet skirmish AI hostile to
 * the human plays its first game minutes. It must draw the difficulty's number of slots, send nothing before a slot's
 * unlock minute, never strike a hostile base on Normal, fly its recon with aircraft that belong to it, and see the
 * human's units or structures through that recon. At minute 11 an invulnerable human group stands in the open field
 * between the bases: the light strike must be sent at it once unlocked, not at the human base.
 */
UCLASS()
class USkirmishAbilityLoadoutTestSubsystem : public UTickableWorldSubsystem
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

#if RTS_WITH_MAP_TESTS
	bool StartScenario();
	void SampleAircraft();
	/** The map's human army is gone by the strike unlock: puts a hostile group in the open field to strike at. */
	void SpawnFieldTargets();
	/** @return Empty when every sent ability kept its slot's rules; else why not. */
	FString CheckExecutions() const;
	void LogStatus(double Now) const;
	void FinishScenario();
	void Finish(bool bPassed, const FString& Reason);
	USkirmishAbilityLoadoutComponent* GetLoadout() const;
	USkirmishPerceptionComponent* GetPerception() const;

	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_NextStatusTime = 0.0;
	double M_ScenarioStartGameTime = 0.0;
	bool bM_Finished = false;
	FVector M_BaseAnchor = FVector::ZeroVector;

	// Aircraft present before the AI could send any: map props and other systems' planes.
	TSet<TWeakObjectPtr<AAircraftMaster>> M_InitialAircraft;
	// Aircraft that appeared later, by owner: the AI's ability aircraft must fly for player 3.
	TSet<TWeakObjectPtr<AAircraftMaster>> M_NewAircraftOfAI;
	TSet<TWeakObjectPtr<AAircraftMaster>> M_NewAircraftOfOthers;
	double M_FirstAirDropFieldGameTime = -1.0;
	int32 M_FieldTargetsSpawned = 0;
	bool bM_FieldTargetsTried = false;
#endif
};
