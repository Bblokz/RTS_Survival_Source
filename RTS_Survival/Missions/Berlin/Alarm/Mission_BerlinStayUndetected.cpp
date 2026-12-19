// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Mission_BerlinStayUndetected.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"

#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftBombing/GA_AircraftBombing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FireStrikes/GA_IncendiaryAirStrike.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GA_ReconFlight.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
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
	// The player's ability manager is set up during the first frames; retry binding until it exists.
	constexpr float AimListenRetrySeconds = 2.f;
	// Strips are sampled this far apart for the aircraft alarm area.
	constexpr float StripSampleSpacing = 1000.f;
}

UMission_BerlinStayUndetected::UMission_BerlinStayUndetected()
{
	AirAlarmAbilityClasses = {
		UGA_ReconFlight::StaticClass(), UGA_AircraftStrafing::StaticClass(), UGA_AircraftBombing::StaticClass(),
		UGA_IncendiaryAirStrike::StaticClass()
	};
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
	StopNativeWatches();
	RespondToAlarm();
	Super::OnMissionFailed();
}

void UMission_BerlinStayUndetected::OnCleanUpMission()
{
	StopNativeWatches();
	Super::OnCleanUpMission();
}

void UMission_BerlinStayUndetected::OnMissionStartedNative()
{
	Super::OnMissionStartedNative();
	StartStuckRunnerWatch();
	SchedulePatrolBaseCheck();
	StartListeningToPlayerAbilities();
}

void UMission_BerlinStayUndetected::StopNativeWatches()
{
	StopStuckRunnerWatch();
	StopListeningToPlayerAbilities();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PatrolBaseCheckTimerHandle);
	}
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
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM stuck runner %s still alive %.0f s after it fled, at %s: alarm"),
	       *Runner->GetName(), FleeingSeconds, *Runner->GetActorLocation().ToCompactString());
	// Same cause as a runner at the forecourt: the patrols go for the player units it ran from.
	RaiseAlarmNatively(EBerlinAlarmCause::RunnerArrived, GetClosestPlayerUnitLocation(Runner->GetActorLocation()));
}

