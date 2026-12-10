// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishPerceptionTestSubsystem.generated.h"

class ABuildingExpansion;
class ASkirmishEnemyController;
class UGlobalAbility;
class USkirmishConstructionComponent;
class USkirmishPerceptionComponent;
enum class EBuildingExpansionType : uint8;

/**
 * @brief -SkirmishPerception on RTS_ToCopySmall: a Soviet skirmish AI hostile to the human builds its base with its own
 * transports flying (no anti-air need, no anti-air position). The test then aims air strike abilities at the base
 * through the human's ability manager: the anti-air need rises, an anti-air position is queued and stands. A barrage
 * and a recon flight are told apart, a simulated armour sighting tops up anti-tank training. When the strikes stop the
 * need decays, and a destroyed position is not rebuilt.
 */
UCLASS()
class USkirmishPerceptionTestSubsystem : public UTickableWorldSubsystem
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

	// Stand-ins for the abilities the human clicks; the perception component only looks at their class.
	UPROPERTY()
	TArray<TObjectPtr<UGlobalAbility>> M_AirStrikeAbilities;

	UPROPERTY()
	TObjectPtr<UGlobalAbility> M_BarrageAbility;

	UPROPERTY()
	TObjectPtr<UGlobalAbility> M_ReconAbility;

#if RTS_WITH_MAP_TESTS
	enum class EPhase : uint8
	{
		Baseline,
		AirStrikes,
		Decay,
		AfterDecay
	};

	bool StartScenario();
	void TickBaseline(double Now);
	void TickAirStrikes(double Now);
	void TickDecay(double Now);
	void TickAfterDecay(double Now);

	/** @return Whether the baseline held: nothing perceived and nothing built for it. Finishes the test when not. */
	bool CheckBaseline();
	/** @return Whether the barrage, the recon flight and the armour sighting were told apart. Finishes when not. */
	bool CheckOtherReactions();
	void AimAbilityAtBase(UGlobalAbility* Ability);
	void SampleWorld();
	void LogStatus(double Now, const TCHAR* Phase);
	void DestroyAntiAirPositions();
	void Finish(bool bPassed, const TCHAR* Reason);

	USkirmishPerceptionComponent* GetPerception() const;
	USkirmishConstructionComponent* GetConstruction() const;
	ABuildingExpansion* FindStandingBuilding(EBuildingExpansionType Type) const;
	int32 CountBuildings(EBuildingExpansionType Type, bool bStandingOnly) const;
	double GetGameSeconds() const;

	EPhase M_Phase = EPhase::Baseline;
	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_PhaseStartTime = 0.0;
	double M_NextStatusTime = 0.0;
	bool bM_Finished = false;

	FVector M_BaseAnchor = FVector::ZeroVector;
	// Game seconds.
	double M_ScenarioStartGameTime = 0.0;
	double M_NextStrikeGameTime = 0.0;
	double M_DecayedGameTime = 0.0;

	int32 M_StrikesAimed = 0;
	bool bM_OtherAbilitiesAimed = false;
	bool bM_SawOwnAircraftOverBase = false;
	int32 M_PeakWantedPositions = 0;
	int32 M_PeakPositions = 0;
	int32 M_PeakStandingPositions = 0;
	int32 M_StartedAtDecay = 0;
	float M_PeakScore = 0.f;
#endif
};
