// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MissionDivisionEntryTypes.h"
#include "MissionDivisionEntryDirector.generated.h"

class AMissionDivisionEntryPoint;
struct FWorldMissionResult;

/**
 * @brief Brings the enemy world divisions of a mission into the map one by one. The mission manager owns it and hands it
 * its FMissionDivisionEntrySettings at BeginPlay; the divisions come from the world mission context (or the editor test
 * list), the places from the AMissionDivisionEntryPoint actors in the level. UI reads the schedule (division timer).
 */
UCLASS(ClassGroup = (Custom))
class RTS_SURVIVAL_API UMissionDivisionEntryDirector : public UActorComponent
{
	GENERATED_BODY()

public:
	UMissionDivisionEntryDirector();

	/** @return The director of the level's mission manager; null when the map has none. */
	static UMissionDivisionEntryDirector* Get(const UObject* WorldContextObject);

	/**
	 * @brief Builds the arrival schedule (divisions + entry points) and starts the clock when the settings say so.
	 * Runs once; the mission manager calls it from BeginPlay.
	 * @param Settings The manager's timing and test divisions.
	 */
	void InitDivisionEntries(const FMissionDivisionEntrySettings& Settings);

	// Starts the countdown to the first arrival; a second call does nothing. For maps whose clock starts FromBlueprint.
	void StartDivisionClock();

	bool GetIsClockRunning() const { return bM_IsClockRunning; }

	const TArray<FMissionDivisionArrival>& GetArrivals() const { return M_Arrivals; }

	/** @return Seconds until that arrival enters (0 once due); -1 while the clock has not started or the index is bad. */
	float GetSecondsUntilArrival(const int32 ArrivalIndex) const;

	/** @return The first arrival that is still Waiting; INDEX_NONE when none is left. */
	int32 GetNextWaitingArrivalIndex() const;

	int32 GetWaitingArrivalCount() const;

	/** @return Units of that arrival still alive and hostile to the player; 0 before it arrived or for a bad index. */
	int32 GetLivingUnitCount(const int32 ArrivalIndex) const;

	/**
	 * @brief What became of every scheduled division so far (not entered, survived, destroyed). Written into the
	 * campaign result when the mission reports it, so destroyed divisions leave the world map.
	 * @return One outcome per arrival, in arrival order.
	 */
	UFUNCTION(BlueprintPure, Category = "Division Entry")
	TArray<FWorldMissionDivisionOutcome> BuildDivisionOutcomes() const;

	FOnMissionDivisionArrivalsChanged OnArrivalsChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FMissionDivisionEntrySettings M_Settings;

	UPROPERTY()
	TArray<FMissionDivisionArrival> M_Arrivals;

	bool bM_IsInitialised = false;
	bool bM_IsClockRunning = false;
	FTimerHandle M_NextArrivalTimerHandle;

	TArray<FWorldMissionEnteringDivision> GatherEnteringDivisions() const;
	TArray<AMissionDivisionEntryPoint*> GatherEntryPoints() const;
	int32 GetAssignmentSeed() const;
	void BuildArrivalSchedule(const TArray<FWorldMissionEnteringDivision>& Divisions);
	void ScheduleNextArrivalTimer();
	void OnArrivalTimerDue();
	void StartArrival(const int32 ArrivalIndex);
	void HandleArrivalFinished(const int32 ArrivalIndex, const int32 SpawnedUnitCount,
	                           UEnemyDivisionArmySpawner* ArmySpawner);
	void SetArrivalStatus(const int32 ArrivalIndex, const EMissionDivisionArrivalStatus NewStatus);

	// Bound to URTSGameInstance::OnWorldMissionResultReporting while this mission runs; removed in EndPlay.
	FDelegateHandle M_ResultReportingHandle;

	void BindToWorldMissionResultReporting();
	void UnbindFromWorldMissionResultReporting();
	void HandleWorldMissionResultReporting(FWorldMissionResult& Result) const;
	FWorldMissionDivisionOutcome BuildDivisionOutcome(const int32 ArrivalIndex) const;
	// The "Enemy Division" circle on the minimap and tactical map, at the entry point.
	void ShowArrivalOnMiniMap(const int32 ArrivalIndex) const;
};
