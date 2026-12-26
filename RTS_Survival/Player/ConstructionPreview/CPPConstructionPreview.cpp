// Copyright Bas Blokzijl - All rights reserved.


#include "CPPConstructionPreview.h"

#include "Blueprint/UserWidget.h"
#include "EngineUtils.h"
#include "PreviewToGridHelpers/PlacementHarvester.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "MoveUnitsFromConstruction/FMoveUnitsFromConstruction.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "NomadicPreviewAttachments/FNomadicPreviewAttachmentState.h"
#include "PreviewToGridHelpers/PreviewToGridHelpers.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"
#include "RTS_Survival/Player/ConstructionPreview/BuildingGridOverlay/BuildingGridOverlay.h"
#include "PreviewWidget/W_PreviewStats.h"
#include "PlacementPanel/W_PlacementPanel.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionAbilityComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Player/ConstructionPreview/ConstructionRadiusHelper/ConstructionRadiusHelper.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"
FName ACPPConstructionPreview::PreviewMeshComponentName(TEXT("PreviewMesh"));

namespace ConstructionPreviewFrontArrow
{
	// Engine basic shapes: 100 units across, so a scale of 1 is one metre.
	const TCHAR* const ShaftMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const HeadMeshPath = TEXT("/Engine/BasicShapes/Cone.Cone");
	constexpr float BasicShapeSize = 100.f;

	constexpr float ShaftLength = 220.f;
	constexpr float ShaftWidth = 50.f;
	constexpr float HeadLength = 130.f;
	constexpr float HeadWidth = 150.f;
	// Thin, so from the top-down camera it reads as an arrow painted on the ground.
	constexpr float Thickness = 12.f;
	constexpr float TotalLength = ShaftLength + HeadLength;

	// Open ground between the preview's front edge and the arrow's tail.
	constexpr float GapPastFrontEdge = 60.f;
	// Above the preview pivot (the ground under the cursor): a 5 degree slope rises ~40 cm over the arrow's reach.
	constexpr float HeightAboveGround = 45.f;
	// Pitch that turns the cone's +Z tip to the arrow's +X.
	constexpr float HeadPitchToForward = -90.f;
}

namespace ConstructionPreviewBuildingMarkers
{
	constexpr float SiteRefreshInterval = 0.5f;
	// Unlit colour (Color, Brightness) for the drop-off outlines and the training exit arrow.
	const TCHAR* const ColorMaterialPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/M_PreviewMarkerColor.M_PreviewMarkerColor");
	// Unlit copy of the engine's text material: the label keeps its colour on dark maps.
	const TCHAR* const TextMaterialPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/M_PreviewMarkerText.M_PreviewMarkerText");
}

namespace ConstructionPreviewRotateClick
{
	// Right after the first click the cursor sits on the spot, where its direction means nothing; inside this ground
	// radius the facing chosen with the rotate keys is kept.
	constexpr float CursorDeadZoneRadius = 150.f;
}

namespace ConstructionPreviewAimArrow
{
	// A little slimmer than the front arrow, so the two read as different things: facing versus "aiming now".
	constexpr float ShaftWidth = 40.f;
	constexpr float HeadLength = 110.f;
	constexpr float HeadWidth = 130.f;
	constexpr float Thickness = 10.f;
	// Shorter than this and only a stub of shaft is left behind the head; the dead zone hides it anyway.
	constexpr float MinShaftLength = 40.f;
	// The hologram material is opaque: the arrow floats this far above the preview's top so the building never hides it.
	constexpr float ClearanceAboveRoof = 40.f;
	// The camera must sit at least this far above the arrow plane to project the cursor onto it.
	constexpr float MinCameraHeightAboveArrow = 100.f;
}

namespace ConstructionPreviewArrowShapes
{
	/** Sizes of a flat arrow made of a cube shaft and a cone head, in cm. */
	struct FFlatArrowSize
	{
		float ShaftLength = 0.f;
		float ShaftWidth = 0.f;
		float HeadLength = 0.f;
		float HeadWidth = 0.f;
		float Thickness = 0.f;
	};

	/** Constructor only: a pure visual shape under the arrow root, hidden and without collision. */
	void SetupArrowShapeComponent(UStaticMeshComponent* ShapeComponent, USceneComponent* ArrowRoot,
	                              UStaticMesh* ShapeMesh)
	{
		ShapeComponent->SetupAttachment(ArrowRoot);
		ShapeComponent->SetStaticMesh(ShapeMesh);
		// Pure visual: never part of the placement overlap checks, navigation or shadows.
		ShapeComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ShapeComponent->SetGenerateOverlapEvents(false);
		ShapeComponent->SetCanEverAffectNavigation(false);
		ShapeComponent->SetCastShadow(false);
		ShapeComponent->SetVisibility(false);
	}

	/** Lays the shaft and the head flat along the root's +X from the root, the head's base on the shaft's tip. */
	void LayOutFlatArrow(UStaticMeshComponent* Shaft, UStaticMeshComponent* Head, const FFlatArrowSize& Size)
	{
		using namespace ConstructionPreviewFrontArrow;
		// The cube is centred on its pivot: its middle sits halfway along the shaft.
		Shaft->SetRelativeLocationAndRotation(FVector(Size.ShaftLength * 0.5f, 0.f, 0.f), FRotator::ZeroRotator);
		Shaft->SetRelativeScale3D(FVector(Size.ShaftLength, Size.ShaftWidth, Size.Thickness) / BasicShapeSize);

		// The cone points along its +Z; pitched so +Z becomes the arrow's +X, its local X becomes the (thin) height.
		const float HeadLengthScale = Size.HeadLength / BasicShapeSize;
		Head->SetRelativeScale3D(FVector(Size.Thickness, Size.HeadWidth, Size.HeadLength) / BasicShapeSize);
		const UStaticMesh* const HeadMesh = Head->GetStaticMesh();
		const float ConeBaseLocalZ = IsValid(HeadMesh) ? HeadMesh->GetBoundingBox().Min.Z : 0.f;
		// Shift so the cone's base, wherever the mesh has its pivot, lands on the shaft's tip.
		const float HeadOffsetX = Size.ShaftLength - ConeBaseLocalZ * HeadLengthScale;
		Head->SetRelativeLocationAndRotation(FVector(HeadOffsetX, 0.f, 0.f), FRotator(HeadPitchToForward, 0.f, 0.f));
	}
}


ACPPConstructionPreview::ACPPConstructionPreview(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer),
	  M_ExpansionRadiusHelper(nullptr),
	  M_ActivePreviewStatus(EConstructionPreviewMode::Construct_None),
	  M_ConstructionPreviewMaterial(nullptr),
	  bM_IsValidCursorLocation(false),
	  bM_IsValidBuildingLocation(false),
	  M_SlopeAngle(0),
	  M_PreviewStatsWidget(nullptr),
	  M_PreviewStatsWidgetComponent(nullptr),
	  M_DynamicMaterialPool(),
	  M_BuildRadii(),
	  M_DistanceToClosestRadius(0.f),
	  M_MaXDistanceToClosestRadius(0.f),
	  bM_NeedWithinBuildRadius(false)
	  , M_SocketWidgetHeight(100.f)
{
	// Set this actor to call Tick() every frame.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	M_SocketToSnapTo = nullptr;

	// Initialize the preview mesh component
	PreviewMesh = CreateDefaultSubobject<UStaticMeshComponent>(PreviewMeshComponentName);
	if (IsValid(PreviewMesh))
	{
		PreviewMesh->BodyInstance.bSimulatePhysics = false;
		PreviewMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		PreviewMesh->SetCollisionObjectType(ECollisionChannel::COLLISION_OBJ_BUILDING_PLACEMENT);
		PreviewMesh->SetCollisionResponseToChannel(
			ECollisionChannel::COLLISION_OBJ_BUILDING_PLACEMENT, ECollisionResponse::ECR_Overlap);
		PreviewMesh->SetCollisionResponseToChannel(
			ECollisionChannel::COLLISION_OBJ_ENEMY, ECollisionResponse::ECR_Overlap);
		PreviewMesh->SetCollisionResponseToChannel(
			ECollisionChannel::COLLISION_TRACE_ENEMY, ECollisionResponse::ECR_Overlap);
		PreviewMesh->SetGenerateOverlapEvents(true);
		PreviewMesh->SetCanEverAffectNavigation(false);
		PreviewMesh->SetCastShadow(false);
		RootComponent = PreviewMesh;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "PreviewMesh",
		                                             "ACPPConstructionPreview::ACPPConstructionPreview");
	}

	CreateFrontArrowComponents();
	CreateAimArrowComponents();
	CreateNomadicBuildingMarkerAssets();
	// Initialize rotation degrees
	RotationDegrees = 10.f;
}

EFieldConstructionType ACPPConstructionPreview::GetActiveFieldConstructionType() const
{
	if (M_ActivePreviewStatus != EConstructionPreviewMode::Construct_FieldConstruction)
	{
		RTSFunctionLibrary::ReportError(
			"Requested active field construction type but the active preview mode is not field construction"
			"\n See GetActiveFieldConstructionType");
		return EFieldConstructionType::DefaultGerHedgeHog;
	}
	return FieldConstructionData.FieldConstructionType;
}

FVector ACPPConstructionPreview::GetBxpPreviewLocation(const FVector& ClickedLocation) const
{
	switch (M_ActivePreviewStatus)
	{
	case EConstructionPreviewMode::Construct_None:
		RTSFunctionLibrary::ReportError("Requested bxp preview location but the construction mode is None"
			"\n See GetBxpPreviewLocation");
		return ClickedLocation;
	case EConstructionPreviewMode::Construct_NomadicPreview:
		RTSFunctionLibrary::ReportError("Requested bxp preview location but the construction mode Nomadic"
			"\n See GetBxpPreviewLocation");
		return ClickedLocation;
	case EConstructionPreviewMode::Construct_BxpFree:
		return ClickedLocation;
	// Falls through.
	case EConstructionPreviewMode::Construct_BxpSocket:
	case EConstructionPreviewMode::Construct_BxpOrigin:
	case EConstructionPreviewMode::Construct_FieldDefense:
		return GetActorLocation();
	case EConstructionPreviewMode::Construct_FieldConstruction:
		return ClickedLocation;
	}
	return ClickedLocation;
}

FName ACPPConstructionPreview::GetBxpSocketName() const
{
	if (M_ActivePreviewStatus == EConstructionPreviewMode::Construct_BxpSocket)
	{
		if (IsValid(M_SocketToSnapTo))
		{
			return M_SocketToSnapTo->SocketName;
		}
		RTSFunctionLibrary::ReportError("M_SocketToSnapTo is null in GetBxpSocketName in CPPConstructionPreview.cpp"
			"\n Actor: " + GetName());
		return NAME_None;
	}
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::DisplayNotification(FText::FromString(
			"Requested Bxp Socket for placement to save in the construction data"
			"but the bxp is not of type socket so we return NAME_None"));
	}
	return NAME_None;
}

#if RTS_WITH_MAP_TESTS
bool ACPPConstructionPreview::MapTest_EvaluateFieldDefensePlacement(const FVector& CursorLocation,
                                                                   float& OutInclineDegrees)
{
	OutInclineDegrees = 0.f;
	if (M_ActivePreviewStatus != EConstructionPreviewMode::Construct_FieldDefense)
	{
		return false;
	}
	SetCursorPosition(CursorLocation);
	bool bHasValidIncline = false;
	bM_IsValidBuildingLocation = TickFieldDefensePlacement(bHasValidIncline);
	OutInclineDegrees = M_SlopeAngle;
	return bM_IsValidBuildingLocation;
}

void ACPPConstructionPreview::MapTest_SetPreviewYaw(const float Yaw)
{
	if (not EnsureIsValidPreviewMesh())
	{
		return;
	}
	FRotator NewRotation = PreviewMesh->GetComponentRotation();
	NewRotation.Yaw = Yaw;
	PreviewMesh->SetWorldRotation(NewRotation);
}

bool ACPPConstructionPreview::MapTest_EvaluateNomadicPlacement(const FVector& CursorLocation)
{
	if (M_ActivePreviewStatus != EConstructionPreviewMode::Construct_NomadicPreview)
	{
		return false;
	}
	SetCursorPosition(CursorLocation);
	bool bHasValidIncline = false;
	bM_IsValidBuildingLocation = TickRadiiBuildingPlacement(bHasValidIncline);
	return bM_IsValidBuildingLocation;
}
#endif

#if RTS_WITH_SHIPPING_MAP_TESTS || RTS_WITH_MAP_TESTS
bool ACPPConstructionPreview::ShippingTest_GetHasActivePreview() const
{
	return GetHasActivePreview();
}

bool ACPPConstructionPreview::ShippingTest_PrimeBxpPlacementAtLocation(const FVector& InClickedLocation)
{
	if (not GetHasActivePreview())
	{
		return false;
	}

	if (M_ActivePreviewStatus == EConstructionPreviewMode::Construct_BxpSocket)
	{
		bool bHasValidIncline = false;
		SetCursorPosition(InClickedLocation);
		bM_IsValidBuildingLocation = TickSocketBxpBuildingPlacement(bHasValidIncline);
		return bM_IsValidBuildingLocation;
	}

	if (M_ActivePreviewStatus == EConstructionPreviewMode::Construct_BxpOrigin)
	{
		bool bHasValidIncline = false;
		SetCursorPosition(InClickedLocation);
		bM_IsValidBuildingLocation = TickAtBuildingOriginBxpPlacement(bHasValidIncline);
		return bM_IsValidBuildingLocation;
	}

	SetCursorPosition(InClickedLocation);
	return true;
}
#endif


