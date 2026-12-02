// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Mission_BerlinStayUndetected.h"

#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Missions/Berlin/Reichstag/BerlinReichstagTrainingSubsystem.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace BerlinStayUndetectedConstants
{
	// The human player's number in the unit manager.
	constexpr uint8 HumanPlayer = 1;
	const FName PlaySirenFunctionName(TEXT("PlaySiren"));
	// The Blueprint graph's alarm function: guard flag, stop the fallback watch, OnMissionFailed.
	const FName RaiseAlarmFunctionName(TEXT("RaiseAlarm"));
	constexpr float StuckRunnerCheckIntervalSeconds = 1.f;
}

void UMission_BerlinStayUndetected::RefreshPatrolObjectiveText()
{
	const int32 LivingPatrolUnits = GetLivingPatrolUnitCount();
	if (LivingPatrolUnits < 0)
	{
		// The patrols have not spawned yet: only the alarm rule.
		SetMissionObjectiveText(AlarmObjectiveTitle, AlarmObjectiveDescription);
		return;
	}
	FFormatNamedArguments PatrolArguments;
	PatrolArguments.Add(TEXT("Count"), LivingPatrolUnits);
	const FText PatrolText = LivingPatrolUnits > 0
		                         ? FText::Format(PatrolsRemainFormat, PatrolArguments)
		                         : PatrolsClearedText;
	const FText Description = FText::Format(
		FText::FromString(TEXT("{0}\n{1}")), AlarmObjectiveDescription, PatrolText);
	SetMissionObjectiveText(AlarmObjectiveTitle, Description);
}

int32 UMission_BerlinStayUndetected::GetLivingPatrolUnitCount() const
{
	int32 LivingUnits = 0;
	int32 SpawnedWaves = 0;
	for (const FName& SpawnerId : PatrolSpawnerIds)
	{
		const AEnemyWaveSpawner* PatrolSpawner = AEnemyWaveSpawner::FindEnemyWaveSpawner(this, SpawnerId);
		if (not IsValid(PatrolSpawner))
		{
			continue;
		}
		LivingUnits += PatrolSpawner->GetLivingSpawnedUnitCount();
		SpawnedWaves += PatrolSpawner->GetSpawnedWaveCount();
	}
	return SpawnedWaves > 0 ? LivingUnits : INDEX_NONE;
}

void UMission_BerlinStayUndetected::OnTriggerAreaCallback(AActor* OverlappingActor, const int32 TriggerID,
                                                         ATriggerArea* TriggerVolume)
{
	if (not GetIsTriggerAllowedToRaiseAlarm(TriggerID))
	{
		// A switched-off source (detection zone, relay bunker): the Blueprint never hears of the overlap.
		return;
	}
	// Recorded first: the Blueprint may raise the alarm (OnMissionFailed) from inside this callback.
	RecordAlarmCandidate(OverlappingActor, TriggerID);
	Super::OnTriggerAreaCallback(OverlappingActor, TriggerID, TriggerVolume);
}

bool UMission_BerlinStayUndetected::GetIsTriggerAllowedToRaiseAlarm(const int32 TriggerID) const
{
	if (TriggerID >= AlarmFirstZoneTriggerId)
	{
		return bDetectionZonesRaiseAlarm;
	}
	if (TriggerID == AlarmRelayBunkerTriggerId)
	{
		return bRelayBunkerRaisesAlarm;
	}
	return true;
}

void UMission_BerlinStayUndetected::RecordAlarmCandidate(const AActor* OverlappingActor, const int32 TriggerID)
{
	if (bM_HasRespondedToAlarm || not IsValid(OverlappingActor))
	{
		return;
	}
	if (TriggerID >= AlarmFirstZoneTriggerId)
	{
		M_AlarmCause = EBerlinAlarmCause::Spotted;
		M_AlarmLocation = OverlappingActor->GetActorLocation();
		return;
	}
	if (TriggerID == AlarmRelayBunkerTriggerId)
	{
		M_AlarmCause = EBerlinAlarmCause::RelayBunker;
		M_AlarmLocation = OverlappingActor->GetActorLocation();
		return;
	}
	if (TriggerID == AlarmForecourtTriggerId)
	{
		// The runner is a Soviet guard; the patrols go for the player units it ran from.
		M_AlarmCause = EBerlinAlarmCause::RunnerArrived;
		M_AlarmLocation = GetClosestPlayerUnitLocation(OverlappingActor->GetActorLocation());
	}
}

void UMission_BerlinStayUndetected::OnMissionFailed()
{
	StopStuckRunnerWatch();
	RespondToAlarm();
	Super::OnMissionFailed();
}

