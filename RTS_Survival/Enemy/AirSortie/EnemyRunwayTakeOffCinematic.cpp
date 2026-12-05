// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyRunwayTakeOffCinematic.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "TimerManager.h"
#include "RTS_Survival/GameUI/InfoTakeover/InfoTakeoverSubsystem.h"
#include "RTS_Survival/GameUI/InfoTakeover/W_InfoTakeover.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogEnemyRunwayTakeOffCinematic, Log, All);

namespace EnemyRunwayTakeOffCinematicConstants
{
	constexpr float WaitPollSeconds = 0.05f;
	constexpr float CameraTickSeconds = 0.01f;
	constexpr float CameraEaseExponent = 2.f;
	// The camera (and sequence actor) live this long after the shot: the session may end inside their broadcast.
	constexpr float ActorLifeSpanAfterShot = 0.5f;
	constexpr float RevealExtraSeconds = 3.f;
	// A blocked view from the camera to the lift-off point lifts the camera in these steps, up to MaxCameraLift.
	constexpr float CameraLiftStep = 500.f;
	constexpr float MaxCameraLift = 3000.f;
	constexpr float ViewTargetHeightAboveRunway = 300.f;
}

// ------------------------------------------------------------------
// Shot maths
// ------------------------------------------------------------------

FVector FEnemyRunwayTakeOffShot::GetRunwayDirection(const FAircraftRunwayTakeOffRoute& Route)
{
	const FVector Direction = (Route.LiftOff - Route.RollStart).GetSafeNormal2D();
	return Direction.IsNearlyZero() ? FVector::ForwardVector : Direction;
}

FVector FEnemyRunwayTakeOffShot::GetCameraLocation(const FAircraftRunwayTakeOffRoute& Route,
                                                   const FEnemyRunwayTakeOffCinematicSettings& Settings,
                                                   const float ShotAlpha)
{
	const FVector Forward = GetRunwayDirection(Route);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
	// The camera goes to the side of the runway the backdrop is not on, so the aircraft passes in front of it.
	const float BackdropSide = FVector::DotProduct(Settings.BackdropLocation - Route.LiftOff, Side);
	const FVector AwayFromBackdrop = BackdropSide >= 0.f ? -Side : Side;
	const float Drift = Settings.CameraDriftDistance * FMath::Clamp(ShotAlpha, 0.f, 1.f);
	return Route.LiftOff
		+ AwayFromBackdrop * Settings.CameraSideDistance
		+ Forward * (Drift - Settings.CameraBackDistance)
		+ FVector(0.f, 0.f, Settings.CameraHeight);
}

FVector FEnemyRunwayTakeOffShot::GetLookAt(const FVector& AircraftLocation,
                                           const FEnemyRunwayTakeOffCinematicSettings& Settings)
{
	return FMath::Lerp(AircraftLocation, Settings.BackdropLocation, Settings.BackdropLookWeight);
}

float FEnemyRunwayTakeOffShot::GetRunwayLeftBeforeLiftOff(const FAircraftRunwayTakeOffRoute& Route,
                                                         const FVector& AircraftLocation)
{
	return FVector::DotProduct(Route.LiftOff - AircraftLocation, GetRunwayDirection(Route));
}

bool FEnemyRunwayTakeOffShot::GetShouldOpenShot(const FAircraftRunwayTakeOffRoute& Route,
                                                const FEnemyRunwayTakeOffCinematicSettings& Settings,
                                                const FVector& AircraftLocation)
{
	return GetRunwayLeftBeforeLiftOff(Route, AircraftLocation) <= Settings.OpenDistanceBeforeLiftOff;
}

float FEnemyRunwayTakeOffShot::GetYawOffViewDegrees(const FVector& CameraLocation, const FVector& LookAt,
                                                    const FVector& Point)
{
	const float ViewYaw = (LookAt - CameraLocation).Rotation().Yaw;
	const float PointYaw = (Point - CameraLocation).Rotation().Yaw;
	return FMath::Abs(FRotator::NormalizeAxis(PointYaw - ViewYaw));
}

// ------------------------------------------------------------------
// Runtime shot
// ------------------------------------------------------------------

