// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "PlayerCameraController.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PlayerCameraTerrainFollow
{
	// Starts far above and ends far below the pivot so ridges higher than the pivot are found too.
	constexpr float GroundTraceHalfHeight = 200000.f;
	// Movable blockers on the landscape channel (team weapon meshes) skipped before giving up on the ground.
	constexpr int32 MaxSkippedMovableHits = 3;
	// A pivot jump wider than this in one frame is a teleport (minimap click, scripted move): snap the height.
	constexpr float SnapHorizontalJumpDistance = 5000.f;
	// Part of the camera clearance the lagged camera (spring arm lag) must keep; the rest is headroom for the lag.
	constexpr float LaggedCameraClearanceShare = 0.25f;
	// Height changes smaller than this are not worth moving the pivot for.
	constexpr float MinHeightChange = 0.01f;
}

UPlayerCameraController::UPlayerCameraController(): M_PlayerCamera(nullptr), M_SpringArmComponent(nullptr),
                                                    M_EdgeScrollAccelX(1),
                                                    M_EdgeScrollAccelY(1),
                                                    M_CameraMovementSpeedMultiplier(RTSGameUserSettingsRanges::DefaultCameraMovementSpeedMultiplier),
                                                    bM_IsPlayerInTechTreeOrArchive(false),
                                                    M_BaseCameraZoomLevel(0),
                                                    M_CurrentMove(), M_MoveStartLocation()
{
	EdgeScrollSpeedX = 0.0f;
	EdgeScrollSpeedY = 0.0f;
	bM_IsCameraMovementDisabled = false;
	bM_IsCameraLocked = false;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.bCanEverTick = true;
}

void UPlayerCameraController::SetCameraMovementSpeedMultiplier(const float NewMultiplier)
{
	M_CameraMovementSpeedMultiplier = FMath::Clamp(
		NewMultiplier,
		RTSGameUserSettingsRanges::MinCameraMovementSpeedMultiplier,
		RTSGameUserSettingsRanges::MaxCameraMovementSpeedMultiplier
	);
}

void UPlayerCameraController::ZoomIn()
{
	if (bM_IsPlayerInTechTreeOrArchive || not GetIsValidSpringArmComponent() || GetIsLockedOrDisabled())
	{
		return;
	}
	float NewLength = M_SpringArmComponent->TargetArmLength;
	NewLength -= M_CachedCameraSettings.M_ZoomSpeed;
	M_SpringArmComponent->TargetArmLength = FMath::Clamp(NewLength, M_CachedCameraSettings.M_MinZoomLimit,
	                                                     M_CachedCameraSettings.M_MaxZoomLimit);
	if constexpr (DeveloperSettings::Debugging::GCamera_Player_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			"Camera Zoom In: " + FString::SanitizeFloat(M_SpringArmComponent->TargetArmLength));
	}
}

void UPlayerCameraController::ZoomOut()
{
	if (bM_IsPlayerInTechTreeOrArchive || not GetIsValidSpringArmComponent() || GetIsLockedOrDisabled())
	{
		return;
	}
	float NewLength = M_SpringArmComponent->TargetArmLength;
	NewLength += M_CachedCameraSettings.M_ZoomSpeed;
	M_SpringArmComponent->TargetArmLength = FMath::Clamp(NewLength, M_CachedCameraSettings.M_MinZoomLimit,
	                                                     M_CachedCameraSettings.M_MaxZoomLimit);
	if constexpr (DeveloperSettings::Debugging::GCamera_Player_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			"Camera Zoom Out: " + FString::SanitizeFloat(M_SpringArmComponent->TargetArmLength));
	}
}

void UPlayerCameraController::InitPlayerCameraController(ACameraPawn* NewCameraRef,
                                                         USpringArmComponent* NewSpringarmRef)
{
	M_PlayerCamera = NewCameraRef;
	M_SpringArmComponent = NewSpringarmRef;
	if (not GetIsValidSpringArmComponent())
	{
		return;
	}

	M_SpringArmComponent->PrimaryComponentTick.bCanEverTick = true;
	M_SpringArmComponent->PrimaryComponentTick.bTickEvenWhenPaused = true;
	M_SpringArmComponent->PrimaryComponentTick.bStartWithTickEnabled = true;
	M_BaseCameraZoomLevel = M_SpringArmComponent->TargetArmLength;
}

void UPlayerCameraController::SetPlayableAreaBounds(const FVector& NewPlayableAreaCenter, const float NewPlayableAreaExtent)
{
	SetFowBoundaryConstraints(NewPlayableAreaCenter, NewPlayableAreaExtent);
}

bool UPlayerCameraController::RegisterAdditionalCameraBoundary(
	const FCameraBoundaryRegistrationParams& BoundaryRegistrationParams)
{
	if (not GetIsBoundaryIdValidForRegistration(BoundaryRegistrationParams.M_BoundaryId,
	                                            "RegisterAdditionalCameraBoundary"))
	{
		return false;
	}
	if (not GetCanBuildBoundaryFromActor(BoundaryRegistrationParams.M_BoundaryActor,
	                                     "RegisterAdditionalCameraBoundary"))
	{
		return false;
	}

	const AActor* const BoundaryActor = BoundaryRegistrationParams.M_BoundaryActor.Get();
	TArray<FPlayerCameraBoundaryPlaneConstraint> CachedPlaneConstraints = {};
	const bool bHasAnyBlockedSideFlags = GetHasAnyBlockedSideFlags(BoundaryRegistrationParams.M_BlockedSideFlags);
	if (BoundaryRegistrationParams.bM_UseActorBoundsAsBoundary && not bHasAnyBlockedSideFlags)
	{
		const FBox WorldSpaceActorBounds = BoundaryActor->GetComponentsBoundingBox(true);
		AddBoxBoundaryConstraints(WorldSpaceActorBounds, CachedPlaneConstraints);
	}

	AddDirectionalSideConstraints(
		BoundaryActor,
		BoundaryRegistrationParams.M_AxisSpaceForBlockedSides,
		BoundaryRegistrationParams.M_BlockedSideFlags,
		CachedPlaneConstraints);
	if (CachedPlaneConstraints.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"No camera boundary constraints were generated for boundary id: "
			+ BoundaryRegistrationParams.M_BoundaryId.ToString()
			+ "\n See function: UPlayerCameraController::RegisterAdditionalCameraBoundary()");
		return false;
	}

	for (FPlayerCameraBoundarySubmissionCache& ExistingSubmission : M_AdditionalBoundarySubmissionCaches)
	{
		if (ExistingSubmission.M_BoundaryId != BoundaryRegistrationParams.M_BoundaryId)
		{
			continue;
		}

		ExistingSubmission.M_CachedPlaneConstraints = CachedPlaneConstraints;
		RebuildCachedAdditionalPlaneConstraints();
		return true;
	}

	FPlayerCameraBoundarySubmissionCache NewSubmission = {};
	NewSubmission.M_BoundaryId = BoundaryRegistrationParams.M_BoundaryId;
	NewSubmission.M_CachedPlaneConstraints = CachedPlaneConstraints;
	M_AdditionalBoundarySubmissionCaches.Add(NewSubmission);
	RebuildCachedAdditionalPlaneConstraints();
	return true;
}

