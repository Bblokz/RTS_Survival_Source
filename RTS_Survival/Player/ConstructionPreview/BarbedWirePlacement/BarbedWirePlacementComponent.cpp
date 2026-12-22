// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BarbedWirePlacementComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSHedgehogLine.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"

namespace BarbedWirePlacementPrivate
{
	// The local player; barbed wire lines are only laid out by the player.
	constexpr int32 PlayerOwnedTeam = 1;
	// A short line turns to the mouse once the mouse is this far from the start; closer, a shaking hand would spin it.
	constexpr float MinimumShortLineAimCm = 25.0f;
	// An open end this close to the start of the line is the end the line started on; the end never snaps back to it.
	constexpr float StartEndTolerance = 75.0f;
	// From the camera's forward to screen right.
	constexpr float ScreenRightYawOffsetDegrees = 90.0f;

	float GetPathLength(const TArray<FVector2D>& Path)
	{
		float Length = 0.0f;
		for (int32 PointIndex = 1; PointIndex < Path.Num(); ++PointIndex)
		{
			Length += FVector2D::Distance(Path[PointIndex - 1], Path[PointIndex]);
		}
		return Length;
	}
}

UBarbedWirePlacementComponent::UBarbedWirePlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	LineClass = ARTSBarbedWireLine::StaticClass();
	HedgehogLineClass = ARTSHedgehogLine::StaticClass();
}

void UBarbedWirePlacementComponent::StartPlacement(
	UTrainerComponent* Trainer,
	const TMap<ERTSResourceType, int32>& CostPerPiece,
	const TArray<URadiusComp*>& BuildRadii,
	const EBarrierLineKind LineKind)
{
	CancelPlacement();
	M_LineKind = LineKind;
	M_ActiveLineClass = ResolveLineClass(LineKind);
	M_Trainer = Trainer;
	M_CostPerPiece = CostPerPiece;
	M_BuildRadii.Reset();
	for (URadiusComp* BuildRadius : BuildRadii)
	{
		M_BuildRadii.Add(BuildRadius);
	}
	M_Phase = EBarbedWirePlacementPhase::Hovering;
	SetComponentTickEnabled(true);
	// Shown at once, not only from the next tick.
	UpdateHover();
	UpdatePlacementPanel(0.0f);
}

bool UBarbedWirePlacementComponent::OnPrimaryClick(const FVector& ClickedLocation)
{
	ACPPController* PlayerController = GetPlayerController();
	if (not GetIsPlacing() || not IsValid(PlayerController))
	{
		return true;
	}
	if (M_Phase == EBarbedWirePlacementPhase::Hovering)
	{
		return BeginDrawing(ClickedLocation, *PlayerController);
	}
	if (not IsValid(M_PreviewLine))
	{
		return true;
	}
	UpdateDrawing();
	if (M_PlannedSpans.IsEmpty())
	{
		// Nothing of it lies where the player may build.
		PlayerController->DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	FRTSPlayerCommand StartLineCommand;
	StartLineCommand.Type = ERTSPlayerCommandType::StartBarrierLine;
	if (FRTSPlayers::HasMatchRoles())
	{
		auto* const Producer = M_Trainer.Get();
		if (not IsValid(Producer))
		{
			return false;
		}
		StartLineCommand.SubObject.LocalObjectPointer = Producer;
		StartLineCommand.SubObject.Owner.Actor = Producer->GetOwner();
		StartLineCommand.CustomType = int32(M_LineKind);
		for (const FVector2D& Anchor : M_LastPlanPath)
		{
			StartLineCommand.OrderPath.Emplace(Anchor, M_StartHeight);
		}
		FRTSPlayerCommandResult Pending;
		FRTSPlayerCommandRouter::Submit(*PlayerController, StartLineCommand, Pending);
		return false;
	}
	StartLineCommand.Target.Actor = M_PreviewLine.Get();
	StartLineCommand.OwningPlayer = BarbedWirePlacementPrivate::PlayerOwnedTeam;
	StartLineCommand.ResourceCosts = M_CostPerPiece;
	FRTSPlayerCommandResult StartLineResult;
	FRTSPlayerCommandRouter::Submit(*PlayerController, StartLineCommand, StartLineResult);
	M_LastConfirmedLine = M_PreviewLine;
	// Handed over: the line strings itself from here on and must outlive the placement.
	M_PreviewLine = nullptr;
	ResetPlacement();
	return true;
}

bool UBarbedWirePlacementComponent::GetIsDrawing() const
{
	return M_Phase == EBarbedWirePlacementPhase::Drawing && IsValid(M_PreviewLine);
}

void UBarbedWirePlacementComponent::CancelPlacement()
{
	if (IsValid(M_PreviewLine))
	{
		M_PreviewLine->Destroy();
	}
	M_PreviewLine = nullptr;
	ResetPlacement();
}

void UBarbedWirePlacementComponent::TickComponent(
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
		// The HQ died or packed up while the player was laying the wire out.
		if (ACPPController* PlayerController = GetPlayerController())
		{
			PlayerController->StopBarbedWirePlacement();
		}
		else
		{
			CancelPlacement();
		}
		return;
	}
	if (M_Phase == EBarbedWirePlacementPhase::Hovering)
	{
		UpdateHover();
	}
	else if (GetIsDrawing())
	{
		UpdateDrawing();
	}
	UpdatePlacementPanel(DeltaTime);
}

