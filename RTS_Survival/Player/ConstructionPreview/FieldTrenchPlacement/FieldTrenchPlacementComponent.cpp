// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "Algo/Reverse.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorSubsystem.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrackMask.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"

namespace FieldTrenchPlacementPrivate
{
	// The local player; trenches are only laid out by the player.
	constexpr int32 PlayerOwnedTeam = 1;
	// Shortening a plan to the buildable part of it rarely takes more than two tries (cut at the bad piece, then
	// once more when the end cap lands on the same bad ground); the rest is headroom for winding drags.
	constexpr int32 MaximumShortenAttempts = 8;
	// Lengths are summed from floats; the shortened plan must still have room for the pieces it keeps.
	constexpr float LengthTolerance = 1.0f;
	// A short trench turns to the mouse once the mouse is this far from the start; closer, a shaking hand would
	// spin it round.
	constexpr float MinimumShortTrenchAimCm = 25.0f;
	// Near the end of a trench both its end and its side are in reach; the side has to be this much nearer.
	constexpr float SideJoinHandicapCm = 25.0f;
	// A side join turns to the other side of the trench once the mouse is this far across its middle.
	constexpr float SideFlipDistanceCm = 100.0f;
	// A junction that suits the drag better may lie this far along the trench from the one that was clicked.
	constexpr float StartJunctionSlideCm = 125.0f;
	// The point a junction is turned towards lies at least this far out, so it is never on the other side.
	constexpr float MinimumOutOfTrenchCm = 10.0f;
	// From the camera's forward to screen right.
	constexpr float ScreenRightYawOffsetDegrees = 90.0f;
	// The engine's sphere mesh is this wide at scale 1.
	constexpr float MarkerMeshDiameter = 100.0f;
	// Drawn over the translucent trench ghosts.
	constexpr int32 MarkerSortPriority = 10;
	const FName MarkerColorParameter(TEXT("Color"));
	const TCHAR* const DefaultAnchorMarkerMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const DefaultAnchorMarkerMaterial =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/M_PreviewMarkerColor.M_PreviewMarkerColor");

	FVector2D GetYawDirection(const float YawDegrees)
	{
		const float YawRadians = FMath::DegreesToRadians(YawDegrees);
		return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	}
}

TOptional<FFieldTrenchOpenPort> FFieldTrenchJoinTarget::GetPort() const
{
	if (const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get(); IsValid(AnchorComponent))
	{
		return AnchorComponent->GetAnchorPort(Anchor.AnchorIndex);
	}
	return Side.IsSet() ? Side.Plan.BranchPort : TOptional<FFieldTrenchOpenPort>();
}

FVector FFieldTrenchJoinTarget::GetLocationOr(const FVector& Fallback) const
{
	if (const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get(); IsValid(AnchorComponent))
	{
		return AnchorComponent->GetAnchorLocation(Anchor.AnchorIndex);
	}
	return Side.IsSet() ? FVector(Side.Plan.BranchPort.Location, Side.Height) : Fallback;
}

UFieldTrenchPlacementComponent::UFieldTrenchPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// The C++ class has the trench collision and the construction preview ghost; a Blueprint may be set instead.
	TrenchClass = ARTSFieldTrench::StaticClass();
	static ConstructorHelpers::FObjectFinder<UStaticMesh> EngineSphere(
		FieldTrenchPlacementPrivate::DefaultAnchorMarkerMesh);
	if (EngineSphere.Succeeded())
	{
		AnchorMarkerMesh = EngineSphere.Object;
	}
	AnchorMarkerMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(FieldTrenchPlacementPrivate::DefaultAnchorMarkerMaterial));
}

void UFieldTrenchPlacementComponent::StartPlacement(
	UTrainerComponent* Trainer,
	const TMap<ERTSResourceType, int32>& CostPerPiece,
	const TArray<URadiusComp*>& BuildRadii)
{
	CancelPlacement();
	M_Trainer = Trainer;
	M_CostPerPiece = CostPerPiece;
	M_BuildRadii.Reset();
	for (URadiusComp* BuildRadius : BuildRadii)
	{
		M_BuildRadii.Add(BuildRadius);
	}
	M_Phase = EFieldTrenchPlacementPhase::Hovering;
	SetComponentTickEnabled(true);
	// Shown at once, not only from the next tick.
	UpdateHover();
	UpdatePlacementPanel(0.f);
}

#include "RTS_Survival/Game/Net/Orders/RTSOrderTrenchInput.inl"

bool UFieldTrenchPlacementComponent::GetIsDrawing() const
{
	return M_Phase == EFieldTrenchPlacementPhase::Drawing && IsValid(M_PreviewTrench);
}

void UFieldTrenchPlacementComponent::CancelPlacement()
{
	if (IsValid(M_PreviewTrench))
	{
		M_PreviewTrench->Destroy();
	}
	M_PreviewTrench = nullptr;
	ResetPlacement();
}

void UFieldTrenchPlacementComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsPlacing())
	{
		SetComponentTickEnabled(false);
		return;
	}
	const UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
	{
		// The HQ died or packed up while the player was laying the trench out.
		if (ACPPController* PlayerController = GetPlayerController())
		{
			PlayerController->StopFieldTrenchPlacement();
		}
		else
		{
			CancelPlacement();
		}
		return;
	}
	if (M_Phase == EFieldTrenchPlacementPhase::Hovering)
	{
		UpdateHover();
	}
	else if (GetIsDrawing())
	{
		UpdateDrawing();
	}
	UpdatePlacementPanel(DeltaTime);
}

void UFieldTrenchPlacementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_AnchorMarkerHost))
	{
		M_AnchorMarkerHost->Destroy();
	}
	M_AnchorMarkerHost = nullptr;
	M_AnchorMarkerComponents.Reset();
	M_ShownAnchorMarkers.Reset();
	DestroyJunctionPreview(M_JunctionPreview);
	DestroyJunctionPreview(M_EndJunctionPreview);
	DropCrossingLegs();
	M_WaitingPaths.Reset();
	FRTSOrderFeedback::Notice.Remove(M_OrderReceiptHandle);
	M_OrderReceiptHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

