// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkirmishPerceptionRecord.h"
#include "SkirmishPerceptionSettings.h"
#include "TimerManager.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "SkirmishPerceptionComponent.generated.h"

class AAircraftMaster;
class ASkirmishEnemyController;
class UGameUnitManager;
class UGlobalAbilitiesManager;
class UGlobalAbility;

/**
 * @brief Created by ASkirmishEnemyController: keeps a decaying record of what the hostile players do to this AI (air
 * strikes and aircraft attacking over it, barrages, the army it sees) and turns it into needs. The construction planner
 * asks it how many anti-air positions the AI wants; the component itself tops up anti-tank and anti-infantry training
 * pressure. It never orders units, picks targets or changes attack timing.
 */
UCLASS(ClassGroup=(Custom))
class USkirmishPerceptionComponent : public UActorComponent
{
	GENERATED_BODY()
	friend class FCoopEnemyPolicy;
public:
	USkirmishPerceptionComponent();

	float GetNeedScore(ESkirmishPerceivedNeed Need) const;
	/** @return How many thresholds of the need are reached now: 0 = no need. */
	int32 GetNeedLevel(ESkirmishPerceivedNeed Need) const;
	/** @return The anti-air positions the base should have for the air attacks perceived lately. */
	int32 GetWantedAntiAirPositions() const;
	/** @return Where the recent air attacks on this AI's structures fell, blended; unset while none is remembered. */
	TOptional<FVector> GetAirAttackHotSpot() const;
	const FSkirmishPerceptionTuning& GetTuning() const;

	/**
	 * @brief Records one air attack by a hostile player. Called by the component's own observations.
	 * @param HostilePlayer Who attacked; ignored when not hostile to this AI.
	 * @param Location Where it fell or flew.
	 * @param Evidence Added to that player's air attack score.
	 * @param Source Short tag for the log (ability, aircraft).
	 */
	void ReportAirAttack(int32 HostilePlayer, const FVector& Location, float Evidence, const TCHAR* Source);
	void ReportBarrage(int32 HostilePlayer, const FVector& Location, float Evidence);

	int32 GetAirStrikeAbilitiesCounted() const { return M_Counters.AirStrikeAbilities; }
	int32 GetBarrageAbilitiesCounted() const { return M_Counters.BarrageAbilities; }
	int32 GetAircraftSightingsCounted() const { return M_Counters.AircraftSightings; }
	// Hostile units and structures seen inside this AI's own recon vision bubbles, summed over every look.
	int32 GetSeenThroughReconCount() const { return M_Counters.SeenThroughRecon; }
	int32 GetKnownHostileStructureCount() const { return M_KnownStructures.Num(); }
	/** @return Where the hostile structures this AI has seen stood when last seen (alive ones only). */
	TArray<FVector> GetKnownHostileStructureLocations() const;
	int32 GetTrainingTopUps(ESkirmishPerceivedNeed Need) const;
	bool GetIsListeningToHumanAbilities() const { return M_HumanAbilityHandle.IsValid(); }

#if RTS_WITH_MAP_TESTS
	/** Stands in for hostile units in vision: the scenario has no hostile army to look at. */
	void MapTest_ObserveStrength(int32 HostilePlayer, ESkirmishPerceivedThreat Threat, float Amount);
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Unset or missing: the code defaults of FSkirmishPerceptionTuning apply.
	UPROPERTY(EditAnywhere, Category = "Skirmish|Perception")
	TSoftObjectPtr<USkirmishPerceptionSettings> Settings;

private:
	/** Positions of this AI's own things, gathered once per look: what an attack must come close to to count. */
	struct FOwnAssets
	{
		TArray<FVector> Structures;
		TArray<FVector> Units;
	};

	/** Where an air strike ability was aimed, so its aircraft are not counted a second time. */
	struct FStrikeMarker
	{
		int32 Player = INDEX_NONE;
		FVector Location = FVector::ZeroVector;
		double Time = 0.0;
	};

	struct FPerceptionCounters
	{
		int32 AirStrikeAbilities = 0;
		int32 BarrageAbilities = 0;
		int32 AircraftSightings = 0;
		int32 SeenThroughRecon = 0;
		int32 TrainingTopUps[static_cast<int32>(ESkirmishPerceivedNeed::Count)] = {};
	};