bool UEnemyRunwayTakeOffCinematic::Begin(AAircraftMaster* Aircraft, const FAircraftRunwayTakeOffRoute& Route,
                                         const FEnemyRunwayTakeOffCinematicSettings& Settings)
{
	UWorld* const World = GetWorld();
	if (not Settings.bEnabled || not IsValid(Aircraft) || World == nullptr)
	{
		return false;
	}
	M_Aircraft = Aircraft;
	M_Route = Route;
	M_Settings = Settings;
	M_State = EEnemyRunwayTakeOffCinematicState::Waiting;
	World->GetTimerManager().SetTimer(M_WaitTimer, this, &UEnemyRunwayTakeOffCinematic::PollWaiting,
	                                  EnemyRunwayTakeOffCinematicConstants::WaitPollSeconds, true);
	return true;
}

void UEnemyRunwayTakeOffCinematic::Cancel()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WaitTimer);
	}
	OnOver.Clear();
	ClearShot(true);
	if (not GetIsOver())
	{
		M_State = EEnemyRunwayTakeOffCinematicState::Dropped;
	}
}

void UEnemyRunwayTakeOffCinematic::PollWaiting()
{
	if (M_State != EEnemyRunwayTakeOffCinematicState::Waiting)
	{
		return;
	}
	AAircraftMaster* const Aircraft = M_Aircraft.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Aircraft))
	{
		UE_LOG(LogEnemyRunwayTakeOffCinematic, Display, TEXT("TAKEOFF_CINEMATIC dropped: the aircraft is gone."));
		Finish(EEnemyRunwayTakeOffCinematicState::Dropped);
		return;
	}
	if (not FEnemyRunwayTakeOffShot::GetShouldOpenShot(M_Route, M_Settings, Aircraft->GetActorLocation()))
	{
		return;
	}
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WaitTimer);
	}
	// Opens now or never: the aircraft does not wait, and a later shot would miss the lift-off.
	if (not GetIsScreenFree())
	{
		UE_LOG(LogEnemyRunwayTakeOffCinematic, Display, TEXT("TAKEOFF_CINEMATIC dropped: the screen is busy."));
		Finish(EEnemyRunwayTakeOffCinematicState::Dropped);
		return;
	}
	if (not OpenShot())
	{
		ClearShot(true);
		Finish(EEnemyRunwayTakeOffCinematicState::Dropped);
	}
}

bool UEnemyRunwayTakeOffCinematic::GetIsScreenFree() const
{
	const ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	if (not IsValid(PlayerController) || not PlayerController->GetCanStartScreenTakeover())
	{
		return false;
	}
	const UWorld* const World = GetWorld();
	const UInfoTakeoverSubsystem* const Takeovers = World != nullptr
		                                                ? World->GetSubsystem<UInfoTakeoverSubsystem>()
		                                                : nullptr;
	if (IsValid(Takeovers) && (IsValid(Takeovers->GetActiveTakeover()) || Takeovers->GetQueuedTakeoverCount() > 0))
	{
		return false;
	}
	const AMissionManager* const MissionManager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(MissionManager))
	{
		return false;
	}
	for (const UMissionBase* const Mission : MissionManager->GetActiveMissions())
	{
		if (IsValid(Mission) && Mission->GetIsCameraTourPlaying())
		{
			return false;
		}
	}
	return true;
}

UMissionBase* UEnemyRunwayTakeOffCinematic::FindHostMission() const
{
	const AMissionManager* const MissionManager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(MissionManager))
	{
		return nullptr;
	}
	for (UMissionBase* const Mission : MissionManager->GetActiveMissions())
	{
		if (IsValid(Mission) && not Mission->GetIsMissionComplete())
		{
			return Mission;
		}
	}
	return nullptr;
}