ACPPController* UBarbedWirePlacementComponent::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

bool UBarbedWirePlacementComponent::TryGetCursorGround(FVector& OutGround) const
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

bool UBarbedWirePlacementComponent::GetIsWithinBuildRadii(const FVector& Location) const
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

float UBarbedWirePlacementComponent::GetPieceLength() const
{
	return IsValid(M_PreviewLine)
		       ? M_PreviewLine->GetPieceLength()
		       : GetActiveLineClass()->GetDefaultObject<ARTSBarbedWireLine>()->GetPieceLength();
}

EBarrierLineClosingFit UBarbedWirePlacementComponent::GetClosingFit() const
{
	return IsValid(M_PreviewLine)
		       ? M_PreviewLine->GetClosingFit()
		       : GetActiveLineClass()->GetDefaultObject<ARTSBarbedWireLine>()->GetClosingFit();
}

TSubclassOf<ARTSBarbedWireLine> UBarbedWirePlacementComponent::ResolveLineClass(const EBarrierLineKind LineKind) const
{
	const bool bIsHedgehogs = LineKind == EBarrierLineKind::Hedgehogs;
	UClass* LoadedClass = bIsHedgehogs ? HedgehogLineClass.LoadSynchronous() : LineClass.LoadSynchronous();
	if (IsValid(LoadedClass))
	{
		return LoadedClass;
	}
	return bIsHedgehogs ? ARTSHedgehogLine::StaticClass() : ARTSBarbedWireLine::StaticClass();
}

TSubclassOf<ARTSBarbedWireLine> UBarbedWirePlacementComponent::GetActiveLineClass() const
{
	return M_ActiveLineClass ? M_ActiveLineClass : TSubclassOf<ARTSBarbedWireLine>(ARTSBarbedWireLine::StaticClass());
}

bool UBarbedWirePlacementComponent::EnsurePreviewLine(const FVector& SpawnLocation)
{
	if (IsValid(M_PreviewLine))
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	UClass* SpawnClass = GetActiveLineClass();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_PreviewLine = World->SpawnActor<ARTSBarbedWireLine>(SpawnClass, FTransform(SpawnLocation), SpawnParameters);
	return IsValid(M_PreviewLine);
}

