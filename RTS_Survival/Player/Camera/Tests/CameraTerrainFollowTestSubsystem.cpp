// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CameraTerrainFollowTestSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSCameraFollowTest, Log, All);

namespace CameraTerrainFollowTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("CameraTerrainFollowValidate");
	// Skips the valley runs and only crosses the ground structure (faster iteration on structure changes).
	const TCHAR* const StructureOnlySwitch = TEXT("CameraFollowStructureOnly");
	constexpr float StartDelaySeconds = 5.f;
	constexpr float StartTimeoutSeconds = 240.f;
	constexpr float ZoomSettleSeconds = 1.5f;
	constexpr float ValleySettleSeconds = 2.5f;
	constexpr float PanSettleSeconds = 2.5f;
	constexpr float LockSettleSeconds = 1.5f;
	constexpr int32 ExitFrames = 30;

	constexpr float GroundTraceHalfHeight = 200000.f;
	constexpr float ValleySearchRadius = 15000.f;
	constexpr float ValleySearchStep = 1000.f;
	// Keeps the valley away from the playable edge, where the camera bounds would stop the pawn short of it.
	constexpr float ValleyEdgeMargin = 3000.f;
	// A drop smaller than this is no valley; the height checks then prove little and are logged as such.
	constexpr float MeaningfulDrop = 300.f;

	constexpr float HeightTolerance = 10.f;
	constexpr float CameraHeightTolerance = 25.f;
	constexpr float LockedTolerance = 0.5f;
	constexpr float PanSpeed = 2500.f;
	constexpr float ScriptedHeightOffset = 123.f;

	// Run 0: start yaw at min zoom; run 1: turned around (camera on the other side of the pivot); run 2: mid zoom.
	constexpr int32 RunCount = 3;
	constexpr float TurnedRunYawOffset = 180.f;
	constexpr int32 TurnedRunIndex = 1;
	constexpr int32 MidZoomRunIndex = 2;
	// Height steps smaller than this are noise for the oscillation check.
	constexpr float SignificantHeightStep = 5.f;
	// A reversal this soon after the previous one counts as the correction fighting itself.
	constexpr int32 OscillationWindowFrames = 3;
	// Mission cinematics that interrupt a run more often than this end the test.
	constexpr int32 MaxRunRestarts = 6;

	// The crossing starts and ends this far past the structure's bounds.
	constexpr float CrossOvershoot = 3000.f;
	// Without the look-ahead ramp a 10 m pier lifts the camera its full height in one frame at its edge.
	constexpr float MaxStructureHeightStep = 300.f;
	constexpr int32 CrossStepBegin = 0;
	constexpr int32 CrossStepSettle = 1;
	constexpr int32 CrossStepForward = 2;
	constexpr int32 CrossStepBack = 3;
	constexpr int32 CrossStepCentre = 4;
	constexpr int32 CrossStepBeside = 5;
	// The beside spot lies this far off the structure's edge, in the gap towards the crossing start.
	constexpr float BesideEdgeDistance = 300.f;
	constexpr float BesideSearchStep = 50.f;
	// Settling beside the structure includes the pan speed decaying to rest and the glide coming down.
	constexpr float BesideSettleSeconds = 4.f;
}

bool UCameraTerrainFollowTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), CameraTerrainFollowTestPrivate::ValidateSwitch);
}

TStatId UCameraTerrainFollowTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCameraTerrainFollowTestSubsystem, STATGROUP_Tickables);
}