bool UPlayerCameraController::RemoveAdditionalCameraBoundaryById(const FName BoundaryId)
{
	if (not GetIsBoundaryIdValidForRegistration(BoundaryId, "RemoveAdditionalCameraBoundaryById"))
	{
		return false;
	}

	const int32 InitialSubmissionCount = M_AdditionalBoundarySubmissionCaches.Num();
	M_AdditionalBoundarySubmissionCaches.RemoveAll(
		[BoundaryId](const FPlayerCameraBoundarySubmissionCache& Submission)
		{
			return Submission.M_BoundaryId == BoundaryId;
		});

	if (M_AdditionalBoundarySubmissionCaches.Num() == InitialSubmissionCount)
	{
		return false;
	}

	RebuildCachedAdditionalPlaneConstraints();
	return true;
}

void UPlayerCameraController::RemoveAllAdditionalCameraBounds()
{
	M_AdditionalBoundarySubmissionCaches.Empty();
	M_CachedAdditionalPlaneConstraints.Empty();
}

void UPlayerCameraController::ResetCameraToBaseZoomLevel() const
{
	if (not GetIsValidSpringArmComponent() || GetIsLockedOrDisabled())
	{
		return;
	}
	M_SpringArmComponent->TargetArmLength = M_BaseCameraZoomLevel;
}

void UPlayerCameraController::SetCustomCameraZoomLevel(const float NewZoomLevel) const
{
	if (not GetIsValidSpringArmComponent() || GetIsLockedOrDisabled())
	{
		return;
	}
	M_SpringArmComponent->TargetArmLength = NewZoomLevel;
}