// Called when the game starts or when spawned
void ACPPConstructionPreview::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(ExpansionRadiusHelperClass))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		M_ExpansionRadiusHelper = GetWorld()->SpawnActor<AConstructionRadiusHelper>(ExpansionRadiusHelperClass,
			SpawnParams);
		if (!IsValid(M_ExpansionRadiusHelper))
		{
			RTSFunctionLibrary::ReportError(
				"Failed to spawn ExpansionRadiusHelper in BeginPlay in CPPConstructionPreview.cpp");
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError("ExpansionRadiusHelperClass is null in BeginPlay in CPPConstructionPreview.cpp"
			"\n forgot to set class in defaults of: " + GetName());
	}
}

void ACPPConstructionPreview::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	M_WeaponRangeRing.Hide(*this);
	Super::EndPlay(EndPlayReason);
	DestroySocketWidgets();
	if (IsValid(M_PlacementPanel))
	{
		M_PlacementPanel->RemoveFromParent();
	}
}


float ACPPConstructionPreview::GetGridStep() const
{
	float Step = DeveloperSettings::GamePlay::Construction::GridSnapSize;
	if (not EnsureIsValidGridOverlay())
	{
		return Step;
	}
	// Default to CellSize
	Step = M_GridOverlay->GetCellSize();

	// If we can, snap to actual center-to-center step (CellSize + Gap)
	FTransform T0, T1;
	if (M_GridOverlay->GetInstanceWorldTransform(0, T0) &&
		M_GridOverlay->GetInstanceWorldTransform(1, T1))
	{
		const float StepX = FMath::Abs(T1.GetLocation().X - T0.GetLocation().X);
		if (StepX > KINDA_SMALL_NUMBER)
		{
			Step = StepX;
		}
	}
	return Step;
}

FVector ACPPConstructionPreview::GetGridSnapAdjusted(
	const FVector& MouseWorldPosition, const float ExtraHeight) const
{
	const float Snap = GetGridStep();

	const float X = FMath::RoundToFloat(MouseWorldPosition.X / Snap) * Snap;
	const float Y = FMath::RoundToFloat(MouseWorldPosition.Y / Snap) * Snap;
	const float Z = MouseWorldPosition.Z + ExtraHeight;
	return FVector(X, Y, Z);
}


FVector ACPPConstructionPreview::GetSnapToClosestSocketLocation(
	const UStaticMeshComponent* SocketMeshComp,
	const TArray<UStaticMeshSocket*>& SocketList,
	const FVector& InMouseWorldPosition,
	bool& bOutValidPosition,
	UStaticMeshSocket*& OutSocket,
	FRotator& OutSocketRotation) const
{
	// Start out invalid
	bOutValidPosition = false;

	// Nothing to snap to?
	if (SocketList.Num() == 0 || !IsValid(SocketMeshComp))
	{
		return FVector::ZeroVector;
	}

	float BestDistSq = TNumericLimits<float>::Max();
	FVector BestLocation = FVector::ZeroVector;
	UStaticMeshSocket* PrevSocket = OutSocket;

	for (UStaticMeshSocket* Socket : SocketList)
	{
		if (!IsValid(Socket))
		{
			RTSFunctionLibrary::PrintString(
				"Invalid socket found in GetSnapToClosestSocketLocation for " + SocketMeshComp->GetName());
			continue;
		}

		// Grab the socket’s world‐space position
		FVector SocketWorldPos = SocketMeshComp->GetSocketLocation(Socket->SocketName);

		if (SocketWorldPos.IsNearlyZero())
		{
			RTSFunctionLibrary::PrintString(
				"Socket position is nearly zero for socket: " + Socket->SocketName.ToString() + " in "
				+ SocketMeshComp->GetName() + ". Please check the socket setup.");
			continue;
		}

		// Compare squared distances (faster than Dist)
		const float DistSq = FVector::DistSquared(InMouseWorldPosition, SocketWorldPos);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestLocation = SocketWorldPos;
			OutSocket = Socket;
			OutSocketRotation = SocketMeshComp->GetSocketRotation(Socket->SocketName);
			bOutValidPosition = true;
		}
	}
	if (OutSocket && PrevSocket != OutSocket)
	{
		M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::Socket);
	}

	// If we never found a valid socket, bOutValidPosition stays false and we return zero
	return BestLocation;
}

FVector ACPPConstructionPreview::GetSnapToBuildingOriginLocation(const UStaticMeshComponent* SocketMeshComp,
                                                                 bool& bOutValidPosition) const
{
	if (not IsValid(SocketMeshComp))
	{
		RTSFunctionLibrary::PrintString("Invalid socket mesh component cannot snap to building origin!"
			"\n at function GetSnapToBuildingOriginLocation in CPPConstructionPreview.cpp"
			"\n Actor: " + GetName());
		bOutValidPosition = false;
		return FVector::ZeroVector;
	}
	bOutValidPosition = true;
	return SocketMeshComp->GetComponentLocation();
}


bool ACPPConstructionPreview::GetIsValidExpansionRadiusHelper() const
{
	if (IsValid(M_ExpansionRadiusHelper))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this,
	                                             "M_ExpansionRadiusHelper",
	                                             "ACPPConstructionPreview::GetIsValidExpansionRadiusHelper");
	return false;
}

bool ACPPConstructionPreview::GetHasActivePreview() const
{
	return M_ActivePreviewStatus != EConstructionPreviewMode::Construct_None;
}


bool ACPPConstructionPreview::IsOverlayFootprintOverlapping() const
{
	if (not EnsureIsValidGridOverlay())
	{
		return false;
	}
	return M_GridOverlay->AreConstructionPreviewSquaresValid() == false;
}

bool ACPPConstructionPreview::GetIsFootprintOnRails() const
{
	return IsValid(M_GridOverlay) && M_GridOverlay->GetIsFootprintOnRails();
}


void ACPPConstructionPreview::InitConstructionPreview(
	ACPPController* NewPlayerController,
	UMaterialInstance* ConstructionMaterial,
	UW_PreviewStats* PreviewStatsWidget,
	UWidgetComponent* PreviewStatsWidgetComponent,
	const FConstructionPreviewSounds NewPreviewSoundSettings,
	const TSubclassOf<UWSocketConstructionWidget> InSocketWidgetClass, TSubclassOf<ABuildingGridOverlay>
	InGridOverlayClass)
{
	SocketWidgetClass = InSocketWidgetClass;
	M_GridOverlayClass = InGridOverlayClass;
	if (!SocketWidgetClass)
	{
		RTSFunctionLibrary::ReportError(
			"SocketWidgetClass is null in InitConstructionPreview");
	}
	M_PreviewSounds = NewPreviewSoundSettings;
	if (IsValid(NewPlayerController))
	{
		PlayerController = NewPlayerController;
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Playercontroller is null in InitConstructionPreview in CPPConstructionPreview.cpp");
	}
	if (IsValid(ConstructionMaterial) && IsValid(PreviewStatsWidget) && IsValid(PreviewStatsWidgetComponent))
	{
		M_ConstructionPreviewMaterial = ConstructionMaterial;
		M_PreviewStatsWidget = PreviewStatsWidget;
		M_PreviewStatsWidget->SetVisibility(ESlateVisibility::Collapsed);
		PreviewStatsWidget->InitW_PreviewStats();
		M_PreviewStatsWidgetComponent = PreviewStatsWidgetComponent;
		// Replaced by the screen-space placement panel: a widget above the mesh covered it on the top-down camera.
		M_PreviewStatsWidgetComponent->SetHiddenInGame(true);
		M_PreviewStatsWidgetComponent->SetVisibility(false);
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Obtianed NULL for either ConstructionMaterial, PreviewStatsWidget or PreviewStatsWidgetComponent"
			"\n at function InitConstructionPreview in CPPConstructionPreview.cpp"
			"\n Actor: " + GetName());
	}
	// Initialize the pool of dynamic material instances
	InitializeDynamicMaterialPool(ConstructionMaterial);
	CreateGridOverlay();
	CreatePlacementPanel();
}


void ACPPConstructionPreview::Tick(float DetlaTime)
{
	Super::Tick(DetlaTime);
	bool bIsSlopeValid = false;
	if (not GetHasActivePreview())
	{
		return;
	}
	if (not GetIsValidPlayerController())
	{
		return;
	}
	M_DropOffRefreshRemaining -= DetlaTime;
	if (M_DropOffRefreshRemaining <= 0.f)
	{
		RefreshExistingDropOffMarkers();
	}
	if (not UpdateCursorPositionForTick())
	{
		// Location outside of view.
		if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("location outside of view", FColor::Red);
		}
		bM_IsValidBuildingLocation = false;
		M_PlacementIssue = EConstructionPlacementIssue::NoGroundUnderCursor;
		UpdatePlacementPanel(DetlaTime);
		return;
	}
	switch (M_ActivePreviewStatus)
	{
	case EConstructionPreviewMode::Construct_None:
		break;
	case EConstructionPreviewMode::Construct_BxpFree:
		bM_IsValidBuildingLocation = TickRadiiBuildingPlacement(bIsSlopeValid);
		break;
	case EConstructionPreviewMode::Construct_BxpSocket:
		bM_IsValidBuildingLocation = TickSocketBxpBuildingPlacement(bIsSlopeValid);
		break;
	case EConstructionPreviewMode::Construct_BxpOrigin:
		bM_IsValidBuildingLocation = TickAtBuildingOriginBxpPlacement(bIsSlopeValid);
		break;
	case EConstructionPreviewMode::Construct_NomadicPreview:
		bM_IsValidBuildingLocation = TickRadiiBuildingPlacement(bIsSlopeValid);
		break;
	case EConstructionPreviewMode::Construct_FieldConstruction:
		bM_IsValidBuildingLocation = TickFieldConstructionPlacement(bIsSlopeValid);
		break;
	case EConstructionPreviewMode::Construct_FieldDefense:
		bM_IsValidBuildingLocation = TickFieldDefensePlacement(bIsSlopeValid);
		break;
	}
	// Update materials depending on whether we can place the preview.
	UpdatePreviewMaterial(bM_IsValidBuildingLocation);
	UpdateSocketMarkerVisibility();
	UpdateNomadicBuildingMarkers();
	UpdatePlacementPanel(DetlaTime);
}

bool ACPPConstructionPreview::UpdateCursorPositionForTick()
{
#if RTS_WITH_MAP_TESTS
	if (M_MapTestFixedCursorLocation.IsSet())
	{
		bM_IsValidCursorLocation = true;
		SetCursorPosition(M_MapTestFixedCursorLocation.GetValue());
		return true;
	}
#endif
	bool bIsLiveCursorValid = false;
	const FVector LiveCursorLocation = PlayerController->GetCursorWorldPosition(
		DeveloperSettings::UIUX::SightDistanceMouse, bIsLiveCursorValid);
	if (not M_RotateClickState.bIsLocked)
	{
		bM_IsValidCursorLocation = bIsLiveCursorValid;
		SetCursorPosition(LiveCursorLocation);
		return bM_IsValidCursorLocation;
	}
	// The first click fixed the spot: the checks keep running there while the cursor only aims the front. A cursor
	// off the ground (sky, UI) keeps the last facing.
	if (bIsLiveCursorValid)
	{
		TurnLockedPreviewTowardsCursor(LiveCursorLocation);
		UpdateAimArrowTowardsCursor(LiveCursorLocation);
	}
	bM_IsValidCursorLocation = true;
	SetCursorPosition(M_RotateClickState.AnchorCursorLocation);
	return true;
}

void ACPPConstructionPreview::TurnLockedPreviewTowardsCursor(const FVector& LiveCursorLocation)
{
	if (not EnsureIsValidPreviewMesh())
	{
		return;
	}
	const FVector2D PreviewToCursor(LiveCursorLocation - GetActorLocation());
	if (PreviewToCursor.SizeSquared() < FMath::Square(ConstructionPreviewRotateClick::CursorDeadZoneRadius))
	{
		return;
	}
	const float CursorYaw = FMath::RadiansToDegrees(FMath::Atan2(PreviewToCursor.Y, PreviewToCursor.X));
	// The same steps as the rotate keys: a nomadic building only ever faces one of four grid directions.
	const float YawStep = GetRotationDegrees();
	const float SnappedYaw = YawStep > KINDA_SMALL_NUMBER ? FMath::GridSnap(CursorYaw, YawStep) : CursorYaw;
	if (M_RotateClickState.bHasAppliedCursorYaw
		&& FMath::IsNearlyEqual(SnappedYaw, M_RotateClickState.LastAppliedCursorYaw))
	{
		return;
	}
	M_RotateClickState.bHasAppliedCursorYaw = true;
	M_RotateClickState.LastAppliedCursorYaw = SnappedYaw;
	FRotator NewRotation = PreviewMesh->GetComponentRotation();
	NewRotation.Yaw = SnappedYaw;
	PreviewMesh->SetWorldRotation(NewRotation);
}