ACPPController* UFieldTrenchPlacementComponent::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

bool UFieldTrenchPlacementComponent::TryGetCursorGround(FVector& OutGround) const
{
#if RTS_WITH_MAP_TESTS
	if (M_MapTestCursorOverride.IsSet())
	{
		OutGround = M_MapTestCursorOverride.GetValue();
		return true;
	}
#endif
	const ACPPController* PlayerController = GetPlayerController();
	if (not IsValid(PlayerController))
	{
		return false;
	}
	bool bIsValidCursor = false;
	OutGround = PlayerController->GetCursorWorldPosition(DeveloperSettings::UIUX::SightDistanceMouse, bIsValidCursor);
	return bIsValidCursor;
}

bool UFieldTrenchPlacementComponent::GetIsWithinBuildRadii(const FVector& Location) const
{
	for (const TWeakObjectPtr<URadiusComp>& BuildRadius : M_BuildRadii)
	{
		const URadiusComp* RadiusComp = BuildRadius.Get();
		// Barriers may go further out than buildings so they fit in front of them; the zone shows this larger radius.
		if (IsValid(RadiusComp) && IsValid(RadiusComp->GetOwner()) &&
			FBuildRadiusPlacementRules::GetIsBarrierLocationInRadius(Location,
			                                                         RadiusComp->GetOwner()->GetActorLocation(),
			                                                         RadiusComp->GetRadius()))
		{
			return true;
		}
	}
	return false;
}

bool UFieldTrenchPlacementComponent::EnsurePreviewTrench(const FVector& SpawnLocation)
{
	if (IsValid(M_PreviewTrench))
	{
		return true;
	}
	M_PreviewTrench = SpawnGhostTrench(SpawnLocation);
	return IsValid(M_PreviewTrench);
}

ARTSFieldTrench* UFieldTrenchPlacementComponent::SpawnGhostTrench(const FVector& SpawnLocation) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	UClass* SpawnClass = TrenchClass.LoadSynchronous();
	if (not IsValid(SpawnClass))
	{
		SpawnClass = ARTSFieldTrench::StaticClass();
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSFieldTrench* GhostTrench = World->SpawnActor<ARTSFieldTrench>(
		SpawnClass, FTransform(SpawnLocation), SpawnParameters);
	if (not IsValid(GhostTrench))
	{
		return nullptr;
	}
	// The player's HQ trench is always the German one, whatever kit a Blueprint set as TrenchClass carries; set
	// before any piece exists, so every piece is made from the German meshes. The Soviet AI lays its own trenches.
	GhostTrench->SetKit(EFieldTrenchKit::German);
	return GhostTrench;
}

