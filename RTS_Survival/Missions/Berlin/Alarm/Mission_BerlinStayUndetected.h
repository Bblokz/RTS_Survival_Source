// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"

#include "Mission_BerlinStayUndetected.generated.h"

class USoundBase;

/** What raised the Berlin alarm; picks the Soviet radio line and where the patrols go. */
UENUM(BlueprintType)
enum class EBerlinAlarmCause : uint8
{
	None,
	// A player unit entered a detection zone.
	Spotted,
	// A fleeing guard reached the Reichstag forecourt.
	RunnerArrived,
	// Player infantry entered the relay bunker at the Zoo tower.
	RelayBunker
};

/** Soviet rifleman radio (Russian, English subtitles) that plays once when the alarm goes off, one line per cause. */
USTRUCT(BlueprintType)
struct FBerlinAlarmLines
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Alarm Lines")
	ERTSPortraitTypes Portrait = ERTSPortraitTypes::SovietMosin;

	// Berlin_Alarm_Spotted.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm Lines")
	TObjectPtr<USoundBase> SpottedLine = nullptr;

	// Berlin_Alarm_RunnerArrived.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm Lines")
	TObjectPtr<USoundBase> RunnerArrivedLine = nullptr;

	// Berlin_Alarm_RelayBunker.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm Lines")
	TObjectPtr<USoundBase> RelayBunkerLine = nullptr;
};

/**
 * @brief C++ parent of Mission_Berlin_StayUndetected ("Prevent alarm": the stage whose failure is the alarm). The
 * Blueprint keeps its graph; natively this class filters which triggers may raise the alarm (since 2026-11-30 only a
 * fleeing Soviet reaching the Reichstag forecourt), remembers the cause and, when the Blueprint fails the stage, starts
 * the siren of the alarm megaphone at the Reichstag and sends every patrol (placed wave spawners, the Reichstag's own
 * patrols, the air-landed patrols) to attack the player HQ for good.
 */
UCLASS(Blueprintable, EditInlineNew)
class RTS_SURVIVAL_API UMission_BerlinStayUndetected : public UMissionBase
{
	GENERATED_BODY()

public:
	virtual void OnMissionFailed() override;
	virtual void OnCleanUpMission() override;

	EBerlinAlarmCause GetAlarmCause() const { return M_AlarmCause; }

	/** @return The cause's Soviet radio line; Mission_Berlin_ResponseForce plays it over the alarm cinematic. */
	UFUNCTION(BlueprintPure, Category = "Alarm")
	USoundBase* GetAlarmLine() const { return GetLineForCause(M_AlarmCause); }
	bool GetHasRespondedToAlarm() const { return bM_HasRespondedToAlarm; }

	/**
	 * @brief The "Prevent alarm" plate also carries the early patrols (owner 2026-12-02: the separate "Soviet patrols"
	 * plate is merged in). Writes AlarmObjectiveTitle + description with the living patrol unit count; call it from
	 * a repeated callback in the graph.
	 */
	UFUNCTION(BlueprintCallable, Category = "Alarm|Patrols")
	void RefreshPatrolObjectiveText();

	/** @return Living units of the placed patrol spawners in PatrolSpawnerIds; -1 before any of them spawned a wave. */
	UFUNCTION(BlueprintPure, Category = "Alarm|Patrols")
	int32 GetLivingPatrolUnitCount() const;

protected:
	// Plate title of the merged objective.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Patrols")
	FText AlarmObjectiveTitle = FText::FromString(TEXT("Prevent alarm"));

	// First paragraph of the plate: the alarm rule.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Patrols", meta = (MultiLine = true))
	FText AlarmObjectiveDescription = FText::FromString(
		TEXT("Prevent any Soviet unit from reaching the alarm at the Reichstag base."));

	// Second paragraph while patrol units live; {Count} = living units of all placed patrols.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Patrols", meta = (MultiLine = true))
	FText PatrolsRemainFormat = FText::FromString(TEXT(
		"Soviet patrols roam the city: {Count} {Count}|plural(one=unit remains,other=units remain). Take them out or "
		"avoid them; don't let them retreat to the Reichstag after contact!"));

	// Second paragraph once every patrol unit is gone (the alarm rule stays: garrison runners can still raise it).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Patrols", meta = (MultiLine = true))
	FText PatrolsClearedText = FText::FromString(TEXT("The Soviet patrols are gone. Stay quiet."));

	// SpawnerId of every placed patrol wave spawner counted on the plate (same list as Mission_Berlin_Patrols).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Patrols")
	TArray<FName> PatrolSpawnerIds = {
		FName(TEXT("BerlinPatrol_Central")), FName(TEXT("BerlinPatrol_North")), FName(TEXT("BerlinPatrol_South"))
	};

	virtual void OnTriggerAreaCallback(AActor* OverlappingActor, const int32 TriggerID,
	                                   ATriggerArea* TriggerVolume) override;