void ACPPConstructionPreview::LockPlacementLocationForRotation(const FVector& ClickedLocation)
{
	if (not GetHasActivePreview() || not GetIsRotationAllowed())
	{
		return;
	}
	M_RotateClickState.Reset();
	M_RotateClickState.bIsLocked = true;
	M_RotateClickState.ClickedLocation = ClickedLocation;
	// The spot the last tick checked and showed, so the preview does not shift when the click locks it.
	M_RotateClickState.AnchorCursorLocation = CursorWorldPosition;
}

void ACPPConstructionPreview::UnlockPlacementLocation()
{
	M_RotateClickState.Reset();
	SetAimArrowVisible(false);
}


bool ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid(
	const UStaticMesh* NewPreviewMesh,
	const bool bNeedWithinBuildRadius,
	const FVector& HostLocation,
	const FBxpConstructionData& ConstructionData) const
{
	const FString ModeName = Global_GetBxpConstructionTypeEnumAsString(ConstructionData.GetConstructionType());
	if (not IsValid(NewPreviewMesh))
	{
		RTSFunctionLibrary::ReportError("Cannot start bxp preview of type : " + ModeName +
			"\n as the provided preview mesh is null!"
			"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
			"\n Actor: " + GetName());
		return false;
	}
	switch (ConstructionData.GetConstructionType())
	{
	case EBxpConstructionType::None:
		RTSFunctionLibrary::ReportError("Cannot start bxp previw of type : " + ModeName +
			"\n as the provided construction type is NONE!"
			"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
			"\n Actor: " + GetName());
		return false;
	case EBxpConstructionType::Free:
		if (bNeedWithinBuildRadius)
		{
			if (HostLocation.IsNearlyZero())
			{
				RTSFunctionLibrary::ReportError("Cannot start bxp preview of type : " + ModeName +
					"\n as the provided host location is nearly zero!"
					"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
					"\n Actor: " + GetName());
				return false;
			}
			if (ConstructionData.GetBxpBuildRadius() <= 0)
			{
				RTSFunctionLibrary::ReportError("Cannot start bxp preview of type : " + ModeName +
					"\n as the provided BXP build radius is not greater than zero!"
					"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
					"\n Actor: " + GetName());
				return false;
			}
		}
		break;
	case EBxpConstructionType::Socket:
		if (ConstructionData.GetSocketList().IsEmpty())
		{
			RTSFunctionLibrary::ReportError("Cannot start bxp preview of type : " + ModeName +
				"\n as the provided socket list is empty!"
				"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
				"\n Actor: " + GetName());
			return false;
		}
		if (not IsValid(ConstructionData.GetAttachToMesh()))
		{
			RTSFunctionLibrary::ReportError("Cannot start bxp preview of type : " + ModeName +
				"\n as the provided attach to mesh is not valid!"
				"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
				"\n Actor: " + GetName());
			return false;
		}
		break;
	case EBxpConstructionType::AtBuildingOrigin:

		if (not IsValid(ConstructionData.GetAttachToMesh()))
		{
			RTSFunctionLibrary::ReportError("Cannot start bxp preview of type : " + ModeName +
				"\n as the provided attach to mesh is not valid!"
				"\n at function ACPPConstructionPreview::EnsureBxpPreviewRequestIsValid"
				"\n Actor: " + GetName());
			return false;
		}
		break;
	}
	return true;
}

bool ACPPConstructionPreview::EnsureFieldConstructionRequestIsValid(const UStaticMesh* NewPreviewMesh,
                                                                    const FFieldConstructionData& ConstructionData)
const
{
	const FString ConstructionTypeName = UEnum::GetValueAsString(ConstructionData.FieldConstructionType);
	if (not IsValid(NewPreviewMesh))
	{
		RTSFunctionLibrary::ReportError("Cannot start field construction preview of type : " + ConstructionTypeName +
			"\n as the provided preview mesh is null!"
			"\n at function ACPPConstructionPreview::EnsureFieldConstructionRequestIsValid"
			"\n Actor: " + GetName());
		return false;
	}
	if (ConstructionData.DeltaDegreeOnPreviewRotation <= 0.f)
	{
		RTSFunctionLibrary::ReportError("Cannot start field construction preview of type : " + ConstructionTypeName +
			"\n as the provided DeltaDegreeOnPreviewRotation is not greater than zero!"
			"\n at function ACPPConstructionPreview::EnsureFieldConstructionRequestIsValid"
			"\n Actor: " + GetName());
		return false;
	}
	return true;
}

bool ACPPConstructionPreview::TickRadiiBuildingPlacement(bool& bOutHasValidIncline)
{
	// todo ignore player actors?
	TArray<AActor*> ActorsToIgnore;
	// Move preview along grid.
	SetActorLocation(GetGridSnapAdjusted(CursorWorldPosition));
	UpdateOverlayGridOverlaps();

	// Check if the slope is valid for the current cursor position.
	// Makes sure the landscape blocks visibility traces!
	bOutHasValidIncline = IsSlopeValid(CursorWorldPosition);
	// Every check runs (no short circuit) so the placement panel shows the current distance and names the issue.
	const bool bIsOverlapping = IsOverlayFootprintOverlapping();
	const bool bIsWithinBuildRadii = GetisWithinBuildRadii(CursorWorldPosition);
	M_PlacementIssue = GetPlacementIssue(bIsWithinBuildRadii, bIsOverlapping, bOutHasValidIncline);
	if (M_PlacementIssue != EConstructionPlacementIssue::None)
	{
		// Invalid location due to slope or overlap.
		if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Cannot place building here", FColor::Red);
		}
		UpdatePreviewMaterial(false);
		// No valid placement
		return false;
	}
	// Valid location.
	UpdatePreviewMaterial(true);
	return true;
}

FText ACPPConstructionPreview::FindBuilderRefusal(const UFieldConstructionAbilityComponent& Builder) const
{
	const float Yaw = GetPreviewRotation().Yaw;
	const FText Refusal = Builder.GetPlacementRefusal(CursorWorldPosition, Yaw);
	if (Refusal.IsEmpty() || not GetIsRotationAllowed() || GetIsChoosingPlacementRotation())
	{
		return Refusal;
	}
	// The first click only fixes the spot: it must not be refused for a direction the player still has to aim.
	constexpr int32 Directions = 8;
	constexpr float HalfCircle = 180.f;
	for (int32 Step = 1; Step < Directions; ++Step)
	{
		if (Builder.GetPlacementRefusal(CursorWorldPosition, Yaw + Step * HalfCircle / Directions).IsEmpty())
		{
			return FText::GetEmpty();
		}
	}
	return Refusal;
}

bool ACPPConstructionPreview::TickFieldConstructionPlacement(bool& bOutHasValidIncline)
{
	// Move preview along grid.
	SetActorLocation(GetGridSnapAdjusted(CursorWorldPosition));
	UpdateOverlayGridOverlaps();

	// Field constructions disregard slope validation entirely.
	bOutHasValidIncline = true;
	M_SlopeAngle = 0.0f;

	const UFieldConstructionAbilityComponent* const Builder = M_FieldConstructionBuilder.Get();
	const bool bBuilderChecksGround = IsValid(Builder) && Builder->GetChecksOwnGround();
	const bool bIsOverlapping =
		bBuilderChecksGround ? GetIsFootprintOnRails() : IsOverlayFootprintOverlapping();
	const bool bIsWithinBuildRadii = GetisWithinBuildRadii(CursorWorldPosition);
	M_PlacementIssue = GetPlacementIssue(bIsWithinBuildRadii, bIsOverlapping, bOutHasValidIncline);
	if (M_PlacementIssue == EConstructionPlacementIssue::None && IsValid(Builder))
	{
		// The order goes to the cursor, not to the grid spot the preview jumps to.
		M_BuilderRefusal = FindBuilderRefusal(*Builder);
		M_PlacementIssue = M_BuilderRefusal.IsEmpty() ? EConstructionPlacementIssue::None
			                   : EConstructionPlacementIssue::RefusedByBuilder;
	}
	if (M_PlacementIssue != EConstructionPlacementIssue::None)
	{
		if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Cannot place field construction here", FColor::Red);
		}
		UpdatePreviewMaterial(false);
		return false;
	}

	UpdatePreviewMaterial(true);
	return true;
}

bool ACPPConstructionPreview::TickFieldDefensePlacement(bool& bOutHasValidIncline)
{
	// Move preview along grid.
	SetActorLocation(GetGridSnapAdjusted(CursorWorldPosition));
	// Also refreshes the footprint area that the incline check samples.
	UpdateOverlayGridOverlaps();

	bOutHasValidIncline = IsFieldDefenseInclineValid();
	const bool bIsOverlapping = IsOverlayFootprintOverlapping();
	const bool bIsWithinBuildRadii = GetisWithinBuildRadii(GetActorLocation());
	M_PlacementIssue = GetPlacementIssue(bIsWithinBuildRadii, bIsOverlapping, bOutHasValidIncline);
	const bool bIsValidPlacement = M_PlacementIssue == EConstructionPlacementIssue::None;
	if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
	{
		if (not bIsValidPlacement)
		{
			RTSFunctionLibrary::PrintString("Cannot place field defense here", FColor::Red);
		}
	}
	UpdatePreviewMaterial(bIsValidPlacement);
	return bIsValidPlacement;
}

bool ACPPConstructionPreview::IsFieldDefenseInclineValid()
{
	using namespace DeveloperSettings::GamePlay::Construction;
	using namespace DeveloperSettings::GamePlay::Construction::FieldDefense;
	if (not M_FieldDefenseFootprintArea.bIsValid)
	{
		return false;
	}
	const FVector2D Center = M_FieldDefenseFootprintArea.GetCenter();
	const FVector2D SampleHalfSize = M_FieldDefenseFootprintArea.GetExtent() - FVector2D(InclineSampleInset);
	const float PlacementHeight = GetActorLocation().Z;
	constexpr int32 SampleCount = InclineSamplesPerAxis * InclineSamplesPerAxis;
	constexpr float LastSampleOnAxis = InclineSamplesPerAxis - 1;

	// The samples lie on a regular grid around the centre, so the cross terms of the least squares plane cancel
	// and its slopes are SumXZ / SumXX and SumYZ / SumYY.
	TArray<FVector> SampleOffsets;
	SampleOffsets.Reserve(SampleCount);
	float SumXZ = 0.f, SumXX = 0.f, SumYZ = 0.f, SumYY = 0.f, SumZ = 0.f;
	for (int32 SampleIndex = 0; SampleIndex < SampleCount; ++SampleIndex)
	{
		const float AlphaX = (SampleIndex % InclineSamplesPerAxis) / LastSampleOnAxis;
		const float AlphaY = (SampleIndex / InclineSamplesPerAxis) / LastSampleOnAxis;
		const FVector2D Offset(FMath::Lerp(-SampleHalfSize.X, SampleHalfSize.X, AlphaX),
		                       FMath::Lerp(-SampleHalfSize.Y, SampleHalfSize.Y, AlphaY));
		FVector GroundPoint;
		if (not TraceFieldDefenseGroundSample(Center + Offset, PlacementHeight, GroundPoint))
		{
			// No ground under part of the footprint, for instance over a cliff edge.
			return false;
		}
		SampleOffsets.Add(FVector(Offset.X, Offset.Y, GroundPoint.Z));
		SumXZ += Offset.X * GroundPoint.Z;
		SumXX += Offset.X * Offset.X;
		SumYZ += Offset.Y * GroundPoint.Z;
		SumYY += Offset.Y * Offset.Y;
		SumZ += GroundPoint.Z;
	}
	const float SlopeX = SumXX > KINDA_SMALL_NUMBER ? SumXZ / SumXX : 0.f;
	const float SlopeY = SumYY > KINDA_SMALL_NUMBER ? SumYZ / SumYY : 0.f;
	const float PlaneHeightAtCenter = SumZ / SampleCount;

	float MaxDeviationFromPlane = 0.f;
	for (const FVector& Sample : SampleOffsets)
	{
		const float PlaneHeight = PlaneHeightAtCenter + SlopeX * Sample.X + SlopeY * Sample.Y;
		MaxDeviationFromPlane = FMath::Max(MaxDeviationFromPlane, FMath::Abs(Sample.Z - PlaneHeight));
	}
	M_SlopeAngle = FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(SlopeX * SlopeX + SlopeY * SlopeY)));
	return M_SlopeAngle <= DegreesAllowedOnHill && MaxDeviationFromPlane <= MaxHeightDeviationFromPlane;
}

bool ACPPConstructionPreview::TraceFieldDefenseGroundSample(
	const FVector2D& SampleLocation2D,
	const float PlacementHeight,
	FVector& OutGroundPoint) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	using DeveloperSettings::GamePlay::Construction::FieldDefense::InclineTraceHalfHeight;
	const FVector TraceStart(SampleLocation2D.X, SampleLocation2D.Y, PlacementHeight + InclineTraceHalfHeight);
	const FVector TraceEnd(SampleLocation2D.X, SampleLocation2D.Y, PlacementHeight - InclineTraceHalfHeight);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FieldDefenseInclineSample), false);
	QueryParams.AddIgnoredActor(this);
	if (EnsureIsValidGridOverlay())
	{
		QueryParams.AddIgnoredActor(M_GridOverlay);
	}
	FHitResult GroundHit;
	// The landscape channel is the one the cursor uses: it is not blocked by units standing on the spot.
	if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		return false;
	}
	OutGroundPoint = GroundHit.ImpactPoint;
	return true;
}

