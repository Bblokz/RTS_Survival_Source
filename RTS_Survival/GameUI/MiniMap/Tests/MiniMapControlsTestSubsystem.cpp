// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MiniMapControlsTestSubsystem.h"

#include "UnrealClient.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "Camera/PlayerCameraManager.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/W_MiniMap.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSMiniMapTest, Log, All);

namespace MiniMapControlsTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("MiniMapControlsValidate");
	constexpr float StartDelaySeconds = 4.f;
	constexpr float StartTimeoutSeconds = 90.f;
	constexpr float TankTimeoutSeconds = 25.f;
	constexpr float SettleSeconds = 0.6f;
	constexpr float ShortSettleSeconds = 0.25f;
	constexpr float OrderMoveSeconds = 6.f;
	constexpr int32 ExitFramesAfterLastShot = 30;
	constexpr int32 TankSpawnId = 4242;
	constexpr ETankSubtype TankSubtype = ETankSubtype::Tank_Pz38t;

	// The yaws the camera is turned to; 30 degrees leaves the map visibly off axis for the screenshot and the drags.
	const TArray<float> CameraYaws = {0.f, 90.f, 180.f, -90.f, 30.f};
	constexpr float ShotYaw = 30.f;

	constexpr float AngleToleranceDegrees = 0.5f;
	// The frame's top edge is a projection of the screen's top edge; it runs along the view's right exactly.
	constexpr float FrameEdgeToleranceDegrees = 3.f;
	constexpr float FrameToleranceScreenUnits = 1.5f;
	constexpr double RoundTripToleranceUV = 0.002;
	constexpr float CameraJumpToleranceWorld = 200.f;
	constexpr float OrderRingToleranceWorld = 200.f;
	constexpr double OrderRingMaxAgeSeconds = 1.5;
	constexpr float MinApproachWorld = 150.f;
	constexpr float CornerInsetScreenUnits = 2.f;

	const FVector2D DragStartUV(0.35, 0.4);
	const FVector2D DragEndUV(0.65, 0.6);
	const TArray<FVector> TankSpawnOffsets = {
		FVector(1500.f, 0.f, 0.f), FVector(0.f, 1500.f, 0.f), FVector(-1500.f, 0.f, 0.f), FVector(0.f, -1500.f, 0.f)
	};
	const FVector OrderOffset(1800.f, 1200.f, 0.f);
	// Screen units a right-click target keeps away from the zoom dial's edge.
	constexpr float OrderTargetDialClearance = 6.f;
	const FName CameraFrameTopParameter(TEXT("P1P2"));
	const FName CameraFrameBottomParameter(TEXT("P3P4"));

	constexpr float ZoomTolerance = 0.02f;
	constexpr float DialDragPixels = 25.f;
	constexpr float DialLockTravelPixels = 50.f;
	constexpr float CentreToleranceScreenUnits = 3.f;
	constexpr float RimInsetShare = 0.97f;
	constexpr int32 RimSampleCount = 16;
	const FVector2D ZoomedDragOffset(30.0, -20.0);
	// Where the camera is put before zooming: well inside the map, so the zoomed view is not held by an edge.
	const FVector2D ZoomCameraUV(0.45, 0.35);
	// W_BP_MiniMap's defaults: the dial points at its 1x tick at -25 degrees and at its 4x tick at 115 degrees.
	constexpr float DialStartAngleDegrees = -25.f;
	constexpr float DialEndAngleDegrees = 115.f;
	constexpr float DialMaxZoom = 4.f;
	const FName DialAngleParameter(TEXT("DialAngle"));
}

// ---------------------------------------------------------------------------------------------------------------
// Lifetime and bookkeeping
// ---------------------------------------------------------------------------------------------------------------

bool UMiniMapControlsTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), MiniMapControlsTestPrivate::ValidateSwitch);
}

TStatId UMiniMapControlsTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMiniMapControlsTestSubsystem, STATGROUP_Tickables);
}

void UMiniMapControlsTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case EMiniMapControlsTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EMiniMapControlsTestStage::WaitingForTank:
		TickWaitingForTank();
		return;
	case EMiniMapControlsTestStage::Rotation:
		TickRotation();
		return;
	case EMiniMapControlsTestStage::CameraDrag:
		TickCameraDrag();
		return;
	case EMiniMapControlsTestStage::RightClickOrder:
		TickRightClickOrder();
		return;
	case EMiniMapControlsTestStage::Zoom:
		TickZoom();
		return;
	case EMiniMapControlsTestStage::TacticalMap:
		TickTacticalMap();
		return;
	case EMiniMapControlsTestStage::ExitPending:
		if (--M_ExitFramesLeft <= 0)
		{
			EnterStage(EMiniMapControlsTestStage::Finished);
			FPlatformMisc::RequestExit(false, MiniMapControlsTestPrivate::ValidateSwitch);
		}
		return;
	case EMiniMapControlsTestStage::Finished:
		return;
	}
}

void UMiniMapControlsTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSMiniMapTest, Display, TEXT("RTS_MINIMAP_TEST PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSMiniMapTest, Error, TEXT("RTS_MINIMAP_TEST FAIL %s %s"), *Description, *Details);
}

void UMiniMapControlsTestSubsystem::LogInfo(const FString& Text) const
{
	UE_LOG(LogRTSMiniMapTest, Display, TEXT("RTS_MINIMAP_TEST INFO %s"), *Text);
}

float UMiniMapControlsTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UMiniMapControlsTestSubsystem::GetStepElapsed() const
{
	return GetNow() - M_StepSeconds;
}

void UMiniMapControlsTestSubsystem::EnterStage(const EMiniMapControlsTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	M_StepSeconds = M_StageSeconds;
	M_StageStep = 0;
	UE_LOG(LogRTSMiniMapTest, Display, TEXT("RTS_MINIMAP_TEST STAGE %s"), *UEnum::GetValueAsString(NewStage));
}

void UMiniMapControlsTestSubsystem::AdvanceStep()
{
	++M_StageStep;
	M_StepSeconds = GetNow();
}

void UMiniMapControlsTestSubsystem::Finish()
{
	if (M_Stage == EMiniMapControlsTestStage::ExitPending || M_Stage == EMiniMapControlsTestStage::Finished)
	{
		return;
	}
	UE_LOG(LogRTSMiniMapTest, Display, TEXT("RTS_MINIMAP_TEST SUMMARY passed=%d failed=%d"), M_PassedCheckCount,
	       M_FailedCheckCount);
	M_ExitFramesLeft = MiniMapControlsTestPrivate::ExitFramesAfterLastShot;
	EnterStage(EMiniMapControlsTestStage::ExitPending);
}

// ---------------------------------------------------------------------------------------------------------------
// Lookups
// ---------------------------------------------------------------------------------------------------------------

ACPPController* UMiniMapControlsTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(this);
}

UW_MiniMap* UMiniMapControlsTestSubsystem::GetMiniMap() const
{
	const UMainGameUI* MainGameUI = FRTS_Statics::GetMainGameUI(this);
	return IsValid(MainGameUI) ? MainGameUI->GetIsValidMiniMap().Get() : nullptr;
}