void UMission_BerlinStayUndetected::OnCleanUpMission()
{
	StopStuckRunnerWatch();
	Super::OnCleanUpMission();
}

void UMission_BerlinStayUndetected::OnMissionStartedNative()
{
	Super::OnMissionStartedNative();
	StartStuckRunnerWatch();
}

void UMission_BerlinStayUndetected::StartStuckRunnerWatch()
{
	UWorld* const World = GetWorld();
	if (not bStuckRunnersRaiseAlarm || not IsValid(World))
	{
		return;
	}
	M_StageStartSeconds = World->GetTimeSeconds();
	World->GetTimerManager().SetTimer(M_StuckRunnerTimerHandle, this,
	                                  &UMission_BerlinStayUndetected::CheckStuckRunners,
	                                  BerlinStayUndetectedConstants::StuckRunnerCheckIntervalSeconds, true);
}

void UMission_BerlinStayUndetected::StopStuckRunnerWatch()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StuckRunnerTimerHandle);
	}
}

void UMission_BerlinStayUndetected::CheckStuckRunners()
{
	const UWorld* const World = GetWorld();
	if (bM_HasRespondedToAlarm || GetIsMissionComplete() || not IsValid(World))
	{
		StopStuckRunnerWatch();
		return;
	}
	const UEnemyFallbackSubsystem* const Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	if (not IsValid(Fallback))
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	for (const AActor* const Runner : Fallback->GetFleeingUnits())
	{
		const double FleeStartSeconds = Fallback->GetFleeStartSeconds(Runner);
		if (FleeStartSeconds < 0.0)
		{
			continue;
		}
		const double FleeingSeconds = NowSeconds - FMath::Max(FleeStartSeconds, M_StageStartSeconds);
		if (FleeingSeconds >= StuckRunnerAlarmSeconds)
		{
			RaiseAlarmForStuckRunner(Runner, FleeingSeconds);
			return;
		}
	}
}

void UMission_BerlinStayUndetected::RaiseAlarmForStuckRunner(const AActor* Runner, const double FleeingSeconds)
{
	StopStuckRunnerWatch();
	// Same cause as a runner at the forecourt: the patrols go for the player units it ran from.
	M_AlarmCause = EBerlinAlarmCause::RunnerArrived;
	M_AlarmLocation = GetClosestPlayerUnitLocation(Runner->GetActorLocation());
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM stuck runner %s still alive %.0f s after it fled, at %s: alarm"),
	       *Runner->GetName(), FleeingSeconds, *Runner->GetActorLocation().ToCompactString());
	UFunction* const RaiseAlarm = FindFunction(BerlinStayUndetectedConstants::RaiseAlarmFunctionName);
	if (RaiseAlarm != nullptr && RaiseAlarm->NumParms == 0)
	{
		ProcessEvent(RaiseAlarm, nullptr);
		if (bM_HasRespondedToAlarm || GetIsMissionComplete())
		{
			return;
		}
	}
	// No Blueprint RaiseAlarm, a changed one, or its guard swallowed the call: do what it does natively.
	if (UEnemyFallbackSubsystem* const Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this))
	{
		Fallback->StopFallbackWatch();
	}
	OnMissionFailed();
}

void UMission_BerlinStayUndetected::RespondToAlarm()
{
	if (bM_HasRespondedToAlarm || M_AlarmCause == EBerlinAlarmCause::None)
	{
		return;
	}
	bM_HasRespondedToAlarm = true;
	// Played before Super fails the stage, so it queues ahead of the advisor's alarm line (ResponseForce).
	USoundBase* const Line = GetLineForCause(M_AlarmCause);
	if (bPlayAlarmLineOnPortrait && IsValid(Line))
	{
		PlayPortrait(AlarmLines.Portrait, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM raised: cause %s at %s"), *UEnum::GetValueAsString(M_AlarmCause),
	       *M_AlarmLocation.ToCompactString());
	StartAlarmSirens();
	if (bStartRunwaySortiesOnAlarm)
	{
		const int32 AirstripsStarted = AEnemyRunwaySortieBase::StartAllRunwaySorties(this);
		UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM runway sorties started on %d airstrip(s)"), AirstripsStarted);
	}
	if (bPatrolsStayOnAttack)
	{
		SendPatrolsToAttackPlayerBase();
		return;
	}
	AEnemyWaveSpawner::ConvergeAllPatrolsOnAlarm(this, GetPatrolTargetLocation(), PatrolCombatSecondsBeforeReturn,
	                                             PatrolCombatCheckDelaySeconds);
}

void UMission_BerlinStayUndetected::StartAlarmSirens() const
{
	TArray<AActor*> AlarmActors;
	UGameplayStatics::GetAllActorsWithTag(this, AlarmSirenActorTag, AlarmActors);
	int32 SirensStarted = 0;
	for (AActor* AlarmActor : AlarmActors)
	{
		if (not RTSFunctionLibrary::RTSIsValid(AlarmActor))
		{
			// Destroyed by the player before the alarm: it stays silent.
			continue;
		}
		UFunction* PlaySiren = AlarmActor->FindFunction(BerlinStayUndetectedConstants::PlaySirenFunctionName);
		if (PlaySiren == nullptr || PlaySiren->NumParms != 0)
		{
			RTSFunctionLibrary::ReportError("Berlin alarm actor " + AlarmActor->GetName() +
				" has no PlaySiren event without parameters (expected a Rus_Bxp_Megaphone).");
			continue;
		}
		AlarmActor->ProcessEvent(PlaySiren, nullptr);
		++SirensStarted;
	}
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM sirens started: %d (tag %s)"), SirensStarted,
	       *AlarmSirenActorTag.ToString());
}