FBuildingFootprint ACPPConstructionPreview::GetActiveGridFootprint() const
{
	switch (M_ActivePreviewStatus)
	{
	case EConstructionPreviewMode::Construct_NomadicPreview:
		// Nomadic: always project mesh.
		return FBuildingFootprint();
	case EConstructionPreviewMode::Construct_FieldDefense:
		return M_FieldDefenseFootprint;
	case EConstructionPreviewMode::Construct_FieldConstruction:
		// The rules below belong to the last expansion previewed on this machine; the host of a match has not seen it.
		return FRTSPlayers::HasMatchRoles() ? FBuildingFootprint() : BxpConstructionData.GetConstructionRules().Footprint;
	default:
		return BxpConstructionData.GetConstructionRules().Footprint;
	}
}

void ACPPConstructionPreview::UpdateFieldDefenseFootprintArea(const TArray<int32>& FootprintIndices)
{
	M_FieldDefenseFootprintArea.Init();
	const float HalfStep = GetGridStep() * 0.5f;
	for (const int32 TileIndex : FootprintIndices)
	{
		FTransform TileTransform;
		if (not EnsureIsValidGridOverlay() || not M_GridOverlay->GetInstanceWorldTransform(TileIndex, TileTransform))
		{
			continue;
		}
		const FVector2D TileCenter(TileTransform.GetLocation());
		M_FieldDefenseFootprintArea += FBox2D(TileCenter - FVector2D(HalfStep), TileCenter + FVector2D(HalfStep));
	}
	if (M_FieldDefenseFootprintArea.bIsValid)
	{
		return;
	}
	// Without grid tiles the footprint is centred on the preview.
	const FVector2D Center(GetActorLocation());
	const FVector2D HalfSize(M_FieldDefenseFootprint.SizeX * 0.5f, M_FieldDefenseFootprint.SizeY * 0.5f);
	M_FieldDefenseFootprintArea = FBox2D(Center - HalfSize, Center + HalfSize);
}

AStaticPreviewMesh* ACPPConstructionPreview::CreateFieldDefenseStaticPreview() const
{
	if (M_ActivePreviewStatus != EConstructionPreviewMode::Construct_FieldDefense)
	{
		RTSFunctionLibrary::ReportError("Requested a field defense static preview while not planning a field defense."
			"\n See ACPPConstructionPreview::CreateFieldDefenseStaticPreview");
		return nullptr;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World) || not EnsureIsValidPreviewStaticMesh())
	{
		return nullptr;
	}
	const FRotator PreviewRotation = GetPreviewRotation();
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticPreviewMesh* StaticPreviewMesh = World->SpawnActor<AStaticPreviewMesh>(
		GetActorLocation(), PreviewRotation, SpawnParams);
	if (not IsValid(StaticPreviewMesh))
	{
		return nullptr;
	}
	StaticPreviewMesh->SetPreviewMesh(PreviewMesh->GetStaticMesh(), M_ConstructionPreviewMaterial);
	// Reserves exactly the tiles that were checked and shown; later previews and other buildings see them as occupied.
	if (M_FootprintSquareCenters.Num() > 0)
	{
		StaticPreviewMesh->BlockPlacementTiles(M_FootprintSquareCenters, GetGridStep(), GetActorLocation().Z);
	}
	else
	{
		StaticPreviewMesh->BlockPlacementFootprint(M_FieldDefenseFootprintArea, GetActorLocation().Z);
	}
	// Uses the bounds of the preview, which now include the whole footprint.
	FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayFromConstruction(
		this, StaticPreviewMesh, PreviewRotation);
	return StaticPreviewMesh;
}

bool ACPPConstructionPreview::TickSocketBxpBuildingPlacement(bool& bOutHasValidIncline)
{
	const TArray<AActor*> ActorsToIgnore = {BxpConstructionData.GetBxpOwnerActor()};
	bool bIsValidLocation = false;
	// Disregard incline for socket attachment. Saves the snapping socket.
	bOutHasValidIncline = true;
	FRotator SocketRotation = FRotator::ZeroRotator;
	const FVector PlacementLocation = GetSnapToClosestSocketLocation(BxpConstructionData.GetAttachToMesh(),
	                                                                 BxpConstructionData.GetSocketList(),
	                                                                 CursorWorldPosition,
	                                                                 bIsValidLocation,
	                                                                 M_SocketToSnapTo,
	                                                                 SocketRotation);
	if (not bIsValidLocation)
	{
		RTSFunctionLibrary::PrintString("Cannot snap location", FColor::Red);
		M_PlacementIssue = EConstructionPlacementIssue::NoAttachPoint;
		return false;
	}
	SetActorLocation(PlacementLocation);
	SetActorRotation(SocketRotation);
	const bool bIsOverlapping = BxpConstructionData.GetUseCollision() && IsOverlayFootprintOverlapping();
	M_PlacementIssue = bIsOverlapping ? EConstructionPlacementIssue::Blocked : EConstructionPlacementIssue::None;
	// If no overlaps we can place the bxp.
	return not bIsOverlapping;
}

bool ACPPConstructionPreview::TickAtBuildingOriginBxpPlacement(bool& bOutHasValidIncline)
{
	bool bIsValidLocation = false;
	// Disregard incline for socket attachment.
	bOutHasValidIncline = true;
	const FVector PlacementLocation = GetSnapToBuildingOriginLocation(BxpConstructionData.GetAttachToMesh(),
	                                                                  bIsValidLocation);
	if (not bIsValidLocation)
	{
		RTSFunctionLibrary::PrintString("Cannot snap location to building origin", FColor::Red);
		M_PlacementIssue = EConstructionPlacementIssue::NoAttachPoint;
		return false;
	}
	M_PlacementIssue = EConstructionPlacementIssue::None;
	SetActorLocation(PlacementLocation);
	// Origin expansions turn with their building mesh (yaw only); the truck actor's yaw can differ by a degree or two.
	if (const UStaticMeshComponent* AttachToMesh = BxpConstructionData.GetAttachToMesh())
	{
		SetActorRotation(FRotator(0.f, AttachToMesh->GetComponentRotation().Yaw, 0.f));
	}
	return true;
}


void ACPPConstructionPreview::SetCursorPosition(const FVector& CursorLocation)
{
	CursorWorldPosition = CursorLocation;
}

bool ACPPConstructionPreview::GetisWithinBuildRadii(const FVector& PreviewLocation)
{
	if (M_BuildRadii.Num() == 0)
	{
		if (!bM_NeedWithinBuildRadius)
		{
			// No build radii defined; allow placement anywhere as no need for buildradii.
			M_DistanceToClosestRadius = 0.0f;
			M_MaXDistanceToClosestRadius = 0.0f;
			return true;
		}
		return false;
	}
	bool bIsWithinAnyRadius = false;

	// For outside all radii
	float MinDistanceToPerimeter = TNumericLimits<float>::Max();
	float CorrespondingRadiusAtMinDistance = 0.0f;

	// For inside radii
	float MaxRadiusWithin = 0.0f;
	for (const URadiusComp* RadiusComp : M_BuildRadii)
	{
		if (IsValid(RadiusComp) && IsValid(RadiusComp->GetOwner()))
		{
			const FVector HostLocation = RadiusComp->GetOwner()->GetActorLocation();
			const float Radius = RadiusComp->GetRadius();

			// Not the building's centre: its nearest grid square, so a building may stick out of the radius.
			const float DistanceToCenter = GetClosestFootprintDistanceToHost(PreviewLocation, HostLocation);

			if (DistanceToCenter <= Radius)
			{
				// We are inside this build radius
				if (Radius > MaxRadiusWithin)
				{
					// This is the largest radius we've found that we are within
					MaxRadiusWithin = Radius;

					// Update variables for display
					M_DistanceToClosestRadius = DistanceToCenter;
					M_MaXDistanceToClosestRadius = Radius;
				}
				bIsWithinAnyRadius = true;
			}
			else
			{
				// We are outside this radius
				// Calculate distance to perimeter
				float DistanceToPerimeter = DistanceToCenter - Radius;
				if (DistanceToPerimeter < MinDistanceToPerimeter)
				{
					// This is the closest perimeter so far
					MinDistanceToPerimeter = DistanceToPerimeter;
					CorrespondingRadiusAtMinDistance = Radius;
				}
			}
		}
	}

	if (bIsWithinAnyRadius)
	{
		// We are within at least one radius
		// M_DistanceToClosestRadius and M_MaxDistanceToClosestRadius have been updated
		return true;
	}
	// We are outside all radii
	// Save the minimal distance to the closest circle's perimeter
	M_DistanceToClosestRadius = MinDistanceToPerimeter + CorrespondingRadiusAtMinDistance;
	M_MaXDistanceToClosestRadius = CorrespondingRadiusAtMinDistance;
	return false;
}


float ACPPConstructionPreview::GetClosestFootprintDistanceToHost(const FVector& PreviewLocation,
                                                                 const FVector& HostLocation) const
{
	return FBuildRadiusPlacementRules::GetDistanceToNearestSquare(M_FootprintSquareCenters,
	                                                              FVector2D(PreviewLocation),
	                                                              FVector2D(HostLocation));
}

bool ACPPConstructionPreview::GetIsBuildingPreviewBlocked() const
{
	return not bM_IsValidBuildingLocation;
}

AStaticPreviewMesh* ACPPConstructionPreview::CreateStaticMeshActor(const FRotator& Rotation,
                                                                   ANomadicVehicle* NomadicConstructing) const
{
	// Validate world first (early return).
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("World is null in CreateStaticMeshActor in CPPConstructionPreview.cpp"
			"\n actor name: " + GetName());
		return nullptr;
	}

	// Validate preview mesh next (early return).
	if (not IsValid(PreviewMesh))
	{
		RTSFunctionLibrary::ReportError("PreviewMesh is null in CreateStaticMeshActor in CPPConstructionPreview.cpp"
			"\n actor name: " + GetName());
		return nullptr;
	}

	// Create a static preview mesh actor and set the preview mesh of this actor.
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AStaticPreviewMesh* StaticPreviewMesh = World->SpawnActor<AStaticPreviewMesh>(
		CursorWorldPosition,
		Rotation,
		SpawnParams);

	if (not IsValid(StaticPreviewMesh))
	{
		return nullptr;
	}

	StaticPreviewMesh->SetPreviewMesh(PreviewMesh->GetStaticMesh(), M_ConstructionPreviewMaterial);

	if (IsValid(NomadicConstructing))
	{
		// Move overlapping player-1 units out of the construction bounds.
		FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayFromConstruction(
			this,
			StaticPreviewMesh,
			Rotation, NomadicConstructing);
	}
	else
	{
		// Move overlapping player-1 units out of the construction bounds.
		FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayFromConstruction(
			this,
			StaticPreviewMesh,
			Rotation);
	}

	return StaticPreviewMesh;
}


void ACPPConstructionPreview::StartNomadicPreview(
	UStaticMesh* NewPreviewMesh, const TArray<URadiusComp*>& BuildRadii, const bool bNeedWithinBuildRadius, const
	FNomadicPreviewAttachments& PreviewAttachments)
{
	SetGridOverlayEnabled(true);
	M_NomadicPreviewAttachmentState.AttachBuildRadiusToPreview(this, PreviewAttachments.BuildingRadius,
	                                                           PreviewAttachments.AttachmentOffset);
	M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::StartPreview);
	bM_IsValidBuildingLocation = false;
	bM_NeedWithinBuildRadius = bNeedWithinBuildRadius;
	M_BuildRadii = BuildRadii;
	InitPreviewAndStatWidgetForConstruction(NewPreviewMesh, EConstructionPreviewMode::Construct_NomadicPreview
	                                        , true);
	if (EnsureIsValidPreviewMesh())
	{
		M_NomadicBuildingMarkers.Show(*this, *PreviewMesh, PreviewAttachments);
		UpdateNomadicBuildingMarkers();
	}
}