AFowManager* UMiniMapControlsTestSubsystem::GetFowManager() const
{
	return FRTS_Statics::GetFowManager(this);
}

APawn* UMiniMapControlsTestSubsystem::GetCameraPawn() const
{
	const ACPPController* Controller = GetPlayerController();
	return IsValid(Controller) ? Controller->GetPawn() : nullptr;
}

bool UMiniMapControlsTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = GetPlayerController();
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

// ---------------------------------------------------------------------------------------------------------------
// Start and the test tank
// ---------------------------------------------------------------------------------------------------------------

void UMiniMapControlsTestSubsystem::TickWaitingForStart()
{
	using namespace MiniMapControlsTestPrivate;
	if (M_BootSeconds < 0.f)
	{
		M_BootSeconds = GetNow();
	}
	const float SecondsSinceBoot = GetNow() - M_BootSeconds;
	if (not StartGameAndGetIsReady() || SecondsSinceBoot < StartDelaySeconds)
	{
		return;
	}
	const UW_MiniMap* MiniMap = GetMiniMap();
	const UImage* MapImage = IsValid(MiniMap) ? MiniMap->GetIsValidMiniMapImg() : nullptr;
	const bool bIsReady = IsValid(MapImage) && IsValid(GetFowManager()) && IsValid(GetCameraPawn())
		&& MapImage->GetCachedGeometry().GetLocalSize().X > 0.f;
	if (not bIsReady)
	{
		if (SecondsSinceBoot > StartTimeoutSeconds)
		{
			Check(false, TEXT("minimap_ready"));
			Finish();
		}
		return;
	}
	LogInfo(FString::Printf(TEXT("map_image_size=%s fixed_angle=%.1f"),
	                        *FVector2D(MapImage->GetCachedGeometry().GetLocalSize()).ToString(),
	                        MiniMap->GetFixedMapAngle()));
	RequestTank();
	EnterStage(EMiniMapControlsTestStage::WaitingForTank);
}

void UMiniMapControlsTestSubsystem::RequestTank()
{
	using namespace MiniMapControlsTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const APawn* CameraPawn = GetCameraPawn();
	if (not IsValid(Spawner) || not IsValid(CameraPawn))
	{
		return;
	}
	for (const FVector& Offset : TankSpawnOffsets)
	{
		FVector SpawnLocation;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, CameraPawn->GetActorLocation() + Offset,
		                                                    SpawnLocation))
		{
			continue;
		}
		TWeakObjectPtr<UMiniMapControlsTestSubsystem> WeakThis(this);
		bM_HasRequestedTank = Spawner->AsyncSpawnOptionAtLocation(
			FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(TankSubtype)), SpawnLocation, this,
			TankSpawnId, [WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
			{
				if (WeakThis.IsValid())
				{
					WeakThis->M_Tank = Cast<APawn>(SpawnedActor);
				}
			},
			FRotator::ZeroRotator);
		if (bM_HasRequestedTank)
		{
			LogInfo(FString::Printf(TEXT("tank requested at %s"), *SpawnLocation.ToCompactString()));
			return;
		}
	}
}

void UMiniMapControlsTestSubsystem::TickWaitingForTank()
{
	using namespace MiniMapControlsTestPrivate;
	const bool bTimedOut = GetNow() - M_StageSeconds > TankTimeoutSeconds;
	if (not M_Tank.IsValid() && bM_HasRequestedTank && not bTimedOut)
	{
		return;
	}
	Check(M_Tank.IsValid(), TEXT("test_tank_spawned"));
	EnterStage(EMiniMapControlsTestStage::Rotation);
}

// ---------------------------------------------------------------------------------------------------------------
// Rotation
// ---------------------------------------------------------------------------------------------------------------

void UMiniMapControlsTestSubsystem::SetCameraYaw(const float YawDegrees) const
{
	APawn* CameraPawn = GetCameraPawn();
	if (not IsValid(CameraPawn))
	{
		return;
	}
	FRotator Rotation = CameraPawn->GetActorRotation();
	Rotation.Yaw = YawDegrees;
	CameraPawn->SetActorRotation(Rotation);
}

void UMiniMapControlsTestSubsystem::TickRotation()
{
	using namespace MiniMapControlsTestPrivate;
	const int32 YawIndex = M_StageStep / 2;
	if (not CameraYaws.IsValidIndex(YawIndex))
	{
		EnterStage(EMiniMapControlsTestStage::CameraDrag);
		return;
	}
	const bool bIsSetStep = M_StageStep % 2 == 0;
	if (bIsSetStep)
	{
		SetCameraYaw(CameraYaws[YawIndex]);
		AdvanceStep();
		return;
	}
	if (GetStepElapsed() < SettleSeconds)
	{
		return;
	}
	CheckRotationAtYaw(CameraYaws[YawIndex]);
	if (FMath::IsNearlyEqual(CameraYaws[YawIndex], ShotYaw) || YawIndex == 0)
	{
		RequestShot(FString::Printf(TEXT("minimap_yaw%.0f"), CameraYaws[YawIndex]));
	}
	AdvanceStep();
}

void UMiniMapControlsTestSubsystem::CheckRotationAtYaw(const float YawDegrees)
{
	using namespace MiniMapControlsTestPrivate;
	const UW_MiniMap* MiniMap = GetMiniMap();
	const AFowManager* FowManager = GetFowManager();
	const ACPPController* Controller = GetPlayerController();
	if (not IsValid(MiniMap) || not IsValid(FowManager) || not IsValid(Controller)
		|| not IsValid(Controller->PlayerCameraManager))
	{
		Check(false, TEXT("rotation_lookups"), FString::Printf(TEXT("yaw=%.0f"), YawDegrees));
		return;
	}
	const FString Label = FString::Printf(TEXT("yaw=%.0f"), YawDegrees);
	const float ViewYaw = Controller->PlayerCameraManager->GetCameraRotation().Yaw;
	const float ExpectedAngle = FRotator::NormalizeAxis(-90.f - ViewYaw);
	const float ImageAngle = MiniMap->GetIsValidMiniMapImg()->GetRenderTransformAngle();
	Check(FMath::Abs(FRotator::NormalizeAxis(MiniMap->GetMapAngleDegrees() - ExpectedAngle)) < AngleToleranceDegrees
	      && FMath::Abs(FRotator::NormalizeAxis(ImageAngle - ExpectedAngle)) < AngleToleranceDegrees,
	      TEXT("map_angle_follows_view_yaw"),
	      FString::Printf(TEXT("%s view_yaw=%.1f map=%.1f image=%.1f expected=%.1f"), *Label, ViewYaw,
	                      MiniMap->GetMapAngleDegrees(), ImageAngle, ExpectedAngle));
	CheckTurnedMap(*MiniMap, Label);
}

void UMiniMapControlsTestSubsystem::CheckTurnedMap(const UW_MiniMap& MiniMap, const FString& Label)
{
	CheckCameraFrameIsUpright(MiniMap, Label);
	if (MiniMap.GetIsRoundMap())
	{
		CheckRoundMapFull(MiniMap, Label);
	}
	else
	{
		CheckMapInsideFrame(MiniMap, Label);
	}
	if (const AFowManager* FowManager = GetFowManager())
	{
		CheckWorldPointRoundTrip(MiniMap, *FowManager, Label);
	}
}