void UMission_BerlinStayUndetected::RaiseAlarmNatively(const EBerlinAlarmCause Cause, const FVector& AlarmLocation)
{
	if (bM_HasRespondedToAlarm || GetIsMissionComplete())
	{
		return;
	}
	M_AlarmCause = Cause;
	M_AlarmLocation = AlarmLocation;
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
	if (bStartBattalionMustersOnAlarm)
	{
		const int32 MustersStarted = AEnemyBattalionMuster::StartAllBattalionMusters(this);
		UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM battalion musters started: %d"), MustersStarted);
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
	if (FRTSPlayers::HasMatchRoles())
	{
		return EnemyMissionPlayers::TargetHQ(this, FRTSPlayers::EnemySeat(), FRTSMatchSlots::Host, &M_AlarmLocation);
	}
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
	if (FRTSPlayers::HasMatchRoles() && bPatrolsAttackPlayerHQ)
	{
		const AActor* const Target = GetPlayerHQActor();
		return Target ? Target->GetActorLocation() : M_AlarmLocation;
	}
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
	case EBerlinAlarmCause::AircraftSighted:
		return IsValid(AlarmLines.AircraftSightedLine) ? AlarmLines.AircraftSightedLine.Get() : AlarmLines.SpottedLine.Get();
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
	for (ASquadUnit* const SquadUnit : FRTSPlayers::HasMatchRoles()
		? UnitManager->GetSquadUnitsOfPlayers(EnemyMissionPlayers::Humans())
		: UnitManager->GetSquadUnitsOfPlayer(BerlinStayUndetectedConstants::HumanPlayer))
	{
		PlayerUnits.Add(SquadUnit);
	}
	for (ATankMaster* const Tank : FRTSPlayers::HasMatchRoles()
		? UnitManager->GetTanksOfPlayers(EnemyMissionPlayers::Humans())
		: UnitManager->GetPlayerTanks(BerlinStayUndetectedConstants::HumanPlayer))
	{
		PlayerUnits.Add(Tank);
	}
	FVector ClosestLocation = From;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (AActor* const Unit : PlayerUnits)
	{
		if (not IsValid(Unit) || (FRTSPlayers::HasMatchRoles() && not Unit->IsUnitAlive()))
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

// ------------------------------------------------------------------
// Patrols check the player base (owner 2026-12-09)
// ------------------------------------------------------------------

void UMission_BerlinStayUndetected::SchedulePatrolBaseCheck()
{
	UWorld* const World = GetWorld();
	if (not bPatrolsCheckPlayerBase || not IsValid(World))
	{
		return;
	}
	const float Delay = FMath::Max(1.f, PatrolBaseCheckAtPlaySeconds - static_cast<float>(World->GetTimeSeconds()));
	World->GetTimerManager().SetTimer(M_PatrolBaseCheckTimerHandle, this,
	                                  &UMission_BerlinStayUndetected::OnPatrolBaseCheckTimer, Delay, false);
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM patrol base check in %.0f s (at %.0f s of play)"), Delay,
	       PatrolBaseCheckAtPlaySeconds);
}

void UMission_BerlinStayUndetected::OnPatrolBaseCheckTimer()
{
	SendPatrolsToCheckPlayerBase();
}

int32 UMission_BerlinStayUndetected::SendPatrolsToCheckPlayerBase()
{
	if (bM_HasRespondedToAlarm || GetIsMissionComplete())
	{
		return 0;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		int32 Sent = 0;
		FEnemyAttackRoute::ForEachHostileHQ(this, FRTSPlayers::EnemySeat(), [&](const FVector& Location)
		{
			if (Sent < MaxPatrolsSentToBase)
			{
				Sent += SendClosestPatrols(Location, 1);
			}
		});
		return Sent;
	}
	FVector HQLocation;
	if (not FEnemyAttackRoute::FindPlayerHQLocation(this, HQLocation))
	{
		UE_LOG(LogTemp, Warning, TEXT("BERLIN_ALARM patrol base check: the player has no HQ; no patrol sent."));
		return 0;
	}
	return SendClosestPatrols(HQLocation, MaxPatrolsSentToBase);
}

int32 UMission_BerlinStayUndetected::SendClosestPatrols(const FVector& HQLocation, const int32 Limit)
{
	struct FPatrolCandidate
	{
		AEnemyWaveSpawner* Spawner = nullptr;
		float DistanceToHQ = 0.f;
	};
	TArray<FPatrolCandidate> Candidates;
	for (const FName& SpawnerId : PatrolSpawnerIds)
	{
		AEnemyWaveSpawner* const Spawner = AEnemyWaveSpawner::FindEnemyWaveSpawner(this, SpawnerId);
		if (not IsValid(Spawner) || Spawner->GetArePatrolsSentToAttack())
		{
			continue;
		}
		const TArray<AActor*> Units = Spawner->GetUnitsAvailableForRelease();
		if (Units.IsEmpty())
		{
			continue;
		}
		FVector Centroid = FVector::ZeroVector;
		for (const AActor* const Unit : Units)
		{
			Centroid += Unit->GetActorLocation();
		}
		Centroid /= Units.Num();
		Candidates.Add({Spawner, static_cast<float>(FVector::Dist2D(Centroid, HQLocation))});
	}
	Candidates.Sort([](const FPatrolCandidate& A, const FPatrolCandidate& B)
	{
		return A.DistanceToHQ < B.DistanceToHQ;
	});
	int32 PatrolsSent = 0;
	for (const FPatrolCandidate& Candidate : Candidates)
	{
		if (PatrolsSent >= Limit)
		{
			break;
		}
		const int32 UnitsSent = Candidate.Spawner->SendPatrolsToAttack(HQLocation);
		if (UnitsSent <= 0)
		{
			continue;
		}
		++PatrolsSent;
		UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM patrol base check: %s sends %d unit(s) at the HQ (%.0f m away)"),
		       *Candidate.Spawner->GetSpawnerId().ToString(), UnitsSent, Candidate.DistanceToHQ / 100.f);
	}
	if (PatrolsSent == 0)
	{
		UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM patrol base check: no living patrol left; nothing sent."));
	}
	return PatrolsSent;
}

// ------------------------------------------------------------------
// Aircraft over the Shield base (owner 2026-12-09)
// ------------------------------------------------------------------

void UMission_BerlinStayUndetected::StartListeningToPlayerAbilities()
{
	UWorld* const World = GetWorld();
	if (not bAircraftOverShieldBaseRaisesAlarm || not IsValid(World) || bM_HasRespondedToAlarm)
	{
		return;
	}
	const ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	UGlobalAbilitiesManager* const Manager = IsValid(PlayerController)
		                                         ? PlayerController->GetGlobalAbilitiesManager()
		                                         : nullptr;
	UGlobalAbilitiesManager* const Guest = FRTSPlayers::HasMatchRoles() ? EnemyMissionPlayers::GuestAbilities(this) : nullptr;
	StopListeningToPlayerAbilities();
	if (IsValid(Guest))
	{
		M_GuestAimManager = Guest;
		M_GuestAimHandle = Guest->OnPlayerAbilityAimed.AddUObject(
			this, &UMission_BerlinStayUndetected::HandlePlayerAbilityAimed);
	}
	if (IsValid(Manager))
	{
		M_AimListenManager = Manager;
		M_AimListenHandle = Manager->OnPlayerAbilityAimed.AddUObject(
			this, &UMission_BerlinStayUndetected::HandlePlayerAbilityAimed);
	}
	if (not IsValid(Manager) || (FRTSPlayers::HasMatchRoles() && not IsValid(Guest)))
	{
		// Not set up yet: try again shortly.
		World->GetTimerManager().SetTimer(M_AimListenRetryTimerHandle, this,
		                                  &UMission_BerlinStayUndetected::StartListeningToPlayerAbilities,
		                                  BerlinStayUndetectedConstants::AimListenRetrySeconds, false);
		return;
	}
}

void UMission_BerlinStayUndetected::StopListeningToPlayerAbilities()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AimListenRetryTimerHandle);
	}
	if (UGlobalAbilitiesManager* const Manager = M_AimListenManager.Get())
	{
		Manager->OnPlayerAbilityAimed.Remove(M_AimListenHandle);
	}
	M_AimListenManager.Reset();
	M_AimListenHandle.Reset();
	if (UGlobalAbilitiesManager* const Guest = M_GuestAimManager.Get())
	{
		Guest->OnPlayerAbilityAimed.Remove(M_GuestAimHandle);
	}
	M_GuestAimManager.Reset();
	M_GuestAimHandle.Reset();
}