void UMission_BerlinStayUndetected::SendPatrolsToAttackPlayerBase() const
{
	AActor* const HQ = GetPlayerHQActor();
	const FVector Target = IsValid(HQ) ? HQ->GetActorLocation() : GetPatrolTargetLocation();
	const int32 WaveUnits = AEnemyWaveSpawner::SendAllPatrolsToAttack(this, Target);
	const int32 AirUnits = AEnemyAirPatrolBase::SendAllAirPatrolsToAttack(this, Target);
	// The Reichstag's own route patrols and every group it trains from now on.
	if (UBerlinReichstagTrainingSubsystem* Reichstag =
		UBerlinReichstagTrainingSubsystem::GetBerlinReichstagTrainingSubsystem(this))
	{
		Reichstag->StartAttacksOnPlayerBase(HQ);
	}
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM patrols sent at %s: wave patrols %d units, air patrols %d units"),
	       *Target.ToCompactString(), WaveUnits, AirUnits);
}

AActor* UMission_BerlinStayUndetected::GetPlayerHQActor() const
{
	const ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	ANomadicVehicle* const HQ = IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	if (RTSFunctionLibrary::RTSIsValid(HQ))
	{
		return HQ;
	}
	for (ANomadicVehicle* const Nomadic : GetPlayerNomadicsOfType(ENomadicSubtype::Nomadic_GerHq))
	{
		if (RTSFunctionLibrary::RTSIsValid(Nomadic))
		{
			return Nomadic;
		}
	}
	return nullptr;
}

FVector UMission_BerlinStayUndetected::GetPatrolTargetLocation() const
{
	if (not bPatrolsAttackPlayerHQ)
	{
		return M_AlarmLocation;
	}
	const ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	ANomadicVehicle* const HQ = IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	if (RTSFunctionLibrary::RTSIsValid(HQ))
	{
		return HQ->GetActorLocation();
	}
	// The controller may not know the HQ (map without profile units): look for a deployed or moving one.
	for (ANomadicVehicle* const Nomadic : GetPlayerNomadicsOfType(ENomadicSubtype::Nomadic_GerHq))
	{
		if (RTSFunctionLibrary::RTSIsValid(Nomadic))
		{
			return Nomadic->GetActorLocation();
		}
	}
	return M_AlarmLocation;
}

USoundBase* UMission_BerlinStayUndetected::GetLineForCause(const EBerlinAlarmCause Cause) const
{
	switch (Cause)
	{
	case EBerlinAlarmCause::Spotted:
		return AlarmLines.SpottedLine;
	case EBerlinAlarmCause::RunnerArrived:
		return AlarmLines.RunnerArrivedLine;
	case EBerlinAlarmCause::RelayBunker:
		return AlarmLines.RelayBunkerLine;
	default:
		return nullptr;
	}
}

FVector UMission_BerlinStayUndetected::GetClosestPlayerUnitLocation(const FVector& From) const
{
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return From;
	}
	TArray<AActor*> PlayerUnits;
	for (ASquadUnit* const SquadUnit : UnitManager->GetSquadUnitsOfPlayer(BerlinStayUndetectedConstants::HumanPlayer))
	{
		PlayerUnits.Add(SquadUnit);
	}
	for (ATankMaster* const Tank : UnitManager->GetPlayerTanks(BerlinStayUndetectedConstants::HumanPlayer))
	{
		PlayerUnits.Add(Tank);
	}
	FVector ClosestLocation = From;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (const AActor* const Unit : PlayerUnits)
	{
		if (not IsValid(Unit))
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared2D(Unit->GetActorLocation(), From);
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestLocation = Unit->GetActorLocation();
		}
	}
	return ClosestLocation;
}