void ACPPConstructionPreview::StartBxpPreview(UStaticMesh* NewPreviewMesh,
                                              const bool bNeedWithinBuildRadius,
                                              const FVector& HostLocation,
                                              const FBxpConstructionData& ConstructionData)
{
	if (not EnsureBxpPreviewRequestIsValid(
		NewPreviewMesh,
		bNeedWithinBuildRadius,
		HostLocation,
		ConstructionData))
	{
		return;
	}
	M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::StartPreview);
	// before bxp build radius was Separated from the construction data but is now in that struct too.
	BxpConstructionData = ConstructionData;
	bM_IsValidBuildingLocation = false;
	bM_NeedWithinBuildRadius = bNeedWithinBuildRadius;
	switch (ConstructionData.GetConstructionType())
	{
	// Already checked in EnsureBxpPreviewRequestIsValid.
	case EBxpConstructionType::None:
		return;
	case EBxpConstructionType::Free:
		SetGridOverlayEnabled(true);
	// Moves the radius to the host and makes it visible and scales to the correct size.
		InitExpansionRadiusHelperForPlacement(HostLocation, BxpConstructionData.GetBxpBuildRadius());
		if (GetIsValidExpansionRadiusHelper())
		{
			if (URadiusComp* BxpRadiusComp = M_ExpansionRadiusHelper->GetRadiusComp())
			{
				M_BuildRadii.Empty();
				M_BuildRadii.Add(BxpRadiusComp);
			}
		}
		break;
	// Falls Through.
	case EBxpConstructionType::Socket:
	case EBxpConstructionType::AtBuildingOrigin:
		if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString(
				"Starting BXP preview with construction type: " + Global_GetBxpConstructionTypeEnumAsString(
					ConstructionData.GetConstructionType()));
		}
	}
	const EConstructionPreviewMode NewPreviewMode = Global_GetConstructionTypeFromBxpPreviewMode(
		ConstructionData.GetConstructionType());
	InitPreviewAndStatWidgetForConstruction(
		NewPreviewMesh,
		NewPreviewMode,
		ConstructionData.GetUseCollision());
	if (ConstructionData.GetConstructionType() == EBxpConstructionType::Socket)
	{
		// Use the grid for this bxp socket placement as it used collision.
		if (ConstructionData.GetUseCollision())
		{
			SetGridOverlayEnabled(true);
		}
		CreateSocketWidgets();
	}
}

void ACPPConstructionPreview::StartFieldConstructionPreview(UStaticMesh* FieldPreviewMesh,
                                                            const FFieldConstructionData ConstructionData,
                                                            const TArray<URadiusComp*>& BuildRadii,
                                                            UFieldConstructionAbilityComponent* Builder)
{
	if (not EnsureFieldConstructionRequestIsValid(
		FieldPreviewMesh,
		ConstructionData))
	{
		return;
	}

	M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::StartPreview);
	FieldConstructionData = ConstructionData;
	M_FieldConstructionBuilder = Builder;
	bM_IsValidBuildingLocation = false;
	bM_NeedWithinBuildRadius = ConstructionData.bNeedsToBeWithinBuildRadii;
	M_BuildRadii = BuildRadii;
	SetGridOverlayEnabled(true);
	// Also sets the mode of construction.
	InitPreviewAndStatWidgetForConstruction(FieldPreviewMesh, EConstructionPreviewMode::Construct_FieldConstruction,
	                                        true);
}

void ACPPConstructionPreview::StartFieldDefensePreview(
	UStaticMesh* FieldDefensePreviewMesh,
	const FBuildingFootprint& Footprint,
	const TArray<URadiusComp*>& BuildRadii)
{
	if (not IsValid(FieldDefensePreviewMesh) || not Footprint.IsSet())
	{
		RTSFunctionLibrary::ReportError("Cannot start a field defense preview without a preview mesh or footprint."
			"\n See ACPPConstructionPreview::StartFieldDefensePreview; actor: " + GetName());
		return;
	}
	M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::StartPreview);
	M_FieldDefenseFootprint = Footprint;
	M_FieldDefenseFootprintArea.Init();
	bM_IsValidBuildingLocation = false;
	// Field defenses are planned inside the player's building radii, like the buildings themselves.
	bM_NeedWithinBuildRadius = true;
	M_BuildRadii = BuildRadii;
	SetGridOverlayEnabled(true);
	// Also sets the mode of construction.
	InitPreviewAndStatWidgetForConstruction(FieldDefensePreviewMesh, EConstructionPreviewMode::Construct_FieldDefense,
	                                        true);
}

void ACPPConstructionPreview::ShowWeaponRangeOfExpansion(const EBuildingExpansionType BxpType)
{
	M_WeaponRangeRing.Hide(*this);
	FLongestWeaponRange LongestRange;
	if (not GetHasActivePreview()
		|| not BxpWeaponRange::TryGetLongestRangeOfType(
			this, FRTSPlayerStates::GetLocalPlayer(this), BxpType, LongestRange))
	{
		return;
	}
	M_WeaponRangeRing.Show(*this, LongestRange);
}


void ACPPConstructionPreview::InitPreviewAndStatWidgetForConstruction(
	UStaticMesh* NewPreviewMesh,
	const EConstructionPreviewMode PreviewMode,
	const bool bPreviewUseCollision)
{
	if (not NewPreviewMesh)
	{
		RTSFunctionLibrary::ReportError("Attempt to start building preview with null mesh!"
			"\n at function InitPReviewAndStatsWidgetForConstruction in CPPConstructionPreview.cpp"
			"\n Actor: " + GetName());
		return;
	}

	PreviewMesh->SetStaticMesh(NewPreviewMesh);
	// The ring of the preview this one replaces; ShowWeaponRangeOfExpansion shows the new one.
	M_WeaponRangeRing.Hide(*this);
	// Only a nomadic preview shows them; it shows its own after this.
	M_NomadicBuildingMarkers.Hide();
	FRTS_CollisionSetup::SetupStaticBuildingPreviewCollision(PreviewMesh, bPreviewUseCollision);
	// This starts the tick function to check for valid placement.
	M_ActivePreviewStatus = PreviewMode;
	RefreshExistingDropOffMarkers();
	M_PlacementIssue = EConstructionPlacementIssue::None;
	// A new preview starts free on the cursor, also when it replaced one that was waiting for its confirming click.
	UnlockPlacementLocation();
	ShowFrontArrowForActivePreview();
	RefreshRotateKeyTexts();
	if (GetIsValidPlacementPanel())
	{
		M_PlacementPanel->ShowPanel();
	}

	// Apply a dynamic material from the pool to each material slot.
	for (int i = 0; i < PreviewMesh->GetNumMaterials(); ++i)
	{
		if (M_DynamicMaterialPool.IsValidIndex(i))
		{
			PreviewMesh->SetMaterial(i, M_DynamicMaterialPool[i]);
		}
	}
}

void ACPPConstructionPreview::InitExpansionRadiusHelperForPlacement(const FVector& HostLocation,
                                                                    const float BxpBuildRadius) const
{
	if (not GetIsValidExpansionRadiusHelper())
	{
		return;
	}

	M_ExpansionRadiusHelper->SetConstructionRadius(BxpBuildRadius);
	M_ExpansionRadiusHelper->SetActorLocation(HostLocation);
	M_ExpansionRadiusHelper->SetRadiusVisibility(true);
}

bool ACPPConstructionPreview::GetIsRotationAllowed() const
{
	bool bIsAllowed = false;
	switch (M_ActivePreviewStatus)
	{
	case EConstructionPreviewMode::Construct_None:
		break;
	case EConstructionPreviewMode::Construct_NomadicPreview:
		bIsAllowed = true;
		break;
	case EConstructionPreviewMode::Construct_BxpFree:
		bIsAllowed = true;
		break;
	case EConstructionPreviewMode::Construct_BxpSocket:
		break;
	case EConstructionPreviewMode::Construct_BxpOrigin:
		break;
	case EConstructionPreviewMode::Construct_FieldConstruction:
		bIsAllowed = true;
		break;
	case EConstructionPreviewMode::Construct_FieldDefense:
		bIsAllowed = true;
		break;
	}
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			"GetIsRotationAllowed for construction preview mode: " +
			Global_GetConstructionPreviewModeEnumAsString(M_ActivePreviewStatus) + " returns: " +
			FString(bIsAllowed ? "true" : "false"));
	}
	return bIsAllowed;
}

void ACPPConstructionPreview::CreateSocketWidgets()
{
	if (!SocketWidgetClass)
	{
		RTSFunctionLibrary::ReportError(
			"SocketWidgetClass is null in CreateSocketWidgets");
		return;
	}

	// clean up any old ones
	DestroySocketWidgets();

	if (!IsValid(BxpConstructionData.GetAttachToMesh()))
	{
		RTSFunctionLibrary::ReportError(
			"AttachToMesh is invalid in CreateSocketWidgets");
		return;
	}

	for (UStaticMeshSocket* Socket : BxpConstructionData.GetSocketList())
	{
		if (!IsValid(Socket))
		{
			RTSFunctionLibrary::PrintString(
				FString::Printf(TEXT("Skipping invalid socket in CreateSocketWidgets")));
			continue;
		}

		// new widget‐component
		UWidgetComponent* WidgetComp = NewObject<UWidgetComponent>(this);
		WidgetComp->RegisterComponent();

		WidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WidgetComp->SetGenerateOverlapEvents(false);
		WidgetComp->SetCanEverAffectNavigation(false);

		UStaticMeshComponent* HostMesh = BxpConstructionData.GetAttachToMesh();
		if (IsValid(HostMesh))
		{
			WidgetComp->AttachToComponent(
				HostMesh,
				FAttachmentTransformRules::SnapToTargetNotIncludingScale,
				Socket->SocketName
			);

			// only apply your height offset on the relative Z:
			WidgetComp->SetRelativeLocation(FVector(0.f, 0.f, M_SocketWidgetHeight));
		}
		else
		{
			RTSFunctionLibrary::ReportError(
				"HostMesh is invalid in CreateSocketWidgets");
			return;
		}

		WidgetComp->SetWidgetClass(SocketWidgetClass);
		WidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
		WidgetComp->SetDrawAtDesiredSize(true);

		// position at socket + height offset
		const FVector WorldPos =
			BxpConstructionData.GetAttachToMesh()
			                   ->GetSocketLocation(Socket->SocketName)
			+ FVector(0.f, 0.f, M_SocketWidgetHeight);

		WidgetComp->SetWorldLocation(WorldPos);
		SocketWidgetComponents.Add(WidgetComp);
	}
}


void ACPPConstructionPreview::DestroySocketWidgets()
{
	for (auto* WidgetComp : SocketWidgetComponents)
	{
		if (IsValid(WidgetComp))
		{
			WidgetComp->DestroyComponent();
		}
	}
	SocketWidgetComponents.Empty();
}

void ACPPConstructionPreview::CreateGridOverlay()
{
	if (not IsValid(M_GridOverlayClass))
	{
		RTSFunctionLibrary::ReportError(
			"M_GridOverlayClass is null in CreateGridOverlay in CPPConstructionPreview.cpp\n Actor: " + GetName());
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(
			"World is null in CreateGridOverlay in CPPConstructionPreview.cpp\n Actor: " + GetName());
		return;
	}

	M_GridOverlay = World->SpawnActor<ABuildingGridOverlay>(M_GridOverlayClass);
	if (not EnsureIsValidGridOverlay())
	{
		return;
	}

	// Place it where the preview is so its grid anchor stays world-aligned as before.
	M_GridOverlay->SetActorLocation(GetActorLocation());

	// Ignore the preview itself when testing overlaps.
	TArray<AActor*> ActorsToIgnore = {this};
	M_GridOverlay->SetExtraOverlapActorsToIgnore(ActorsToIgnore);

	// Attach so it follows TRANSLATION only; do not inherit ROTATION or SCALE.
	// KeepWorldTransform prevents a snap/shift on attach.
	M_GridOverlay->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);

	// Make rotation & scale absolute so parent rotation/scale no longer propagate.
	if (USceneComponent* OverlayRoot = M_GridOverlay->GetRootComponent())
	{
		// Location: relative (follows preview movement) = false
		// Rotation: absolute (does NOT rotate with preview) = true
		// Scale:    absolute (does NOT scale with preview)   = true
		OverlayRoot->SetAbsolute(/*bNewAbsoluteLocation=*/false,
		                                                  /*bNewAbsoluteRotation=*/true,
		                                                  /*bNewAbsoluteScale=*/true);
	}

	// Force a neutral world rotation so the grid stays axis-aligned.
	M_GridOverlay->SetActorRotation(FRotator::ZeroRotator);

	// Hide the overlay by default so it does not appear at world origin before a build preview starts.
	SetGridOverlayEnabled(false);
}


void ACPPConstructionPreview::SetGridOverlayEnabled(const bool bEnabled) const
{
	if (not EnsureIsValidGridOverlay())
	{
		return;
	}
	if (bEnabled)
	{
		M_GridOverlay->SetActorHiddenInGame(false);
		M_GridOverlay->SetActorEnableCollision(true);
	}
	else
	{
		M_GridOverlay->SetActorHiddenInGame(true);
		M_GridOverlay->SetActorEnableCollision(false);
	}
}

bool ACPPConstructionPreview::EnsureIsValidGridOverlay() const
{
	if (not IsValid(M_GridOverlay))
	{
		return false;
	}
	return true;
}


void ACPPConstructionPreview::StopBuildingPreview(const bool bIsPlacedSuccessfully)
{
	UnlockPlacementLocation();
	DestroySocketWidgets();
	SetGridOverlayEnabled(false);
	HideFrontArrow();
	M_WeaponRangeRing.Hide(*this);
	M_ExistingDropOffMarkers.Hide();
	M_NomadicBuildingMarkers.Hide();
	M_NomadicPreviewAttachmentState.RemoveAttachmentRadius();
	if (IsValid(PreviewMesh) && IsValid(M_PreviewStatsWidget))
	{
		PreviewMesh->SetStaticMesh(nullptr);
		M_ActivePreviewStatus = EConstructionPreviewMode::Construct_None;
		// Reset rotation.
		PreviewMesh->SetWorldRotation(FRotator::ZeroRotator);
	}
	if (GetIsValidPlacementPanel())
	{
		M_PlacementPanel->HidePanel();
	}
	if (GetIsValidExpansionRadiusHelper())
	{
		M_ExpansionRadiusHelper->SetRadiusVisibility(false);
	}
	M_SocketToSnapTo = nullptr;
	if (bIsPlacedSuccessfully)
	{
		M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::Placement);
	}
}