void UPlayerCameraController::EdgeScroll(const float DeltaTime)
{
	// Early‐return and reset *only* the untouched axis
	if (bM_IsPlayerInTechTreeOrArchive
		|| bM_IsEdgeScrollSuppressed
		|| GetIsLockedOrDisabled()
		|| not GetIsValidCameraPawn())
	{
		M_EdgeScrollAccelX = 1.0f;
		M_EdgeScrollAccelY = 1.0f;
		return;
	}

	// Fetch normalized mouse position in [0,1]
	float ScreenX, ScreenY, MouseX, MouseY;
	bool bIsOnScreen = false;
	GetViewportSizeAndMouse(ScreenX, ScreenY, MouseX, MouseY, bIsOnScreen);


	if (not bIsOnScreen)
	{
		M_EdgeScrollAccelX = 1.0f;
		M_EdgeScrollAccelY = 1.0f;
		return;
	}
	const float NormX = (ScreenX > 0.0f) ? (MouseX / ScreenX) : 0.0f;
	const float NormY = (ScreenY > 0.0f) ? (MouseY / ScreenY) : 0.0f;

	// Time & accel constants
	constexpr float AccelRate = 25.0f; // accel per second
	constexpr float MaxAccelMul = 250.0f; // top multiplier
	constexpr float SoftZone = 0.30f; // 30% blend start
	constexpr float HardZone = 0.025f; // 2.5% hard edge
	const float ZoneSpan = SoftZone - HardZone;
	bool bIsInHardZone = false;
	bool bDirXHardZone = false;
	bool bDirYHardZone = false;
	FString Direction = "null";

	// X axis (left/right) 
	int32 DirX = 0;
	float StrX = 0.0f;
	if (NormX <= HardZone)
	{
		DirX = -1;
		StrX = 1.0f;
		bIsInHardZone = true;
		bDirXHardZone = true;
		Direction = "left";
	}
	else if (NormX <= SoftZone)
	{
		DirX = -1;
		StrX = FMath::Clamp((SoftZone - NormX) / ZoneSpan, 0.0f, 1.0f);
		Direction = "soft left";
	}
	else if (NormX >= 1.0f - HardZone)
	{
		DirX = 1;
		StrX = 1.0f;
		bIsInHardZone = true;
		bDirXHardZone = true;
		Direction = "right";
	}
	else if (NormX >= 1.0f - SoftZone)
	{
		DirX = 1;
		StrX = FMath::Clamp((NormX - (1.0f - SoftZone)) / ZoneSpan, 0.0f, 1.0f);
		Direction = "soft right";
	}

	M_EdgeScrollAccelX = (DirX != 0)
		                     ? FMath::Clamp(M_EdgeScrollAccelX + AccelRate * DeltaTime, 1.0f, MaxAccelMul)
		                     : 1.0f;

	// Y axis (up/down)
	int32 DirY = 0;
	float StrY = 0.0f;
	if (NormY <= HardZone)
	{
		DirY = 1;
		StrY = 1.0f; // top
		bIsInHardZone = true;
		bDirYHardZone = true;
		Direction += " top";
	}
	else if (NormY <= SoftZone)
	{
		DirY = 1;
		StrY = FMath::Clamp((SoftZone - NormY) / ZoneSpan, 0.0f, 1.0f);
		Direction += " soft top";
	}
	else if (NormY >= 1.0f - HardZone)
	{
		DirY = -1;
		StrY = 1.0f; // bottom
		bIsInHardZone = true;
		bDirYHardZone = true;
		Direction += " bottom";
	}
	else if (NormY >= 1.0f - SoftZone)
	{
		DirY = -1;
		StrY = FMath::Clamp((NormY - (1.0f - SoftZone)) / ZoneSpan, 0.0f, 1.0f);
		Direction += " soft bottom";
	}

	M_EdgeScrollAccelY = (DirY != 0)
		                     ? FMath::Clamp(M_EdgeScrollAccelY + AccelRate * DeltaTime, 1.0f, MaxAccelMul)
		                     : 1.0f;
	if (not bIsInHardZone)
	{
		if constexpr (DeveloperSettings::Debugging::GCamera_Player_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("NO hardzone", FColor::Red);
		}
		M_EdgeScrollAccelX = 1.0f;
		M_EdgeScrollAccelY = 1.0f;
		return;
	}
	if constexpr (DeveloperSettings::Debugging::GCamera_Player_Compile_DebugSymbols)
	{
		const FString DirXHardzone = bDirXHardZone ? "Hard" : "";
		const FString DirYHardzone = bDirYHardZone ? "Hard" : "";

		const FString SignX = DirX > 0 ? "Positive" : "Negative";
		const FString SignY = DirY > 0 ? "Positive" : "Negative";

		RTSFunctionLibrary::PrintString("Moving in " + Direction +
		                                "\n With StrenghX: " + FString::SanitizeFloat(StrX) + " --> " + SignX +
		                                "\n With StrenghY: " + FString::SanitizeFloat(StrY) + " --> " + SignY
		                                , FColor::Blue);

		RTSFunctionLibrary::PrintString(
			"\n NormX: " + FString::SanitizeFloat(NormX) + " " + DirXHardzone +
			"\n NormY: " + FString::SanitizeFloat(NormY) + " " + DirYHardzone
			, FColor::White);
	}

	// Build local‐space pan delta (X=forward, Y=right)
	const float BaseSpeed = M_ModifierCameraMovementSpeed * M_CameraMovementSpeedMultiplier * 230.0f;
	const FVector LocalDelta(
		DirY * BaseSpeed * M_EdgeScrollAccelY * StrY * DeltaTime,
		DirX * BaseSpeed * M_EdgeScrollAccelX * StrX * DeltaTime,
		0.0f
	);

	// Rotate by camera yaw so “up” on screen follows the viewport
	const FRotator CameraYawOnlyRotation = FRotator(0.0f, M_PlayerCamera->GetActorRotation().Yaw, 0.0f);
	const FVector WorldDelta = CameraYawOnlyRotation.RotateVector(LocalDelta);

	TryMoveCameraByWorldDelta(WorldDelta);
}


bool UPlayerCameraController::GetIsValidCameraPawn() const
{
	if (IsValid(M_PlayerCamera))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("M_PlayerCamera is not valid in UPlayerCameraController");
	return false;
}