void UMission_BerlinStayUndetected::HandlePlayerAbilityAimed(UGlobalAbility* Ability, const FVector& LineStart,
                                                            const FVector& LineEnd)
{
	if (bM_HasRespondedToAlarm || GetIsMissionComplete() || not GetIsAirAlarmAbility(Ability))
	{
		return;
	}
	FVector AreaPoint;
	if (not GetStripTouchesAircraftAlarmArea(LineStart, LineEnd, AreaPoint))
	{
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("BERLIN_ALARM %s aimed at %s (strip %s - %s): alarm"), *Ability->GetName(),
	       *AreaPoint.ToCompactString(), *LineStart.ToCompactString(), *LineEnd.ToCompactString());
	StopListeningToPlayerAbilities();
	RaiseAlarmNatively(EBerlinAlarmCause::AircraftSighted, AreaPoint);
}

bool UMission_BerlinStayUndetected::GetIsAirAlarmAbility(const UGlobalAbility* Ability) const
{
	if (not IsValid(Ability))
	{
		return false;
	}
	for (const TSubclassOf<UGlobalAbility>& AbilityClass : AirAlarmAbilityClasses)
	{
		if (AbilityClass != nullptr && Ability->IsA(AbilityClass))
		{
			return true;
		}
	}
	return false;
}

bool UMission_BerlinStayUndetected::GetIsInAircraftAlarmArea(const FVector& Location) const
{
	if (Location.Y <= AirAlarmNorthOfY)
	{
		return true;
	}
	return FVector2D::DistSquared(FVector2D(Location.X, Location.Y), AirAlarmCraterCentre) <=
		FMath::Square(AirAlarmCraterRadius);
}

bool UMission_BerlinStayUndetected::GetStripTouchesAircraftAlarmArea(const FVector& LineStart, const FVector& LineEnd,
                                                                    FVector& OutPoint) const
{
	const float Length = FVector::Dist2D(LineStart, LineEnd);
	const int32 Samples = FMath::Max(1, FMath::CeilToInt(Length / BerlinStayUndetectedConstants::StripSampleSpacing));
	for (int32 Index = 0; Index <= Samples; ++Index)
	{
		const FVector Point = FMath::Lerp(LineStart, LineEnd, static_cast<float>(Index) / Samples);
		if (GetIsInAircraftAlarmArea(Point))
		{
			OutPoint = Point;
			return true;
		}
	}
	return false;
}