bool UEnemyRunwayTakeOffCinematic::OpenShot()
{
	UWorld* const World = GetWorld();
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	UMissionBase* const HostMission = FindHostMission();
	if (World == nullptr || not IsValid(PlayerController) || not IsValid(HostMission))
	{
		UE_LOG(LogEnemyRunwayTakeOffCinematic, Display, TEXT("TAKEOFF_CINEMATIC dropped: no player controller or no "
			       "active mission to host the takeover."));
		return false;
	}
	ULevelSequence* const Sequence = M_Settings.Sequence.LoadSynchronous();
	if (Sequence == nullptr)
	{
		RTSFunctionLibrary::ReportError("Runway take-off cinematic: no level sequence in the sortie data; no shot.");
		return false;
	}
	FMovieSceneSequencePlaybackSettings PlaybackSettings;
	// Pausing at the end reports OnFinished without an OnStop first, so the session sees a natural finish.
	PlaybackSettings.bPauseAtEnd = true;
	ALevelSequenceActor* SequenceActor = nullptr;
	ULevelSequencePlayer* const Player = ULevelSequencePlayer::CreateLevelSequencePlayer(
		World, Sequence, PlaybackSettings, SequenceActor);
	if (not IsValid(Player) || not IsValid(SequenceActor))
	{
		return false;
	}
	M_SequenceActor = SequenceActor;
	Player->SetTimeRange(0.f, M_Settings.ShotSeconds);
	if (not SpawnCamera(*World))
	{
		return false;
	}
	const float RevealSeconds = M_Settings.ShotSeconds + EnemyRunwayTakeOffCinematicConstants::RevealExtraSeconds;
	if (M_Settings.RevealRadius > 0.f)
	{
		HostMission->RevealAreaForSeconds(M_Route.LiftOff, M_Settings.RevealRadius, RevealSeconds);
		HostMission->RevealAreaForSeconds(M_Settings.BackdropLocation, M_Settings.RevealRadius, RevealSeconds);
	}
	M_ShotStartWorldSeconds = World->GetTimeSeconds();
	TickCamera();

	bool bStarted = false;
	M_Session = HostMission->OnCinematicTakeOverWithSkipping(Player, M_Settings.bAllowSkipping, bStarted);
	if (not bStarted || not IsValid(M_Session))
	{
		M_Session = nullptr;
		RTSFunctionLibrary::ReportError("Runway take-off cinematic: the takeover did not start; no shot.");
		return false;
	}
	M_HostMission = HostMission;
	M_State = EEnemyRunwayTakeOffCinematicState::Playing;
	M_Session->OnCompletedWithResult.AddDynamic(this, &UEnemyRunwayTakeOffCinematic::OnSessionCompleted);
	PlayerController->SetViewTargetWithBlend(M_Camera, 0.f);
	World->GetTimerManager().SetTimer(M_CameraTimer, this, &UEnemyRunwayTakeOffCinematic::TickCamera,
	                                  EnemyRunwayTakeOffCinematicConstants::CameraTickSeconds, true);
	UE_LOG(LogEnemyRunwayTakeOffCinematic, Display, TEXT("TAKEOFF_CINEMATIC playing (%.1f s, host %s, camera %s)."),
	       M_Settings.ShotSeconds, *HostMission->GetName(), *M_Camera->GetActorLocation().ToCompactString());
	return true;
}

bool UEnemyRunwayTakeOffCinematic::SpawnCamera(UWorld& World)
{
	using namespace EnemyRunwayTakeOffCinematicConstants;
	// A ruin or tree between the camera and the runway lifts the camera until it sees the lift-off point.
	const FVector CameraStart = FEnemyRunwayTakeOffShot::GetCameraLocation(M_Route, M_Settings, 0.f);
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(RunwayTakeOffCinematicView), false);
	TraceParams.AddIgnoredActor(M_Aircraft.Get());
	// Aimed just above the runway, so the trace does not end in the ground it looks at.
	const FVector ViewTarget = M_Route.LiftOff + FVector(0.f, 0.f, ViewTargetHeightAboveRunway);
	float Lift = 0.f;
	FHitResult Hit;
	while (Lift < MaxCameraLift
		&& World.LineTraceSingleByChannel(Hit, CameraStart + FVector(0.f, 0.f, Lift), ViewTarget, ECC_Visibility,
		                                  TraceParams))
	{
		Lift += CameraLiftStep;
	}
	M_CameraLift = Lift;

	FActorSpawnParameters CameraParams;
	CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CameraParams.ObjectFlags |= RF_Transient;
	M_Camera = World.SpawnActor<ACameraActor>(ACameraActor::StaticClass(), CameraStart + FVector(0.f, 0.f, Lift),
	                                          FRotator::ZeroRotator, CameraParams);
	if (not IsValid(M_Camera))
	{
		return false;
	}
	if (UCameraComponent* const CameraComponent = M_Camera->GetCameraComponent())
	{
		CameraComponent->SetFieldOfView(M_Settings.FieldOfView);
		CameraComponent->SetConstraintAspectRatio(false);
	}
	return true;
}