bool UFieldTrenchPlacementComponent::BeginDrawing(const FVector& ClickedLocation, ACPPController& PlayerController)
{
	const FVector2D Clicked(ClickedLocation);
	const FFieldTrenchJoinTarget StartJoin = FindJoinNear(Clicked, Clicked, FFieldTrenchJoinTarget());
	const FVector StartLocation = StartJoin.GetLocationOr(ClickedLocation);
	if (GetHasRadiiConstraint() && not GetIsWithinBuildRadii(StartLocation))
	{
		PlayerController.DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	if (not EnsurePreviewTrench(StartLocation))
	{
		return true;
	}
	// The pieces are laid in world space; the plan is laid again below, after the actor moved to the start.
	M_PreviewTrench->SetActorLocation(StartLocation);
	M_DragPath = {FVector2D(StartLocation)};
	DropCrossingLegs();
	M_LastPlanPath.Reset();
	M_StartJoin = StartJoin;
	M_ClickedJunctionCentre = StartJoin.Side.Plan.Centre;
	M_EndJoin.Reset();
	M_LastPlanJoin.Reset();
	M_LastPlanEndJoin.Reset();
	M_LinkSearch = FFieldTrenchLinkSearch();
	M_StartHeight = StartLocation.Z;
	M_PlannedPieces.Reset();
	M_Phase = EFieldTrenchPlacementPhase::Drawing;
	// The short trench the hover showed stays up instead of vanishing for a frame.
	UpdateDrawing();
	return false;
}

void UFieldTrenchPlacementComponent::UpdateHover()
{
	FVector CursorGround;
	if (not TryGetCursorGround(CursorGround))
	{
		return;
	}
	// Exactly what a click here would start: on the anchor or trench side the click snaps to, or at the mouse.
	const FVector2D Cursor(CursorGround);
	M_StartJoin = FindJoinNear(Cursor, Cursor, FFieldTrenchJoinTarget());
	const FVector StartLocation = M_StartJoin.GetLocationOr(CursorGround);
	if (not EnsurePreviewTrench(StartLocation))
	{
		return;
	}
	M_StartHeight = StartLocation.Z;
	M_ShortTrenchDirection = GetScreenRightDirection();
	ShowPlan({FVector2D(StartLocation)}, M_StartJoin, FFieldTrenchJoinTarget(), false);
	UpdateAnchorMarkers();
}

void UFieldTrenchPlacementComponent::UpdateDrawing()
{
	RefreshCrossings();
	FVector CursorGround;
	const bool bHasCursor = TryGetCursorGround(CursorGround);
	if (bHasCursor)
	{
		UndoCrossings(FVector2D(CursorGround));
	}
	TArray<FVector2D> PlanPath = M_DragPath;
	if (bHasCursor)
	{
		const FVector2D Cursor(CursorGround);
		if (FVector2D::Distance(M_DragPath.Last(), Cursor) >= PathPointSpacing)
		{
			M_DragPath.Add(Cursor);
			PlanPath = M_DragPath;
		}
		else if (not Cursor.Equals(PlanPath.Last()))
		{
			// Between recorded steps the trench still reaches to the mouse. A doubled point would stall the planner.
			PlanPath.Add(Cursor);
		}
	}
	UpdateStartJoin(PlanPath.Last());
	while (TryCrossTrench(PlanPath))
	{
	}
	const FFieldTrenchJoinTarget NearJoin = FindJoinNear(
		PlanPath.Last(), GetDragOrigin(PlanPath), M_EndJoin, M_StartJoin);
	if (M_StartJoin.IsSet())
	{
		M_EndJoin = FindReachableEndJoin(PlanPath, NearJoin);
		ShowPlan(MoveTemp(PlanPath), M_StartJoin, M_EndJoin, false);
		UpdateAnchorMarkers();
		return;
	}
	M_EndJoin = NearJoin;
	// A trench is planned from its join out, so it fits the port exactly; joined at the end, it is planned
	// from there back to the first click.
	ShowPlan(MoveTemp(PlanPath), M_EndJoin, FFieldTrenchJoinTarget(), M_EndJoin.IsSet());
	UpdateAnchorMarkers();
}

void UFieldTrenchPlacementComponent::UpdateStartJoin(const FVector2D& Cursor)
{
	using namespace FieldTrenchPlacementPrivate;
	if (not M_CrossingLegs.IsEmpty())
	{
		// The far side of a crossing stays where it is; RefreshCrossings makes it again.
		return;
	}
	if (M_StartJoin.Anchor.IsSet() && not GetIsAnchorFree(M_StartJoin.Anchor))
	{
		// Its owner went while the trench was laid out; the trench starts with a cap where it was.
		M_StartJoin.Reset();
	}
	const ARTSFieldTrench* JoinedTrench = M_StartJoin.Side.JoinedTrench.Get();
	if (M_StartJoin.Side.Plan.GetJunction() == nullptr)
	{
		return;
	}
	if (not IsValid(JoinedTrench))
	{
		M_StartJoin.Reset();
		return;
	}
	// Made again every time: the drag says which junction suits, and pieces of that trench may have been dug or sold
	// since the click.
	const FFieldTrenchSideJoinPlan ShownPlan = M_StartJoin.Side.Plan;
	const FFieldTrenchSideJoin SuitingJoin = JoinedTrench->FindSideJoin(
		M_ClickedJunctionCentre, GetStartHeadingPoint(ShownPlan, Cursor), StartJunctionSlideCm);
	M_StartJoin.Side = SuitingJoin.IsSet()
		? SuitingJoin
		: JoinedTrench->FindSideJoinAtBranchPort(ShownPlan.BranchPort.Location);
}

FVector2D UFieldTrenchPlacementComponent::GetStartHeadingPoint(
	const FFieldTrenchSideJoinPlan& ShownPlan,
	const FVector2D& Cursor) const
{
	using namespace FieldTrenchPlacementPrivate;
	const bool bIsOnOtherSide =
		FVector2D::DotProduct(Cursor - M_ClickedJunctionCentre, ShownPlan.OutOfTrench) <= -SideFlipDistanceCm;
	const FVector2D OutOfTrench = ShownPlan.OutOfTrench * (bIsOnOtherSide ? -1.0f : 1.0f);
	// Once the drag has left the trench it stays as it is, however the trench winds on.
	const FVector2D* LeavingPoint = M_DragPath.FindByPredicate([this, &OutOfTrench](const FVector2D& PathPoint)
	{
		return FVector2D::Distance(PathPoint, M_ClickedJunctionCentre) >= AnchorReleaseRadius &&
			FVector2D::DotProduct(PathPoint - M_ClickedJunctionCentre, OutOfTrench) > 0.0f;
	});
	const FVector2D HeadingPoint = LeavingPoint != nullptr ? *LeavingPoint : Cursor;
	const float OutCm = FVector2D::DotProduct(HeadingPoint - M_ClickedJunctionCentre, OutOfTrench);
	return HeadingPoint + OutOfTrench * FMath::Max(MinimumOutOfTrenchCm - OutCm, 0.0f);
}

FVector2D UFieldTrenchPlacementComponent::GetDragOrigin(const TArray<FVector2D>& PlanPath) const
{
	// Not the last bit of the drag, which may have crossed the middle of the trench already.
	for (int32 PathIndex = PlanPath.Num() - 1; PathIndex >= 0; --PathIndex)
	{
		if (FVector2D::Distance(PlanPath[PathIndex], PlanPath.Last()) >= AnchorReleaseRadius)
		{
			return PlanPath[PathIndex];
		}
	}
	return PlanPath.IsEmpty() ? FVector2D::ZeroVector : PlanPath[0];
}

void UFieldTrenchPlacementComponent::ShowJunction(
	const FFieldTrenchSideJoin& SideJoin,
	const bool bIsPlanValid,
	TObjectPtr<ARTSFieldTrench>& InOutPreview) const
{
	const FFieldTrenchPiecePlacement* Junction = SideJoin.Plan.GetJunction();
	if (not SideJoin.IsSet() || Junction == nullptr)
	{
		DestroyJunctionPreview(InOutPreview);
		return;
	}
	if (not IsValid(InOutPreview))
	{
		InOutPreview = SpawnGhostTrench(Junction->Location);
	}
	if (not IsValid(InOutPreview))
	{
		return;
	}
	// First: the junction is laid onto the ground under the trench it goes into, not onto its walls.
	InOutPreview->SetStartSideJoin(SideJoin);
	InOutPreview->SetPlannedPieces({*Junction});
	InOutPreview->SetPlanIsValid(bIsPlanValid);
}

void UFieldTrenchPlacementComponent::DestroyJunctionPreview(TObjectPtr<ARTSFieldTrench>& InOutPreview)
{
	if (IsValid(InOutPreview))
	{
		InOutPreview->Destroy();
	}
	InOutPreview = nullptr;
}

void UFieldTrenchPlacementComponent::ShowPlan(
	TArray<FVector2D> PlanPath,
	const FFieldTrenchJoinTarget& PlanJoin,
	const FFieldTrenchJoinTarget& EndJoin,
	const bool bIsJoinedAtEnd)
{
	if (PlanPath.IsEmpty() || not IsValid(M_PreviewTrench))
	{
		return;
	}
	FFieldTrenchPlanOptions Options;
	StartPathOnJoin(PlanPath, Options, PlanJoin, bIsJoinedAtEnd);
	if (EndJoin.IsSet())
	{
		EndPathOnJoin(PlanPath, Options, EndJoin);
	}
	else
	{
		ExtendToMinimumShownLength(PlanPath, Options);
	}
	if (PlanPath == M_LastPlanPath && PlanJoin == M_LastPlanJoin && EndJoin == M_LastPlanEndJoin)
	{
		return;
	}
	M_LastPlanPath = PlanPath;
	M_LastPlanJoin = PlanJoin;
	M_LastPlanEndJoin = EndJoin;
	SetPreviewJoins(PlanJoin, EndJoin);
	M_PlannedPieces = PlanBuildableTrench(PlanPath, Options);
	ShowJunction(PlanJoin.Side, not M_PlannedPieces.IsEmpty(), M_JunctionPreview);
	ShowJunction(EndJoin.Side, not M_PlannedPieces.IsEmpty(), M_EndJunctionPreview);
	if (not M_PlannedPieces.IsEmpty())
	{
		M_PreviewTrench->SetPlannedPieces(M_PlannedPieces);
		M_PreviewTrench->SetPlanIsValid(true);
		return;
	}
	// Nothing of it can be built: the whole plan is shown in red, so the player sees why.
	TArray<FFieldTrenchPiecePlacement> UnbuildablePlan = FieldTrenchLayout::PlanAlongPath(
		PlanPath, GetLengthLeftCm(), Options);
	for (FFieldTrenchPiecePlacement& Piece : UnbuildablePlan)
	{
		Piece.Location.Z = M_StartHeight;
	}
	M_PreviewTrench->SetPlannedPieces(UnbuildablePlan);
	M_PreviewTrench->SetPlanIsValid(false);
}

void UFieldTrenchPlacementComponent::StartPathOnJoin(
	TArray<FVector2D>& InOutPlanPath,
	FFieldTrenchPlanOptions& InOutOptions,
	const FFieldTrenchJoinTarget& PlanJoin,
	const bool bIsJoinedAtEnd) const
{
	const TOptional<FFieldTrenchOpenPort> JoinPort = PlanJoin.GetPort();
	if (not JoinPort.IsSet())
	{
		return;
	}
	InOutOptions.StartPort = JoinPort;
	if (bIsJoinedAtEnd)
	{
		Algo::Reverse(InOutPlanPath);
	}
	const FVector2D AnchorLocation = InOutOptions.StartPort->Location;
	InOutPlanPath[0] = AnchorLocation;
	// The mouse over the anchor's owner, behind the anchor, would turn the trench back into it.
	const FVector2D AnchorOut = FieldTrenchPlacementPrivate::GetYawDirection(InOutOptions.StartPort->Yaw);
	for (int32 PathIndex = InOutPlanPath.Num() - 1; PathIndex >= 1; --PathIndex)
	{
		const FVector2D FromAnchor = InOutPlanPath[PathIndex] - AnchorLocation;
		if (FromAnchor.Size() <= AnchorReleaseRadius && FVector2D::DotProduct(FromAnchor, AnchorOut) < 0.0f)
		{
			InOutPlanPath.RemoveAt(PathIndex);
		}
	}
	// The drag by the anchor is where the player hunted for the snap; followed as drawn, the trench folds back
	// on itself there. It comes out of the anchor in one curve instead and meets the drag further on.
	FieldTrenchLayout::LeadPathOutOfPort(InOutOptions.StartPort.GetValue(), AnchorReleaseRadius, InOutPlanPath);
}

void UFieldTrenchPlacementComponent::ExtendToMinimumShownLength(
	TArray<FVector2D>& InOutPlanPath,
	const FFieldTrenchPlanOptions& Options)
{
	using namespace FieldTrenchPlacementPrivate;
	if (InOutPlanPath.IsEmpty())
	{
		return;
	}
	const FVector2D Start = InOutPlanPath[0];
	float FarthestDistance = 0.0f;
	for (const FVector2D& Point : InOutPlanPath)
	{
		FarthestDistance = FMath::Max(FarthestDistance, FVector2D::Distance(Start, Point));
	}
	if (FarthestDistance >= MinimumShownLength)
	{
		return;
	}
	const FVector2D TowardsMouse = InOutPlanPath.Last() - Start;
	FVector2D Direction = M_ShortTrenchDirection;
	if (TowardsMouse.Size() >= MinimumShortTrenchAimCm)
	{
		Direction = TowardsMouse.GetSafeNormal();
		M_ShortTrenchDirection = Direction;
	}
	else if (Options.StartPort.IsSet())
	{
		// On an anchor the trench leaves the way the anchor points.
		Direction = GetYawDirection(Options.StartPort->Yaw);
	}
	InOutPlanPath = {Start, Start + Direction * MinimumShownLength};
}

FVector2D UFieldTrenchPlacementComponent::GetScreenRightDirection() const
{
	const ACPPController* PlayerController = GetPlayerController();
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return M_ShortTrenchDirection;
	}
	const float CameraYaw = PlayerController->PlayerCameraManager->GetCameraRotation().Yaw;
	return FieldTrenchPlacementPrivate::GetYawDirection(
		CameraYaw + FieldTrenchPlacementPrivate::ScreenRightYawOffsetDegrees);
}