void UMiniMapControlsTestSubsystem::CheckCameraFrameIsUpright(const UW_MiniMap& MiniMap, const FString& Label)
{
	using namespace MiniMapControlsTestPrivate;
	// Convention-free check of the turn's sign: the camera frame the map material draws comes from projecting the
	// screen's corners, so its top edge must run screen right and lie above its bottom edge once the map is turned.
	UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	UMaterialInstanceDynamic* MapMaterial = IsValid(MapImage) ? MapImage->GetDynamicMaterial() : nullptr;
	FLinearColor TopCorners;
	FLinearColor BottomCorners;
	if (not IsValid(MapMaterial)
		|| not MapMaterial->GetVectorParameterValue(FMaterialParameterInfo(CameraFrameTopParameter), TopCorners)
		|| not MapMaterial->GetVectorParameterValue(FMaterialParameterInfo(CameraFrameBottomParameter), BottomCorners))
	{
		Check(false, TEXT("camera_frame_parameters"), Label);
		return;
	}
	FVector2D TopLeft = FVector2D::ZeroVector;
	FVector2D TopRight = FVector2D::ZeroVector;
	FVector2D BottomRight = FVector2D::ZeroVector;
	FVector2D BottomLeft = FVector2D::ZeroVector;
	const bool bHasCorners = GetScreenPositionOfMapUV(MiniMap, FVector2D(TopCorners.R, TopCorners.G), TopLeft)
		&& GetScreenPositionOfMapUV(MiniMap, FVector2D(TopCorners.B, TopCorners.A), TopRight)
		&& GetScreenPositionOfMapUV(MiniMap, FVector2D(BottomCorners.R, BottomCorners.G), BottomRight)
		&& GetScreenPositionOfMapUV(MiniMap, FVector2D(BottomCorners.B, BottomCorners.A), BottomLeft);
	if (not bHasCorners)
	{
		Check(false, TEXT("camera_frame_on_screen"), Label);
		return;
	}
	const FVector2D TopEdge = TopRight - TopLeft;
	const float TopEdgeDegrees = FMath::RadiansToDegrees(FMath::Atan2(TopEdge.Y, TopEdge.X));
	const float TopMidY = (TopLeft.Y + TopRight.Y) * 0.5f;
	const float BottomMidY = (BottomLeft.Y + BottomRight.Y) * 0.5f;
	Check(FMath::Abs(TopEdgeDegrees) < FrameEdgeToleranceDegrees && TopMidY < BottomMidY,
	      TEXT("camera_frame_upright_on_minimap"),
	      FString::Printf(TEXT("%s top_edge_deg=%.2f top_mid_y=%.1f bottom_mid_y=%.1f"), *Label, TopEdgeDegrees,
	                      TopMidY, BottomMidY));
}

void UMiniMapControlsTestSubsystem::CheckMapInsideFrame(const UW_MiniMap& MiniMap, const FString& Label)
{
	using namespace MiniMapControlsTestPrivate;
	const UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	const FGeometry Geometry = MapImage->GetCachedGeometry();
	const FVector2f Size = Geometry.GetLocalSize();
	// The frame is the image's untransformed layout rect; the corners go through its turn and fit scale.
	const FSlateLayoutTransform Layout = Geometry.GetAccumulatedLayoutTransform();
	const FVector2f FrameMin = Layout.TransformPoint(FVector2f::ZeroVector);
	const FVector2f FrameMax = Layout.TransformPoint(Size);
	float WorstOverhang = 0.f;
	for (const FVector2f& Corner : {FVector2f(0.f, 0.f), FVector2f(Size.X, 0.f), FVector2f(0.f, Size.Y), Size})
	{
		const FVector2f Absolute = FVector2f(Geometry.LocalToAbsolute(Corner));
		WorstOverhang = FMath::Max3(WorstOverhang, FrameMin.X - Absolute.X, Absolute.X - FrameMax.X);
		WorstOverhang = FMath::Max3(WorstOverhang, FrameMin.Y - Absolute.Y, Absolute.Y - FrameMax.Y);
	}
	Check(WorstOverhang <= FrameToleranceScreenUnits, TEXT("whole_map_inside_frame"),
	      FString::Printf(TEXT("%s worst_overhang=%.2f frame=%s..%s"), *Label, WorstOverhang,
	                      *FrameMin.ToString(), *FrameMax.ToString()));
}

void UMiniMapControlsTestSubsystem::CheckWorldPointRoundTrip(const UW_MiniMap& MiniMap, const AFowManager& FowManager,
                                                             const FString& Label)
{
	using namespace MiniMapControlsTestPrivate;
	const APawn* CameraPawn = GetCameraPawn();
	const FVector WorldPoint = IsValid(CameraPawn)
		                           ? CameraPawn->GetActorLocation() + OrderOffset
		                           : FowManager.GetActorLocation();
	FVector2D WorldUV;
	FVector2D ScreenPosition;
	FVector2D BackUV;
	const bool bHasScreenPosition = FowManager.GetMiniMapUVFromWorldLocation(WorldPoint, WorldUV)
		&& GetScreenPositionOfMapUV(MiniMap, WorldUV, ScreenPosition);
	FVector2D CircleCentre;
	float CircleRadius = 0.f;
	if (bHasScreenPosition && MiniMap.GetIsRoundMap() && GetMapCircleOnScreen(MiniMap, CircleCentre, CircleRadius)
		&& FVector2D::Distance(ScreenPosition, CircleCentre) > CircleRadius)
	{
		// The round map hides the map's corners; a point there is rightly not on the minimap.
		LogInfo(FString::Printf(TEXT("SKIP world_screen_uv_round_trip %s uv=%s lies outside the circle"), *Label,
		                        *WorldUV.ToString()));
		return;
	}
	const bool bRoundTrip = bHasScreenPosition && MiniMap.GetMiniMapUVFromScreenPosition(ScreenPosition, BackUV);
	Check(bRoundTrip && BackUV.Equals(WorldUV, RoundTripToleranceUV), TEXT("world_screen_uv_round_trip"),
	      FString::Printf(TEXT("%s uv=%s back=%s"), *Label, *WorldUV.ToString(), *BackUV.ToString()));
}

// ---------------------------------------------------------------------------------------------------------------
// Camera drag (left mouse)
// ---------------------------------------------------------------------------------------------------------------