bool ACPPConstructionPreview::IsSlopeValid(const FVector& Location)
{
	if (not EnsureIsValidPreviewMesh() || not EnsureIsValidPreviewStaticMesh())
	{
		return false;
	}
	TArray<FVector> TraceStartPoints;
	TArray<FName> SocketNames = {"FL", "FR", "RL", "RR"};
	bool bSocketsFound = true;

	// Check for sockets and add their locations to the trace points
	for (const FName& SocketName : SocketNames)
	{
		if (PreviewMesh->DoesSocketExist(SocketName))
		{
			TraceStartPoints.Add(PreviewMesh->GetSocketLocation(SocketName) + FVector(0.0f, 0.0f,
				DeveloperSettings::GamePlay::Construction::AddedHeightToTraceSlopeCheckPoint));
		}
		else
		{
			bSocketsFound = false;
			break;
		}
	}

	// The sockets are not found, we fall back to the box extend of the preview mesh.
	if (not bSocketsFound)
	{
		TraceStartPoints.Empty();
		FVector BoxExtent = PreviewMesh->GetStaticMesh()->GetBounds().GetBox().GetExtent();
		// Already adds pivot
		AddBoxExtentToTracePoints(TraceStartPoints, Location, BoxExtent);
	}
	else
	{
		// Add pivot location as the first trace point
		TraceStartPoints.Insert(Location + FVector(0.0f, 0.0f, 100.0f), 0);
	}

	bool bAllPointsValid = true;
	float SlopeAngle = 0;
	constexpr float EndHeightDifference = 2 *
		DeveloperSettings::GamePlay::Construction::AddedHeightToTraceSlopeCheckPoint;
	FCollisionQueryParams SlopeParams(SCENE_QUERY_STAT(ConstructionSlope), false);
	const int32 PlacingPlayer = FRTSPlayerStates::GetLocalPlayer(this);
	for (const FVector& StartPoint : TraceStartPoints)
	{
		FHitResult Hit;
		// Adjust height for added z above the original point.
		FVector EndPoint = StartPoint - FVector(0.0f, 0.0f, EndHeightDifference);

		// Trace through harvesters to the actual slope, keeping buildings and other obstacles intact.
		bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, StartPoint, EndPoint, ECC_Visibility, SlopeParams);
		while (bHit && ConstructionPlacement::IsPlayerHarvester(Hit.GetActor(), PlacingPlayer))
		{
			SlopeParams.AddIgnoredActor(Hit.GetActor());
			bHit = GetWorld()->LineTraceSingleByChannel(Hit, StartPoint, EndPoint, ECC_Visibility, SlopeParams);
		}
		if (bHit)
		{
			SlopeAngle = FMath::RadiansToDegrees(acosf(FVector::DotProduct(Hit.Normal, FVector::UpVector)));
			if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString(
					"Hit angle at (" + StartPoint.ToString() + "): " + FString::SanitizeFloat(SlopeAngle),
					FColor::Red);
			}

			if (SlopeAngle > DeveloperSettings::GamePlay::Construction::DegreesAllowedOnHill)
			{
				bAllPointsValid = false;
				M_SlopeAngle = SlopeAngle;
			}
		}
		else
		{
			// If any trace doesn't hit, consider it invalid
			if constexpr (DeveloperSettings::Debugging::GConstruction_Preview_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString("No hit at trace point: " + StartPoint.ToString(), FColor::Red);
			}
			bAllPointsValid = false;
		}
	}

	if (bAllPointsValid)
	{
		// All valid; take the last slope as the comparison.
		M_SlopeAngle = SlopeAngle;
	}

	return bAllPointsValid;
}

void ACPPConstructionPreview::AddBoxExtentToTracePoints(
	TArray<FVector>& OutTracePoints,
	const FVector& Location,
	const FVector& BoxExtent) const
{
	constexpr float Height = DeveloperSettings::GamePlay::Construction::AddedHeightToTraceSlopeCheckPoint;
	// Add pivot location
	OutTracePoints.Add(Location + FVector(0.0f, 0.0f, Height));
	// Add the box extend points
	OutTracePoints.Add(Location + FVector(BoxExtent.X, BoxExtent.Y, Height));
	OutTracePoints.Add(Location + FVector(-BoxExtent.X, BoxExtent.Y, Height));
	OutTracePoints.Add(Location + FVector(BoxExtent.X, -BoxExtent.Y, Height));
	OutTracePoints.Add(Location + FVector(-BoxExtent.X, -BoxExtent.Y, Height));
}


void ACPPConstructionPreview::InitializeDynamicMaterialPool(UMaterialInstance* BaseMaterial)
{
	if (IsValid(BaseMaterial))
	{
		for (int i = 0; i < DeveloperSettings::GamePlay::Construction::MaxNumberMaterialsOnPreviewMesh; ++i)
		{
			UMaterialInstanceDynamic* DynMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
			M_DynamicMaterialPool.Add(DynMaterial);
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"BaseMaterial is null in InitializeDynamicMaterialPool in CPPConstructionPreview.cpp"
			"\n Actor: " + GetName());
	}
}

void ACPPConstructionPreview::UpdatePreviewMaterial(bool bIsValidLocation)
{
	for (UMaterialInstanceDynamic* DynMaterial : M_DynamicMaterialPool)
	{
		if (DynMaterial)
		{
			DynMaterial->SetScalarParameterValue(FName("PlacementOkay"), bIsValidLocation);
		}
	}
}

void ACPPConstructionPreview::RotatePreviewClockwise() const
{
	if (not EnsureIsValidPreviewMesh() || not GetHasActivePreview() || not GetIsRotationAllowed())
	{
		return;
	}
	const float DeltaYaw = GetRotationDegrees();
	M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::RotateClockWise);
	FRotator CurrentRotation = PreviewMesh->GetComponentRotation();
	CurrentRotation.Yaw += DeltaYaw;
	PreviewMesh->SetWorldRotation(CurrentRotation);
}

void ACPPConstructionPreview::RotatePreviewCounterclockwise() const
{
	if (not EnsureIsValidPreviewMesh() || not GetHasActivePreview() || not GetIsRotationAllowed())
	{
		return;
	}
	const float DeltaYaw = GetRotationDegrees();
	M_PreviewSounds.PlayConstructionSound(this, EConstructionPreviewSoundType::RotateCounterClockWise);
	FRotator CurrentRotation = PreviewMesh->GetComponentRotation();
	CurrentRotation.Yaw -= DeltaYaw;
	PreviewMesh->SetWorldRotation(CurrentRotation);
}

FRotator ACPPConstructionPreview::GetPreviewRotation() const
{
	if (not EnsureIsValidPreviewMesh())
	{
		return FRotator();
	}
	return PreviewMesh->GetComponentToWorld().Rotator();
}

bool ACPPConstructionPreview::GetIsValidPlayerController() const
{
	if (IsValid(PlayerController))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"PlayerController",
		"GetIsValidPlayerController",
		this
	);

	return false;
}

bool ACPPConstructionPreview::EnsureIsValidPreviewMesh() const
{
	if (not IsValid(PreviewMesh))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "PreviewMesh",
		                                             "ACPPConstructionPreview::EnsureIsValidPreviewMesh");
		return false;
	}
	return true;
}

bool ACPPConstructionPreview::EnsureIsValidPreviewStaticMesh() const
{
	if (not EnsureIsValidPreviewMesh())
	{
		return false;
	}

	if (not IsValid(PreviewMesh->GetStaticMesh()))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"PreviewMesh->StaticMesh",
			"EnsureIsValidPreviewStaticMesh",
			this
		);
		return false;
	}

	return true;
}

void ACPPConstructionPreview::UpdateOverlayGridOverlaps()
{
	// Stale squares from the last tick must never pass the build radius check.
	M_FootprintSquareCenters.Reset();
	if (not EnsureIsValidGridOverlay() || not EnsureIsValidPreviewMesh())
	{
		return;
	}

	// Decide which footprinting method to use:
	//  - Field defense: the tiles under the mesh's own top-down silhouette at its yaw, so the green squares match
	//    the pit or bunker exactly, whatever its pivot offset or shape.
	//  - Nomadic preview: always use mesh projection (existing behaviour)
	//  - Otherwise: if the bxp rules have a non-zero footprint, use a GRID-ALIGNED rectangle
	//    so the tile count is invariant under rotation; else, project the mesh.
	TArray<int32> FootprintIndices;
	const FBuildingFootprint Footprint = GetActiveGridFootprint();
	if (M_ActivePreviewStatus == EConstructionPreviewMode::Construct_FieldDefense)
	{
		FPreviewToGridHelpers::ComputeGridIndicesUnderMeshSilhouette(
			M_GridOverlay, PreviewMesh,
			DeveloperSettings::GamePlay::Construction::FieldDefense::MinFootprintTileCoverage, FootprintIndices);
	}
	else if (Footprint.IsSet())
	{
		// Grid-aligned: ignore the preview yaw and take a fixed block centered at the snapped location.
		// This keeps the footprint constant (e.g., 3×3) for any rotation.
		FPreviewToGridHelpers::ComputeGridIndicesForFootprint_GridAligned(
			/*Grid*/ M_GridOverlay,
			         /*CenterWorld*/ GetActorLocation(), // preview actor is snapped to grid already
			         /*FootprintX*/ Footprint.SizeX,
			         /*FootprintY*/ Footprint.SizeY,
			         /*Out*/ FootprintIndices);
	}
	else
	{
		// No explicit footprint → fall back to oriented mesh projection.
		FPreviewToGridHelpers::ComputeGridIndicesUnderPreview(
			M_GridOverlay, PreviewMesh, FootprintIndices);
	}

	if (M_ActivePreviewStatus == EConstructionPreviewMode::Construct_FieldDefense)
	{
		UpdateFieldDefenseFootprintArea(FootprintIndices);
	}
	UpdateFootprintSquareCenters(FootprintIndices);

	// Apply and test overlaps.
	M_GridOverlay->SetConstructionPreviewSquares(FootprintIndices);
	M_GridOverlay->UpdateOverlaps_ForAllTiles();
}

void ACPPConstructionPreview::UpdateFootprintSquareCenters(const TArray<int32>& FootprintIndices)
{
	M_FootprintSquareCenters.Reset(FootprintIndices.Num());
	for (const int32 TileIndex : FootprintIndices)
	{
		FTransform TileTransform;
		if (M_GridOverlay->GetInstanceWorldTransform(TileIndex, TileTransform))
		{
			M_FootprintSquareCenters.Add(FVector2D(TileTransform.GetLocation()));
		}
	}
}

float ACPPConstructionPreview::GetRotationDegrees() const
{
	float DeltaYaw = 0;
	switch (M_ActivePreviewStatus)
	{
	case EConstructionPreviewMode::Construct_None:
	case EConstructionPreviewMode::Construct_NomadicPreview:
		DeltaYaw = 90.f;
		break;
	case EConstructionPreviewMode::Construct_BxpFree:
	case EConstructionPreviewMode::Construct_BxpSocket:
	case EConstructionPreviewMode::Construct_BxpOrigin:
	case EConstructionPreviewMode::Construct_FieldDefense:
		DeltaYaw = RotationDegrees;
		break;
	case EConstructionPreviewMode::Construct_FieldConstruction:
		DeltaYaw = FieldConstructionData.DeltaDegreeOnPreviewRotation;
	}
	return DeltaYaw;
}

bool ACPPConstructionPreview::GetIsValidPlacementPanel() const
{
	if (IsValid(M_PlacementPanel))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlacementPanel", "GetIsValidPlacementPanel", this);
	return false;
}

void ACPPConstructionPreview::CreatePlacementPanel()
{
	if (IsValid(M_PlacementPanel) || not GetIsValidPlayerController())
	{
		return;
	}
	M_PlacementPanel = CreateWidget<UW_PlacementPanel>(PlayerController, UW_PlacementPanel::StaticClass());
	if (not IsValid(M_PlacementPanel))
	{
		RTSFunctionLibrary::ReportError("Could not create the placement panel."
			"\n at function ACPPConstructionPreview::CreatePlacementPanel");
	}
}