void UCameraTerrainFollowTestSubsystem::Tick(const float DeltaTime)
{
	// The offscreen window still reads the desktop cursor; edge scroll would move the camera under the test.
	if (UPlayerCameraController* CameraController = GetCameraController())
	{
		CameraController->SetIsEdgeScrollSuppressed(true);
	}
	if (GetIsWaitingForMissionCamera())
	{
		return;
	}
	switch (M_Stage)
	{
	case ECameraTerrainFollowTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case ECameraTerrainFollowTestStage::RidgeAtMinZoom:
		TickRidgeAtMinZoom();
		return;
	case ECameraTerrainFollowTestStage::Valley:
		TickValley();
		return;
	case ECameraTerrainFollowTestStage::PanBackToRidge:
		TickPanBackToRidge(DeltaTime);
		return;
	case ECameraTerrainFollowTestStage::StructureCrossing:
		TickStructureCrossing(DeltaTime);
		return;
	case ECameraTerrainFollowTestStage::LockedCamera:
		TickLockedCamera();
		return;
	case ECameraTerrainFollowTestStage::ExitPending:
		if (--M_ExitFramesLeft <= 0)
		{
			EnterStage(ECameraTerrainFollowTestStage::Finished);
			FPlatformMisc::RequestExit(false, CameraTerrainFollowTestPrivate::ValidateSwitch);
		}
		return;
	case ECameraTerrainFollowTestStage::Finished:
		return;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Bookkeeping
// ---------------------------------------------------------------------------------------------------------------

void UCameraTerrainFollowTestSubsystem::Check(const bool bCondition, const FString& Description,
                                              const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSCameraFollowTest, Display, TEXT("RTS_CAMERA_FOLLOW_TEST PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSCameraFollowTest, Error, TEXT("RTS_CAMERA_FOLLOW_TEST FAIL %s %s"), *Description, *Details);
}

void UCameraTerrainFollowTestSubsystem::LogInfo(const FString& Text) const
{
	UE_LOG(LogRTSCameraFollowTest, Display, TEXT("RTS_CAMERA_FOLLOW_TEST INFO %s"), *Text);
}

void UCameraTerrainFollowTestSubsystem::EnterStage(const ECameraTerrainFollowTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageStartSeconds = GetNow();
	M_StageStep = 0;
}

void UCameraTerrainFollowTestSubsystem::Finish()
{
	if (M_Stage == ECameraTerrainFollowTestStage::ExitPending || M_Stage == ECameraTerrainFollowTestStage::Finished)
	{
		return;
	}
	UE_LOG(LogRTSCameraFollowTest, Display, TEXT("RTS_CAMERA_FOLLOW_TEST SUMMARY passed=%d failed=%d"),
	       M_PassedCheckCount, M_FailedCheckCount);
	M_ExitFramesLeft = CameraTerrainFollowTestPrivate::ExitFrames;
	EnterStage(ECameraTerrainFollowTestStage::ExitPending);
}

float UCameraTerrainFollowTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UCameraTerrainFollowTestSubsystem::GetStageSeconds() const
{
	return GetNow() - M_StageStartSeconds;
}

// ---------------------------------------------------------------------------------------------------------------
// Lookups
// ---------------------------------------------------------------------------------------------------------------

UPlayerCameraController* UCameraTerrainFollowTestSubsystem::GetCameraController() const
{
	const ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	return IsValid(Controller) ? Controller->FindComponentByClass<UPlayerCameraController>() : nullptr;
}

ACameraPawn* UCameraTerrainFollowTestSubsystem::GetCameraPawn() const
{
	const ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	return IsValid(Controller) ? Cast<ACameraPawn>(Controller->GetPawn()) : nullptr;
}

bool UCameraTerrainFollowTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

bool UCameraTerrainFollowTestSubsystem::TraceGround(const FVector2D& LocationXY, float& OutGroundHeight) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	using namespace CameraTerrainFollowTestPrivate;
	FHitResult Hit;
	const FVector TraceStart(LocationXY.X, LocationXY.Y, GroundTraceHalfHeight);
	const FVector TraceEnd(LocationXY.X, LocationXY.Y, -GroundTraceHalfHeight);
	bool bHasGround = TraceLandscapeOnly(LocationXY, OutGroundHeight);
	if (not bHasGround)
	{
		OutGroundHeight = TNumericLimits<float>::Lowest();
	}
	const UPlayerCameraController* CameraController = GetCameraController();
	if (not IsValid(CameraController))
	{
		return bHasGround;
	}
	for (UPrimitiveComponent* GroundStructure : CameraController->GetTerrainFollowGroundStructures())
	{
		FHitResult StructureHit;
		if (not GroundStructure->LineTraceComponent(StructureHit, TraceStart, TraceEnd, FCollisionQueryParams()))
		{
			continue;
		}
		OutGroundHeight = FMath::Max(OutGroundHeight, StructureHit.ImpactPoint.Z);
		bHasGround = true;
	}
	return bHasGround;
}

bool UCameraTerrainFollowTestSubsystem::TraceLandscapeOnly(const FVector2D& LocationXY, float& OutGroundHeight) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	using namespace CameraTerrainFollowTestPrivate;
	FHitResult Hit;
	const FVector TraceStart(LocationXY.X, LocationXY.Y, GroundTraceHalfHeight);
	const FVector TraceEnd(LocationXY.X, LocationXY.Y, -GroundTraceHalfHeight);
	if (not World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE))
	{
		return false;
	}
	OutGroundHeight = Hit.ImpactPoint.Z;
	return true;
}

FVector UCameraTerrainFollowTestSubsystem::GetCameraLocation() const
{
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (not IsValid(CameraPawn) || not IsValid(CameraPawn->GetCameraComponent()))
	{
		return FVector::ZeroVector;
	}
	return CameraPawn->GetCameraComponent()->GetComponentLocation();
}