FFieldTrenchJoinTarget UFieldTrenchPlacementComponent::FindJoinNear(
	const FVector2D& Location,
	const FVector2D& TowardsLocation,
	const FFieldTrenchJoinTarget& CurrentJoin,
	const FFieldTrenchJoinTarget& OtherJoin) const
{
	FFieldTrenchJoinTarget Join;
	Join.Anchor = FindAnchorNear(Location, CurrentJoin.Anchor, OtherJoin.Anchor);
	FFieldTrenchSideJoin Side = FindSideJoinNear(
		Location, TowardsLocation, CurrentJoin.Side.IsSet() ? SideJoinReleaseRadius : SideJoinSnapRadius,
		OtherJoin.Side);
	if (not Side.IsSet())
	{
		return Join;
	}
	const UFieldTrenchAnchorComponent* AnchorComponent = Join.Anchor.Get();
	const bool bIsAnchorNearer = IsValid(AnchorComponent) &&
		FVector2D::Distance(Location, AnchorComponent->GetAnchorPort(Join.Anchor.AnchorIndex).Location) <=
		FVector2D::Distance(Location, Side.Plan.Centre) + FieldTrenchPlacementPrivate::SideJoinHandicapCm;
	if (not bIsAnchorNearer)
	{
		Join.Anchor.Reset();
		Join.Side = MoveTemp(Side);
	}
	return Join;
}