	virtual void OnMissionStartedNative() override;

	// On (owner 2026-12-02): runners sometimes get stuck on the way to the Reichstag. A runner still alive this long
	// after it started to flee raises the alarm as if it had reached the forecourt. Runners that fled before this
	// stage started count from the stage start.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Sources")
	bool bStuckRunnersRaiseAlarm = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Sources",
		meta = (ClampMin = "1.0", Units = "s", EditCondition = "bStuckRunnersRaiseAlarm"))
	float StuckRunnerAlarmSeconds = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	FBerlinAlarmLines AlarmLines;

	// Off (owner 2026-11-30): the Mosin line is not played on the HUD portrait at the alarm, because
	// Mission_Berlin_ResponseForce plays it over its alarm cinematic (a cinematic would cut the portrait off).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	bool bPlayAlarmLineOnPortrait = false;

	// Off (owner 2026-11-30): a player unit in a BP_BerlinDetectionZone no longer raises the alarm; only fleeing units
	// do. The zone triggers still exist, their overlaps are dropped here.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Sources")
	bool bDetectionZonesRaiseAlarm = false;

	// Off (owner 2026-11-30, "only retreating units"): player infantry in the Zoo relay bunker no longer raises the
	// alarm. On restores the 2026-11-22 finale (holding the relay always brings the response force).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm|Sources")
	bool bRelayBunkerRaisesAlarm = false;

	// Actors with this tag get PlaySiren called at the alarm (the Rus_Bxp_Megaphone alarm at the Reichstag forecourt);
	// the siren loops until the megaphone is destroyed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	FName AlarmSirenActorTag = FName(TEXT("BerlinReichstagAlarm"));

	// On (owner 2026-12-01): the alarm starts every placed AEnemyRunwaySortieBase (the boulevard Sturmoviks); their
	// first take-off follows after the sortie data's FirstSortieDelaySeconds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	bool bStartRunwaySortiesOnAlarm = true;

	// On (owner 2026-11-30): at the alarm every patrol attacks the player base and stays on the attack. Off: the
	// 2026-11-25 converge (the patrols go to the HQ and return to their routes after a fight).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	bool bPatrolsStayOnAttack = true;

	// True: the patrols attack-move to the player HQ. False (or no HQ): to where the alarm unit was seen.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	bool bPatrolsAttackPlayerHQ = true;

	// Seconds after a patrol group first fights before it breaks off and returns to its route.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm", meta = (ClampMin = "0.0"))
	float PatrolCombatSecondsBeforeReturn = 20.f;

	// Seconds after the alarm before fights count for the return above (owner 2026-11-25: by then the patrols are
	// near the player); fights on the way to the HQ before that do not turn a group back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm", meta = (ClampMin = "0.0"))
	float PatrolCombatCheckDelaySeconds = 80.f;

	// Trigger ids the Blueprint gives its areas (BerlinMissionScripting.md, StayUndetected).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	int32 AlarmRelayBunkerTriggerId = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	int32 AlarmForecourtTriggerId = 2;

	// Every detection zone uses this id or higher.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm")
	int32 AlarmFirstZoneTriggerId = 100;

private:
	// The last trigger that can raise the alarm; the forecourt raises it only after a grace wait, so a later zone
	// entry in that window wins (rare; the line then names the zone).
	EBerlinAlarmCause M_AlarmCause = EBerlinAlarmCause::None;
	FVector M_AlarmLocation = FVector::ZeroVector;
	bool bM_HasRespondedToAlarm = false;

	// World seconds at which this stage started; the stuck-runner clock never starts earlier.
	double M_StageStartSeconds = 0.0;
	FTimerHandle M_StuckRunnerTimerHandle;

	void StartStuckRunnerWatch();
	void StopStuckRunnerWatch();
	void CheckStuckRunners();
	/** Raises the alarm through the Blueprint's RaiseAlarm (its guard flag), or fails the stage when that is missing. */
	void RaiseAlarmForStuckRunner(const AActor* Runner, const double FleeingSeconds);

	void RecordAlarmCandidate(const AActor* OverlappingActor, const int32 TriggerID);
	USoundBase* GetLineForCause(const EBerlinAlarmCause Cause) const;
	void RespondToAlarm();
	bool GetIsTriggerAllowedToRaiseAlarm(const int32 TriggerID) const;
	void StartAlarmSirens() const;
	void SendPatrolsToAttackPlayerBase() const;
	AActor* GetPlayerHQActor() const;

	/** @return The location of the player unit closest to the runner, or the runner's own location if none. */
	FVector GetClosestPlayerUnitLocation(const FVector& From) const;

	/** @return Where the patrols attack-move to: the player HQ, or the alarm spot without an HQ. */
	FVector GetPatrolTargetLocation() const;
};