float UCameraTerrainFollowTestSubsystem::GetCameraHeightAboveGround() const
{
	const FVector CameraLocation = GetCameraLocation();
	float GroundHeight = 0.f;
	if (not TraceGround(FVector2D(CameraLocation.X, CameraLocation.Y), GroundHeight))
	{
		return TNumericLimits<float>::Max();
	}
	return CameraLocation.Z - GroundHeight;
}

void UCameraTerrainFollowTestSubsystem::MovePawnTo(const FVector2D& LocationXY) const
{
	UPlayerCameraController* CameraController = GetCameraController();
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (not IsValid(CameraController) || not IsValid(CameraPawn))
	{
		return;
	}
	const FVector Target(LocationXY.X, LocationXY.Y, CameraPawn->GetActorLocation().Z);
	CameraController->ApplyScriptedCameraPose(Target, M_RunRotation);
}

bool UCameraTerrainFollowTestSubsystem::FindValleyLocation()
{
	using namespace CameraTerrainFollowTestPrivate;
	AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	FVector2D MapCentre = M_StartXY;
	float MapHalfSize = ValleySearchRadius + ValleyEdgeMargin;
	if (IsValid(FowManager))
	{
		MapCentre = FVector2D(FowManager->GetActorLocation().X, FowManager->GetActorLocation().Y);
		MapHalfSize = FowManager->GetMapExtent();
	}
	M_ValleyXY = M_StartXY;
	M_ValleyGroundHeight = M_StartGroundHeight;
	for (float OffsetX = -ValleySearchRadius; OffsetX <= ValleySearchRadius; OffsetX += ValleySearchStep)
	{
		for (float OffsetY = -ValleySearchRadius; OffsetY <= ValleySearchRadius; OffsetY += ValleySearchStep)
		{
			const FVector2D Candidate = M_StartXY + FVector2D(OffsetX, OffsetY);
			const FVector2D FromCentre = Candidate - MapCentre;
			const float AllowedHalfSize = MapHalfSize - ValleyEdgeMargin;
			float GroundHeight = 0.f;
			if (FMath::Abs(FromCentre.X) > AllowedHalfSize || FMath::Abs(FromCentre.Y) > AllowedHalfSize
				|| not TraceGround(Candidate, GroundHeight) || GroundHeight >= M_ValleyGroundHeight)
			{
				continue;
			}
			M_ValleyXY = Candidate;
			M_ValleyGroundHeight = GroundHeight;
		}
	}
	return M_StartGroundHeight - M_ValleyGroundHeight >= MeaningfulDrop;
}

// ---------------------------------------------------------------------------------------------------------------
// Stages
// ---------------------------------------------------------------------------------------------------------------

void UCameraTerrainFollowTestSubsystem::TickWaitingForStart()
{
	using namespace CameraTerrainFollowTestPrivate;
	if (M_BootSeconds < 0.f)
	{
		M_BootSeconds = GetNow();
	}
	const float SecondsSinceBoot = GetNow() - M_BootSeconds;
	UPlayerCameraController* CameraController = GetCameraController();
	const ACameraPawn* CameraPawn = GetCameraPawn();
	const bool bHasCamera = StartGameAndGetIsReady() && IsValid(CameraController) && IsValid(CameraPawn);
	const bool bIsFree = bHasCamera && not CameraController->IsCameraLocked()
		&& not CameraController->GetIsCameraMovementDisabled();
	const bool bHasHeight = bHasCamera && CameraController->GetTerrainFollowHeightAboveGround(M_HeightAboveGround);
	if (SecondsSinceBoot < StartDelaySeconds || not bIsFree || not bHasHeight)
	{
		if (SecondsSinceBoot > StartTimeoutSeconds)
		{
			Check(false, TEXT("start"), FString::Printf(TEXT("camera=%d free=%d height=%d"), bHasCamera, bIsFree,
			                                            bHasHeight));
			Finish();
		}
		return;
	}
	FVector PawnLocation;
	CameraController->GetCameraPawnPose(PawnLocation, M_StartRotation);
	M_StartXY = FVector2D(PawnLocation.X, PawnLocation.Y);
	M_StartPawnHeight = PawnLocation.Z;
	TraceGround(M_StartXY, M_StartGroundHeight);
	LogInfo(FString::Printf(TEXT("start pawn=%s ground=%.1f heightAboveGround=%.1f reference=%.1f"),
	                        *PawnLocation.ToString(), M_StartGroundHeight, M_HeightAboveGround,
	                        CameraController->GetReferenceCameraPawnHeight()));
	const bool bHasValley = FindValleyLocation();
	LogInfo(FString::Printf(TEXT("valley %s ground=%.1f drop=%.1f meaningful=%d"), *M_ValleyXY.ToString(),
	                        M_ValleyGroundHeight, M_StartGroundHeight - M_ValleyGroundHeight, bHasValley));
	if (FParse::Param(FCommandLine::Get(), StructureOnlySwitch))
	{
		EnterStage(ECameraTerrainFollowTestStage::StructureCrossing);
		return;
	}
	BeginRun(0);
}