bool UPlayerCameraController::GetIsValidSpringArmComponent() const
{
	if (IsValid(M_SpringArmComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("M_SpringArmComponent is not valid in UPlayerCameraController");
	return false;
}

void UPlayerCameraController::GetViewportSizeAndMouse(
	float& OutScreenX,
	float& OutScreenY,
	float& OutMouseX,
	float& OutMouseY,
	bool& bOutIsMouseInViewport) const
{
	// Ensure we have a valid viewport
	if (GEngine == nullptr || GEngine->GameViewport == nullptr || GetWorld() == nullptr)
	{
		OutScreenX = OutScreenY = OutMouseX = OutMouseY = 0.0f;
		bOutIsMouseInViewport = false;
		return;
	}

	// 1) Get the raw viewport size (in “logical” pixels) :contentReference[oaicite:0]{index=0}
	FVector2D ViewSize = UWidgetLayoutLibrary::GetViewportSize(GetWorld());
	OutScreenX = ViewSize.X;
	OutScreenY = ViewSize.Y;

	// 2) Get the DPI / UI scale factor 
	const float ViewScale = UWidgetLayoutLibrary::GetViewportScale(this);

	// 3) Get the raw mouse position (in widget-local space) 
	const FVector2D RawMousePos = UWidgetLayoutLibrary::GetMousePositionOnViewport(GetWorld());

	// 4) Scale it to match the viewport’s logical pixels :
	const FVector2D ScaledMousePos = RawMousePos * ViewScale;

	OutMouseX = ScaledMousePos.X;
	OutMouseY = ScaledMousePos.Y;

	// 5) Determine if within [0..Size] bounds 
	bOutIsMouseInViewport =
		(OutMouseX >= 0.0f && OutMouseX <= OutScreenX) &&
		(OutMouseY >= 0.0f && OutMouseY <= OutScreenY);
}


void UPlayerCameraController::ForwardRightMovement(const bool bOnForward, float AxisX, const bool bOnRight, float AxisY)
{
	if (bM_IsPlayerInTechTreeOrArchive || GetIsLockedOrDisabled() || not GetIsValidCameraPawn())
	{
		return;
	}

	FVector LocalDelta = FVector::ZeroVector;
	if (bOnForward)
	{
		AxisX = AxisX * M_CachedCameraSettings.M_DefaultCameraMovementSpeed;
		AxisX = AxisX * M_ModifierCameraMovementSpeed * M_CameraMovementSpeedMultiplier;
		LocalDelta.X += AxisX;
	}

	if (bOnRight)
	{
		AxisY = AxisY * M_CachedCameraSettings.M_DefaultCameraMovementSpeed;
		AxisY = AxisY * M_ModifierCameraMovementSpeed * M_CameraMovementSpeedMultiplier;
		LocalDelta.Y += AxisY;
	}

	if (LocalDelta.IsNearlyZero())
	{
		return;
	}

	const FRotator CameraYawOnlyRotation = FRotator(0.0f, M_PlayerCamera->GetActorRotation().Yaw, 0.0f);
	const FVector WorldDelta = CameraYawOnlyRotation.RotateVector(LocalDelta);
	TryMoveCameraByWorldDelta(WorldDelta);
}

void UPlayerCameraController::PanReset()
{
	if (GetIsLockedOrDisabled() || bM_IsPlayerInTechTreeOrArchive || not GetIsValidCameraPawn())
	{
		return;
	}
	FRotator Rotation = M_PlayerCamera->GetActorRotation();
	Rotation.Pitch = 0;
	Rotation.Yaw = 0;
	M_PlayerCamera->SetActorRotation(Rotation);
}

void UPlayerCameraController::MoveCameraOverTime(const FMovePlayerCamera& NewMove)
{
	if (not GetIsValidCameraPawn() || not M_PlayerCamera->GetWorld())
	{
		return;
	}

	// Make a local copy so we can adjust the times.
	FMovePlayerCamera AdjustedMove = NewMove;
	// If TimeCameraInputDisabled is nonzero, ensure it is at least as long as TimeToMove.
	if (AdjustedMove.TimeCameraInputDisabled > 0.0f && AdjustedMove.TimeCameraInputDisabled < AdjustedMove.TimeToMove)
	{
		AdjustedMove.TimeCameraInputDisabled = AdjustedMove.TimeToMove;
	}
	// If a move is already in progress, add this move to the queue.
	if (bM_IsCameraMoving)
	{
		M_CameraMoveQueue.Add(AdjustedMove);
	}
	else
	{
		// Start the move immediately.
		UGameplayStatics::PlaySound2D(this, AdjustedMove.MoveSound, 1.0f,
		                              1.0f, 0.0f);
		bM_IsCameraMoving = true;
		M_CurrentMove = AdjustedMove;
		UWorld* World = M_PlayerCamera->GetWorld();
		if (World == nullptr)
		{
			bM_IsCameraMoving = false;
			return;
		}

		M_MoveStartLocation = M_PlayerCamera->GetActorLocation();
		M_MoveStartTime = World->GetTimeSeconds();
		// The move duration is the max of TimeToMove and TimeCameraInputDisabled.
		M_MoveDuration = FMath::Max(M_CurrentMove.TimeToMove, M_CurrentMove.TimeCameraInputDisabled);
		if (M_MoveDuration <= 0.0f)
		{
			// An instant move: a timer with a zero rate never fires, which would leave the move running forever.
			OnCameraMoveComplete();
			return;
		}
		// Start the timer; when it completes, consider the move finished.
		World->GetTimerManager().SetTimer(M_MoveCameraTimerHandle, this,
		                                                       &UPlayerCameraController::OnCameraMoveComplete,
		                                                       M_MoveDuration,
		                                                       false);
	}
}

bool UPlayerCameraController::GetCameraPawnPose(FVector& OutLocation, FRotator& OutRotation) const
{
	if (not GetIsValidCameraPawn())
	{
		return false;
	}
	OutLocation = M_PlayerCamera->GetActorLocation();
	OutRotation = M_PlayerCamera->GetActorRotation();
	return true;
}

void UPlayerCameraController::ApplyScriptedCameraPose(const FVector& Location, const FRotator& Rotation)
{
	if (not GetIsValidCameraPawn())
	{
		return;
	}
	TryMoveCameraToLocation(Location);
	M_PlayerCamera->SetActorRotation(Rotation);
}

void UPlayerCameraController::ApplyScriptedCameraPoseWithHeight(const FVector& Location, const FRotator& Rotation)
{
	if (not GetIsValidCameraPawn())
	{
		return;
	}
	TryMoveCameraToLocationWithHeight(Location);
	M_PlayerCamera->SetActorRotation(Rotation);
}

float UPlayerCameraController::GetReferenceCameraPawnHeight() const
{
	if (M_TerrainFollow.bM_HasHeightAboveGround)
	{
		return M_TerrainFollow.M_ReferencePawnHeight;
	}
	if (not GetIsValidCameraPawn())
	{
		return 0.f;
	}
	return M_PlayerCamera->GetActorLocation().Z;
}

bool UPlayerCameraController::GetScriptedCameraArmState(float& OutArmLength, FRotator& OutArmRelativeRotation) const
{
	if (not IsValid(M_PlayerCamera) || not IsValid(M_SpringArmComponent))
	{
		return false;
	}
	OutArmLength = M_SpringArmComponent->TargetArmLength;
	OutArmRelativeRotation = M_SpringArmComponent->GetRelativeRotation();
	return true;
}

void UPlayerCameraController::ApplyScriptedCameraArmLength(const float ArmLength) const
{
	if (not GetIsValidSpringArmComponent())
	{
		return;
	}
	M_SpringArmComponent->TargetArmLength = FMath::Max(0.f, ArmLength);
}

void UPlayerCameraController::OnCameraMoveComplete()
{
	// Ensure the camera is exactly at the target location.
	if (GetIsValidCameraPawn())
	{
		TryMoveCameraToLocation(M_CurrentMove.MoveToLocation);
	}
	bM_IsCameraMoving = false;
	// If there is a queued move, start it.
	if (M_CameraMoveQueue.Num() > 0)
	{
		FMovePlayerCamera NextMove = M_CameraMoveQueue[0];
		M_CameraMoveQueue.RemoveAt(0);
		MoveCameraOverTime(NextMove);
	}
}

void UPlayerCameraController::BeginPlay()
{
	Super::BeginPlay();
	CacheCameraSettings();
}

void UPlayerCameraController::CacheCameraSettings()
{
	const URTSCameraDeveloperSettings* const CameraDeveloperSettings = URTSCameraDeveloperSettings::Get();
	if (CameraDeveloperSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError("PlayerCameraController could not load URTSCameraDeveloperSettings!");
		return;
	}
	M_CachedCameraSettings = CameraDeveloperSettings->GetActiveCameraSettings();
	M_ModifierCameraMovementSpeed = M_CachedCameraSettings.M_DefaultModifierCameraMovementSpeed;
}

void UPlayerCameraController::PostInitProperties()
{
	Super::PostInitProperties();
	SetComponentTickEnabled(true);
}

void UPlayerCameraController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_MoveCameraTimerHandle);
	}

	M_CameraMoveQueue.Empty();
	bM_IsCameraMoving = false;
	Super::EndPlay(EndPlayReason);
}

