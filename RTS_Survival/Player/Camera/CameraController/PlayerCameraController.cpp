// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "PlayerCameraController.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "PhysicsEngine/PhysicsSettings.h"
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
	// Height changes smaller than this are not worth moving the pivot for.
	constexpr float MinHeightChange = 0.01f;
	// Room above and below a structure's bounds for its traces.
	constexpr float StructureTraceMargin = 100.f;
	// Ramp grid cell size; very large pieces get coarser cells so no grid passes MaxRampCells.
	constexpr float RampCellSize = 100.f;
	constexpr int32 MaxRampCells = 40000;
	// Ramp slopes 1, 2, 4, 8 and 16 (each level doubles); the camera blends the two around its current slope.
	constexpr int32 RampSlopeLevelCount = 5;
	constexpr float GentlestRampSlope = 1.f;
	constexpr float SteepestRampSlope = 16.f;
	// How quickly the measured pan speed (and with it the ramp slope) follows the pivot's real speed.
	constexpr float PanSpeedSmoothing = 8.f;

	/** @return False when the location is off the structure's top (the trace misses it). */
	bool TraceStructureTop(UPrimitiveComponent& StructureComponent, const FBox& Bounds, const FVector2D& LocationXY,
	                       float& OutTopHeight)
	{
		const FVector TraceStart(LocationXY.X, LocationXY.Y, Bounds.Max.Z + StructureTraceMargin);
		const FVector TraceEnd(LocationXY.X, LocationXY.Y, Bounds.Min.Z - StructureTraceMargin);
		const FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(PlayerCameraGroundStructure), false);
		FHitResult StructureHit;
		if (not StructureComponent.LineTraceComponent(StructureHit, TraceStart, TraceEnd, TraceParams))
		{
			return false;
		}
		OutTopHeight = StructureHit.ImpactPoint.Z;
		return true;
	}

	void RaiseToNeighbourRamp(const FPlayerCameraGroundStructure& Structure, const int32 LevelStart,
	                          const int32 NeighbourX, const int32 NeighbourY, const float Drop, float& InOutHeight)
	{
		if (NeighbourX < 0 || NeighbourY < 0 || NeighbourX >= Structure.M_CellCountX
			|| NeighbourY >= Structure.M_CellCountY)
		{
			return;
		}
		const float NeighbourHeight =
			Structure.M_RampHeights[LevelStart + NeighbourY * Structure.M_CellCountX + NeighbourX];
		InOutHeight = FMath::Max(InOutHeight, NeighbourHeight - Drop);
	}

	/**
	 * @brief Spreads the top heights of one slope level into a ramp: each cell becomes the highest of (top minus slope
	 * times distance). Two chamfer passes over the grid (forward, then backward) with straight and diagonal neighbours.
	 */
	void SpreadRampHeights(FPlayerCameraGroundStructure& Structure, const int32 LevelStart, const float RampSlope)
	{
		const float StraightDrop = RampSlope * Structure.M_CellSize;
		const float DiagonalDrop = StraightDrop * UE_SQRT_2;
		const int32 CountX = Structure.M_CellCountX;
		const int32 CountY = Structure.M_CellCountY;
		for (int32 CellY = 0; CellY < CountY; ++CellY)
		{
			for (int32 CellX = 0; CellX < CountX; ++CellX)
			{
				float& Height = Structure.M_RampHeights[LevelStart + CellY * CountX + CellX];
				RaiseToNeighbourRamp(Structure, LevelStart, CellX - 1, CellY, StraightDrop, Height);
				RaiseToNeighbourRamp(Structure, LevelStart, CellX, CellY - 1, StraightDrop, Height);
				RaiseToNeighbourRamp(Structure, LevelStart, CellX - 1, CellY - 1, DiagonalDrop, Height);
				RaiseToNeighbourRamp(Structure, LevelStart, CellX + 1, CellY - 1, DiagonalDrop, Height);
			}
		}
		for (int32 CellY = CountY - 1; CellY >= 0; --CellY)
		{
			for (int32 CellX = CountX - 1; CellX >= 0; --CellX)
			{
				float& Height = Structure.M_RampHeights[LevelStart + CellY * CountX + CellX];
				RaiseToNeighbourRamp(Structure, LevelStart, CellX + 1, CellY, StraightDrop, Height);
				RaiseToNeighbourRamp(Structure, LevelStart, CellX, CellY + 1, StraightDrop, Height);
				RaiseToNeighbourRamp(Structure, LevelStart, CellX + 1, CellY + 1, DiagonalDrop, Height);
				RaiseToNeighbourRamp(Structure, LevelStart, CellX - 1, CellY + 1, DiagonalDrop, Height);
			}
		}
	}

	/** @brief Traces the piece's top on a grid once and spreads it into the ramps the camera reads every frame. */
	FPlayerCameraGroundStructure BuildGroundStructure(UPrimitiveComponent& StructureComponent)
	{
		FPlayerCameraGroundStructure Structure;
		Structure.M_Component = &StructureComponent;
		const FBox Bounds = StructureComponent.Bounds.GetBox();
		// The gentlest ramp runs out below the piece's foot inside the grid, so no grid edge leaves a step.
		const float RunOut = Bounds.GetSize().Z / GentlestRampSlope + RampCellSize;
		const FVector2D GridSize(Bounds.GetSize().X + 2.f * RunOut, Bounds.GetSize().Y + 2.f * RunOut);
		Structure.M_CellSize = FMath::Max(RampCellSize, FMath::Sqrt(GridSize.X * GridSize.Y / MaxRampCells));
		Structure.M_GridOrigin = FVector2D(Bounds.Min.X - RunOut, Bounds.Min.Y - RunOut);
		Structure.M_CellCountX = FMath::CeilToInt32(GridSize.X / Structure.M_CellSize) + 1;
		Structure.M_CellCountY = FMath::CeilToInt32(GridSize.Y / Structure.M_CellSize) + 1;
		const int32 CellCount = Structure.M_CellCountX * Structure.M_CellCountY;
		TArray<float> TopHeights;
		TopHeights.Init(Bounds.Min.Z - RunOut * GentlestRampSlope, CellCount);
		for (int32 CellIndex = 0; CellIndex < CellCount; ++CellIndex)
		{
			const FVector2D CellOffset(CellIndex % Structure.M_CellCountX, CellIndex / Structure.M_CellCountX);
			const FVector2D CellXY = Structure.M_GridOrigin + CellOffset * Structure.M_CellSize;
			TraceStructureTop(StructureComponent, Bounds, CellXY, TopHeights[CellIndex]);
		}
		Structure.M_RampHeights.Reserve(CellCount * RampSlopeLevelCount);
		for (int32 SlopeLevel = 0; SlopeLevel < RampSlopeLevelCount; ++SlopeLevel)
		{
			const int32 LevelStart = Structure.M_RampHeights.Num();
			Structure.M_RampHeights.Append(TopHeights);
			SpreadRampHeights(Structure, LevelStart, GentlestRampSlope * FMath::Pow(2.f, SlopeLevel));
		}
		return Structure;
	}

	float SampleRampLevel(const FPlayerCameraGroundStructure& Structure, const int32 SlopeLevel, const int32 CellX,
	                      const int32 CellY, const float AlphaX, const float AlphaY)
	{
		const int32 CountX = Structure.M_CellCountX;
		const int32 RowStart = SlopeLevel * CountX * Structure.M_CellCountY + CellY * CountX + CellX;
		const TArray<float>& Heights = Structure.M_RampHeights;
		const float NearRow = FMath::Lerp(Heights[RowStart], Heights[RowStart + 1], AlphaX);
		const float FarRow = FMath::Lerp(Heights[RowStart + CountX], Heights[RowStart + CountX + 1], AlphaX);
		return FMath::Lerp(NearRow, FarRow, AlphaY);
	}

	/**
	 * @brief Ramp height at the location for any slope between the gentlest and steepest: blends the two slope levels
	 * around it, so the camera floor changes smoothly as the pan speed changes.
	 * @return False when the location is outside the structure's ramp grid.
	 */
	bool SampleRampHeight(const FPlayerCameraGroundStructure& Structure, const FVector2D& LocationXY,
	                      const float RampSlope, float& OutRampHeight)
	{
		const FVector2D GridLocation = (LocationXY - Structure.M_GridOrigin) / Structure.M_CellSize;
		const int32 LastCellX = Structure.M_CellCountX - 1;
		const int32 LastCellY = Structure.M_CellCountY - 1;
		if (LastCellX < 1 || LastCellY < 1 || GridLocation.X < 0.f || GridLocation.Y < 0.f
			|| GridLocation.X > LastCellX || GridLocation.Y > LastCellY)
		{
			return false;
		}
		const int32 CellX = FMath::Min(FMath::FloorToInt32(GridLocation.X), LastCellX - 1);
		const int32 CellY = FMath::Min(FMath::FloorToInt32(GridLocation.Y), LastCellY - 1);
		const float AlphaX = GridLocation.X - CellX;
		const float AlphaY = GridLocation.Y - CellY;
		const float SlopeLevel = FMath::Clamp(FMath::Log2(RampSlope / GentlestRampSlope), 0.f,
		                                      static_cast<float>(RampSlopeLevelCount - 1));
		const int32 LowerLevel = FMath::Min(FMath::FloorToInt32(SlopeLevel), RampSlopeLevelCount - 2);
		const float LowerHeight = SampleRampLevel(Structure, LowerLevel, CellX, CellY, AlphaX, AlphaY);
		const float UpperHeight = SampleRampLevel(Structure, LowerLevel + 1, CellX, CellY, AlphaX, AlphaY);
		OutRampHeight = FMath::Lerp(LowerHeight, UpperHeight, SlopeLevel - LowerLevel);
		return true;
	}

	/** @return False when neither the structure's top nor (with ramps) its ramp is at the location. */
	bool TraceGroundStructure(const FPlayerCameraGroundStructure& Structure, const FVector& Location,
	                          const EPlayerCameraGroundQuery Query, const float RampSlope, float& OutHeight)
	{
		UPrimitiveComponent* const StructureComponent = Structure.M_Component.Get();
		if (not IsValid(StructureComponent))
		{
			return false;
		}
		const FVector2D LocationXY(Location.X, Location.Y);
		const FBox Bounds = StructureComponent->Bounds.GetBox();
		const bool bIsOverBounds = LocationXY.X >= Bounds.Min.X && LocationXY.X <= Bounds.Max.X
			&& LocationXY.Y >= Bounds.Min.Y && LocationXY.Y <= Bounds.Max.Y;
		bool bHasHeight = bIsOverBounds && TraceStructureTop(*StructureComponent, Bounds, LocationXY, OutHeight);
		float RampHeight = 0.f;
		if (Query != EPlayerCameraGroundQuery::WithStructureRamps
			|| not SampleRampHeight(Structure, LocationXY, RampSlope, RampHeight))
		{
			return bHasHeight;
		}
		// The ramp grid is coarser than the top; the exact top right under the location wins where it is higher.
		OutHeight = bHasHeight ? FMath::Max(OutHeight, RampHeight) : RampHeight;
		return true;
	}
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