void UCameraTerrainFollowTestSubsystem::BeginRun(const int32 RunIndex)
{
	using namespace CameraTerrainFollowTestPrivate;
	UPlayerCameraController* CameraController = GetCameraController();
	if (not IsValid(CameraController))
	{
		Finish();
		return;
	}
	M_RunIndex = RunIndex;
	M_RunRotation = M_StartRotation;
	if (RunIndex == TurnedRunIndex)
	{
		M_RunRotation.Yaw += TurnedRunYawOffset;
	}
	const FRTSCameraTuningSettings& Settings = CameraController->GetCameraSettings();
	const float Zoom = RunIndex == MidZoomRunIndex
		                   ? (Settings.M_MinZoomLimit + Settings.M_MaxZoomLimit) * 0.5f
		                   : Settings.M_MinZoomLimit;
	CameraController->SetCustomCameraZoomLevel(Zoom);
	MovePawnTo(M_StartXY);
	LogInfo(FString::Printf(TEXT("%s yaw=%.1f zoom=%.1f"), *GetRunLabel(), M_RunRotation.Yaw, Zoom));
	EnterStage(ECameraTerrainFollowTestStage::RidgeAtMinZoom);
}

FString UCameraTerrainFollowTestSubsystem::GetRunLabel() const
{
	using namespace CameraTerrainFollowTestPrivate;
	if (M_RunIndex == TurnedRunIndex)
	{
		return TEXT("[turned 180, min zoom]");
	}
	if (M_RunIndex == MidZoomRunIndex)
	{
		return TEXT("[mid zoom]");
	}
	return TEXT("[start yaw, min zoom]");
}

bool UCameraTerrainFollowTestSubsystem::GetIsWaitingForMissionCamera()
{
	using namespace CameraTerrainFollowTestPrivate;
	const bool bIsStructureStage = M_Stage == ECameraTerrainFollowTestStage::StructureCrossing;
	const bool bIsRunStage = M_Stage == ECameraTerrainFollowTestStage::RidgeAtMinZoom
		|| M_Stage == ECameraTerrainFollowTestStage::Valley
		|| M_Stage == ECameraTerrainFollowTestStage::PanBackToRidge
		|| bIsStructureStage;
	const UPlayerCameraController* CameraController = GetCameraController();
	if (not bIsRunStage || not IsValid(CameraController))
	{
		return false;
	}
	const bool bIsTaken = CameraController->IsCameraLocked() || CameraController->GetIsCameraMovementDisabled()
		|| CameraController->GetIsMovingOverTime();
	if (bIsTaken)
	{
		if (not bM_IsWaitingForMissionCamera)
		{
			LogInfo(GetRunLabel() + TEXT(" the mission took the camera; waiting to restart the run"));
		}
		bM_IsWaitingForMissionCamera = true;
		return true;
	}
	if (not bM_IsWaitingForMissionCamera)
	{
		return false;
	}
	bM_IsWaitingForMissionCamera = false;
	if (++M_RunRestartCount > MaxRunRestarts)
	{
		Check(false, TEXT("runs"), TEXT("mission cinematics kept interrupting the runs"));
		Finish();
		return true;
	}
	if (bIsStructureStage)
	{
		EnterStage(ECameraTerrainFollowTestStage::StructureCrossing);
		return true;
	}
	BeginRun(M_RunIndex);
	return true;
}

void UCameraTerrainFollowTestSubsystem::TrackPanHeightStep(const float PawnHeight, const float DeltaTime)
{
	using namespace CameraTerrainFollowTestPrivate;
	const float Step = PawnHeight - M_PanLastPawnHeight;
	M_PanLastPawnHeight = PawnHeight;
	M_PanMaxHeightStep = FMath::Max(M_PanMaxHeightStep, FMath::Abs(Step));
	if (DeltaTime > KINDA_SMALL_NUMBER)
	{
		M_PanMaxHeightSpeed = FMath::Max(M_PanMaxHeightSpeed, FMath::Abs(Step) / DeltaTime);
	}
	++M_PanFramesSinceReversal;
	if (FMath::Abs(Step) < SignificantHeightStep)
	{
		return;
	}
	const bool bIsReversal = M_PanLastSignificantStep * Step < 0.f;
	M_PanLastSignificantStep = Step;
	if (not bIsReversal)
	{
		return;
	}
	if (M_PanFramesSinceReversal <= OscillationWindowFrames)
	{
		++M_PanOscillationCount;
	}
	M_PanFramesSinceReversal = 0;
}