bool UBarbedWirePlacementComponent::BeginDrawing(const FVector& ClickedLocation, ACPPController& PlayerController)
{
	bool bIsSnapped = false;
	const FVector StartLocation = GetSnappedStart(ClickedLocation, bIsSnapped);
	if (GetHasRadiiConstraint() && not GetIsWithinBuildRadii(StartLocation))
	{
		PlayerController.DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	if (not EnsurePreviewLine(StartLocation))
	{
		return true;
	}
	M_PreviewLine->SetActorLocation(StartLocation);
	M_DragPath = {FVector2D(StartLocation)};
	M_LastPlanPath.Reset();
	M_PlannedSpans.Reset();
	M_EndSnap.Reset();
	bM_IsStartSnapped = bIsSnapped;
	M_StartHeight = StartLocation.Z;
	M_Phase = EBarbedWirePlacementPhase::Drawing;
	// The piece the hover showed stays up instead of vanishing for a frame.
	UpdateDrawing();
	return false;
}

FVector UBarbedWirePlacementComponent::GetSnappedStart(const FVector& Location, bool& bOutIsSnapped) const
{
	FVector OpenEnd;
	bOutIsSnapped = ARTSBarbedWireLine::FindOpenEndNear(
		GetWorld(), FVector2D(Location), SnapRadius, FRTSPlayerStates::GetLocalPlayer(this), M_PreviewLine,
		OpenEnd, GetActiveLineClass());
	return bOutIsSnapped ? OpenEnd : Location;
}

void UBarbedWirePlacementComponent::UpdateHover()
{
	FVector CursorGround;
	if (not TryGetCursorGround(CursorGround))
	{
		return;
	}
	// Exactly what a click here would start: on the open end the click snaps to, or at the mouse.
	const FVector StartLocation = GetSnappedStart(CursorGround, bM_IsStartSnapped);
	if (not EnsurePreviewLine(StartLocation))
	{
		return;
	}
	M_StartHeight = StartLocation.Z;
	M_ShortLineDirection = GetScreenRightDirection();
	ShowPlan({FVector2D(StartLocation)}, false);
}

void UBarbedWirePlacementComponent::UpdateDrawing()
{
	FVector CursorGround;
	TArray<FVector2D> PlanPath = M_DragPath;
	if (TryGetCursorGround(CursorGround))
	{
		const FVector2D Cursor(CursorGround);
		if (FVector2D::Distance(M_DragPath.Last(), Cursor) >= PathPointSpacing)
		{
			M_DragPath.Add(Cursor);
			PlanPath = M_DragPath;
		}
		else if (not Cursor.Equals(PlanPath.Last()))
		{
			// Between recorded steps the line still reaches to the mouse.
			PlanPath.Add(Cursor);
		}
	}
	UpdateEndSnap(PlanPath.Last(), BarbedWirePlacementPrivate::GetPathLength(PlanPath));
	if (M_EndSnap.IsSet())
	{
		// The line closes onto the open end instead of the mouse beside it.
		const FVector2D SnappedEnd(M_EndSnap.GetValue());
		if (PlanPath.Num() > 1)
		{
			PlanPath.Last() = SnappedEnd;
		}
		else
		{
			PlanPath.Add(SnappedEnd);
		}
	}
	ShowPlan(MoveTemp(PlanPath), M_EndSnap.IsSet());
}

void UBarbedWirePlacementComponent::UpdateEndSnap(const FVector2D& PathEnd, const float PathLength)
{
	using namespace BarbedWirePlacementPrivate;
	const FVector2D LineStart = M_DragPath.IsEmpty() ? PathEnd : M_DragPath[0];
	const float Radius = M_EndSnap.IsSet() ? SnapReleaseRadius : SnapRadius;
	// A long line closes a ring on its own start.
	const bool bIsLongEnoughForRing = PathLength >= MinimumPiecesToCloseRing * GetPieceLength();
	if (bIsLongEnoughForRing && FVector2D::Distance(PathEnd, LineStart) <= Radius)
	{
		M_EndSnap = FVector(LineStart, M_StartHeight);
		return;
	}
	FVector OpenEnd;
	const bool bFoundOpenEnd = ARTSBarbedWireLine::FindOpenEndNear(
		GetWorld(), PathEnd, Radius, FRTSPlayerStates::GetLocalPlayer(this), M_PreviewLine, OpenEnd, GetActiveLineClass());
	// The end the line started on is open while the line is only laid out; the line never closes back onto it.
	const bool bIsStartEnd = bFoundOpenEnd && FVector2D::Distance(FVector2D(OpenEnd), LineStart) <= StartEndTolerance;
	if (bFoundOpenEnd && not bIsStartEnd)
	{
		M_EndSnap = OpenEnd;
		return;
	}
	M_EndSnap.Reset();
}

void UBarbedWirePlacementComponent::ShowPlan(TArray<FVector2D> PlanPath, const bool bEndsOnPathEnd)
{
	if (PlanPath.IsEmpty() || not IsValid(M_PreviewLine))
	{
		return;
	}
	if (not bEndsOnPathEnd)
	{
		ExtendToOnePiece(PlanPath);
	}
	if (PlanPath == M_LastPlanPath && bEndsOnPathEnd == bM_LastPlanEndSnapped)
	{
		return;
	}
	M_LastPlanPath = PlanPath;
	bM_LastPlanEndSnapped = bEndsOnPathEnd;
	const TArray<FBarbedWireSpan> Spans = ARTSBarbedWireLine::PlanAlongPath(
		PlanPath, GetPieceLength(), MaximumLineLength, bEndsOnPathEnd, GetClosingFit());
	M_PlannedSpans = KeepBuildablePieces(Spans);
	if (not M_PlannedSpans.IsEmpty())
	{
		M_PreviewLine->SetPlannedPieces(M_PlannedSpans, M_StartHeight);
		M_PreviewLine->SetPlanIsValid(true);
		return;
	}
	// Nothing of it can be built: the whole plan is shown in red, so the player sees why.
	M_PreviewLine->SetPlannedPieces(Spans, M_StartHeight);
	M_PreviewLine->SetPlanIsValid(false);
}

void UBarbedWirePlacementComponent::ExtendToOnePiece(TArray<FVector2D>& InOutPlanPath)
{
	using namespace BarbedWirePlacementPrivate;
	if (InOutPlanPath.IsEmpty())
	{
		return;
	}
	const float PieceLength = GetPieceLength();
	if (GetPathLength(InOutPlanPath) >= PieceLength)
	{
		return;
	}
	const FVector2D Start = InOutPlanPath[0];
	const FVector2D TowardsMouse = InOutPlanPath.Last() - Start;
	if (TowardsMouse.Size() >= MinimumShortLineAimCm)
	{
		M_ShortLineDirection = TowardsMouse.GetSafeNormal();
	}
	InOutPlanPath = {Start, Start + M_ShortLineDirection * PieceLength};
}

FVector2D UBarbedWirePlacementComponent::GetScreenRightDirection() const
{
	const ACPPController* PlayerController = GetPlayerController();
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return M_ShortLineDirection;
	}
	const float CameraYaw = PlayerController->PlayerCameraManager->GetCameraRotation().Yaw;
	const float YawRadians = FMath::DegreesToRadians(
		CameraYaw + BarbedWirePlacementPrivate::ScreenRightYawOffsetDegrees);
	return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
}