void UMiniMapControlsTestSubsystem::TickCameraDrag()
{
	using namespace MiniMapControlsTestPrivate;
	UW_MiniMap* MiniMap = GetMiniMap();
	const AFowManager* FowManager = GetFowManager();
	const APawn* CameraPawn = GetCameraPawn();
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(MiniMap) || not IsValid(FowManager) || not IsValid(CameraPawn) || not IsValid(Controller))
	{
		Check(false, TEXT("drag_lookups"));
		Finish();
		return;
	}
	if (GetStepElapsed() < ShortSettleSeconds)
	{
		return;
	}
	FVector2D StartScreen, EndScreen;
	if (not GetScreenPositionOfMapUV(*MiniMap, DragStartUV, StartScreen)
		|| not GetScreenPositionOfMapUV(*MiniMap, DragEndUV, EndScreen))
	{
		Check(false, TEXT("drag_points_on_screen"));
		Finish();
		return;
	}
	const auto GetCameraDistanceToUV = [&](const FVector2D& UV)
	{
		return FVector::Dist2D(CameraPawn->GetActorLocation(), GetWorldFromMapUV(*FowManager, UV));
	};
	switch (M_StageStep)
	{
	case 0:
		if (M_Tank.IsValid())
		{
			Controller->SelectSingleUnitFromUI(M_Tank.Get());
		}
		SendMouseMove(StartScreen);
		SendMouseButton(StartScreen, EKeys::LeftMouseButton, true);
		Check(GetCameraDistanceToUV(DragStartUV) < CameraJumpToleranceWorld && MiniMap->GetIsDraggingCamera(),
		      TEXT("left_press_jumps_camera_and_starts_drag"),
		      FString::Printf(TEXT("dist=%.0f dragging=%d"), GetCameraDistanceToUV(DragStartUV),
		                      MiniMap->GetIsDraggingCamera() ? 1 : 0));
		AdvanceStep();
		return;
	case 1:
		SendMouseMove((StartScreen + EndScreen) * 0.5);
		SendMouseMove(EndScreen);
		Check(GetCameraDistanceToUV(DragEndUV) < CameraJumpToleranceWorld, TEXT("drag_moves_camera"),
		      FString::Printf(TEXT("dist=%.0f"), GetCameraDistanceToUV(DragEndUV)));
		AdvanceStep();
		return;
	case 2:
		SendMouseButton(EndScreen, EKeys::LeftMouseButton, false);
		Check(not MiniMap->GetIsDraggingCamera() && not MiniMap->HasMouseCapture(), TEXT("left_release_ends_drag"));
		Check(not M_Tank.IsValid() || GetIsTankSelected(), TEXT("left_drag_keeps_selection"));
		AdvanceStep();
		return;
	default:
		EnterStage(EMiniMapControlsTestStage::RightClickOrder);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Move order (right mouse)
// ---------------------------------------------------------------------------------------------------------------

void UMiniMapControlsTestSubsystem::TickRightClickOrder()
{
	using namespace MiniMapControlsTestPrivate;
	UW_MiniMap* MiniMap = GetMiniMap();
	const AFowManager* FowManager = GetFowManager();
	ACPPController* Controller = GetPlayerController();
	APawn* Tank = M_Tank.Get();
	if (not IsValid(Tank) || not IsValid(MiniMap) || not IsValid(FowManager) || not IsValid(Controller))
	{
		LogInfo(TEXT("SKIP right_click_order reason=no test tank"));
		Finish();
		return;
	}
	if (M_StageStep == 0)
	{
		if (not RightClickTankTarget(*MiniMap, OrderOffset))
		{
			Check(false, TEXT("order_target_on_minimap"));
			Finish();
			return;
		}
		Check(GetIsTankSelected(), TEXT("right_click_keeps_selection"));
		AdvanceStep();
		return;
	}
	if (M_StageStep == 1)
	{
		if (GetStepElapsed() < SettleSeconds)
		{
			return;
		}
		ICommands* TankCommands = Cast<ICommands>(Tank);
		const EAbilityID ActiveCommand = TankCommands != nullptr ? TankCommands->GetActiveCommandID() : EAbilityID::IdNoAbility;
		Check(ActiveCommand == EAbilityID::IdMove, TEXT("right_click_gives_move_order"),
		      FString::Printf(TEXT("active=%s"), *UEnum::GetValueAsString(ActiveCommand)));
		CheckMapOrderShownAtTarget(TEXT("minimap"));
		RequestShot(TEXT("minimap_order"));
		// A press in an open frame corner (off the turned map) must be swallowed: no order, no deselect.
		FVector2D CornerScreen;
		if (GetFrameCornerScreenPosition(*MiniMap, CornerScreen))
		{
			FVector2D CornerUV;
			const bool bCornerIsOnMap = MiniMap->GetMiniMapUVFromScreenPosition(CornerScreen, CornerUV);
			LogInfo(FString::Printf(TEXT("frame corner uv=%s on_map=%d"), *CornerUV.ToString(), bCornerIsOnMap ? 1 : 0));
			SendMouseMove(CornerScreen);
			SendMouseButton(CornerScreen, EKeys::RightMouseButton, true);
			SendMouseButton(CornerScreen, EKeys::RightMouseButton, false);
			Check(GetIsTankSelected() && not MiniMap->HasMouseCapture(), TEXT("right_click_frame_corner_swallowed"));
		}
		AdvanceStep();
		return;
	}
	if (GetStepElapsed() < OrderMoveSeconds)
	{
		return;
	}
	const float DistanceAfter = FVector::Dist2D(Tank->GetActorLocation(), M_OrderTarget);
	Check(DistanceAfter < M_TankDistanceBeforeOrder - MinApproachWorld && GetIsTankSelected(),
	      TEXT("tank_drives_to_minimap_target"),
	      FString::Printf(TEXT("before=%.0f after=%.0f selected=%d"), M_TankDistanceBeforeOrder, DistanceAfter,
	                      GetIsTankSelected() ? 1 : 0));
	EnterStage(EMiniMapControlsTestStage::Zoom);
}

bool UMiniMapControlsTestSubsystem::RightClickTankTarget(const UW_MiniMap& MiniMap, const FVector& Offset)
{
	using namespace MiniMapControlsTestPrivate;
	const AFowManager* FowManager = GetFowManager();
	ACPPController* Controller = GetPlayerController();
	APawn* Tank = M_Tank.Get();
	if (not IsValid(FowManager) || not IsValid(Controller) || not IsValid(Tank))
	{
		return false;
	}
	// The camera (and so the tank) can start near the map edge: turn the offset until the target lies inside the round
	// map and off the zoom dial (which covers part of its rim), or anywhere on the square tactical map.
	// A tank in a map corner can fail all four; straight towards the map centre always stays on the map.
	const FVector TowardsMapCentre =
		(FowManager->GetActorLocation() - Tank->GetActorLocation()).GetSafeNormal2D() * Offset.Size2D();
	const FVector CandidateOffsets[] = {
		Offset, FVector(-Offset.Y, Offset.X, 0.f), -Offset, FVector(Offset.Y, -Offset.X, 0.f), TowardsMapCentre
	};
	FVector2D CircleCentre;
	float CircleRadius = 0.f;
	const bool bMustBeInCircle = MiniMap.GetIsRoundMap() && GetMapCircleOnScreen(MiniMap, CircleCentre, CircleRadius);
	FVector2D DialCentre = FVector2D::ZeroVector;
	float DialRadius = 0.f;
	if (bMustBeInCircle && GetWidgetCentreOnScreen(MiniMap.GetZoomDial(), DialCentre))
	{
		const FGeometry DialGeometry = MiniMap.GetZoomDial()->GetCachedGeometry();
		DialRadius = static_cast<float>(FVector2D(DialGeometry.GetAbsoluteSize()).GetMax()) * 0.5f;
	}
	FString RejectedTargets;
	FVector Target = FVector::ZeroVector;
	FVector2D TargetUV, TargetScreen;
	bool bHasTarget = false;
	for (const FVector& CandidateOffset : CandidateOffsets)
	{
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, Tank->GetActorLocation() + CandidateOffset, Target)
			|| not FowManager->GetMiniMapUVFromWorldLocation(Target, TargetUV)
			|| not GetScreenPositionOfMapUV(MiniMap, TargetUV, TargetScreen))
		{
			continue;
		}
		if (bMustBeInCircle
			&& (FVector2D::Distance(TargetScreen, CircleCentre) > CircleRadius * RimInsetShare
				|| FVector2D::Distance(TargetScreen, DialCentre) < DialRadius + OrderTargetDialClearance))
		{
			RejectedTargets += FString::Printf(TEXT(" screen=%s"), *TargetScreen.ToString());
			continue;
		}
		bHasTarget = true;
		break;
	}
	if (not bHasTarget)
	{
		LogInfo(FString::Printf(TEXT("no order target circle=%s r=%.1f dial=%s r=%.1f rejected:%s"),
		                        *CircleCentre.ToString(), CircleRadius, *DialCentre.ToString(), DialRadius,
		                        *RejectedTargets));
		return false;
	}
	M_OrderTarget = Target;
	M_TankDistanceBeforeOrder = FVector::Dist2D(Tank->GetActorLocation(), Target);
	Controller->SelectSingleUnitFromUI(Tank);
	SendMouseMove(TargetScreen);
	SendMouseButton(TargetScreen, EKeys::RightMouseButton, true);
	SendMouseButton(TargetScreen, EKeys::RightMouseButton, false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Tactical map (the large map of W_FullMapView, same widget class)
// ---------------------------------------------------------------------------------------------------------------

UW_MiniMap* UMiniMapControlsTestSubsystem::FindTacticalMap() const
{
	const UW_MiniMap* SmallMap = GetMiniMap();
	for (TObjectIterator<UW_MiniMap> It; It; ++It)
	{
		UW_MiniMap* Candidate = *It;
		if (Candidate != SmallMap && Candidate->GetWorld() == GetWorld() && Candidate->IsVisible()
			&& not Candidate->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
		{
			return Candidate;
		}
	}
	return nullptr;
}

void UMiniMapControlsTestSubsystem::TickTacticalMap()
{
	using namespace MiniMapControlsTestPrivate;
	UMainGameUI* MainGameUI = FRTS_Statics::GetMainGameUI(this);
	if (not IsValid(MainGameUI))
	{
		Check(false, TEXT("tactical_lookups"));
		Finish();
		return;
	}
	if (M_StageStep == 0)
	{
		SetCameraYaw(ShotYaw);
		MainGameUI->OpenFullMapView();
		AdvanceStep();
		return;
	}
	if (GetStepElapsed() < SettleSeconds)
	{
		return;
	}
	UW_MiniMap* TacticalMap = FindTacticalMap();
	const UW_MiniMap* SmallMap = GetMiniMap();
	if (not IsValid(TacticalMap) || not IsValid(SmallMap))
	{
		Check(false, TEXT("tactical_map_open"));
		MainGameUI->CloseFullMapView();
		Finish();
		return;
	}
	if (M_StageStep == 1)
	{
		// The tactical map is square and keeps the map's start direction while the minimap turns with the camera.
		Check(FMath::Abs(FRotator::NormalizeAxis(TacticalMap->GetMapAngleDegrees() - SmallMap->GetFixedMapAngle()))
		      < AngleToleranceDegrees && not TacticalMap->GetIsRoundMap()
		      && FMath::IsNearlyEqual(TacticalMap->GetZoomLevel(), 1.f),
		      TEXT("tactical_map_square_and_fixed"),
		      FString::Printf(TEXT("tactical=%.1f fixed=%.1f minimap=%.1f round=%d zoom=%.2f"),
		                      TacticalMap->GetMapAngleDegrees(), SmallMap->GetFixedMapAngle(),
		                      SmallMap->GetMapAngleDegrees(), TacticalMap->GetIsRoundMap() ? 1 : 0,
		                      TacticalMap->GetZoomLevel()));
		CheckMapInsideFrame(*TacticalMap, TEXT("tactical"));
		if (const AFowManager* FowManager = GetFowManager())
		{
			CheckWorldPointRoundTrip(*TacticalMap, *FowManager, TEXT("tactical"));
		}
		RequestShot(TEXT("tactical_yaw30"));
		AdvanceStep();
		return;
	}
	if (M_StageStep == 2)
	{
		Check(RightClickTankTarget(*TacticalMap, -OrderOffset), TEXT("tactical_order_target_on_map"));
		AdvanceStep();
		return;
	}
	if (M_StageStep == 3)
	{
		ICommands* TankCommands = Cast<ICommands>(M_Tank.Get());
		const EAbilityID ActiveCommand = TankCommands != nullptr ? TankCommands->GetActiveCommandID() : EAbilityID::IdNoAbility;
		Check(ActiveCommand == EAbilityID::IdMove && GetIsTankSelected(), TEXT("tactical_right_click_gives_move_order"),
		      FString::Printf(TEXT("active=%s"), *UEnum::GetValueAsString(ActiveCommand)));
		CheckMapOrderShownAtTarget(TEXT("tactical"));
		RequestShot(TEXT("tactical_order"));
		AdvanceStep();
		return;
	}
	MainGameUI->CloseFullMapView();
	SetCameraYaw(0.f);
	Finish();
}

// ---------------------------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------------------------

void UMiniMapControlsTestSubsystem::CheckMapOrderShownAtTarget(const FString& Label)
{
	using namespace MiniMapControlsTestPrivate;
	const URTSCombatPingSubsystem* const PingSubsystem = GetWorld()->GetSubsystem<URTSCombatPingSubsystem>();
	if (not IsValid(PingSubsystem) || not PingSubsystem->GetLatestMapOrder().IsSet())
	{
		Check(false, Label + TEXT("_order_ring_shown"), TEXT("no map order"));
		return;
	}
	const FRTSMapOrderPing& Order = PingSubsystem->GetLatestMapOrder().GetValue();
	const double AgeSeconds = PingSubsystem->GetRealTimeSeconds() - Order.M_SpawnRealTimeSeconds;
	const double TargetDistance = FVector::Dist2D(Order.M_WorldLocation, M_OrderTarget);
	Check(Order.M_Kind == ERTSMapOrderKind::Move && TargetDistance < OrderRingToleranceWorld
	      && AgeSeconds < OrderRingMaxAgeSeconds, Label + TEXT("_order_ring_shown"),
	      FString::Printf(TEXT("distance=%.0f age=%.2f"), TargetDistance, AgeSeconds));
}

bool UMiniMapControlsTestSubsystem::GetScreenPositionOfMapUV(const UW_MiniMap& MiniMap, const FVector2D& UV,
                                                             FVector2D& OutScreenPosition) const
{
	const UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	if (not IsValid(MapImage))
	{
		return false;
	}
	const FGeometry Geometry = MapImage->GetCachedGeometry();
	const FVector2D Size = FVector2D(Geometry.GetLocalSize());
	if (Size.X <= 0.0 || Size.Y <= 0.0)
	{
		return false;
	}
	OutScreenPosition = FVector2D(Geometry.LocalToAbsolute(UV * Size));
	return true;
}

bool UMiniMapControlsTestSubsystem::GetFrameCornerScreenPosition(const UW_MiniMap& MiniMap,
                                                                 FVector2D& OutScreenPosition) const
{
	using namespace MiniMapControlsTestPrivate;
	const UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	if (not IsValid(MapImage))
	{
		return false;
	}
	const FGeometry Geometry = MapImage->GetCachedGeometry();
	if (Geometry.GetLocalSize().X <= 0.f)
	{
		return false;
	}
	const FVector2f FrameTopLeft = Geometry.GetAccumulatedLayoutTransform().TransformPoint(FVector2f::ZeroVector);
	OutScreenPosition = FVector2D(FrameTopLeft) + FVector2D(CornerInsetScreenUnits, CornerInsetScreenUnits);
	return true;
}

FVector UMiniMapControlsTestSubsystem::GetWorldFromMapUV(const AFowManager& FowManager, const FVector2D& UV) const
{
	const float MapSize = FowManager.GetMapExtent() * 2.f;
	const FVector2D Offset = (UV - FVector2D(0.5, 0.5)) * MapSize;
	return FowManager.GetActorLocation() + FVector(Offset.X, Offset.Y, 0.0);
}

bool UMiniMapControlsTestSubsystem::GetIsTankSelected() const
{
	const ACPPController* Controller = GetPlayerController();
	const ASelectablePawnMaster* Tank = Cast<ASelectablePawnMaster>(M_Tank.Get());
	return IsValid(Controller) && IsValid(Tank)
		&& Controller->TSelectedPawnMasters.Contains(const_cast<ASelectablePawnMaster*>(Tank));
}

void UMiniMapControlsTestSubsystem::SendMouseMove(const FVector2D& ScreenPosition)
{
	FSlateApplication& SlateApplication = FSlateApplication::Get();
	const FVector2D LastPosition = SlateApplication.GetCursorPos();
	SlateApplication.SetCursorPos(ScreenPosition);
	TSet<FKey> PressedButtons;
	if (SlateApplication.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
	{
		PressedButtons.Add(EKeys::LeftMouseButton);
	}
	const FPointerEvent MouseMove(
		SlateApplication.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, ScreenPosition, LastPosition,
		PressedButtons, EKeys::Invalid, 0, SlateApplication.GetModifierKeys());
	SlateApplication.ProcessMouseMoveEvent(MouseMove);
}

void UMiniMapControlsTestSubsystem::SendMouseButton(const FVector2D& ScreenPosition, const FKey& Button,
                                                   const bool bIsDown)
{
	FSlateApplication& SlateApplication = FSlateApplication::Get();
	TSet<FKey> PressedButtons;
	if (bIsDown)
	{
		PressedButtons.Add(Button);
	}
	const FPointerEvent MouseEvent(
		SlateApplication.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, ScreenPosition, ScreenPosition,
		PressedButtons, Button, 0, SlateApplication.GetModifierKeys());
	if (bIsDown)
	{
		SlateApplication.ProcessMouseButtonDownEvent(nullptr, MouseEvent);
		return;
	}
	SlateApplication.ProcessMouseButtonUpEvent(MouseEvent);
}

void UMiniMapControlsTestSubsystem::RequestShot(const FString& ShotName)
{
	const FString ShotPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MiniMapControlsTest"),
	                                         ShotName + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
	UE_LOG(LogRTSMiniMapTest, Display, TEXT("RTS_MINIMAP_TEST SHOT %s"), *ShotPath);
}

// ---------------------------------------------------------------------------------------------------------------
// Round map and zoom
// ---------------------------------------------------------------------------------------------------------------

bool UMiniMapControlsTestSubsystem::GetMapCircleOnScreen(const UW_MiniMap& MiniMap, FVector2D& OutCentre,
                                                         float& OutRadius) const
{
	const UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	if (not IsValid(MapImage))
	{
		return false;
	}
	const FGeometry Geometry = MapImage->GetCachedGeometry();
	const FVector2f Size = Geometry.GetLocalSize();
	if (Size.X <= 0.f)
	{
		return false;
	}
	const FSlateLayoutTransform Layout = Geometry.GetAccumulatedLayoutTransform();
	const FVector2f FrameMin = Layout.TransformPoint(FVector2f::ZeroVector);
	const FVector2f FrameMax = Layout.TransformPoint(Size);
	OutCentre = FVector2D((FrameMin + FrameMax) * 0.5f);
	OutRadius = FMath::Min(FrameMax.X - FrameMin.X, FrameMax.Y - FrameMin.Y) * 0.5f * MiniMap.GetMapRadiusShare();
	return true;
}

void UMiniMapControlsTestSubsystem::CheckRoundMapFull(const UW_MiniMap& MiniMap, const FString& Label)
{
	using namespace MiniMapControlsTestPrivate;
	FVector2D Centre;
	float Radius = 0.f;
	if (not GetMapCircleOnScreen(MiniMap, Centre, Radius))
	{
		Check(false, TEXT("round_map_full"), Label);
		return;
	}
	int32 OnMapCount = 0;
	for (int32 SampleIndex = 0; SampleIndex < RimSampleCount; ++SampleIndex)
	{
		const double Angle = 2.0 * PI * SampleIndex / RimSampleCount;
		const FVector2D Sample = Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius * RimInsetShare;
		FVector2D UV;
		OnMapCount += MiniMap.GetMiniMapUVFromScreenPosition(Sample, UV) ? 1 : 0;
	}
	FVector2D OutsideUV;
	const bool bOutsideIsOff = not MiniMap.GetMiniMapUVFromScreenPosition(
		Centre + FVector2D(Radius * 1.05f, 0.0), OutsideUV);
	const UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	const UMaterialInstanceDynamic* MapMaterial = IsValid(MapImage) ? Cast<UMaterialInstanceDynamic>(
		                                              MapImage->GetBrush().GetResourceObject()) : nullptr;
	float MaskRadius = -1.f;
	FLinearColor MaskCentre = FLinearColor::Black;
	if (IsValid(MapMaterial))
	{
		MapMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RoundMaskRadius")), MaskRadius);
		MapMaterial->GetVectorParameterValue(FMaterialParameterInfo(TEXT("RoundMaskCenter")), MaskCentre);
	}
	LogInfo(FString::Printf(TEXT("round mask %s radius=%.3f centre=%s material=%s"), *Label, MaskRadius,
	                        *MaskCentre.ToString(), IsValid(MapMaterial) ? *MapMaterial->GetPathName() : TEXT("none")));
	Check(OnMapCount == RimSampleCount && bOutsideIsOff, TEXT("round_map_full"),
	      FString::Printf(TEXT("%s rim_on_map=%d/%d outside_off=%d zoom=%.2f"), *Label, OnMapCount, RimSampleCount,
	                      bOutsideIsOff ? 1 : 0, MiniMap.GetZoomLevel()));
}

void UMiniMapControlsTestSubsystem::CheckDialAngleFollowsZoom(const UW_MiniMap& MiniMap)
{
	using namespace MiniMapControlsTestPrivate;
	const float Zoom = MiniMap.GetZoomLevel();
	const float ExpectedAngle = FMath::Lerp(DialStartAngleDegrees, DialEndAngleDegrees,
	                                        (Zoom - 1.f) / (DialMaxZoom - 1.f));
	float MaterialAngle = TNumericLimits<float>::Max();
	UImage* const ZoomDial = MiniMap.GetZoomDial();
	UMaterialInstanceDynamic* const DialMaterial = IsValid(ZoomDial) ? ZoomDial->GetDynamicMaterial() : nullptr;
	if (DialMaterial != nullptr)
	{
		DialMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(DialAngleParameter), MaterialAngle);
	}
	Check(FMath::IsNearlyEqual(MiniMap.GetDialAngleDegrees(), ExpectedAngle, AngleToleranceDegrees)
	      && FMath::IsNearlyEqual(MaterialAngle, ExpectedAngle, AngleToleranceDegrees),
	      TEXT("dial_angle_follows_zoom"),
	      FString::Printf(TEXT("zoom=%.2f expected=%.1f widget=%.1f material=%.1f"), Zoom, ExpectedAngle,
	                      MiniMap.GetDialAngleDegrees(), MaterialAngle));
}

void UMiniMapControlsTestSubsystem::CheckZoomCentredOnCamera(const UW_MiniMap& MiniMap, const FString& Label)
{
	using namespace MiniMapControlsTestPrivate;
	const UImage* MapImage = MiniMap.GetIsValidMiniMapImg();
	UMaterialInstanceDynamic* MapMaterial = IsValid(MapImage) ? Cast<UMaterialInstanceDynamic>(
		                                        MapImage->GetBrush().GetResourceObject()) : nullptr;
	FLinearColor Top, Bottom;
	FVector2D Centre;
	float Radius = 0.f;
	if (not IsValid(MapMaterial) || not GetMapCircleOnScreen(MiniMap, Centre, Radius)
		|| not MapMaterial->GetVectorParameterValue(FMaterialParameterInfo(CameraFrameTopParameter), Top)
		|| not MapMaterial->GetVectorParameterValue(FMaterialParameterInfo(CameraFrameBottomParameter), Bottom))
	{
		Check(false, TEXT("zoom_centred_on_camera"), Label);
		return;
	}
	const FVector2D CameraUV((Top.R + Top.B + Bottom.R + Bottom.B) / 4.0, (Top.G + Top.A + Bottom.G + Bottom.A) / 4.0);
	const double VisibleRadiusUV = 0.5 / MiniMap.GetZoomLevel();
	const bool bIsHeldByEdge = CameraUV.X < VisibleRadiusUV || CameraUV.X > 1.0 - VisibleRadiusUV
		|| CameraUV.Y < VisibleRadiusUV || CameraUV.Y > 1.0 - VisibleRadiusUV;
	FVector2D CameraScreen;
	GetScreenPositionOfMapUV(MiniMap, CameraUV, CameraScreen);
	const double Offset = FVector2D::Distance(CameraScreen, Centre);
	Check(not bIsHeldByEdge && Offset < CentreToleranceScreenUnits, TEXT("zoom_centred_on_camera"),
	      FString::Printf(TEXT("%s camera_uv=%s offset=%.2f held_by_edge=%d"), *Label, *CameraUV.ToString(), Offset,
	                      bIsHeldByEdge ? 1 : 0));
}

void UMiniMapControlsTestSubsystem::TickZoom()
{
	using namespace MiniMapControlsTestPrivate;
	UW_MiniMap* MiniMap = GetMiniMap();
	const AFowManager* FowManager = GetFowManager();
	const APawn* CameraPawn = GetCameraPawn();
	if (not IsValid(MiniMap) || not IsValid(FowManager) || not IsValid(CameraPawn))
	{
		Check(false, TEXT("zoom_lookups"));
		Finish();
		return;
	}
	if (not MiniMap->GetIsRoundMap())
	{
		LogInfo(TEXT("SKIP zoom reason=minimap is not round"));
		EnterStage(EMiniMapControlsTestStage::TacticalMap);
		return;
	}
	if (GetStepElapsed() < ShortSettleSeconds)
	{
		return;
	}
	const float Zoom = MiniMap->GetZoomLevel();
	FVector2D Centre;
	float Radius = 0.f;
	GetMapCircleOnScreen(*MiniMap, Centre, Radius);
	switch (M_StageStep)
	{
	case 0:
	{
		SetCameraYaw(ShotYaw);
		if (APawn* const MovableCameraPawn = GetCameraPawn())
		{
			const FVector Target = GetWorldFromMapUV(*FowManager, ZoomCameraUV);
			MovableCameraPawn->SetActorLocation(FVector(Target.X, Target.Y, MovableCameraPawn->GetActorLocation().Z));
		}
		MiniMap->SetZoomLevel(1.f);
		const bool bHasElements = IsValid(MiniMap->GetZoomDial()) && IsValid(MiniMap->GetZoomDialScale())
			&& IsValid(MiniMap->GetZoomInButton())
			&& IsValid(MiniMap->GetZoomOutButton()) && IsValid(MiniMap->GetZoomLevelText());
		Check(bHasElements, TEXT("zoom_elements_present"));
		if (not bHasElements)
		{
			EnterStage(EMiniMapControlsTestStage::TacticalMap);
			return;
		}
		FVector2D ButtonScreen;
		GetWidgetCentreOnScreen(MiniMap->GetZoomInButton(), ButtonScreen);
		M_ZoomBeforeStep = MiniMap->GetZoomLevel();
		SendMouseMove(ButtonScreen);
		SendMouseButton(ButtonScreen, EKeys::LeftMouseButton, true);
		SendMouseButton(ButtonScreen, EKeys::LeftMouseButton, false);
		AdvanceStep();
		return;
	}
	case 1:
		Check(FMath::IsNearlyEqual(Zoom, M_ZoomBeforeStep + 0.5f, ZoomTolerance), TEXT("plus_button_zooms_in"),
		      FString::Printf(TEXT("zoom=%.2f text=%s"), Zoom, *MiniMap->GetZoomLevelText()->GetText().ToString()));
		// The cursor still rests on +.
		Check(GetIsCameraEdgeScrollSuppressed(), TEXT("hover_plus_stops_edge_scroll"));
		M_ZoomBeforeStep = Zoom;
		SendMouseMove(Centre);
		SendMouseWheel(Centre, 1.f);
		AdvanceStep();
		return;
	case 2:
		Check(FMath::IsNearlyEqual(Zoom, M_ZoomBeforeStep + 0.25f, ZoomTolerance), TEXT("scroll_over_map_zooms_in"),
		      FString::Printf(TEXT("zoom=%.2f"), Zoom));
		M_ZoomBeforeStep = Zoom;
		GetWidgetCentreOnScreen(MiniMap->GetZoomDial(), M_DialScreenPosition);
		SendMouseMove(M_DialScreenPosition);
		SendMouseButton(M_DialScreenPosition, EKeys::LeftMouseButton, true);
		SendMouseMove(M_DialScreenPosition - FVector2D(0.0, DialDragPixels));
		SendMouseButton(M_DialScreenPosition - FVector2D(0.0, DialDragPixels), EKeys::LeftMouseButton, false);
		AdvanceStep();
		return;
	case 3:
		Check(FMath::IsNearlyEqual(Zoom, M_ZoomBeforeStep + DialDragPixels * 0.01f, ZoomTolerance)
		      && not MiniMap->GetIsZoomDialHeld() && not MiniMap->HasMouseCapture(),
		      TEXT("left_drag_on_dial_zooms"), FString::Printf(TEXT("zoom=%.2f"), Zoom));
		M_ZoomBeforeStep = Zoom;
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
		SendMouseMove(M_DialScreenPosition);
		SendKey(EKeys::LeftControl, true);
		AdvanceStep();
		return;
	case 4:
		Check(MiniMap->GetIsZoomDialLocked(), TEXT("ctrl_over_dial_locks_it"));
		Check(GetIsCameraEdgeScrollSuppressed(), TEXT("hover_dial_stops_edge_scroll"));
		SendMouseMove(M_DialScreenPosition - FVector2D(0.0, DialLockTravelPixels));
		AdvanceStep();
		return;
	case 5:
		Check(FMath::IsNearlyEqual(Zoom, M_ZoomBeforeStep + DialLockTravelPixels * 0.01f, ZoomTolerance),
		      TEXT("ctrl_lock_mouse_up_zooms_in"), FString::Printf(TEXT("zoom=%.2f"), Zoom));
		SendKey(EKeys::LeftControl, false);
		AdvanceStep();
		return;
	case 6:
		// The controller's key state drops Ctrl on the next frame; a free cursor move after that must not zoom.
		SendMouseMove(Centre);
		AdvanceStep();
		return;
	case 7:
		if (GetStepElapsed() < SettleSeconds)
		{
			return;
		}
		// Moving the free cursor after Ctrl went up must not turn the dial any further.
		Check(not MiniMap->GetIsZoomDialLocked()
		      && FMath::IsNearlyEqual(Zoom, M_ZoomBeforeStep + DialLockTravelPixels * 0.01f, ZoomTolerance),
		      TEXT("ctrl_release_unlocks_dial"), FString::Printf(TEXT("zoom=%.2f"), Zoom));
		CheckZoomCentredOnCamera(*MiniMap, TEXT("zoomed"));
		CheckTurnedMap(*MiniMap, FString::Printf(TEXT("zoom=%.2f"), Zoom));
		CheckDialAngleFollowsZoom(*MiniMap);
		// The free cursor rests on the map now: edge scrolling is back.
		Check(not GetIsCameraEdgeScrollSuppressed(), TEXT("edge_scroll_back_off_zoom_controls"));
		RequestShot(TEXT("minimap_zoomed"));
		AdvanceStep();
		return;
	case 8:
	{
		// A press on a zoomed map jumps the camera there; the drag then reads the map as it was when pressed.
		const FVector2D PressScreen = Centre + ZoomedDragOffset;
		FVector2D PressUV;
		MiniMap->GetMiniMapUVFromScreenPosition(PressScreen, PressUV);
		SendMouseMove(PressScreen);
		SendMouseButton(PressScreen, EKeys::LeftMouseButton, true);
		const float Distance = FVector::Dist2D(CameraPawn->GetActorLocation(), GetWorldFromMapUV(*FowManager, PressUV));
		SendMouseButton(PressScreen, EKeys::LeftMouseButton, false);
		Check(Distance < CameraJumpToleranceWorld, TEXT("zoomed_left_press_jumps_camera"),
		      FString::Printf(TEXT("dist=%.0f"), Distance));
		AdvanceStep();
		return;
	}
	case 9:
	{
		FVector2D ButtonScreen;
		GetWidgetCentreOnScreen(MiniMap->GetZoomOutButton(), ButtonScreen);
		M_ZoomBeforeStep = Zoom;
		SendMouseMove(ButtonScreen);
		SendMouseButton(ButtonScreen, EKeys::LeftMouseButton, true);
		SendMouseButton(ButtonScreen, EKeys::LeftMouseButton, false);
		AdvanceStep();
		return;
	}
	case 10:
		Check(FMath::IsNearlyEqual(Zoom, M_ZoomBeforeStep - 0.5f, ZoomTolerance), TEXT("minus_button_zooms_out"),
		      FString::Printf(TEXT("zoom=%.2f"), Zoom));
		Check(GetIsCameraEdgeScrollSuppressed(), TEXT("hover_minus_stops_edge_scroll"));
		MiniMap->SetZoomLevel(1.f);
		AdvanceStep();
		return;
	default:
		CheckRoundMapFull(*MiniMap, TEXT("back_to_1x"));
		EnterStage(EMiniMapControlsTestStage::TacticalMap);
	}
}

bool UMiniMapControlsTestSubsystem::GetIsCameraEdgeScrollSuppressed() const
{
	ACPPController* const Controller = GetPlayerController();
	const UPlayerCameraController* const CameraController = IsValid(Controller)
		                                                        ? Controller->GetValidPlayerCameraController()
		                                                        : nullptr;
	return CameraController != nullptr && CameraController->GetIsEdgeScrollSuppressed();
}

bool UMiniMapControlsTestSubsystem::GetWidgetCentreOnScreen(const UWidget* Widget, FVector2D& OutScreenPosition)
{
	if (not IsValid(Widget))
	{
		return false;
	}
	const FGeometry Geometry = Widget->GetCachedGeometry();
	OutScreenPosition = FVector2D(Geometry.LocalToAbsolute(FVector2D(Geometry.GetLocalSize()) * 0.5));
	return true;
}

void UMiniMapControlsTestSubsystem::SendMouseWheel(const FVector2D& ScreenPosition, const float WheelDelta)
{
	FSlateApplication& SlateApplication = FSlateApplication::Get();
	const FPointerEvent WheelEvent(
		SlateApplication.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, ScreenPosition, ScreenPosition,
		TSet<FKey>(), EKeys::MouseWheelAxis, WheelDelta, SlateApplication.GetModifierKeys());
	SlateApplication.ProcessMouseWheelOrGestureEvent(WheelEvent, nullptr);
}

void UMiniMapControlsTestSubsystem::SendKey(const FKey& Key, const bool bIsDown)
{
	FSlateApplication& SlateApplication = FSlateApplication::Get();
	const FKeyEvent KeyEvent(Key, SlateApplication.GetModifierKeys(), SlateApplication.GetUserIndexForKeyboard(), false,
	                         0, 0);
	if (bIsDown)
	{
		SlateApplication.ProcessKeyDownEvent(KeyEvent);
		return;
	}
	SlateApplication.ProcessKeyUpEvent(KeyEvent);
}