void UCameraTerrainFollowTestSubsystem::ResetPanTracking(const float PawnHeight)
{
	M_PanAlpha = 0.f;
	M_PanLastPawnHeight = PawnHeight;
	M_PanMaxHeightStep = 0.f;
	M_PanMaxHeightSpeed = 0.f;
	M_PanLastSignificantStep = 0.f;
	M_PanFramesSinceReversal = 0;
	M_PanOscillationCount = 0;
	M_PanMinCameraClearance = TNumericLimits<float>::Max();
}

void UCameraTerrainFollowTestSubsystem::TickRidgeAtMinZoom()
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (GetStageSeconds() < ZoomSettleSeconds || not IsValid(CameraPawn))
	{
		return;
	}
	float GroundHeight = 0.f;
	TraceGround(M_StartXY, GroundHeight);
	const float PawnGap = CameraPawn->GetActorLocation().Z - GroundHeight;
	M_RidgeCameraHeightAboveGround = GetCameraHeightAboveGround();
	Check(FMath::Abs(PawnGap - M_HeightAboveGround) < HeightTolerance,
	      GetRunLabel() + TEXT(" ridge pivot keeps its start height above ground"),
	      FString::Printf(TEXT("gap=%.1f expected=%.1f"), PawnGap, M_HeightAboveGround));
	LogInfo(FString::Printf(TEXT("%s ridge camera height above ground=%.1f"), *GetRunLabel(),
	                        M_RidgeCameraHeightAboveGround));
	MovePawnTo(M_ValleyXY);
	EnterStage(ECameraTerrainFollowTestStage::Valley);
}

void UCameraTerrainFollowTestSubsystem::TickValley()
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	const UPlayerCameraController* CameraController = GetCameraController();
	if (GetStageSeconds() < ValleySettleSeconds || not IsValid(CameraPawn) || not IsValid(CameraController))
	{
		return;
	}
	const FVector PawnLocation = CameraPawn->GetActorLocation();
	float GroundHeight = 0.f;
	TraceGround(FVector2D(PawnLocation.X, PawnLocation.Y), GroundHeight);
	const float PawnGap = PawnLocation.Z - GroundHeight;
	const float CameraAboveGround = GetCameraHeightAboveGround();
	const float Clearance = CameraController->GetCameraSettings().M_TerrainFollowMinCameraClearance;
	const bool bIsLiftedForCamera = FMath::Abs(CameraAboveGround - Clearance) < HeightTolerance
		&& PawnGap > M_HeightAboveGround + HeightTolerance;
	const float Drop = M_StartGroundHeight - GroundHeight;
	const FString Label = GetRunLabel();
	LogInfo(FString::Printf(TEXT("%s valley pawn=%s ground=%.1f gap=%.1f cameraAboveGround=%.1f drop=%.1f lifted=%d"),
	                        *Label, *PawnLocation.ToString(), GroundHeight, PawnGap, CameraAboveGround, Drop,
	                        bIsLiftedForCamera));
	Check(FMath::Abs(PawnGap - M_HeightAboveGround) < HeightTolerance || bIsLiftedForCamera,
	      Label + TEXT(" valley pivot keeps its start height above ground"),
	      FString::Printf(TEXT("gap=%.1f expected=%.1f"), PawnGap, M_HeightAboveGround));
	Check(CameraAboveGround >= Clearance - HeightTolerance, Label + TEXT(" valley camera stays above the ground under it"),
	      FString::Printf(TEXT("cameraAboveGround=%.1f clearance=%.1f"), CameraAboveGround, Clearance));
	// At mid zoom the camera hangs far behind the pivot over other ground; only at min zoom do both sit together.
	if (Drop >= MeaningfulDrop && not bIsLiftedForCamera && M_RunIndex != MidZoomRunIndex)
	{
		Check(FMath::Abs(CameraAboveGround - M_RidgeCameraHeightAboveGround) < CameraHeightTolerance,
		      Label + TEXT(" camera as close to the valley floor as to the ridge"),
		      FString::Printf(TEXT("valley=%.1f ridge=%.1f"), CameraAboveGround, M_RidgeCameraHeightAboveGround));
		Check(GetCameraLocation().Z < M_StartGroundHeight, Label + TEXT(" camera goes below the ridge height"),
		      FString::Printf(TEXT("cameraZ=%.1f ridgeGround=%.1f"), GetCameraLocation().Z, M_StartGroundHeight));
	}
	ResetPanTracking(PawnLocation.Z);
	EnterStage(ECameraTerrainFollowTestStage::PanBackToRidge);
}