FFieldTrenchSideJoin UFieldTrenchPlacementComponent::FindSideJoinNear(
	const FVector2D& Location,
	const FVector2D& TowardsLocation,
	const float MaximumDistance,
	const FFieldTrenchSideJoin& OtherJoin) const
{
	FFieldTrenchSideJoin Nearest;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Nearest;
	}
	const int32 LocalPlayer = FRTSPlayerStates::GetLocalPlayer(this);
	const TArray<FFieldTrenchSideJoin> EarlierJoins = GetSideJoinsBefore(OtherJoin);
	float NearestDistance = MaximumDistance;
	// The ghosts have no owner, so the trench being laid out never joins itself.
	for (TActorIterator<ARTSFieldTrench> Trench(World); Trench; ++Trench)
	{
		if (Trench->GetOwningPlayer() != LocalPlayer)
		{
			continue;
		}
		FFieldTrenchSideJoin SideJoin = Trench->FindSideJoin(Location, TowardsLocation, NearestDistance, EarlierJoins);
		if (SideJoin.IsSet())
		{
			NearestDistance = FVector2D::Distance(Location, SideJoin.Plan.Centre);
			Nearest = MoveTemp(SideJoin);
		}
	}
	return Nearest;
}

FFieldTrenchAnchorHandle UFieldTrenchPlacementComponent::FindAnchorNear(
	const FVector2D& Location,
	const FFieldTrenchAnchorHandle& CurrentAnchor,
	const FFieldTrenchAnchorHandle& OtherAnchor) const
{
	using namespace FieldTrenchPlacementPrivate;
	if (const UFieldTrenchAnchorComponent* CurrentComponent = CurrentAnchor.Get(); GetIsAnchorFree(CurrentAnchor) &&
		FVector2D::Distance(Location, CurrentComponent->GetAnchorPort(CurrentAnchor.AnchorIndex).Location) <=
		AnchorReleaseRadius)
	{
		return CurrentAnchor;
	}
	const UWorld* World = GetWorld();
	const UFieldTrenchAnchorSubsystem* AnchorSubsystem = IsValid(World)
		? World->GetSubsystem<UFieldTrenchAnchorSubsystem>()
		: nullptr;
	if (not IsValid(AnchorSubsystem))
	{
		return FFieldTrenchAnchorHandle();
	}
	const FFieldTrenchAnchorHandle Nearest = AnchorSubsystem->FindFreeAnchorNear(
		Location, AnchorSnapRadius, FRTSPlayerStates::GetLocalPlayer(this), OtherAnchor);
	return GetIsAnchorOfLeg(Nearest) ? FFieldTrenchAnchorHandle() : Nearest;
}

bool UFieldTrenchPlacementComponent::GetIsAnchorFree(const FFieldTrenchAnchorHandle& Anchor)
{
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	return IsValid(AnchorComponent) && AnchorComponent->GetIsAnchorFree(Anchor.AnchorIndex);
}

void UFieldTrenchPlacementComponent::AddJoinedMarker(
	const FFieldTrenchJoinTarget& Join,
	TArray<FFieldTrenchAnchorMarker>& OutMarkers) const
{
	if (GetIsAnchorFree(Join.Anchor))
	{
		OutMarkers.Add(MakeAnchorMarker(Join.GetLocationOr(FVector::ZeroVector), true));
	}
	else if (Join.Side.IsSet())
	{
		// Over the middle of the junction, so it is seen which trench opens.
		OutMarkers.Add(MakeAnchorMarker(FVector(Join.Side.Plan.Centre, Join.Side.Height), true));
	}
}

void UFieldTrenchPlacementComponent::UpdateAnchorMarkers()
{
	TArray<FFieldTrenchAnchorMarker> Markers;
	AddJoinedMarker(M_LastPlanJoin, Markers);
	AddJoinedMarker(M_LastPlanEndJoin, Markers);
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		// The crossing itself is marked by the part behind it.
		AddJoinedMarker(Leg.StartJoin, Markers);
	}
	const UWorld* World = GetWorld();
	const UFieldTrenchAnchorSubsystem* AnchorSubsystem = IsValid(World)
		? World->GetSubsystem<UFieldTrenchAnchorSubsystem>()
		: nullptr;
	if (not IsValid(AnchorSubsystem))
	{
		ShowAnchorMarkers(Markers);
		return;
	}
	TArray<FFieldTrenchAnchorHandle> FreeAnchors;
	AnchorSubsystem->GetFreeAnchorsOfPlayer(FRTSPlayerStates::GetLocalPlayer(this), FreeAnchors);
	for (const FFieldTrenchAnchorHandle& Anchor : FreeAnchors)
	{
		// The first click is refused outside the build radii, so an anchor there is not offered.
		const FVector AnchorLocation = Anchor.Get()->GetAnchorLocation(Anchor.AnchorIndex);
		const bool bIsBuildable = not GetHasRadiiConstraint() || GetIsWithinBuildRadii(AnchorLocation);
		const bool bIsJoined = Anchor == M_LastPlanJoin.Anchor || Anchor == M_LastPlanEndJoin.Anchor ||
			GetIsAnchorOfLeg(Anchor);
		if (bIsBuildable && not bIsJoined)
		{
			Markers.Add(MakeAnchorMarker(AnchorLocation, false));
		}
	}
	ShowAnchorMarkers(Markers);
}

FFieldTrenchAnchorMarker UFieldTrenchPlacementComponent::MakeAnchorMarker(
	const FVector& GroundLocation,
	const bool bIsJoined) const
{
	FFieldTrenchAnchorMarker Marker;
	Marker.Location = GroundLocation + FVector(0.0f, 0.0f, AnchorMarkerHeight);
	Marker.bIsJoined = bIsJoined;
	return Marker;
}