void UPlayerCameraController::TickComponent(float DeltaTime, ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Menu maps run a controller without an RTS camera pawn; there is no camera to move or edge-scroll then.
	if (not IsValid(M_PlayerCamera))
	{
		return;
	}

	// Process camera movement over time.
	if (bM_IsCameraMoving && GetIsValidCameraPawn())
	{
		float ElapsedTime = World->GetTimeSeconds() - M_MoveStartTime;
		float Alpha = (M_MoveDuration > 0.0f) ? FMath::Clamp(ElapsedTime / M_MoveDuration, 0.0f, 1.0f) : 1.0f;
		FVector NewLocation = FMath::Lerp(M_MoveStartLocation, M_CurrentMove.MoveToLocation, Alpha);
		TryMoveCameraToLocation(NewLocation);
	}
	EdgeScroll(DeltaTime);
	Tick_FollowTerrainHeight(DeltaTime);
}

void UPlayerCameraController::Tick_FollowTerrainHeight(const float DeltaTime)
{
	if (not M_CachedCameraSettings.bM_FollowTerrainHeight)
	{
		return;
	}
	// Measured regardless of locks: the start-location flow disables the camera and may move it away from the start.
	if (not M_TerrainFollow.bM_HasHeightAboveGround && not TryCaptureHeightAboveGround())
	{
		return;
	}
	using namespace PlayerCameraTerrainFollow;
	const FVector PawnLocation = M_PlayerCamera->GetActorLocation();
	const FVector2D PawnXY(PawnLocation.X, PawnLocation.Y);
	const bool bHasJumped = FVector2D::DistSquared(PawnXY, M_TerrainFollow.M_LastPawnXY)
		> FMath::Square(SnapHorizontalJumpDistance);
	M_TerrainFollow.M_LastPawnXY = PawnXY;
	if (GetIsLockedOrDisabled())
	{
		return;
	}

	float GroundHeightUnderPawn = 0.f;
	if (not TraceLandscapeGroundHeight(PawnLocation, GroundHeightUnderPawn))
	{
		return;
	}
	M_PlayerCamera->SetMiniMapProjectionGroundHeight(GroundHeightUnderPawn);
	float TargetHeight = 0.f;
	float MinHeight = 0.f;
	GetTerrainFollowHeights(PawnLocation, GroundHeightUnderPawn, TargetHeight, MinHeight);
	const float GlidedHeight = bHasJumped
		                           ? TargetHeight
		                           : FMath::FInterpTo(PawnLocation.Z, TargetHeight, DeltaTime,
		                                              M_CachedCameraSettings.M_TerrainFollowInterpSpeed);
	// The glide lags behind when panning fast uphill; it may never sink the pivot or the camera into the ground.
	const float NewHeight = FMath::Max(GlidedHeight, MinHeight);
	if (FMath::IsNearlyEqual(NewHeight, PawnLocation.Z, MinHeightChange))
	{
		return;
	}
	M_PlayerCamera->SetActorLocation(FVector(PawnLocation.X, PawnLocation.Y, NewHeight), false);
}

bool UPlayerCameraController::TryCaptureHeightAboveGround()
{
	const FVector PawnLocation = M_PlayerCamera->GetActorLocation();
	float GroundHeight = 0.f;
	if (not TraceLandscapeGroundHeight(PawnLocation, GroundHeight))
	{
		return false;
	}
	M_TerrainFollow.M_HeightAboveGround = FMath::Max(0.f, PawnLocation.Z - GroundHeight);
	M_TerrainFollow.M_ReferencePawnHeight = PawnLocation.Z;
	M_TerrainFollow.M_LastPawnXY = FVector2D(PawnLocation.X, PawnLocation.Y);
	M_TerrainFollow.bM_HasHeightAboveGround = true;
	return true;
}

void UPlayerCameraController::GetTerrainFollowHeights(const FVector& PawnLocation, const float GroundHeightUnderPawn,
                                                      float& OutTargetHeight, float& OutMinHeight) const
{
	OutTargetHeight = GroundHeightUnderPawn + M_TerrainFollow.M_HeightAboveGround;
	OutMinHeight = GroundHeightUnderPawn;
	if (not IsValid(M_SpringArmComponent))
	{
		return;
	}
	// Where the spring arm puts the camera once its lag settles. The lagged camera itself would make each frame's
	// correction chase a moving target; the clearance below absorbs the lag instead.
	const FRotator ArmRotation = M_SpringArmComponent->GetTargetRotation();
	const FVector ArmOrigin = M_SpringArmComponent->GetComponentLocation() + M_SpringArmComponent->TargetOffset;
	const FVector CameraLocation = ArmOrigin - ArmRotation.Vector() * M_SpringArmComponent->TargetArmLength
		+ ArmRotation.RotateVector(M_SpringArmComponent->SocketOffset);
	float GroundHeightUnderCamera = 0.f;
	if (not TraceLandscapeGroundHeight(CameraLocation, GroundHeightUnderCamera))
	{
		return;
	}
	// The clearance is a hard minimum rather than a glide target: the spring arm's camera lag trails a rising pivot,
	// and the clearance is the headroom that keeps the trailing camera out of the slope.
	const float CameraHeightAbovePawn = CameraLocation.Z - PawnLocation.Z;
	const float PawnHeightWithCameraClear = GroundHeightUnderCamera - CameraHeightAbovePawn
		+ M_CachedCameraSettings.M_TerrainFollowMinCameraClearance;
	OutTargetHeight = FMath::Max(OutTargetHeight, PawnHeightWithCameraClear);
	OutMinHeight = FMath::Max(OutMinHeight, PawnHeightWithCameraClear);
	OutMinHeight = FMath::Max(OutMinHeight, GetPawnHeightToLiftLaggedCamera(PawnLocation));
}