void ACPPConstructionPreview::RefreshRotateKeyTexts()
{
	static const TCHAR* const RotateActionPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Player/Input/Actions/Construction/IA_RotateLeft.IA_RotateLeft"),
		TEXT("/Game/RTS_Survival/Blueprints/Player/Input/Actions/Construction/IA_RotateRight.IA_RotateRight")
	};
	// IMC_RTSDefault binds comma and period, the keys printed ", <" and ". >". A comma or full stop is a dot on a
	// key cap, so those two show as < and >, which also read as turning left and right. Also used when the
	// mappings cannot be read.
	static const TCHAR* const DefaultRotateKeys[] = {TEXT("<"), TEXT(">")};
	const auto GetKeyCapText = [](const FKey& Key) -> FText
	{
		if (Key == EKeys::Comma || Key == EKeys::Period)
		{
			return FText::FromString(Key == EKeys::Comma ? DefaultRotateKeys[0] : DefaultRotateKeys[1]);
		}
		return Key.GetDisplayName(/*bLongDisplayName=*/ false);
	};
	const ULocalPlayer* const LocalPlayer = GetIsValidPlayerController() ? PlayerController->GetLocalPlayer() : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* const InputSubsystem = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;
	M_RotateKeyTexts.Reset();
	for (int32 ActionIndex = 0; ActionIndex < static_cast<int32>(UE_ARRAY_COUNT(RotateActionPaths)); ++ActionIndex)
	{
		const UInputAction* const RotateAction = IsValid(InputSubsystem)
			? LoadObject<UInputAction>(nullptr, RotateActionPaths[ActionIndex])
			: nullptr;
		const TArray<FKey> BoundKeys = IsValid(RotateAction)
			? InputSubsystem->QueryKeysMappedToAction(RotateAction)
			: TArray<FKey>();
		M_RotateKeyTexts.Add(BoundKeys.IsEmpty()
			                     ? FText::FromString(DefaultRotateKeys[ActionIndex])
			                     : GetKeyCapText(BoundKeys[0]));
	}
}

void ACPPConstructionPreview::UpdatePlacementPanel(const float DeltaTime) const
{
	if (not GetHasActivePreview() || not GetIsValidPlacementPanel())
	{
		return;
	}
	// Every tick, not only when the preview starts: another placement mode cancelled after this preview started
	// (a trench, a wire line) hides the shared panel. ShowPanel does nothing while it already shows.
	M_PlacementPanel->ShowPanel();
	M_PlacementPanel->SetContent(MakePlacementPanelContent());
	// World bounds of the rotated preview and its front arrow; the panel docks beside their screen rectangle.
	M_PlacementPanel->UpdateDocking(GetPreviewBoundsWithFrontArrow(), DeltaTime);
}

FBox ACPPConstructionPreview::GetPreviewBoundsWithFrontArrow() const
{
	const bool bHasPreviewMesh = IsValid(PreviewMesh) && IsValid(PreviewMesh->GetStaticMesh());
	if (not bHasPreviewMesh)
	{
		return FBox(ForceInit);
	}
	FBox Bounds = PreviewMesh->Bounds.GetBox();
	M_NomadicBuildingMarkers.AddShownMarkerBounds(Bounds);
	// By mode, not by visibility: the aim arrow hides the front arrow while aiming and the panel should not jump.
	if (not IsValid(M_FrontArrowRoot) || not GetDoesActivePreviewShowFrontArrow())
	{
		return Bounds;
	}
	// The arrow runs from its root (the tail) along the preview's forward axis; hold its tail and tip.
	const FVector ArrowTail = M_FrontArrowRoot->GetComponentLocation();
	Bounds += ArrowTail;
	Bounds += ArrowTail + M_FrontArrowRoot->GetForwardVector() * ConstructionPreviewFrontArrow::TotalLength;
	return Bounds;
}

void ACPPConstructionPreview::CreateFrontArrowComponents()
{
	if (not IsValid(PreviewMesh))
	{
		return;
	}
	M_FrontArrowRoot = CreateDefaultSubobject<USceneComponent>(TEXT("FrontArrowRoot"));
	M_FrontArrowShaft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontArrowShaft"));
	M_FrontArrowHead = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrontArrowHead"));
	if (not IsValid(M_FrontArrowRoot) || not IsValid(M_FrontArrowShaft) || not IsValid(M_FrontArrowHead))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "FrontArrow",
		                                             "ACPPConstructionPreview::CreateFrontArrowComponents");
		return;
	}
	// Attached to the preview mesh so it turns with every rotate key press.
	M_FrontArrowRoot->SetupAttachment(PreviewMesh);
	M_FrontArrowRoot->SetVisibility(false, /*bPropagateToChildren=*/true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ShaftMesh(ConstructionPreviewFrontArrow::ShaftMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> HeadMesh(ConstructionPreviewFrontArrow::HeadMeshPath);
	const TArray<TPair<UStaticMeshComponent*, UStaticMesh*>> ArrowShapes = {
		{M_FrontArrowShaft.Get(), ShaftMesh.Object},
		{M_FrontArrowHead.Get(), HeadMesh.Object}
	};
	for (const TPair<UStaticMeshComponent*, UStaticMesh*>& ArrowShape : ArrowShapes)
	{
		ConstructionPreviewArrowShapes::SetupArrowShapeComponent(ArrowShape.Key, M_FrontArrowRoot, ArrowShape.Value);
	}
}

void ACPPConstructionPreview::CreateNomadicBuildingMarkerAssets()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ColorMaterial(
		ConstructionPreviewBuildingMarkers::ColorMaterialPath);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> TextMaterial(
		ConstructionPreviewBuildingMarkers::TextMaterialPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(ConstructionPreviewFrontArrow::ShaftMeshPath);
	M_NomadicBuildingMarkers.SetAssets(ColorMaterial.Object, TextMaterial.Object, CubeMesh.Object);
	M_ExistingDropOffMarkers.SetAssets(ColorMaterial.Object, TextMaterial.Object, CubeMesh.Object);
	M_QueueMarker.SetAssets(ColorMaterial.Object, TextMaterial.Object, CubeMesh.Object);
	CreateQueueDots();
}

void ACPPConstructionPreview::RefreshExistingDropOffMarkers()
{
	M_DropOffRefreshRemaining = ConstructionPreviewBuildingMarkers::SiteRefreshInterval;
	if (not EnsureIsValidPreviewMesh())
	{
		return;
	}
	FNomadicPreviewAttachments Sites;
	TArray<double> Heights;
	for (TActorIterator<ANomadicVehicle> It(GetWorld()); It; ++It)
	{
		FTransform Site;
		if (not It->TryGetDropOffSiteTransform(Site)
			|| not RTSPlayerOneUI::AlliedCommandTarget(this, FRTSPlayers::GetOwningPlayerOfActor(*It)))
		{
			continue;
		}
		FNomadicPreviewAttachments Local;
		FNomadicPreviewAttachments::AddBuildingMarkers(**It, Local);
		const float Yaw = Site.Rotator().Yaw;
		for (FNomadicPreviewDropOffArea Area : Local.DropOffAreas)
		{
			Area.Center = FVector2D(Site.GetLocation()) + Area.Center.GetRotated(Yaw);
			Area.Yaw += Yaw;
			Sites.DropOffAreas.Add(Area);
			Heights.Add(Site.GetLocation().Z);
		}
	}
	M_ExistingDropOffMarkers.Show(*this, *PreviewMesh, Sites);
	M_ExistingDropOffMarkers.AnchorToWorld(Heights);
	M_ExistingDropOffMarkers.FollowGround(
		[this](const FVector2D& Location, const float Height, FVector& Ground)
		{
			return TraceFieldDefenseGroundSample(Location, Height, Ground);
		});
}

void ACPPConstructionPreview::UpdateNomadicBuildingMarkers()
{
	if (not GetIsValidPlayerController())
	{
		return;
	}
	const APlayerCameraManager* const CameraManager = PlayerController->PlayerCameraManager.Get();
	if (not IsValid(CameraManager))
	{
		return;
	}
	M_ExistingDropOffMarkers.FaceLabelsToCamera(CameraManager->GetCameraRotation());
	M_NomadicBuildingMarkers.FaceLabelsToCamera(CameraManager->GetCameraRotation());
	M_NomadicBuildingMarkers.FollowGround(
		[this](const FVector2D& GroundLocation2D, const float PlacementHeight, FVector& OutGroundPoint)
		{
			return TraceFieldDefenseGroundSample(GroundLocation2D, PlacementHeight, OutGroundPoint);
		});
}

void ACPPConstructionPreview::CreateAimArrowComponents()
{
	if (not IsValid(PreviewMesh))
	{
		return;
	}
	M_AimArrowRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AimArrowRoot"));
	M_AimArrowShaft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimArrowShaft"));
	M_AimArrowHead = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimArrowHead"));
	if (not IsValid(M_AimArrowRoot) || not IsValid(M_AimArrowShaft) || not IsValid(M_AimArrowHead))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "AimArrow",
		                                             "ACPPConstructionPreview::CreateAimArrowComponents");
		return;
	}
	M_AimArrowRoot->SetupAttachment(PreviewMesh);
	// Placed in world space every tick: it points at the cursor, not along the preview's snapped facing.
	M_AimArrowRoot->SetUsingAbsoluteLocation(true);
	M_AimArrowRoot->SetUsingAbsoluteRotation(true);
	M_AimArrowRoot->SetUsingAbsoluteScale(true);
	M_AimArrowRoot->SetVisibility(false, /*bPropagateToChildren=*/true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ShaftMesh(ConstructionPreviewFrontArrow::ShaftMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> HeadMesh(ConstructionPreviewFrontArrow::HeadMeshPath);
	ConstructionPreviewArrowShapes::SetupArrowShapeComponent(M_AimArrowShaft, M_AimArrowRoot, ShaftMesh.Object);
	ConstructionPreviewArrowShapes::SetupArrowShapeComponent(M_AimArrowHead, M_AimArrowRoot, HeadMesh.Object);
}

bool ACPPConstructionPreview::GetIsValidAimArrow() const
{
	if (IsValid(M_AimArrowRoot) && IsValid(M_AimArrowShaft) && IsValid(M_AimArrowHead))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_AimArrowRoot/Shaft/Head",
		"GetIsValidAimArrow",
		this
	);
	return false;
}

void ACPPConstructionPreview::UpdateAimArrowTowardsCursor(const FVector& LiveCursorLocation)
{
	using namespace ConstructionPreviewAimArrow;
	if (not GetIsValidAimArrow())
	{
		return;
	}
	const FVector PreviewOrigin = GetActorLocation();
	const float GroundDistanceToCursor = FVector2D::Distance(FVector2D(PreviewOrigin), FVector2D(LiveCursorLocation));
	// Inside the dead zone the cursor does not turn the preview, so there is nothing to point at.
	if (GroundDistanceToCursor < ConstructionPreviewRotateClick::CursorDeadZoneRadius)
	{
		SetAimArrowVisible(false);
		return;
	}
	const float ArrowHeight = GetAimArrowWorldHeight();
	const FVector ArrowTail(PreviewOrigin.X, PreviewOrigin.Y, ArrowHeight);
	const FVector ArrowTip = GetCursorPointAtHeight(LiveCursorLocation, ArrowHeight);
	const float ArrowLength = FVector::Dist(ArrowTail, ArrowTip);
	if (ArrowLength < HeadLength + MinShaftLength)
	{
		SetAimArrowVisible(false);
		return;
	}
	M_AimArrowRoot->SetWorldLocationAndRotation(ArrowTail, (ArrowTip - ArrowTail).Rotation());
	ConstructionPreviewArrowShapes::FFlatArrowSize ArrowSize;
	ArrowSize.ShaftLength = ArrowLength - HeadLength;
	ArrowSize.ShaftWidth = ShaftWidth;
	ArrowSize.HeadLength = HeadLength;
	ArrowSize.HeadWidth = HeadWidth;
	ArrowSize.Thickness = Thickness;
	ConstructionPreviewArrowShapes::LayOutFlatArrow(M_AimArrowShaft, M_AimArrowHead, ArrowSize);
	// The preview's own hologram material, so the arrow turns green or red with the building. Set once, not per tick.
	const bool bHasHologramMaterial = M_DynamicMaterialPool.IsValidIndex(0) && IsValid(M_DynamicMaterialPool[0]);
	if (bHasHologramMaterial && M_AimArrowShaft->GetMaterial(0) != M_DynamicMaterialPool[0])
	{
		M_AimArrowShaft->SetMaterial(0, M_DynamicMaterialPool[0]);
		M_AimArrowHead->SetMaterial(0, M_DynamicMaterialPool[0]);
	}
	SetAimArrowVisible(true);
}

float ACPPConstructionPreview::GetAimArrowWorldHeight() const
{
	const float PreviewTopHeight = IsValid(PreviewMesh) && IsValid(PreviewMesh->GetStaticMesh())
		                               ? PreviewMesh->Bounds.GetBox().Max.Z
		                               : GetActorLocation().Z;
	return PreviewTopHeight + ConstructionPreviewAimArrow::ClearanceAboveRoof;
}

FVector ACPPConstructionPreview::GetCursorPointAtHeight(const FVector& LiveCursorLocation, const float Height) const
{
	const FVector FallbackPoint(LiveCursorLocation.X, LiveCursorLocation.Y, Height);
	const APlayerCameraManager* const CameraManager = GetIsValidPlayerController()
		                                                  ? PlayerController->PlayerCameraManager.Get()
		                                                  : nullptr;
	if (not IsValid(CameraManager))
	{
		return FallbackPoint;
	}
	// The cursor's ground point and the camera lie on one view ray; where that ray crosses the arrow's height is
	// under the mouse on screen, even though the arrow floats above the building's roof.
	const FVector CameraLocation = CameraManager->GetCameraLocation();
	const float CameraHeightAboveCursor = CameraLocation.Z - LiveCursorLocation.Z;
	const float ArrowHeightAboveCursor = Height - LiveCursorLocation.Z;
	if (CameraLocation.Z - Height < ConstructionPreviewAimArrow::MinCameraHeightAboveArrow
		|| ArrowHeightAboveCursor <= 0.f)
	{
		return FallbackPoint;
	}
	const float RayFraction = ArrowHeightAboveCursor / CameraHeightAboveCursor;
	return LiveCursorLocation + (CameraLocation - LiveCursorLocation) * RayFraction;
}