void UCameraTerrainFollowTestSubsystem::TickPanBackToRidge(const float DeltaTime)
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (not IsValid(CameraPawn))
	{
		return;
	}
	const float PawnHeight = CameraPawn->GetActorLocation().Z;
	TrackPanHeightStep(PawnHeight, DeltaTime);
	M_PanMinCameraClearance = FMath::Min(M_PanMinCameraClearance, GetCameraHeightAboveGround());
	const float PanDistance = FMath::Max(1.f, FVector2D::Distance(M_ValleyXY, M_StartXY));
	if (M_PanAlpha < 1.f)
	{
		M_PanAlpha = FMath::Min(1.f, M_PanAlpha + DeltaTime * PanSpeed / PanDistance);
		MovePawnTo(FMath::Lerp(M_ValleyXY, M_StartXY, M_PanAlpha));
		M_StageStartSeconds = GetNow();
		return;
	}
	if (GetStageSeconds() < PanSettleSeconds)
	{
		return;
	}
	float GroundHeight = 0.f;
	TraceGround(M_StartXY, GroundHeight);
	const float PawnGap = PawnHeight - GroundHeight;
	const FString Label = GetRunLabel();
	LogInfo(FString::Printf(TEXT("%s pan back: largest height step=%.1f (%.0f/s) lowest camera clearance=%.1f"),
	                        *Label, M_PanMaxHeightStep, M_PanMaxHeightSpeed, M_PanMinCameraClearance));
	Check(M_PanMinCameraClearance >= -1.f, Label + TEXT(" camera never inside the ground while panning uphill"),
	      FString::Printf(TEXT("lowest=%.1f"), M_PanMinCameraClearance));
	Check(M_PanOscillationCount == 0, Label + TEXT(" height follows without up-down-up oscillation"),
	      FString::Printf(TEXT("oscillations=%d"), M_PanOscillationCount));
	Check(FMath::Abs(PawnGap - M_HeightAboveGround) < HeightTolerance,
	      Label + TEXT(" pivot back at its height on the ridge"),
	      FString::Printf(TEXT("gap=%.1f expected=%.1f"), PawnGap, M_HeightAboveGround));
	if (M_RunIndex + 1 < RunCount)
	{
		BeginRun(M_RunIndex + 1);
		return;
	}
	EnterStage(ECameraTerrainFollowTestStage::StructureCrossing);
}

// ---------------------------------------------------------------------------------------------------------------
// Structure crossing
// ---------------------------------------------------------------------------------------------------------------

void UCameraTerrainFollowTestSubsystem::TickStructureCrossing(const float DeltaTime)
{
	using namespace CameraTerrainFollowTestPrivate;
	switch (M_StageStep)
	{
	case CrossStepBegin:
		BeginStructureCrossing();
		return;
	case CrossStepSettle:
		TickStructureSettleAtStart();
		return;
	case CrossStepForward:
		TickStructureForwardPan(DeltaTime);
		return;
	case CrossStepBack:
		if (TickStructurePan(DeltaTime, M_CrossEndXY, M_CrossStartXY))
		{
			CheckStructurePans();
		}
		return;
	case CrossStepCentre:
		TickStructureCentre();
		return;
	case CrossStepBeside:
		TickStructureBeside();
		return;
	default:
		return;
	}
}

void UCameraTerrainFollowTestSubsystem::BeginStructureCrossing()
{
	using namespace CameraTerrainFollowTestPrivate;
	UPlayerCameraController* CameraController = GetCameraController();
	if (not IsValid(CameraController))
	{
		Finish();
		return;
	}
	const UPrimitiveComponent* TallestStructure = nullptr;
	float TallestHeight = 0.f;
	const TArray<UPrimitiveComponent*> GroundStructures = CameraController->GetTerrainFollowGroundStructures();
	for (const UPrimitiveComponent* GroundStructure : GroundStructures)
	{
		if (GroundStructure->Bounds.BoxExtent.Z > TallestHeight)
		{
			TallestStructure = GroundStructure;
			TallestHeight = GroundStructure->Bounds.BoxExtent.Z;
		}
	}
	LogInfo(FString::Printf(TEXT("[structure] %d ground structures on the map"), GroundStructures.Num()));
	if (TallestStructure == nullptr)
	{
		LogInfo(TEXT("[structure] none: crossing skipped"));
		EnterStage(ECameraTerrainFollowTestStage::LockedCamera);
		return;
	}
	// Viaduct pieces run along their mesh +X; the crossing follows the line over the neighbouring pieces too.
	FVector Along = TallestStructure->GetForwardVector();
	Along.Z = 0.f;
	const FVector2D AlongXY = FVector2D(Along.GetSafeNormal());
	M_CrossAlongXY = AlongXY;
	const float HalfLength = TallestStructure->Bounds.BoxExtent.Size2D() + CrossOvershoot;
	M_CrossCentreXY = FVector2D(TallestStructure->Bounds.Origin.X, TallestStructure->Bounds.Origin.Y);
	M_CrossStartXY = M_CrossCentreXY - AlongXY * HalfLength;
	M_CrossEndXY = M_CrossCentreXY + AlongXY * HalfLength;
	M_RunRotation = M_StartRotation;
	CameraController->SetCustomCameraZoomLevel(CameraController->GetCameraSettings().M_MinZoomLimit);
	MovePawnTo(M_CrossStartXY);
	LogInfo(FString::Printf(TEXT("[structure] crossing %s from %s to %s over %s (top %.1f)"),
	                        *GetNameSafe(TallestStructure->GetOwner()), *M_CrossStartXY.ToString(),
	                        *M_CrossEndXY.ToString(), *M_CrossCentreXY.ToString(),
	                        TallestStructure->Bounds.GetBox().Max.Z));
	M_StageStartSeconds = GetNow();
	M_StageStep = CrossStepSettle;
}