TArray<FBarbedWireSpan> UBarbedWirePlacementComponent::KeepBuildablePieces(const TArray<FBarbedWireSpan>& Spans)
{
	// The preview lays the pieces onto the ground, which tells how far each leans and whether it has ground.
	M_PreviewLine->SetPlannedPieces(Spans, M_StartHeight);
	int32 FirstUnbuildablePiece = INDEX_NONE;
	for (int32 PieceIndex = 0; PieceIndex < M_PreviewLine->GetPieceCount(); ++PieceIndex)
	{
		// Solid pieces (hedgehogs) also stop before pieces of their kind they would stand in.
		if (not GetIsPieceBuildable(M_PreviewLine->GetPieces()[PieceIndex]) ||
			M_PreviewLine->GetIsPieceStackedOnOwnKind(PieceIndex))
		{
			FirstUnbuildablePiece = PieceIndex;
			break;
		}
	}
	if (FirstUnbuildablePiece == INDEX_NONE)
	{
		return Spans;
	}
	TArray<FBarbedWireSpan> BuildableSpans;
	for (int32 SpanIndex = 0; SpanIndex < FirstUnbuildablePiece && Spans.IsValidIndex(SpanIndex); ++SpanIndex)
	{
		BuildableSpans.Add(Spans[SpanIndex]);
	}
	return BuildableSpans;
}