void UFieldTrenchPlacementComponent::ShowAnchorMarkers(const TArray<FFieldTrenchAnchorMarker>& Markers)
{
	using namespace FieldTrenchPlacementPrivate;
	if (Markers == M_ShownAnchorMarkers)
	{
		return;
	}
	M_ShownAnchorMarkers = Markers;
	for (int32 MarkerIndex = 0; MarkerIndex < Markers.Num(); ++MarkerIndex)
	{
		UStaticMeshComponent* MarkerComponent = GetOrCreateAnchorMarkerComponent(MarkerIndex);
		if (not IsValid(MarkerComponent))
		{
			return;
		}
		const FFieldTrenchAnchorMarker& Marker = Markers[MarkerIndex];
		const float Diameter = Marker.bIsJoined ? JoinedAnchorMarkerDiameter : AnchorMarkerDiameter;
		MarkerComponent->SetWorldLocationAndRotation(Marker.Location, FRotator::ZeroRotator);
		MarkerComponent->SetWorldScale3D(FVector(Diameter / MarkerMeshDiameter));
		MarkerComponent->SetVisibility(true);
	}
	for (int32 MarkerIndex = Markers.Num(); MarkerIndex < M_AnchorMarkerComponents.Num(); ++MarkerIndex)
	{
		if (UStaticMeshComponent* UnusedComponent = M_AnchorMarkerComponents[MarkerIndex]; IsValid(UnusedComponent))
		{
			UnusedComponent->SetVisibility(false);
		}
	}
}

void UFieldTrenchPlacementComponent::HideAnchorMarkers()
{
	ShowAnchorMarkers({});
}

UStaticMeshComponent* UFieldTrenchPlacementComponent::GetOrCreateAnchorMarkerComponent(const int32 MarkerIndex)
{
	if (M_AnchorMarkerComponents.IsValidIndex(MarkerIndex) && IsValid(M_AnchorMarkerComponents[MarkerIndex]))
	{
		return M_AnchorMarkerComponents[MarkerIndex];
	}
	if (not IsValid(AnchorMarkerMesh) || not EnsureAnchorMarkerHost())
	{
		return nullptr;
	}
	UStaticMeshComponent* MarkerComponent = NewObject<UStaticMeshComponent>(M_AnchorMarkerHost);
	MarkerComponent->SetMobility(EComponentMobility::Movable);
	MarkerComponent->SetStaticMesh(AnchorMarkerMesh);
	MarkerComponent->SetMaterial(0, GetAnchorMarkerMaterial());
	// Only seen: nothing traces, overlaps, steers round or is shaded by the sphere.
	MarkerComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MarkerComponent->SetGenerateOverlapEvents(false);
	MarkerComponent->SetCanEverAffectNavigation(false);
	MarkerComponent->SetCastShadow(false);
	MarkerComponent->SetTranslucentSortPriority(FieldTrenchPlacementPrivate::MarkerSortPriority);
	MarkerComponent->SetupAttachment(M_AnchorMarkerHost->GetRootComponent());
	MarkerComponent->RegisterComponent();
	if (M_AnchorMarkerComponents.IsValidIndex(MarkerIndex))
	{
		M_AnchorMarkerComponents[MarkerIndex] = MarkerComponent;
	}
	else
	{
		M_AnchorMarkerComponents.Add(MarkerComponent);
	}
	return MarkerComponent;
}

bool UFieldTrenchPlacementComponent::EnsureAnchorMarkerHost()
{
	if (IsValid(M_AnchorMarkerHost))
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.ObjectFlags |= RF_Transient;
	M_AnchorMarkerHost = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParameters);
	if (not IsValid(M_AnchorMarkerHost))
	{
		return false;
	}
	USceneComponent* HostRoot = NewObject<USceneComponent>(M_AnchorMarkerHost);
	HostRoot->SetMobility(EComponentMobility::Movable);
	M_AnchorMarkerHost->SetRootComponent(HostRoot);
	HostRoot->RegisterComponent();
	return true;
}

UMaterialInterface* UFieldTrenchPlacementComponent::GetAnchorMarkerMaterial()
{
	using namespace FieldTrenchPlacementPrivate;
	if (IsValid(M_AnchorMarkerMaterial))
	{
		return M_AnchorMarkerMaterial;
	}
	UMaterialInterface* BaseMaterial = AnchorMarkerMaterial.LoadSynchronous();
	if (not IsValid(BaseMaterial))
	{
		return nullptr;
	}
	M_AnchorMarkerMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	M_AnchorMarkerMaterial->SetVectorParameterValue(MarkerColorParameter, AnchorMarkerColor);
	return M_AnchorMarkerMaterial;
}

#if RTS_WITH_MAP_TESTS
int32 UFieldTrenchPlacementComponent::MapTest_GetVisibleAnchorMarkerCount() const
{
	int32 VisibleCount = 0;
	for (const UStaticMeshComponent* MarkerComponent : M_AnchorMarkerComponents)
	{
		if (IsValid(MarkerComponent) && MarkerComponent->IsVisible())
		{
			++VisibleCount;
		}
	}
	return VisibleCount;
}
#endif