	void BeginPlay_LoadTuning();
	void Think();
	void ReviewTraining();

	/** The human's ability manager appears after this controller; tried again each think until bound. */
	void TryBindHumanAbilities();
	void UnbindHumanAbilities();
	void OnHumanAbilityAimed(UGlobalAbility* Ability, const FVector& LineStart, const FVector& LineEnd);

	FOwnAssets GatherOwnAssets(const UGameUnitManager& UnitManager, int32 Player) const;
	/**
	 * @brief How much of an attack's evidence counts for where it fell.
	 * @param Assets This AI's structures and units.
	 * @param LineStart Start of the attack's strip; equal to LineEnd for a point.
	 * @param LineEnd End of the strip.
	 * @param OutNearest The point of the strip nearest the asset that made it count.
	 * @return 1 beside a structure, the unit share beside a unit only, 0 when it concerns nothing of this AI.
	 */
	float GetEvidenceShare(const FOwnAssets& Assets, const FVector& LineStart, const FVector& LineEnd,
	                       FVector& OutNearest) const;

	void ObserveAircraft(const FOwnAssets& Assets, uint8 HostileMask, double Now);
	/** @return Evidence of this aircraft now; 0 when it is no hostile aircraft attacking over the AI or was just counted. */
	float GetAircraftSightingEvidence(AAircraftMaster& Aircraft, const FOwnAssets& Assets, uint8 HostileMask,
	                                  double Now, int32& OutOwner);
	bool GetIsPartOfCountedStrike(int32 Player, const FVector& Location, double Now) const;

	void ObserveArmy(const UGameUnitManager& UnitManager, int32 Player, uint8 HostileMask, double Now);
	void ObserveArmyOfPlayer(const UGameUnitManager& UnitManager, int32 HostilePlayer,
	                         const TArray<TPair<FVector, double>>& Vision, double Now);
	/** Adds the vision of this AI's recon flights (their vision bubbles) and returns only those circles. */
	TArray<TPair<FVector, double>> AddReconVision(int32 Player, TArray<TPair<FVector, double>>& InOutVision) const;
	/** Remembers the hostile structures in vision; counts what recon saw. */
	void ObserveStructuresOfPlayer(const UGameUnitManager& UnitManager, int32 HostilePlayer,
	                               const TArray<TPair<FVector, double>>& Vision,
	                               const TArray<TPair<FVector, double>>& ReconVision);
	void CountSeenThroughRecon(const UGameUnitManager& UnitManager, int32 HostilePlayer,
	                           const TArray<TPair<FVector, double>>& ReconVision);

	void TopUpTrainingPressure(ESkirmishPerceivedNeed Need, int32 Level);
	void LogNeedChanges(double Now);
	void LogStatus(double Now);
	void BlendHotSpot(const FVector& Location);

	ASkirmishEnemyController* GetController() const;
	double GetNow() const;

	FSkirmishPerceptionTuning M_Tuning;
	FSkirmishPerceptionRecord M_Record;
	FPerceptionCounters M_Counters;

	TArray<FStrikeMarker> M_StrikeMarkers;
	// Hostile structures seen, with where they stood; recon and base targets of the ability loadout use them.
	TMap<TWeakObjectPtr<AActor>, FVector> M_KnownStructures;
	// When each aircraft over the AI may add evidence again.
	TMap<TWeakObjectPtr<AAircraftMaster>, double> M_AircraftNextCountTime;

	bool bM_HasHotSpot = false;
	FVector M_HotSpot = FVector::ZeroVector;

	int32 M_LoggedNeedLevels[static_cast<int32>(ESkirmishPerceivedNeed::Count)] = {};
	double M_NextStatusLogTime = 0.0;

	TWeakObjectPtr<UGlobalAbilitiesManager> M_HumanAbilityManager;
	FDelegateHandle M_HumanAbilityHandle;
	UPROPERTY()
	TWeakObjectPtr<UGlobalAbilitiesManager> M_GuestAimManager;
	FDelegateHandle M_GuestAimHandle;

	FTimerHandle M_ThinkTimer;
	FTimerHandle M_TrainingTimer;
};