bool UBarbedWirePlacementComponent::GetIsPieceBuildable(const FBarbedWirePieceRuntime& Piece) const
{
	if (not Piece.bHasGround || Piece.SlopeDegrees > MaximumSlope)
	{
		return false;
	}
	if (GetHasRadiiConstraint() && not GetIsWithinBuildRadii(Piece.GroundTransform.GetLocation()))
	{
		return false;
	}
	// Last, as the only query: wire is not strung through buildings, pits or walls.
	return not IsValid(M_PreviewLine) || not M_PreviewLine->GetIsPieceOnObstacle(Piece);
}

void UBarbedWirePlacementComponent::ResetPlacement()
{
	M_Trainer.Reset();
	M_BuildRadii.Reset();
	M_CostPerPiece.Reset();
	M_DragPath.Reset();
	M_LastPlanPath.Reset();
	bM_LastPlanEndSnapped = false;
	M_PlannedSpans.Reset();
	M_EndSnap.Reset();
	bM_IsStartSnapped = false;
	M_Phase = EBarbedWirePlacementPhase::Idle;
	SetComponentTickEnabled(false);
	HidePlacementPanel();
}

UW_PlacementPanel* UBarbedWirePlacementComponent::GetPlacementPanel() const
{
	const ACPPController* PlayerController = GetPlayerController();
	const ACPPConstructionPreview* ConstructionPreview = IsValid(PlayerController)
		                                                     ? PlayerController->CPPConstructionPreviewRef
		                                                     : nullptr;
	return IsValid(ConstructionPreview) ? ConstructionPreview->GetPlacementPanel() : nullptr;
}

void UBarbedWirePlacementComponent::UpdatePlacementPanel(const float DeltaTime) const
{
	UW_PlacementPanel* PlacementPanel = GetPlacementPanel();
	if (not IsValid(PlacementPanel) || not GetIsPlacing())
	{
		return;
	}
	PlacementPanel->ShowPanel();
	PlacementPanel->SetContent(MakePlacementPanelContent());
	// The whole drawn line, so the panel docks beside it and never over the wire being laid.
	constexpr bool bIncludeNonColliding = true;
	PlacementPanel->UpdateDocking(IsValid(M_PreviewLine)
		                              ? M_PreviewLine->GetComponentsBoundingBox(bIncludeNonColliding)
		                              : FBox(ForceInit), DeltaTime);
}