void ACPPConstructionPreview::SetAimArrowVisible(const bool bVisible) const
{
	if (not GetIsValidAimArrow())
	{
		return;
	}
	M_AimArrowRoot->SetVisibility(bVisible, /*bPropagateToChildren=*/true);
	// While the aim arrow shows the facing, the front arrow would only clutter the same direction.
	if (GetDoesActivePreviewShowFrontArrow() && GetIsValidFrontArrow())
	{
		M_FrontArrowRoot->SetVisibility(not bVisible, /*bPropagateToChildren=*/true);
	}
}

bool ACPPConstructionPreview::GetIsValidFrontArrow() const
{
	if (IsValid(M_FrontArrowRoot) && IsValid(M_FrontArrowShaft) && IsValid(M_FrontArrowHead))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_FrontArrowRoot/Shaft/Head",
		"GetIsValidFrontArrow",
		this
	);
	return false;
}

bool ACPPConstructionPreview::GetDoesActivePreviewShowFrontArrow() const
{
	// Snapped expansions take their facing from the host building; the player cannot turn them.
	return M_ActivePreviewStatus == EConstructionPreviewMode::Construct_BxpFree
		|| M_ActivePreviewStatus == EConstructionPreviewMode::Construct_FieldDefense;
}

void ACPPConstructionPreview::ShowFrontArrowForActivePreview() const
{
	if (not GetIsValidFrontArrow())
	{
		return;
	}
	const UStaticMesh* const PreviewStaticMesh = IsValid(PreviewMesh) ? PreviewMesh->GetStaticMesh() : nullptr;
	if (not GetDoesActivePreviewShowFrontArrow() || not IsValid(PreviewStaticMesh))
	{
		HideFrontArrow();
		return;
	}
	// Mesh space: the preview pivot stands on the ground under the cursor, +X is the expansion's front.
	const FBox LocalMeshBounds = PreviewStaticMesh->GetBoundingBox();
	const FVector ArrowTailLocation(
		LocalMeshBounds.Max.X + ConstructionPreviewFrontArrow::GapPastFrontEdge,
		LocalMeshBounds.GetCenter().Y,
		ConstructionPreviewFrontArrow::HeightAboveGround);
	M_FrontArrowRoot->SetRelativeLocationAndRotation(ArrowTailLocation, FRotator::ZeroRotator);
	LayOutFrontArrowShapes();
	// The preview's own hologram material, so the arrow turns green or red with the expansion.
	if (M_DynamicMaterialPool.IsValidIndex(0) && IsValid(M_DynamicMaterialPool[0]))
	{
		M_FrontArrowShaft->SetMaterial(0, M_DynamicMaterialPool[0]);
		M_FrontArrowHead->SetMaterial(0, M_DynamicMaterialPool[0]);
	}
	M_FrontArrowRoot->SetVisibility(true, /*bPropagateToChildren=*/true);
}

void ACPPConstructionPreview::LayOutFrontArrowShapes() const
{
	using namespace ConstructionPreviewFrontArrow;
	ConstructionPreviewArrowShapes::FFlatArrowSize ArrowSize;
	ArrowSize.ShaftLength = ShaftLength;
	ArrowSize.ShaftWidth = ShaftWidth;
	ArrowSize.HeadLength = HeadLength;
	ArrowSize.HeadWidth = HeadWidth;
	ArrowSize.Thickness = Thickness;
	ConstructionPreviewArrowShapes::LayOutFlatArrow(M_FrontArrowShaft, M_FrontArrowHead, ArrowSize);
}

void ACPPConstructionPreview::HideFrontArrow() const
{
	if (not GetIsValidFrontArrow())
	{
		return;
	}
	M_FrontArrowRoot->SetVisibility(false, /*bPropagateToChildren=*/true);
}

FPlacementPanelContent ACPPConstructionPreview::MakePlacementPanelContent() const
{
	FPlacementPanelContent Content;
	Content.Title = GetPlacementPanelTitle();
	Content.Status = M_PlacementIssue == EConstructionPlacementIssue::None
		                 ? EPlacementPanelStatus::Ready
		                 : EPlacementPanelStatus::Blocked;
	Content.StatusText = GetPlacementIssueText();
	AddPlacementPanelStats(Content.Stats);
	const bool bIsChoosingRotation = GetIsChoosingPlacementRotation();
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "PrimaryKey", "LMB")},
		bIsChoosingRotation
			? NSLOCTEXT("PlacementPanel", "ConfirmAction", "Confirm")
			: NSLOCTEXT("PlacementPanel", "PlaceAction", "Place")});
	if (bIsChoosingRotation)
	{
		Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "MouseKey", "Mouse")},
			NSLOCTEXT("PlacementPanel", "AimAction", "Aim front")});
	}
	// While aiming, a right click only takes back the first click; the next one cancels.
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "SecondaryKey", "RMB")},
		bIsChoosingRotation
			? NSLOCTEXT("PlacementPanel", "BackAction", "Move spot")
			: NSLOCTEXT("PlacementPanel", "CancelAction", "Cancel")});
	if (GetIsRotationAllowed())
	{
		Content.KeyHints.Add({M_RotateKeyTexts, NSLOCTEXT("PlacementPanel", "RotateAction", "Rotate")});
	}
	return Content;
}

FText ACPPConstructionPreview::GetPlacementPanelTitle() const
{
	switch (M_ActivePreviewStatus)
	{
	case EConstructionPreviewMode::Construct_None:
		return FText::GetEmpty();
	case EConstructionPreviewMode::Construct_NomadicPreview:
		return NSLOCTEXT("PlacementPanel", "NomadicTitle", "DEPLOY BUILDING");
	case EConstructionPreviewMode::Construct_BxpFree:
		return NSLOCTEXT("PlacementPanel", "BxpFreeTitle", "PLACE EXPANSION");
	case EConstructionPreviewMode::Construct_BxpSocket:
		return NSLOCTEXT("PlacementPanel", "BxpSocketTitle", "ATTACH EXPANSION");
	case EConstructionPreviewMode::Construct_BxpOrigin:
		return NSLOCTEXT("PlacementPanel", "BxpOriginTitle", "BUILD EXPANSION");
	case EConstructionPreviewMode::Construct_FieldConstruction:
		return NSLOCTEXT("PlacementPanel", "FieldConstructionTitle", "FIELD CONSTRUCTION");
	case EConstructionPreviewMode::Construct_FieldDefense:
		return NSLOCTEXT("PlacementPanel", "FieldDefenseTitle", "PLAN FIELD DEFENSE");
	}
	return FText::GetEmpty();
}

FText ACPPConstructionPreview::GetPlacementIssueText() const
{
	switch (M_PlacementIssue)
	{
	case EConstructionPlacementIssue::None:
		return GetIsChoosingPlacementRotation()
			       ? NSLOCTEXT("PlacementPanel", "ReadyToConfirm", "Aim with the mouse, click to confirm")
			       : NSLOCTEXT("PlacementPanel", "Ready", "Ready to place");
	case EConstructionPlacementIssue::NoGroundUnderCursor:
		return NSLOCTEXT("PlacementPanel", "NoGround", "Point at open ground");
	case EConstructionPlacementIssue::NoBuildRadius:
		return NSLOCTEXT("PlacementPanel", "NoBuildRadius", "No build radius: deploy your HQ first");
	case EConstructionPlacementIssue::OutsideBuildRadius:
		return NSLOCTEXT("PlacementPanel", "OutsideBuildRadius", "Outside the build radius");
	case EConstructionPlacementIssue::Blocked:
		return GetIsFootprintOnRails()
			       ? NSLOCTEXT("PlacementPanel", "OnRails", "Rails are in the way")
			       : NSLOCTEXT("PlacementPanel", "Blocked", "Something is in the way");
	case EConstructionPlacementIssue::TooSteep:
		return NSLOCTEXT("PlacementPanel", "TooSteep", "Ground too steep");
	case EConstructionPlacementIssue::NoAttachPoint:
		return NSLOCTEXT("PlacementPanel", "NoAttachPoint", "No free spot on the building");
	case EConstructionPlacementIssue::RefusedByBuilder:
		return M_BuilderRefusal;
	}
	return FText::GetEmpty();
}

void ACPPConstructionPreview::AddPlacementPanelStats(TArray<FPlacementPanelStatRow>& OutStats) const
{
	constexpr float CentimetresPerMetre = 100.f;
	constexpr int32 FullCircleDegrees = 360;
	if (GetIsRotationAllowed() && IsValid(PreviewMesh))
	{
		const int32 YawDegrees = FMath::RoundToInt(FRotator::ClampAxis(PreviewMesh->GetComponentRotation().Yaw))
			% FullCircleDegrees;
		OutStats.Add({NSLOCTEXT("PlacementPanel", "RotationLabel", "Rotation"),
			FText::FromString(FString::Printf(TEXT("%d°"), YawDegrees)), false});
	}
	if (GetDoesActivePreviewCheckIncline())
	{
		using DeveloperSettings::GamePlay::Construction::DegreesAllowedOnHill;
		OutStats.Add({NSLOCTEXT("PlacementPanel", "InclineLabel", "Incline"),
			FText::FromString(FString::Printf(TEXT("%.1f° / %.0f°"), M_SlopeAngle, DegreesAllowedOnHill)),
			M_PlacementIssue == EConstructionPlacementIssue::TooSteep});
	}
	const bool bShowsBuildRadius = M_BuildRadii.Num() > 0
		&& M_ActivePreviewStatus != EConstructionPreviewMode::Construct_BxpSocket
		&& M_ActivePreviewStatus != EConstructionPreviewMode::Construct_BxpOrigin;
	if (not bShowsBuildRadius)
	{
		return;
	}
	const float DistanceMetres = M_DistanceToClosestRadius / CentimetresPerMetre;
	const float RadiusMetres = M_MaXDistanceToClosestRadius / CentimetresPerMetre;
	const bool bIsOutside = M_PlacementIssue == EConstructionPlacementIssue::OutsideBuildRadius;
	const FString RadiusValue = bIsOutside
		                            ? FString::Printf(TEXT("%.0f m outside"), DistanceMetres - RadiusMetres)
		                            : FString::Printf(TEXT("%.0f / %.0f m"), DistanceMetres, RadiusMetres);
	OutStats.Add({NSLOCTEXT("PlacementPanel", "BuildRadiusLabel", "Build radius"),
		FText::FromString(RadiusValue), bIsOutside});
}

bool ACPPConstructionPreview::GetDoesActivePreviewCheckIncline() const
{
	return M_ActivePreviewStatus == EConstructionPreviewMode::Construct_NomadicPreview
		|| M_ActivePreviewStatus == EConstructionPreviewMode::Construct_BxpFree
		|| M_ActivePreviewStatus == EConstructionPreviewMode::Construct_FieldDefense;
}

EConstructionPlacementIssue ACPPConstructionPreview::GetPlacementIssue(
	const bool bIsWithinBuildRadii,
	const bool bIsOverlapping,
	const bool bHasValidIncline) const
{
	if (not bIsWithinBuildRadii)
	{
		const bool bHasNoRadiusAtAll = bM_NeedWithinBuildRadius && M_BuildRadii.Num() == 0;
		return bHasNoRadiusAtAll
			       ? EConstructionPlacementIssue::NoBuildRadius
			       : EConstructionPlacementIssue::OutsideBuildRadius;
	}
	if (bIsOverlapping)
	{
		return EConstructionPlacementIssue::Blocked;
	}
	if (not bHasValidIncline)
	{
		return EConstructionPlacementIssue::TooSteep;
	}
	return EConstructionPlacementIssue::None;
}

void ACPPConstructionPreview::UpdateSocketMarkerVisibility() const
{
	const bool bIsSnappedToSocket = M_ActivePreviewStatus == EConstructionPreviewMode::Construct_BxpSocket
		&& IsValid(M_SocketToSnapTo);
	const FName SnappedSocketName = bIsSnappedToSocket ? M_SocketToSnapTo->SocketName : NAME_None;
	for (UWidgetComponent* const SocketMarker : SocketWidgetComponents)
	{
		UUserWidget* const MarkerWidget = IsValid(SocketMarker) ? SocketMarker->GetUserWidgetObject() : nullptr;
		if (not IsValid(MarkerWidget))
		{
			continue;
		}
		const bool bIsUnderPreview = bIsSnappedToSocket && SocketMarker->GetAttachSocketName() == SnappedSocketName;
		// Markers never take clicks: the placement click lands on the world under them.
		const ESlateVisibility WantedVisibility = bIsUnderPreview
			                                          ? ESlateVisibility::Collapsed
			                                          : ESlateVisibility::HitTestInvisible;
		if (MarkerWidget->GetVisibility() != WantedVisibility)
		{
			MarkerWidget->SetVisibility(WantedVisibility);
		}
	}
}