namespace PlayerCameraControllerPrivate
{
	/** @return With host and guest side by side on one PC (-NetSmokePlay): whether the cursor is in the other one. */
	bool GetIsOtherWindowInUse()
	{
#if RTS_WITH_MAP_TESTS
		static const bool bIsSideBySide = FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlay"));
		return bIsSideBySide && not FApp::HasFocus();
#else
		return false;
#endif
	}
}

void UPlayerCameraController::EdgeScroll(const float DeltaTime)
{
	// Early‐return and reset *only* the untouched axis
	if (bM_IsPlayerInTechTreeOrArchive
		|| bM_IsEdgeScrollSuppressed
		|| PlayerCameraControllerPrivate::GetIsOtherWindowInUse()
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
	const float FollowHeightChange = Tick_FollowTerrainHeight(DeltaTime);
	Tick_CancelTerrainFollowCameraLag(DeltaTime, FollowHeightChange);
}

float UPlayerCameraController::Tick_FollowTerrainHeight(const float DeltaTime)
{
	constexpr float NoHeightChange = 0.f;
	if (not M_CachedCameraSettings.bM_FollowTerrainHeight)
	{
		return NoHeightChange;
	}
	if (not M_TerrainFollow.bM_HasGatheredGroundStructures)
	{
		GatherGroundStructures();
	}
	// Measured regardless of locks: the start-location flow disables the camera and may move it away from the start.
	if (not M_TerrainFollow.bM_HasHeightAboveGround && not TryCaptureHeightAboveGround())
	{
		return NoHeightChange;
	}
	using namespace PlayerCameraTerrainFollow;
	const FVector PawnLocation = M_PlayerCamera->GetActorLocation();
	const FVector2D PawnXY(PawnLocation.X, PawnLocation.Y);
	const bool bHasJumped = FVector2D::DistSquared(PawnXY, M_TerrainFollow.M_LastPawnXY)
		> FMath::Square(SnapHorizontalJumpDistance);
	UpdateStructureRampSlope(DeltaTime, PawnXY, bHasJumped);
	M_TerrainFollow.M_LastPawnXY = PawnXY;
	if (GetIsLockedOrDisabled())
	{
		return NoHeightChange;
	}

	float GroundHeightUnderPawn = 0.f;
	if (not TraceCameraGroundHeight(PawnLocation, EPlayerCameraGroundQuery::UnderLocation, GroundHeightUnderPawn))
	{
		return NoHeightChange;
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
		return NoHeightChange;
	}
	M_PlayerCamera->SetActorLocation(FVector(PawnLocation.X, PawnLocation.Y, NewHeight), false);
	// A snap is a teleport; the spring arm lags it like any other move, and the lag correction then hides that too.
	return NewHeight - PawnLocation.Z;
}

void UPlayerCameraController::Tick_CancelTerrainFollowCameraLag(const float DeltaTime, const float FollowHeightChange)
{
	if (not IsValid(M_SpringArmComponent))
	{
		return;
	}
	if (not M_TerrainFollow.bM_HasBaseSocketOffset)
	{
		M_TerrainFollow.M_BaseSocketOffset = M_SpringArmComponent->SocketOffset;
		M_TerrainFollow.bM_HasBaseSocketOffset = true;
	}
	const float PreviousCameraLag = M_TerrainFollow.M_TerrainFollowCameraLag;
	float CameraLag = GetSpringArmLagAfterFrame(PreviousCameraLag + FollowHeightChange, DeltaTime);
	if (FMath::Abs(CameraLag) < PlayerCameraTerrainFollow::MinHeightChange)
	{
		CameraLag = 0.f;
	}
	M_TerrainFollow.M_TerrainFollowCameraLag = CameraLag;
	if (CameraLag == 0.f && PreviousCameraLag == 0.f)
	{
		// Nothing to correct: leave the socket offset alone for anything else that sets it.
		return;
	}
	// The socket offset is applied after the lag, in the arm's rotation frame.
	const FRotator ArmRotation = M_SpringArmComponent->GetTargetRotation();
	M_SpringArmComponent->SocketOffset = M_TerrainFollow.M_BaseSocketOffset
		+ ArmRotation.UnrotateVector(FVector(0.f, 0.f, CameraLag));
}

float UPlayerCameraController::GetSpringArmLagAfterFrame(const float HeightGap, const float DeltaTime) const
{
	const USpringArmComponent* const SpringArm = M_SpringArmComponent;
	if (not SpringArm->bEnableCameraLag || SpringArm->CameraLagSpeed <= 0.f || DeltaTime <= 0.f)
	{
		return 0.f;
	}
	const float LagDeltaTime = SpringArm->bClampToMaxPhysicsDeltaTime
		                           ? FMath::Min(DeltaTime, UPhysicsSettings::Get()->MaxPhysicsDeltaTime)
		                           : DeltaTime;
	if (not SpringArm->bUseCameraLagSubstepping || LagDeltaTime <= SpringArm->CameraLagMaxTimeStep)
	{
		return HeightGap * (1.f - FMath::Clamp(LagDeltaTime * SpringArm->CameraLagSpeed, 0.f, 1.f));
	}
	// Substeps move the lag target across the gap in even steps and lag behind it each step.
	const float GapPerSecond = HeightGap / LagDeltaTime;
	float SubstepTarget = 0.f;
	float LaggedHeight = 0.f;
	float RemainingTime = LagDeltaTime;
	while (RemainingTime > UE_KINDA_SMALL_NUMBER)
	{
		const float SubstepTime = FMath::Min(SpringArm->CameraLagMaxTimeStep, RemainingTime);
		SubstepTarget += GapPerSecond * SubstepTime;
		RemainingTime -= SubstepTime;
		LaggedHeight += (SubstepTarget - LaggedHeight) * FMath::Clamp(SubstepTime * SpringArm->CameraLagSpeed, 0.f, 1.f);
	}
	return HeightGap - LaggedHeight;
}

FVector UPlayerCameraController::GetBaseSocketOffset() const
{
	if (M_TerrainFollow.bM_HasBaseSocketOffset || not IsValid(M_SpringArmComponent))
	{
		return M_TerrainFollow.M_BaseSocketOffset;
	}
	return M_SpringArmComponent->SocketOffset;
}



bool UPlayerCameraController::TryCaptureHeightAboveGround()
{
	const FVector PawnLocation = M_PlayerCamera->GetActorLocation();
	float GroundHeight = 0.f;
	if (not TraceCameraGroundHeight(PawnLocation, EPlayerCameraGroundQuery::UnderLocation, GroundHeight))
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
	// The pivot may sink into a structure for the moment its glide needs to climb onto it; only the camera may not.
	float LandscapeHeightUnderPawn = 0.f;
	OutMinHeight = TraceLandscapeGroundHeight(PawnLocation, LandscapeHeightUnderPawn)
		               ? LandscapeHeightUnderPawn
		               : TNumericLimits<float>::Lowest();
	if (not IsValid(M_SpringArmComponent))
	{
		return;
	}
	// Where the spring arm puts the camera once its lag settles. The lagged camera itself would make each frame's
	// correction chase a moving target; the clearance below absorbs the lag instead.
	const FRotator ArmRotation = M_SpringArmComponent->GetTargetRotation();
	const FVector ArmOrigin = M_SpringArmComponent->GetComponentLocation() + M_SpringArmComponent->TargetOffset;
	const FVector CameraLocation = ArmOrigin - ArmRotation.Vector() * M_SpringArmComponent->TargetArmLength
		+ ArmRotation.RotateVector(GetBaseSocketOffset());
	float GroundHeightUnderCamera = 0.f;
	if (not TraceCameraGroundHeight(CameraLocation, EPlayerCameraGroundQuery::WithStructureRamps,
	                                GroundHeightUnderCamera))
	{
		return;
	}
	// The clearance is a hard minimum rather than a glide target: the glide lags behind a fast climb, and the camera
	// may not cut into the slope meanwhile. The lag correction keeps the real camera at this rest height.
	const float CameraHeightAbovePawn = CameraLocation.Z - PawnLocation.Z;
	const float PawnHeightWithCameraClear = GroundHeightUnderCamera - CameraHeightAbovePawn
		+ M_CachedCameraSettings.M_TerrainFollowMinCameraClearance;
	OutTargetHeight = FMath::Max(OutTargetHeight, PawnHeightWithCameraClear);
	OutMinHeight = FMath::Max(OutMinHeight, PawnHeightWithCameraClear);
	OutMinHeight = FMath::Max(OutMinHeight, GetPawnHeightToClearTrailingCamera(CameraHeightAbovePawn));
}

float UPlayerCameraController::GetPawnHeightToClearTrailingCamera(const float CameraHeightAbovePawn) const
{
	constexpr float NoMinimumHeight = TNumericLimits<float>::Lowest();
	const UCameraComponent* const CameraComponent = M_PlayerCamera->GetCameraComponent();
	if (not IsValid(CameraComponent))
	{
		return NoMinimumHeight;
	}
	// Only the camera's XY trails (the lag correction cancels the height part), so it hangs at its rest height above
	// the pivot, over the ground it trails across.
	const FVector TrailingCameraLocation = CameraComponent->GetComponentLocation();
	float GroundHeightUnderTrailingCamera = 0.f;
	if (not TraceCameraGroundHeight(TrailingCameraLocation, EPlayerCameraGroundQuery::WithStructureRamps,
	                                GroundHeightUnderTrailingCamera))
	{
		return NoMinimumHeight;
	}
	return GroundHeightUnderTrailingCamera - CameraHeightAbovePawn
		+ M_CachedCameraSettings.M_TerrainFollowMinCameraClearance;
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

bool UPlayerCameraController::TraceCameraGroundHeight(const FVector& Location, const EPlayerCameraGroundQuery Query,
                                                      float& OutGroundHeight) const
{
	float LandscapeHeight = 0.f;
	const bool bHasLandscape = TraceLandscapeGroundHeight(Location, LandscapeHeight);
	float StructureHeight = 0.f;
	const bool bHasStructure = TraceGroundStructureHeight(Location, Query, StructureHeight);
	if (not bHasLandscape && not bHasStructure)
	{
		return false;
	}
	if (not bHasStructure)
	{
		OutGroundHeight = LandscapeHeight;
		return true;
	}
	OutGroundHeight = bHasLandscape ? FMath::Max(LandscapeHeight, StructureHeight) : StructureHeight;
	return true;
}

bool UPlayerCameraController::TraceGroundStructureHeight(const FVector& Location, const EPlayerCameraGroundQuery Query,
                                                         float& OutStructureHeight) const
{
	bool bHasStructure = false;
	OutStructureHeight = TNumericLimits<float>::Lowest();
	for (const FPlayerCameraGroundStructure& GroundStructure : M_TerrainFollow.M_GroundStructures)
	{
		float StructureHeight = 0.f;
		if (not PlayerCameraTerrainFollow::TraceGroundStructure(GroundStructure, Location, Query,
		                                                        M_TerrainFollow.M_StructureRampSlope, StructureHeight))
		{
			continue;
		}
		OutStructureHeight = FMath::Max(OutStructureHeight, StructureHeight);
		bHasStructure = true;
	}
	return bHasStructure;
}

void UPlayerCameraController::GatherGroundStructures()
{
	M_TerrainFollow.bM_HasGatheredGroundStructures = true;
	M_TerrainFollow.M_GroundStructures.Reset();
	const URTSCameraDeveloperSettings* const CameraDeveloperSettings = URTSCameraDeveloperSettings::Get();
	UWorld* const World = GetWorld();
	if (CameraDeveloperSettings == nullptr || World == nullptr
		|| CameraDeveloperSettings->M_TerrainFollowGroundMeshes.IsEmpty())
	{
		return;
	}
	TSet<FSoftObjectPath> GroundMeshPaths;
	for (const TSoftObjectPtr<UStaticMesh>& GroundMesh : CameraDeveloperSettings->M_TerrainFollowGroundMeshes)
	{
		GroundMeshPaths.Add(GroundMesh.ToSoftObjectPath());
	}
	const double GatherStartSeconds = FPlatformTime::Seconds();
	for (TActorIterator<AActor> ActorIterator(World); ActorIterator; ++ActorIterator)
	{
		AddGroundStructuresOfActor(**ActorIterator, GroundMeshPaths);
	}
	UE_LOG(LogTemp, Log, TEXT("PlayerCameraController: %d camera ground structures, ramps built in %.1f ms"),
	       M_TerrainFollow.M_GroundStructures.Num(), (FPlatformTime::Seconds() - GatherStartSeconds) * 1000.0);
}

void UPlayerCameraController::UpdateStructureRampSlope(const float DeltaTime, const FVector2D& PawnXY,
                                                       const bool bHasJumped)
{
	using namespace PlayerCameraTerrainFollow;
	if (DeltaTime <= 0.f)
	{
		return;
	}
	const float PanSpeed = bHasJumped ? 0.f : FVector2D::Distance(PawnXY, M_TerrainFollow.M_LastPawnXY) / DeltaTime;
	M_TerrainFollow.M_SmoothedPanSpeed = FMath::FInterpTo(M_TerrainFollow.M_SmoothedPanSpeed, PanSpeed, DeltaTime,
	                                                      PanSpeedSmoothing);
	// Steep enough that the climb onto a structure ahead never outpaces the rise speed; standing still is steepest.
	const float RiseSpeed = M_CachedCameraSettings.M_TerrainFollowStructureRiseSpeed;
	M_TerrainFollow.M_StructureRampSlope = FMath::Clamp(
		RiseSpeed / FMath::Max(M_TerrainFollow.M_SmoothedPanSpeed, KINDA_SMALL_NUMBER),
		GentlestRampSlope, SteepestRampSlope);
}

void UPlayerCameraController::AddGroundStructuresOfActor(AActor& Actor, const TSet<FSoftObjectPath>& GroundMeshPaths)
{
	const TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Actor);
	for (UStaticMeshComponent* const MeshComponent : MeshComponents)
	{
		const UStaticMesh* const StaticMesh = MeshComponent->GetStaticMesh();
		if (StaticMesh == nullptr || not GroundMeshPaths.Contains(FSoftObjectPath(StaticMesh)))
		{
			continue;
		}
		M_TerrainFollow.M_GroundStructures.Add(PlayerCameraTerrainFollow::BuildGroundStructure(*MeshComponent));
	}
}

TArray<UPrimitiveComponent*> UPlayerCameraController::GetTerrainFollowGroundStructures() const
{
	TArray<UPrimitiveComponent*> StructureComponents;
	for (const FPlayerCameraGroundStructure& GroundStructure : M_TerrainFollow.M_GroundStructures)
	{
		if (UPrimitiveComponent* const StructureComponent = GroundStructure.M_Component.Get())
		{
			StructureComponents.Add(StructureComponent);
		}
	}
	return StructureComponents;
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