void UCameraTerrainFollowTestSubsystem::TickStructureSettleAtStart()
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (GetStageSeconds() < ValleySettleSeconds || not IsValid(CameraPawn))
	{
		return;
	}
	ResetPanTracking(CameraPawn->GetActorLocation().Z);
	M_StageStep = CrossStepForward;
}

bool UCameraTerrainFollowTestSubsystem::TickStructurePan(const float DeltaTime, const FVector2D& FromXY,
                                                         const FVector2D& ToXY)
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (not IsValid(CameraPawn))
	{
		return false;
	}
	TrackPanHeightStep(CameraPawn->GetActorLocation().Z, DeltaTime);
	M_PanMinCameraClearance = FMath::Min(M_PanMinCameraClearance, GetCameraHeightAboveGround());
	if (M_PanAlpha >= 1.f)
	{
		return true;
	}
	const float PanDistance = FMath::Max(1.f, FVector2D::Distance(FromXY, ToXY));
	M_PanAlpha = FMath::Min(1.f, M_PanAlpha + DeltaTime * PanSpeed / PanDistance);
	MovePawnTo(FMath::Lerp(FromXY, ToXY, M_PanAlpha));
	return false;
}

void UCameraTerrainFollowTestSubsystem::TickStructureForwardPan(const float DeltaTime)
{
	using namespace CameraTerrainFollowTestPrivate;
	if (not TickStructurePan(DeltaTime, M_CrossStartXY, M_CrossEndXY))
	{
		return;
	}
	// The back pan keeps tracking from here, so the oscillation count and clearance cover both directions.
	M_CrossForwardMaxHeightStep = M_PanMaxHeightStep;
	LogInfo(FString::Printf(TEXT("[structure] forward: largest height step=%.1f (%.0f/s) lowest camera clearance=%.1f"),
	                        M_PanMaxHeightStep, M_PanMaxHeightSpeed, M_PanMinCameraClearance));
	M_PanAlpha = 0.f;
	M_StageStep = CrossStepBack;
}

void UCameraTerrainFollowTestSubsystem::CheckStructurePans()
{
	using namespace CameraTerrainFollowTestPrivate;
	LogInfo(FString::Printf(TEXT("[structure] back: largest height step=%.1f (%.0f/s) lowest camera clearance=%.1f"),
	                        M_PanMaxHeightStep, M_PanMaxHeightSpeed, M_PanMinCameraClearance));
	const float LargestStep = FMath::Max(M_CrossForwardMaxHeightStep, M_PanMaxHeightStep);
	Check(M_PanMinCameraClearance >= -1.f, TEXT("[structure] camera never inside the structure or the ground"),
	      FString::Printf(TEXT("lowest=%.1f"), M_PanMinCameraClearance));
	Check(LargestStep < MaxStructureHeightStep, TEXT("[structure] camera ramps up instead of jumping at the edges"),
	      FString::Printf(TEXT("largest step=%.1f limit=%.1f"), LargestStep, MaxStructureHeightStep));
	Check(M_PanOscillationCount == 0, TEXT("[structure] height follows without up-down-up oscillation"),
	      FString::Printf(TEXT("oscillations=%d"), M_PanOscillationCount));
	MovePawnTo(M_CrossCentreXY);
	M_StageStartSeconds = GetNow();
	M_StageStep = CrossStepCentre;
}