TArray<FFieldTrenchPiecePlacement> UFieldTrenchPlacementComponent::PlanBuildableTrench(
	const TArray<FVector2D>& DragPath,
	const FFieldTrenchPlanOptions& Options)
{
	using namespace FieldTrenchPlacementPrivate;
	if (Options.EndPort.IsSet())
	{
		// A shorter one would not reach the other end.
		const TArray<FFieldTrenchPiecePlacement> Link = M_PreviewTrench->PlanOnGround(
			DragPath, GetLengthLeftCm(), M_StartHeight, Options);
		return GetArePiecesBuildable(Link) ? Link : TArray<FFieldTrenchPiecePlacement>();
	}
	float MaximumLength = GetLengthLeftCm();
	// Without a start cap the first piece is already trench worth keeping.
	const int32 PiecesBeforeTrench = Options.GetHasStartCap() ? 1 : 0;
	TArray<FFieldTrenchPiecePlacement> Pieces;
	for (int32 Attempt = 0; Attempt < MaximumShortenAttempts; ++Attempt)
	{
		Pieces = M_PreviewTrench->PlanOnGround(DragPath, MaximumLength, M_StartHeight, Options);
		if (Pieces.IsEmpty() || GetArePiecesBuildable(Pieces))
		{
			return Pieces;
		}
		// The trench is laid in the same order again, but ends before the first piece that does not fit.
		const int32 FirstBadPiece = M_PreviewTrench->GetPieces().IndexOfByPredicate(
			[this](const FFieldTrenchPieceRuntime& Piece)
			{
				return not GetIsPieceBuildable(Piece);
			});
		if (FirstBadPiece <= PiecesBeforeTrench)
		{
			Pieces.Reset();
			return Pieces;
		}
		float KeptLength = 0.0f;
		for (int32 PieceIndex = 0; PieceIndex < FirstBadPiece; ++PieceIndex)
		{
			KeptLength += Pieces[PieceIndex].LengthCm;
		}
		const float EndCapLength = FieldTrenchLayout::GetPieceDefinition(EFieldTrenchPiece::End).LengthCm;
		const float ShortenedLength = KeptLength + EndCapLength + LengthTolerance;
		if (ShortenedLength < MaximumLength - LengthTolerance)
		{
			MaximumLength = ShortenedLength;
			continue;
		}
		// No progress: the end cap of the shortened plan sits where the bad piece started, on the same bad ground
		// (past the build radius edge or on a slope), so the same plan came back. Without this every drag across the
		// radius edge planned nothing at all after the last try. The last kept piece goes too, so the cap lands on
		// ground the plan already found good.
		const int32 LastKeptPiece = FirstBadPiece - 1;
		if (LastKeptPiece <= PiecesBeforeTrench)
		{
			Pieces.Reset();
			return Pieces;
		}
		MaximumLength = KeptLength - Pieces[LastKeptPiece].LengthCm + EndCapLength + LengthTolerance;
	}
	Pieces.Reset();
	return Pieces;
}

bool UFieldTrenchPlacementComponent::GetArePiecesBuildable(const TArray<FFieldTrenchPiecePlacement>& Pieces)
{
	// The preview lays the pieces onto the ground, which tells how far each has to lean.
	M_PreviewTrench->SetPlannedPieces(Pieces);
	for (const FFieldTrenchPieceRuntime& Piece : M_PreviewTrench->GetPieces())
	{
		if (not GetIsPieceBuildable(Piece))
		{
			return false;
		}
	}
	return true;
}

bool UFieldTrenchPlacementComponent::GetIsPieceBuildable(const FFieldTrenchPieceRuntime& Piece) const
{
	const bool bIsOutsideRadii =
		GetHasRadiiConstraint() && not GetIsWithinBuildRadii(Piece.GroundTransform.GetLocation());
	return Piece.SlopeDegrees <= MaximumSlope && not bIsOutsideRadii && not FShieldRailTrackMask::GetIsSiteOnTrack(
		GetWorld(), Piece.GroundTransform, FVector2D(FShieldRailTrackMask::TrenchHalfSize));
}

void UFieldTrenchPlacementComponent::ResetPlacement()
{
	M_Trainer.Reset();
	M_BuildRadii.Reset();
	M_CostPerPiece.Reset();
	M_DragPath.Reset();
	M_LastPlanPath.Reset();
	M_PlannedPieces.Reset();
	M_StartJoin.Reset();
	M_EndJoin.Reset();
	M_LastPlanJoin.Reset();
	M_LastPlanEndJoin.Reset();
	M_LinkSearch = FFieldTrenchLinkSearch();
	DestroyJunctionPreview(M_JunctionPreview);
	DestroyJunctionPreview(M_EndJunctionPreview);
	DropCrossingLegs();
	const bool bWasPlacing = M_Phase != EFieldTrenchPlacementPhase::Idle;
	M_Phase = EFieldTrenchPlacementPhase::Idle;
	SetComponentTickEnabled(false);
	HideAnchorMarkers();
	// Only the trench's own panel: an idle reset must not hide the panel of a building preview that is showing.
	if (bWasPlacing)
	{
		HidePlacementPanel();
	}
}

UW_PlacementPanel* UFieldTrenchPlacementComponent::GetPlacementPanel() const
{
	const ACPPController* PlayerController = GetPlayerController();
	const ACPPConstructionPreview* ConstructionPreview = IsValid(PlayerController)
		? PlayerController->CPPConstructionPreviewRef
		: nullptr;
	return IsValid(ConstructionPreview) ? ConstructionPreview->GetPlacementPanel() : nullptr;
}

void UFieldTrenchPlacementComponent::UpdatePlacementPanel(const float DeltaTime) const
{
	UW_PlacementPanel* PlacementPanel = GetPlacementPanel();
	if (not IsValid(PlacementPanel) || not GetIsPlacing())
	{
		return;
	}
	PlacementPanel->ShowPanel();
	PlacementPanel->SetContent(MakePlacementPanelContent());
	// The whole drawn trench, so the panel docks beside it and never over the line being laid.
	constexpr bool bWithNonColliding = true;
	FBox TrenchBox = IsValid(M_PreviewTrench)
		? M_PreviewTrench->GetComponentsBoundingBox(bWithNonColliding)
		: FBox(ForceInit);
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		TrenchBox += Leg.Preview.IsValid() ? Leg.Preview->GetComponentsBoundingBox(bWithNonColliding) : FBox(ForceInit);
	}
	PlacementPanel->UpdateDocking(TrenchBox, DeltaTime);
}