float UPlayerCameraController::GetPawnHeightToLiftLaggedCamera(const FVector& PawnLocation) const
{
	constexpr float NoMinimumHeight = TNumericLimits<float>::Lowest();
	const UCameraComponent* const CameraComponent = M_PlayerCamera->GetCameraComponent();
	if (not IsValid(CameraComponent))
	{
		return NoMinimumHeight;
	}
	// On a fast climb the lag trails the camera further below its rest spot than the clearance covers; raise the pivot
	// by what the real camera lacks. It only acts while the camera is that low, so it does not keep lifting.
	const FVector LaggedCameraLocation = CameraComponent->GetComponentLocation();
	float GroundHeightUnderLaggedCamera = 0.f;
	if (not TraceLandscapeGroundHeight(LaggedCameraLocation, GroundHeightUnderLaggedCamera))
	{
		return NoMinimumHeight;
	}
	const float MinLaggedCameraHeight = GroundHeightUnderLaggedCamera
		+ M_CachedCameraSettings.M_TerrainFollowMinCameraClearance * PlayerCameraTerrainFollow::LaggedCameraClearanceShare;
	const float LaggedCameraShortfall = MinLaggedCameraHeight - LaggedCameraLocation.Z;
	if (LaggedCameraShortfall <= 0.f)
	{
		return NoMinimumHeight;
	}
	return PawnLocation.Z + LaggedCameraShortfall;
}

bool UPlayerCameraController::GetTerrainFollowHeightAboveGround(float& OutHeightAboveGround) const
{
	OutHeightAboveGround = M_TerrainFollow.M_HeightAboveGround;
	return M_TerrainFollow.bM_HasHeightAboveGround;
}

bool UPlayerCameraController::TraceLandscapeGroundHeight(const FVector& Location, float& OutGroundHeight) const
{
	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	using namespace PlayerCameraTerrainFollow;
	const FVector TraceStart(Location.X, Location.Y, Location.Z + GroundTraceHalfHeight);
	const FVector TraceEnd(Location.X, Location.Y, Location.Z - GroundTraceHalfHeight);
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(PlayerCameraTerrainFollow), false, M_PlayerCamera);
	for (int32 TraceIndex = 0; TraceIndex <= MaxSkippedMovableHits; ++TraceIndex)
	{
		FHitResult GroundHit;
		if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE,
		                                        TraceParams))
		{
			return false;
		}
		const UPrimitiveComponent* const HitComponent = GroundHit.GetComponent();
		if (not IsValid(HitComponent))
		{
			return false;
		}
		if (HitComponent->Mobility != EComponentMobility::Movable)
		{
			OutGroundHeight = GroundHit.ImpactPoint.Z;
			return true;
		}
		TraceParams.AddIgnoredComponent(HitComponent);
	}
	return false;
}

bool UPlayerCameraController::GetIsLockedOrDisabled() const
{
	return bM_IsCameraLocked || bM_IsCameraMovementDisabled;
}

bool UPlayerCameraController::GetCanMoveCameraByWorldDelta(const FVector& WorldDelta) const
{
	if (not GetIsValidCameraPawn())
	{
		return false;
	}

	const FVector TargetCameraLocation = M_PlayerCamera->GetActorLocation() + WorldDelta;
	return GetCanMoveCameraToLocation(TargetCameraLocation);
}

bool UPlayerCameraController::GetCanMoveCameraToLocation(const FVector& TargetCameraLocation) const
{
	if (bM_HasFowPlayableAreaBounds
		&& not GetAreAllPlaneConstraintsSatisfied(TargetCameraLocation, M_FowPlaneConstraints))
	{
		return false;
	}

	return GetAreAllPlaneConstraintsSatisfied(TargetCameraLocation, M_CachedAdditionalPlaneConstraints);
}

bool UPlayerCameraController::GetAreAllPlaneConstraintsSatisfied(
	const FVector& TargetCameraLocation,
	const TArray<FPlayerCameraBoundaryPlaneConstraint>& PlaneConstraints) const
{
	constexpr float PlaneSignedDistanceTolerance = 0.1f;
	for (const FPlayerCameraBoundaryPlaneConstraint& Constraint : PlaneConstraints)
	{
		if (Constraint.bM_HasSpanLimit)
		{
			const float SpanAxisValue = FVector::DotProduct(TargetCameraLocation, Constraint.M_SpanAxis);
			if (SpanAxisValue < Constraint.M_SpanAxisMin - PlaneSignedDistanceTolerance
				|| SpanAxisValue > Constraint.M_SpanAxisMax + PlaneSignedDistanceTolerance)
			{
				continue;
			}
		}

		const FVector Difference = TargetCameraLocation - Constraint.M_PlaneOrigin;
		const float SignedDistance = FVector::DotProduct(Difference, Constraint.M_PlaneNormal);
		if (Constraint.bM_AllowPositiveSide && SignedDistance >= -PlaneSignedDistanceTolerance)
		{
			continue;
		}
		if (not Constraint.bM_AllowPositiveSide && SignedDistance <= PlaneSignedDistanceTolerance)
		{
			continue;
		}

		return false;
	}
	return true;
}