void UCameraTerrainFollowTestSubsystem::TickStructureCentre()
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (GetStageSeconds() < ValleySettleSeconds || not IsValid(CameraPawn))
	{
		return;
	}
	const FVector PawnLocation = CameraPawn->GetActorLocation();
	float StructureGround = 0.f;
	TraceGround(FVector2D(PawnLocation.X, PawnLocation.Y), StructureGround);
	const float PawnGap = PawnLocation.Z - StructureGround;
	LogInfo(FString::Printf(TEXT("[structure] on top: pawn=%s ground=%.1f gap=%.1f cameraAboveGround=%.1f"),
	                        *PawnLocation.ToString(), StructureGround, PawnGap, GetCameraHeightAboveGround()));
	Check(PawnGap > M_HeightAboveGround - HeightTolerance, TEXT("[structure] pivot rides on top of the structure"),
	      FString::Printf(TEXT("gap=%.1f expected at least=%.1f"), PawnGap, M_HeightAboveGround));
	if (not FindBesideStructureLocation())
	{
		LogInfo(TEXT("[structure] no open ground beside the structure along the crossing: beside check skipped"));
		EnterStage(ECameraTerrainFollowTestStage::LockedCamera);
		return;
	}
	MovePawnTo(M_BesideXY);
	M_StageStartSeconds = GetNow();
	M_StageStep = CrossStepBeside;
}

bool UCameraTerrainFollowTestSubsystem::FindBesideStructureLocation()
{
	using namespace CameraTerrainFollowTestPrivate;
	const float SearchLength = FVector2D::Distance(M_CrossCentreXY, M_CrossStartXY);
	for (float Distance = 0.f; Distance <= SearchLength; Distance += BesideSearchStep)
	{
		const FVector2D CandidateXY = M_CrossCentreXY - M_CrossAlongXY * Distance;
		float Ground = 0.f;
		float Landscape = 0.f;
		if (not TraceGround(CandidateXY, Ground) || not TraceLandscapeOnly(CandidateXY, Landscape)
			|| Ground > Landscape + 1.f)
		{
			continue;
		}
		M_BesideXY = CandidateXY - M_CrossAlongXY * BesideEdgeDistance;
		return TraceGround(M_BesideXY, Ground) && TraceLandscapeOnly(M_BesideXY, Landscape) && Ground <= Landscape + 1.f;
	}
	return false;
}

void UCameraTerrainFollowTestSubsystem::TickStructureBeside()
{
	using namespace CameraTerrainFollowTestPrivate;
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (GetStageSeconds() < BesideSettleSeconds || not IsValid(CameraPawn))
	{
		return;
	}
	const FVector PawnLocation = CameraPawn->GetActorLocation();
	float Landscape = 0.f;
	TraceLandscapeOnly(M_BesideXY, Landscape);
	const float PawnGap = PawnLocation.Z - Landscape;
	LogInfo(FString::Printf(TEXT("[structure] at rest %.0f off the edge: pawn=%s landscape=%.1f gap=%.1f cameraAboveLandscape=%.1f"),
	                        BesideEdgeDistance, *PawnLocation.ToString(), Landscape, PawnGap,
	                        GetCameraLocation().Z - Landscape));
	Check(FMath::Abs(PawnGap - M_HeightAboveGround) < HeightTolerance,
	      TEXT("[structure] camera at rest beside the structure comes down to its normal height"),
	      FString::Printf(TEXT("gap=%.1f expected=%.1f"), PawnGap, M_HeightAboveGround));
	EnterStage(ECameraTerrainFollowTestStage::LockedCamera);
}

void UCameraTerrainFollowTestSubsystem::TickLockedCamera()
{
	using namespace CameraTerrainFollowTestPrivate;
	UPlayerCameraController* CameraController = GetCameraController();
	const ACameraPawn* CameraPawn = GetCameraPawn();
	if (not IsValid(CameraController) || not IsValid(CameraPawn))
	{
		return;
	}
	if (M_StageStep == 0)
	{
		CameraController->SetCameraMovementDisabled(true);
		M_LockedPawnHeight = CameraPawn->GetActorLocation().Z;
		MovePawnTo(M_ValleyXY);
		++M_StageStep;
		return;
	}
	if (M_StageStep == 1)
	{
		if (GetStageSeconds() < LockSettleSeconds)
		{
			return;
		}
		const float PawnHeight = CameraPawn->GetActorLocation().Z;
		Check(FMath::Abs(PawnHeight - M_LockedPawnHeight) < LockedTolerance,
		      TEXT("locked camera (cinematics, tours) keeps its height"),
		      FString::Printf(TEXT("height=%.1f locked=%.1f"), PawnHeight, M_LockedPawnHeight));
		const FVector ScriptedLocation(M_StartXY.X, M_StartXY.Y, M_StartPawnHeight + ScriptedHeightOffset);
		CameraController->ApplyScriptedCameraPoseWithHeight(ScriptedLocation, M_RunRotation);
		const float ScriptedHeight = CameraPawn->GetActorLocation().Z;
		Check(FMath::Abs(ScriptedHeight - ScriptedLocation.Z) < LockedTolerance,
		      TEXT("tour pose places the pivot at the requested height"),
		      FString::Printf(TEXT("height=%.1f requested=%.1f"), ScriptedHeight, ScriptedLocation.Z));
		CameraController->SetCameraMovementDisabled(false);
		Finish();
	}
}