FPlacementPanelContent UFieldTrenchPlacementComponent::MakePlacementPanelContent() const
{
	constexpr float CentimetresPerMetre = 100.f;
	const bool bIsDrawing = M_Phase == EFieldTrenchPlacementPhase::Drawing;
	const bool bCanBuildPlan = not M_PlannedPieces.IsEmpty();
	FPlacementPanelContent Content;
	Content.Title = NSLOCTEXT("PlacementPanel", "TrenchTitle", "DIG FIELD TRENCH");
	Content.Status = not bCanBuildPlan
		                 ? EPlacementPanelStatus::Blocked
		                 : bIsDrawing
		                 ? EPlacementPanelStatus::Ready
		                 : EPlacementPanelStatus::Info;
	Content.StatusText = MakeStatusText();
	const float LengthCm = GetPlannedLengthCm();
	Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchLengthLabel", "Length"),
		FText::FromString(FString::Printf(TEXT("%.1f / %.0f m"), LengthCm / CentimetresPerMetre,
		                                  MaximumTrenchLength / CentimetresPerMetre)), false});
	if (not M_CostPerPiece.IsEmpty())
	{
		Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchCostLabel", "Cost while dug"), MakeCostText(),
			false});
	}
	Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchJoinLabel", "Trench port"),
		MakeJoinText(), false});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "PrimaryKey", "LMB")},
		bIsDrawing
			? NSLOCTEXT("PlacementPanel", "TrenchFinishAction", "Finish")
			: NSLOCTEXT("PlacementPanel", "TrenchStartAction", "Set start")});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "SecondaryKey", "RMB")},
		NSLOCTEXT("PlacementPanel", "CancelAction", "Cancel")});
	return Content;
}

FText UFieldTrenchPlacementComponent::MakeStatusText() const
{
	const bool bIsJoinedToAnchor = M_LastPlanJoin.Anchor.IsSet();
	const bool bIsJoinedToSide = M_LastPlanJoin.Side.IsSet();
	if (M_PlannedPieces.IsEmpty())
	{
		return NSLOCTEXT("PlacementPanel", "TrenchBlocked", "Can't dig here: too steep, on rails or outside the build radius");
	}
	if (M_Phase != EFieldTrenchPlacementPhase::Drawing)
	{
		return bIsJoinedToSide
			? NSLOCTEXT("PlacementPanel", "TrenchStartJunction", "Click to start from the side of this trench")
			: bIsJoinedToAnchor
			? NSLOCTEXT("PlacementPanel", "TrenchStartJoined", "Click to start at the trench port")
			: NSLOCTEXT("PlacementPanel", "TrenchStart", "Click to set the start");
	}
	if (not M_CrossingLegs.IsEmpty())
	{
		return NSLOCTEXT("PlacementPanel", "TrenchFinishCrossing", "Click to finish, crossing the other trench");
	}
	if (M_LastPlanEndJoin.IsSet())
	{
		return NSLOCTEXT("PlacementPanel", "TrenchFinishLink", "Click to finish, joined at both ends");
	}
	if (not M_BlockedCrossings.IsEmpty() && not M_EndJoin.IsSet())
	{
		return NSLOCTEXT("PlacementPanel", "TrenchNoCrossing", "Click to finish; no room to cross the other trench there");
	}
	// Next to its own start the trench is always near the one it comes from.
	const bool bIsAwayFromStart = not M_DragPath.IsEmpty() && not M_LinkSearch.DragPath.IsEmpty() &&
		FVector2D::Distance(M_LinkSearch.DragPath.Last(), M_DragPath[0]) > AnchorReleaseRadius;
	if (M_StartJoin.IsSet() && M_LinkSearch.NearJoin.IsSet() && bIsAwayFromStart)
	{
		return NSLOCTEXT("PlacementPanel", "TrenchLinkOutOfReach", "Click to finish; no room to join at this end too");
	}
	return bIsJoinedToSide
		? NSLOCTEXT("PlacementPanel", "TrenchFinishJunction", "Click to finish, opening the side of the other trench")
		: bIsJoinedToAnchor
		? NSLOCTEXT("PlacementPanel", "TrenchFinishJoined", "Click to finish, joined to the trench port")
		: NSLOCTEXT("PlacementPanel", "TrenchFinish", "Click to finish the trench");
}

FText UFieldTrenchPlacementComponent::MakeJoinText() const
{
	if (not M_CrossingLegs.IsEmpty())
	{
		return MakeJunctionText(EFieldTrenchPiece::Cross);
	}
	if (M_LastPlanEndJoin.IsSet())
	{
		return NSLOCTEXT("PlacementPanel", "TrenchLinked", "Both ends joined");
	}
	if (M_LastPlanJoin.Side.IsSet())
	{
		return MakeJunctionText(M_LastPlanJoin.Side.Plan.GetJunction()->Piece);
	}
	return M_LastPlanJoin.Anchor.IsSet()
		? NSLOCTEXT("PlacementPanel", "TrenchJoined", "Joined")
		: NSLOCTEXT("PlacementPanel", "TrenchNotJoined", "Move near a pit's port or another trench");
}

FText UFieldTrenchPlacementComponent::MakeJunctionText(const EFieldTrenchPiece Junction)
{
	switch (Junction)
	{
	case EFieldTrenchPiece::Cross:
	case EFieldTrenchPiece::Cross_Compact:
		return NSLOCTEXT("PlacementPanel", "TrenchCrossing", "Crossing");
	case EFieldTrenchPiece::Y_45:
	case EFieldTrenchPiece::Y_45_Back:
		return NSLOCTEXT("PlacementPanel", "TrenchYJunction", "Y junction");
	default:
		return NSLOCTEXT("PlacementPanel", "TrenchJunction", "T junction");
	}
}

float UFieldTrenchPlacementComponent::GetPlannedLengthCm() const
{
	float LengthCm = FieldTrenchLayout::GetTotalLengthCm(M_PlannedPieces);
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		LengthCm += FieldTrenchLayout::GetTotalLengthCm(Leg.Pieces);
	}
	return LengthCm;
}

FText UFieldTrenchPlacementComponent::MakeCostText() const
{
	// Every piece, whatever its length, pays the same price when its digging starts.
	int32 PieceCount = M_PlannedPieces.Num();
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		PieceCount += Leg.Pieces.Num();
	}
	TArray<FString> CostParts;
	for (const TPair<ERTSResourceType, int32>& Cost : M_CostPerPiece)
	{
		CostParts.Add(FString::Printf(TEXT("%d %s"), Cost.Value * PieceCount,
		                              *Global_GetResourceTypeDisplayString(Cost.Key)));
	}
	return FText::FromString(FString::Join(CostParts, TEXT(", ")));
}

void UFieldTrenchPlacementComponent::HidePlacementPanel() const
{
	if (UW_PlacementPanel* PlacementPanel = GetPlacementPanel())
	{
		PlacementPanel->HidePanel();
	}
}