bool UPlayerCameraController::GetIsBoundaryIdValidForRegistration(
	const FName& BoundaryId,
	const FString& CallingFunctionName) const
{
	if (BoundaryId != NAME_None)
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Boundary id must be set."
		"\n See function: UPlayerCameraController::" + CallingFunctionName + "()");
	return false;
}

bool UPlayerCameraController::GetCanBuildBoundaryFromActor(
	const AActor* BoundaryActor,
	const FString& CallingFunctionName) const
{
	if (not IsValid(BoundaryActor))
	{
		RTSFunctionLibrary::ReportError("Boundary actor is not valid."
			"\n See function: UPlayerCameraController::" + CallingFunctionName + "()");
		return false;
	}
	return true;
}

bool UPlayerCameraController::GetHasSideFlag(
	const int32 BlockedSideFlags,
	const ECameraBoundaryBlockedSides SideFlag) const
{
	const int32 SideFlagValue = static_cast<int32>(SideFlag);
	return (BlockedSideFlags & SideFlagValue) != 0;
}

bool UPlayerCameraController::GetHasAnyBlockedSideFlags(const int32 BlockedSideFlags) const
{
	return GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::PositiveX)
		|| GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::NegativeX)
		|| GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::PositiveY)
		|| GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::NegativeY);
}

void UPlayerCameraController::SetFowBoundaryConstraints(
	const FVector& NewPlayableAreaCenter,
	const float NewPlayableAreaExtent)
{
	M_FowPlaneConstraints.Empty();
	bM_HasFowPlayableAreaBounds = NewPlayableAreaExtent > 0.0f;
	if (not bM_HasFowPlayableAreaBounds)
	{
		return;
	}

	const FVector LeftBoundaryPoint = NewPlayableAreaCenter + FVector(-NewPlayableAreaExtent, 0.0f, 0.0f);
	const FVector RightBoundaryPoint = NewPlayableAreaCenter + FVector(NewPlayableAreaExtent, 0.0f, 0.0f);
	const FVector BottomBoundaryPoint = NewPlayableAreaCenter + FVector(0.0f, -NewPlayableAreaExtent, 0.0f);
	const FVector TopBoundaryPoint = NewPlayableAreaCenter + FVector(0.0f, NewPlayableAreaExtent, 0.0f);

	AddPlaneConstraint(LeftBoundaryPoint, FVector::ForwardVector, true, M_FowPlaneConstraints);
	AddPlaneConstraint(RightBoundaryPoint, FVector::ForwardVector, false, M_FowPlaneConstraints);
	AddPlaneConstraint(BottomBoundaryPoint, FVector::RightVector, true, M_FowPlaneConstraints);
	AddPlaneConstraint(TopBoundaryPoint, FVector::RightVector, false, M_FowPlaneConstraints);
}

void UPlayerCameraController::AddPlaneConstraint(
	const FVector& PlaneOrigin,
	const FVector& PlaneNormal,
	const bool bAllowPositiveSide,
	TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const
{
	FPlayerCameraBoundaryPlaneConstraint NewConstraint = {};
	NewConstraint.M_PlaneOrigin = PlaneOrigin;
	NewConstraint.M_PlaneNormal = PlaneNormal.GetSafeNormal();
	NewConstraint.bM_AllowPositiveSide = bAllowPositiveSide;
	OutConstraints.Add(NewConstraint);
}

void UPlayerCameraController::AddDirectionalSideConstraintWithSpan(
	const float PlaneAxisValue,
	const FVector& PlaneNormal,
	const bool bAllowPositiveSide,
	const FVector& SpanAxis,
	const float SpanAxisMin,
	const float SpanAxisMax,
	TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const
{
	FPlayerCameraBoundaryPlaneConstraint NewConstraint = {};
	NewConstraint.M_PlaneOrigin = PlaneNormal * PlaneAxisValue;
	NewConstraint.M_PlaneNormal = PlaneNormal.GetSafeNormal();
	NewConstraint.bM_AllowPositiveSide = bAllowPositiveSide;
	NewConstraint.bM_HasSpanLimit = true;
	NewConstraint.M_SpanAxis = SpanAxis.GetSafeNormal();
	NewConstraint.M_SpanAxisMin = SpanAxisMin;
	NewConstraint.M_SpanAxisMax = SpanAxisMax;
	OutConstraints.Add(NewConstraint);
}

void UPlayerCameraController::AddBoxBoundaryConstraints(
	const FBox& WorldSpaceBox,
	TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const
{
	if (not WorldSpaceBox.IsValid)
	{
		return;
	}

	const FVector MinPoint = WorldSpaceBox.Min;
	const FVector MaxPoint = WorldSpaceBox.Max;

	const FVector LeftBoundaryPoint = FVector(MinPoint.X, 0.0f, 0.0f);
	const FVector RightBoundaryPoint = FVector(MaxPoint.X, 0.0f, 0.0f);
	const FVector BottomBoundaryPoint = FVector(0.0f, MinPoint.Y, 0.0f);
	const FVector TopBoundaryPoint = FVector(0.0f, MaxPoint.Y, 0.0f);

	AddPlaneConstraint(LeftBoundaryPoint, FVector::ForwardVector, true, OutConstraints);
	AddPlaneConstraint(RightBoundaryPoint, FVector::ForwardVector, false, OutConstraints);
	AddPlaneConstraint(BottomBoundaryPoint, FVector::RightVector, true, OutConstraints);
	AddPlaneConstraint(TopBoundaryPoint, FVector::RightVector, false, OutConstraints);
}

void UPlayerCameraController::AddDirectionalSideConstraints(
	const AActor* BoundaryActor,
	const ECameraBoundaryAxisSpace AxisSpaceForBlockedSides,
	const int32 BlockedSideFlags,
	TArray<FPlayerCameraBoundaryPlaneConstraint>& OutConstraints) const
{
	if (not GetHasAnyBlockedSideFlags(BlockedSideFlags))
	{
		return;
	}

	FVector AxisX = FVector::ZeroVector;
	FVector AxisY = FVector::ZeroVector;
	float MinX = 0.0f;
	float MaxX = 0.0f;
	float MinY = 0.0f;
	float MaxY = 0.0f;
	if (not TryGetBoundaryAxisExtents(
		BoundaryActor,
		AxisSpaceForBlockedSides,
		AxisX,
		AxisY,
		MinX,
		MaxX,
		MinY,
		MaxY))
	{
		return;
	}

	if (GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::PositiveX))
	{
		AddDirectionalSideConstraintWithSpan(MaxX, AxisX, false, AxisY, MinY, MaxY, OutConstraints);
	}
	if (GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::NegativeX))
	{
		AddDirectionalSideConstraintWithSpan(MinX, AxisX, true, AxisY, MinY, MaxY, OutConstraints);
	}
	if (GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::PositiveY))
	{
		AddDirectionalSideConstraintWithSpan(MaxY, AxisY, false, AxisX, MinX, MaxX, OutConstraints);
	}
	if (GetHasSideFlag(BlockedSideFlags, ECameraBoundaryBlockedSides::NegativeY))
	{
		AddDirectionalSideConstraintWithSpan(MinY, AxisY, true, AxisX, MinX, MaxX, OutConstraints);
	}
}