void UEnemyRunwayTakeOffCinematic::TickCamera()
{
	const UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(M_Camera))
	{
		return;
	}
	AAircraftMaster* const Aircraft = M_Aircraft.Get();
	if (M_State == EEnemyRunwayTakeOffCinematicState::Playing && not RTSFunctionLibrary::RTSIsValid(Aircraft))
	{
		// Shot down on the runway: nothing left to film.
		if (IsValid(M_Session) && not M_Session->GetHasCompleted())
		{
			M_Session->RequestCancel();
		}
		return;
	}
	const float Alpha = FMath::Clamp((World->GetTimeSeconds() - M_ShotStartWorldSeconds)
	                                 / FMath::Max(M_Settings.ShotSeconds, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const float EasedAlpha = FMath::InterpEaseInOut(0.f, 1.f, Alpha,
	                                                EnemyRunwayTakeOffCinematicConstants::CameraEaseExponent);
	const FVector Location = FEnemyRunwayTakeOffShot::GetCameraLocation(M_Route, M_Settings, EasedAlpha)
		+ FVector(0.f, 0.f, M_CameraLift);
	const FVector AircraftLocation = IsValid(Aircraft) ? Aircraft->GetActorLocation() : M_Route.LiftOff;
	const FVector LookAt = FEnemyRunwayTakeOffShot::GetLookAt(AircraftLocation, M_Settings);
	M_Camera->SetActorLocationAndRotation(Location, (LookAt - Location).Rotation());
}

void UEnemyRunwayTakeOffCinematic::OnSessionCompleted(const EMissionCinematicTakeOverResult Result)
{
	ClearShot(false);
	switch (Result)
	{
	case EMissionCinematicTakeOverResult::FinishedNaturally:
		Finish(EEnemyRunwayTakeOffCinematicState::Finished);
		return;
	case EMissionCinematicTakeOverResult::Skipped:
		Finish(EEnemyRunwayTakeOffCinematicState::Skipped);
		return;
	default:
		Finish(EEnemyRunwayTakeOffCinematicState::Dropped);
	}
}

void UEnemyRunwayTakeOffCinematic::ClearShot(const bool bCancelSession)
{
	using namespace EnemyRunwayTakeOffCinematicConstants;
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CameraTimer);
	}
	UMissionCinematicTakeOverSession* const Session = M_Session;
	M_Session = nullptr;
	if (IsValid(Session))
	{
		Session->OnCompletedWithResult.RemoveAll(this);
		if (bCancelSession && not Session->GetHasCompleted())
		{
			Session->RequestCancel();
		}
	}
	if (IsValid(M_Camera))
	{
		ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
		if (IsValid(PlayerController) && PlayerController->GetViewTarget() == M_Camera)
		{
			PlayerController->SetViewTargetWithBlend(PlayerController->GetPawn(), 0.f);
		}
		M_Camera->SetLifeSpan(ActorLifeSpanAfterShot);
	}
	M_Camera = nullptr;
	if (IsValid(M_SequenceActor))
	{
		M_SequenceActor->SetLifeSpan(ActorLifeSpanAfterShot);
	}
	M_SequenceActor = nullptr;
	M_HostMission.Reset();
}

void UEnemyRunwayTakeOffCinematic::Finish(const EEnemyRunwayTakeOffCinematicState EndState)
{
	if (GetIsOver())
	{
		return;
	}
	M_State = EndState;
	UE_LOG(LogEnemyRunwayTakeOffCinematic, Display, TEXT("TAKEOFF_CINEMATIC over: %s"),
	       *UEnum::GetValueAsString(EndState));
	OnOver.Broadcast(EndState);
}