FPlacementPanelContent UBarbedWirePlacementComponent::MakePlacementPanelContent() const
{
	constexpr float CentimetresPerMetre = 100.f;
	const bool bIsDrawing = M_Phase == EBarbedWirePlacementPhase::Drawing;
	const bool bCanBuildPlan = not M_PlannedSpans.IsEmpty();
	const bool bIsJoined = bIsDrawing ? M_EndSnap.IsSet() || bM_IsStartSnapped : bM_IsStartSnapped;
	const bool bIsHedgehogs = GetIsHedgehogs();
	FPlacementPanelContent Content;
	Content.Title = bIsHedgehogs
		                ? NSLOCTEXT("PlacementPanel", "HedgehogTitle", "SET HEDGEHOGS")
		                : NSLOCTEXT("PlacementPanel", "WireTitle", "STRING BARBED WIRE");
	if (not bCanBuildPlan)
	{
		Content.Status = EPlacementPanelStatus::Blocked;
		Content.StatusText = bIsHedgehogs
			                     ? NSLOCTEXT("PlacementPanel", "HedgehogBlocked",
			                                 "Can't set hedgehogs here: blocked, too steep or outside the build radius")
			                     : NSLOCTEXT("PlacementPanel", "WireBlocked",
			                                 "Can't string wire here: blocked, too steep or outside the build radius");
	}
	else if (bIsDrawing)
	{
		Content.Status = EPlacementPanelStatus::Ready;
		if (bIsHedgehogs)
		{
			Content.StatusText = M_EndSnap.IsSet()
				                     ? NSLOCTEXT("PlacementPanel", "HedgehogFinishJoined",
				                                 "Click to finish, joined to the hedgehog row")
				                     : NSLOCTEXT("PlacementPanel", "HedgehogFinish", "Click to finish the row");
		}
		else
		{
			Content.StatusText = M_EndSnap.IsSet()
				                     ? NSLOCTEXT("PlacementPanel", "WireFinishJoined", "Click to finish, joined to the wire end")
				                     : NSLOCTEXT("PlacementPanel", "WireFinish", "Click to finish the wire");
		}
	}
	else
	{
		Content.Status = EPlacementPanelStatus::Info;
		if (bIsHedgehogs)
		{
			Content.StatusText = bM_IsStartSnapped
				                     ? NSLOCTEXT("PlacementPanel", "HedgehogStartJoined", "Click to start on the row's end")
				                     : NSLOCTEXT("PlacementPanel", "WireStart", "Click to set the start");
		}
		else
		{
			Content.StatusText = bM_IsStartSnapped
				                     ? NSLOCTEXT("PlacementPanel", "WireStartJoined", "Click to start on the wire end")
				                     : NSLOCTEXT("PlacementPanel", "WireStart", "Click to set the start");
		}
	}
	const float LengthCm = M_PlannedSpans.Num() * GetPieceLength();
	const FString LengthText = FString::Printf(TEXT("%.0f / %.0f m (%d %s)"), LengthCm / CentimetresPerMetre,
	                                           MaximumLineLength / CentimetresPerMetre, M_PlannedSpans.Num(),
	                                           bIsHedgehogs ? TEXT("hedgehogs") : TEXT("pieces"));
	Content.Stats.Add({NSLOCTEXT("PlacementPanel", "WireLengthLabel", "Length"), FText::FromString(LengthText), false});
	if (not M_CostPerPiece.IsEmpty())
	{
		Content.Stats.Add({
			bIsHedgehogs
				? NSLOCTEXT("PlacementPanel", "HedgehogCostLabel", "Cost while set")
				: NSLOCTEXT("PlacementPanel", "WireCostLabel", "Cost while strung"),
			MakeCostText(), false
		});
	}
	Content.Stats.Add({
		bIsHedgehogs
			? NSLOCTEXT("PlacementPanel", "HedgehogJoinLabel", "Row end")
			: NSLOCTEXT("PlacementPanel", "WireJoinLabel", "Wire end"),
		bIsJoined
			? NSLOCTEXT("PlacementPanel", "WireJoined", "Joined")
			: bIsHedgehogs
			? NSLOCTEXT("PlacementPanel", "HedgehogNotJoined", "Move near an open row end")
			: NSLOCTEXT("PlacementPanel", "WireNotJoined", "Move near an open wire end"),
		false
	});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "PrimaryKey", "LMB")},
		bIsDrawing
			? NSLOCTEXT("PlacementPanel", "WireFinishAction", "Finish")
			: NSLOCTEXT("PlacementPanel", "WireStartAction", "Set start")});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "SecondaryKey", "RMB")},
		NSLOCTEXT("PlacementPanel", "CancelAction", "Cancel")});
	return Content;
}

FText UBarbedWirePlacementComponent::MakeCostText() const
{
	// Every piece pays the same price when it is strung.
	TArray<FString> CostParts;
	for (const TPair<ERTSResourceType, int32>& Cost : M_CostPerPiece)
	{
		CostParts.Add(FString::Printf(TEXT("%d %s"), Cost.Value * M_PlannedSpans.Num(),
		                              *Global_GetResourceTypeDisplayString(Cost.Key)));
	}
	return FText::FromString(FString::Join(CostParts, TEXT(", ")));
}

void UBarbedWirePlacementComponent::HidePlacementPanel() const
{
	if (UW_PlacementPanel* PlacementPanel = GetPlacementPanel())
	{
		PlacementPanel->HidePanel();
	}
}