bool UPlayerCameraController::TryGetBoundaryAxisExtents(
	const AActor* BoundaryActor,
	const ECameraBoundaryAxisSpace AxisSpaceForBlockedSides,
	FVector& OutAxisX,
	FVector& OutAxisY,
	float& OutMinX,
	float& OutMaxX,
	float& OutMinY,
	float& OutMaxY) const
{
	const bool bUseActorLocalAxis = AxisSpaceForBlockedSides == ECameraBoundaryAxisSpace::ActorLocal;
	OutAxisX = bUseActorLocalAxis ? BoundaryActor->GetActorForwardVector() : FVector::ForwardVector;
	OutAxisY = bUseActorLocalAxis ? BoundaryActor->GetActorRightVector() : FVector::RightVector;
	OutAxisX = FVector(OutAxisX.X, OutAxisX.Y, 0.0f).GetSafeNormal();
	OutAxisY = FVector(OutAxisY.X, OutAxisY.Y, 0.0f).GetSafeNormal();
	if (OutAxisX.IsNearlyZero() || OutAxisY.IsNearlyZero())
	{
		RTSFunctionLibrary::ReportError(
			"Cannot build directional camera boundary because a projected axis was zero."
			"\n See function: UPlayerCameraController::TryGetBoundaryAxisExtents()");
		return false;
	}

	const FBox WorldSpaceActorBounds = BoundaryActor->GetComponentsBoundingBox(true);
	if (not WorldSpaceActorBounds.IsValid)
	{
		RTSFunctionLibrary::ReportError(
			"Cannot build directional camera boundary because actor bounds were invalid."
			"\n See function: UPlayerCameraController::TryGetBoundaryAxisExtents()");
		return false;
	}

	const FVector MinPoint = WorldSpaceActorBounds.Min;
	const FVector MaxPoint = WorldSpaceActorBounds.Max;
	const TArray<FVector> BoxCorners =
	{
		FVector(MinPoint.X, MinPoint.Y, 0.0f),
		FVector(MinPoint.X, MaxPoint.Y, 0.0f),
		FVector(MaxPoint.X, MinPoint.Y, 0.0f),
		FVector(MaxPoint.X, MaxPoint.Y, 0.0f)
	};

	OutMinX = TNumericLimits<float>::Max();
	OutMaxX = TNumericLimits<float>::Lowest();
	OutMinY = TNumericLimits<float>::Max();
	OutMaxY = TNumericLimits<float>::Lowest();
	for (const FVector& Corner : BoxCorners)
	{
		const float AxisXValue = FVector::DotProduct(Corner, OutAxisX);
		const float AxisYValue = FVector::DotProduct(Corner, OutAxisY);
		OutMinX = FMath::Min(OutMinX, AxisXValue);
		OutMaxX = FMath::Max(OutMaxX, AxisXValue);
		OutMinY = FMath::Min(OutMinY, AxisYValue);
		OutMaxY = FMath::Max(OutMaxY, AxisYValue);
	}

	return true;
}

void UPlayerCameraController::RebuildCachedAdditionalPlaneConstraints()
{
	M_CachedAdditionalPlaneConstraints.Empty();
	for (const FPlayerCameraBoundarySubmissionCache& Submission : M_AdditionalBoundarySubmissionCaches)
	{
		M_CachedAdditionalPlaneConstraints.Append(Submission.M_CachedPlaneConstraints);
	}
}

void UPlayerCameraController::TryMoveCameraByWorldDelta(const FVector& WorldDelta) const
{
	if (not GetIsValidCameraPawn())
	{
		return;
	}

	FVector HorizontalWorldDelta = WorldDelta;
	HorizontalWorldDelta.Z = 0.0f;
	if (not GetCanMoveCameraByWorldDelta(HorizontalWorldDelta))
	{
		return;
	}

	M_PlayerCamera->AddActorWorldOffset(HorizontalWorldDelta, true);
}

void UPlayerCameraController::TryMoveCameraToLocation(const FVector& TargetCameraLocation) const
{
	if (not GetIsValidCameraPawn())
	{
		return;
	}

	FVector HorizontalTargetLocation = TargetCameraLocation;
	HorizontalTargetLocation.Z = M_PlayerCamera->GetActorLocation().Z;
	TryMoveCameraToLocationWithHeight(HorizontalTargetLocation);
}

void UPlayerCameraController::TryMoveCameraToLocationWithHeight(const FVector& TargetCameraLocation) const
{
	if (not GetIsValidCameraPawn())
	{
		return;
	}
	if (not GetCanMoveCameraToLocation(TargetCameraLocation))
	{
		return;
	}

	M_PlayerCamera->SetActorLocation(TargetCameraLocation, true);
}
