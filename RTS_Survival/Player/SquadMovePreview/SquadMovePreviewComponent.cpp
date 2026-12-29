#include "SquadMovePreviewComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"

#include "Algo/MinElement.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"

namespace SquadMovePreviewPrivate
{
	// The plan is rebuilt when the cursor moved this far or the facing turned this much.
	constexpr float ReplanAnchorDistance = 25.0f;
	constexpr float ReplanFacingDot = 0.9994f;
	// Upper bound on replans per second while the cursor keeps moving.
	constexpr double MinimumReplanIntervalSeconds = 0.04;
	// A standing cursor still replans at this pace, because cover and reservations change underneath it.
	constexpr double IdleReplanIntervalSeconds = 0.5;
	// Closer than this to the squads' centre, the walking direction is too noisy to derive a facing from.
	constexpr float MinimumDistanceForAutomaticFacing = 150.0f;
	// The order goes to where the right click began and the preview's anchor is the arrow's foot; the drag belongs
	// to the order when the two lie this close.
	constexpr float DragSpreadAnchorTolerance = 300.0f;

	const FVector NavigationProjectionExtent(150.0f, 150.0f, 400.0f);

	/** The navmesh soldiers walk on; the default one belongs to vehicles and has no upper floors. */
	bool TryProjectForSoldier(const TArray<FSquadMovePreviewUnit>& Units, const FVector& Location, const FVector& Extent,
	                          FVector& OutPlace)
	{
		const ASquadUnit* const Soldier = Units.IsEmpty() ? nullptr : Units[0].SquadUnit.Get();
		const UNavigationSystemV1* const Navigation = IsValid(Soldier)
			? UNavigationSystemV1::GetCurrent(Soldier->GetWorld())
			: nullptr;
		if (not IsValid(Navigation))
		{
			return false;
		}
		const ANavigationData* const Navmesh = Navigation->GetNavDataForProps(
			Soldier->GetNavAgentPropertiesRef(), Soldier->GetActorLocation());
		const UClimbableRuinSubsystem* const Ruins = Soldier->GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
		const bool bSearchesWide = Extent.X >= NavigationProjectionExtent.X;
		if (bSearchesWide && IsValid(Ruins) && Ruins->TryGetPlaceOnFloor(Location, Navmesh, OutPlace))
		{
			return true;
		}
		FNavLocation Projected;
		if (Navmesh == nullptr || not Navigation->ProjectPointToNavigation(Location, Projected, Extent, Navmesh))
		{
			return false;
		}
		OutPlace = Projected.Location;
		return true;
	}

	/** Places on the clicked floor, a soldier's width apart: a formation is wider than most floors of a ruin. */
	TArray<FVector> GatherPlacesOnFloor(const UClimbableRuinSubsystem& Ruins, const TArray<FSquadMovePreviewUnit>& Units,
	                                    const FVector& FloorPlace)
	{
		constexpr int32 StepsEachWay = 5;
		constexpr float StepLength = 90.0f;
		const FVector FloorExtent(20.0f, 20.0f, 100.0f);
		TArray<FVector> Places;
		for (int32 StepX = -StepsEachWay; StepX <= StepsEachWay; ++StepX)
		{
			for (int32 StepY = -StepsEachWay; StepY <= StepsEachWay; ++StepY)
			{
				FVector Place;
				const FVector Wanted = FloorPlace + FVector(StepX * StepLength, StepY * StepLength, 0.0f);
				if (TryProjectForSoldier(Units, Wanted, FloorExtent, Place) && Ruins.GetIsUpstairs(Place) &&
					not Ruins.GetIsOnOtherFloor(FloorPlace, Place))
				{
					Places.Add(Place);
				}
			}
		}
		return Places;
	}

	bool GetCanPlanForSquad(const ASquadController* SquadController)
	{
		if (not IsValid(SquadController) || SquadController->GetSquadUnitsCount() <= 0)
		{
			return false;
		}
		// Team weapon crews are positioned by their weapon, and squads inside cargo cannot walk.
		if (IsValid(Cast<ATeamWeaponController>(SquadController)))
		{
			return false;
		}
		const UCargoSquad* CargoSquad = SquadController->FindComponentByClass<UCargoSquad>();
		return not IsValid(CargoSquad) || not CargoSquad->GetIsInsideCargo();
	}
}

USquadMovePreviewComponent::USquadMovePreviewComponent()
{
	// Driven by the player controller's tick; the component only ticks itself while its map test runs.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// The map test has to get the game past its paused start screen by itself.
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

void USquadMovePreviewComponent::BeginPlay()
{
	Super::BeginPlay();
	// A dedicated server has nobody to show a preview to.
	UWorld* World = GetWorld();
	if (IsValid(World) && not IsRunningDedicatedServer())
	{
		M_Stances.Setup(*World);
	}
#if RTS_WITH_MAP_TESTS
	if (FParse::Param(FCommandLine::Get(), TEXT("SquadMovePreviewValidate")))
	{
		M_TestScenario.Start();
		SetComponentTickEnabled(true);
	}
#endif
}

void USquadMovePreviewComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	M_Stances.Destroy();
	Super::EndPlay(EndPlayReason);
}

void USquadMovePreviewComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if RTS_WITH_MAP_TESTS
	M_TestScenario.Tick(*this, DeltaTime);
	if (M_TestScenario.GetIsRunning())
	{
		return;
	}
#endif
	// Nothing but the map test ever needs this component to tick.
	SetComponentTickEnabled(false);
}

bool USquadMovePreviewComponent::GetCanPlanForSquads(const TArray<ASquadController*>& Squads)
{
	if (Squads.IsEmpty())
	{
		return false;
	}
	for (const ASquadController* SquadController : Squads)
	{
		if (not SquadMovePreviewPrivate::GetCanPlanForSquad(SquadController))
		{
			return false;
		}
	}
	return true;
}

void USquadMovePreviewComponent::SetFormationShape(const EFormation FormationShape)
{
	if (FormationShape == M_FormationShape)
	{
		return;
	}
	M_FormationShape = FormationShape;
	// The plan on screen was built for the previous shape.
	M_RefreshState.bHasPlan = false;
}

void USquadMovePreviewComponent::UpdatePreview(const FSquadMovePreviewInput& Input)
{
#if RTS_WITH_MAP_TESTS
	// The player controller calls this every tick; with nothing selected it would wipe what the map test shows.
	if (M_TestScenario.GetOwnsPreview())
	{
		return;
	}
#endif
	ApplyPreviewInput(Input);
}

void USquadMovePreviewComponent::ApplyPreviewInput(const FSquadMovePreviewInput& Input)
{
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	const bool bPreviewEnabled = IsValid(CoverSettings) && CoverSettings->bM_EnableSquadMovePreview;
	const bool bHasMoveTarget = Input.bFacingChosenByPlayer || Input.bCursorOnMoveGround;
	const UWorld* World = GetWorld();
	if (not bPreviewEnabled || not Input.bSquadsOnlyMoveContext || not bHasMoveTarget ||
		Input.SelectedSquads == nullptr || not IsValid(World) || not GetCanPlanForSquads(*Input.SelectedSquads))
	{
		M_DragSpread = FSquadMovePreviewDragSpread();
		HidePreview();
		return;
	}
	UpdateDragSpread(Input);

	// While the arrow is dragged the squads stay where the drag began and only their facing follows the cursor.
	const FVector Anchor = Input.bFacingChosenByPlayer ? Input.ChosenAnchorLocation : Input.CursorLocation;
	const FVector ChosenFacing = Input.ChosenRotation.Vector().GetSafeNormal2D();
	const uint32 SelectionHash = BuildSelectionHash(*Input.SelectedSquads);
	const double WorldSeconds = World->GetTimeSeconds();
	if (GetShouldReplan(Input, Anchor, ChosenFacing, SelectionHash, WorldSeconds))
	{
		M_RefreshState.bHasPlan = BuildPlanForSquads(
			*Input.SelectedSquads,
			Anchor,
			Input.bFacingChosenByPlayer,
			ChosenFacing,
			M_CurrentPlanUnits,
			M_CurrentPlan,
			M_DragSpread.DragLength);
		M_RefreshState.Anchor = Anchor;
		M_RefreshState.TrenchSpreadDragLength = M_DragSpread.DragLength;
		M_RefreshState.Facing = ChosenFacing;
		M_RefreshState.bFacingChosenByPlayer = Input.bFacingChosenByPlayer;
		M_RefreshState.SelectionHash = SelectionHash;
		M_RefreshState.PlannedAtWorldSeconds = WorldSeconds;
		// The meshes only move when the plan did; between replans they simply stay where they stand.
		if (M_RefreshState.bHasPlan)
		{
			M_Stances.ShowPlan(M_CurrentPlan);
		}
		else
		{
			M_Stances.Hide();
		}
	}
}

bool USquadMovePreviewComponent::GetShouldReplan(
	const FSquadMovePreviewInput& Input,
	const FVector& Anchor,
	const FVector& Facing,
	const uint32 SelectionHash,
	const double WorldSeconds) const
{
	if (not M_RefreshState.bHasPlan || SelectionHash != M_RefreshState.SelectionHash ||
		Input.bFacingChosenByPlayer != M_RefreshState.bFacingChosenByPlayer)
	{
		return true;
	}
	const double SecondsSincePlan = WorldSeconds - M_RefreshState.PlannedAtWorldSeconds;
	if (SecondsSincePlan < SquadMovePreviewPrivate::MinimumReplanIntervalSeconds)
	{
		return false;
	}
	const bool bAnchorMoved = FVector::DistSquared2D(Anchor, M_RefreshState.Anchor) >
		FMath::Square(SquadMovePreviewPrivate::ReplanAnchorDistance);
	const bool bFacingTurned = Input.bFacingChosenByPlayer &&
		FVector::DotProduct(Facing, M_RefreshState.Facing) < SquadMovePreviewPrivate::ReplanFacingDot;
	// Pulling the arrow straight out turns nothing, but widens the spread along a trench.
	const bool bDragLengthChanged = FMath::Abs(M_DragSpread.DragLength - M_RefreshState.TrenchSpreadDragLength) >
		SquadMovePreviewPrivate::ReplanAnchorDistance;
	return bAnchorMoved || bFacingTurned || bDragLengthChanged ||
		SecondsSincePlan >= SquadMovePreviewPrivate::IdleReplanIntervalSeconds;
}

bool USquadMovePreviewComponent::BuildPlanForSquads(
	const TArray<ASquadController*>& Squads,
	const FVector& Anchor,
	const bool bFacingChosenByPlayer,
	const FVector& Facing,
	TArray<FSquadMovePreviewUnit>& OutUnits,
	FSquadMovePlan& OutPlan,
	const float TrenchSpreadDragLength)
{
	// Taken before the plan is overwritten, so cover that is already on screen keeps a small advantage.
	TSet<int64> PreviousCoverPointIds;
	for (const FSquadUnitPlannedPosition& PreviousPosition : M_CurrentPlan.UnitPositions)
	{
		if (PreviousPosition.GetIsCover())
		{
			PreviousCoverPointIds.Add(PreviousPosition.CoverPoint.PointId);
		}
	}

	OutUnits.Reset();
	OutPlan.Reset();
	if (not GetCanPlanForSquads(Squads))
	{
		return false;
	}
	FSquadMovePlanRequest Request;
	Request.Settings = M_PlannerSettings;
	Request.Anchor = Anchor;
	Request.bFacingChosenByPlayer = bFacingChosenByPlayer;
	Request.Formation = M_FormationShape;
	Request.PreviousCoverPointIds = MoveTemp(PreviousCoverPointIds);
	const FVector UnitsCentre = GatherPlannerUnits(Squads, OutUnits, Request);
	if (OutUnits.IsEmpty())
	{
		return false;
	}
	Request.Facing = ResolveFacing(bFacingChosenByPlayer, Facing, UnitsCentre, Anchor);
	GatherAvailableCoverPoints(OutUnits, Request);
	// Every arrow drag would otherwise pay for the wide query; only one that starts at a trench needs it.
	if (TrenchSpreadDragLength > 0.0f && FSquadMovePlanner::GetIsAnchorAtTrench(Request))
	{
		Request.TrenchSpreadDragLength = TrenchSpreadDragLength;
		GatherAvailableCoverPoints(OutUnits, Request);
	}
	FSquadMovePlanner::BuildPlan(Request, OutPlan);
	FVector FloorPlace = Anchor;
	SquadMovePreviewPrivate::TryProjectForSoldier(
		OutUnits, Anchor, SquadMovePreviewPrivate::NavigationProjectionExtent, FloorPlace);
	ProjectRegularPositionsToNavigation(FloorPlace, OutUnits, OutPlan);
	return true;
}

FVector USquadMovePreviewComponent::GatherPlannerUnits(
	const TArray<ASquadController*>& Squads,
	TArray<FSquadMovePreviewUnit>& OutUnits,
	FSquadMovePlanRequest& OutRequest) const
{
	FVector LocationSum = FVector::ZeroVector;
	OutRequest.SquadCount = Squads.Num();
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		const TArray<ASquadUnit*> SquadUnits = Squads[SquadIndex]->GetSquadUnitsChecked();
		for (ASquadUnit* SquadUnit : SquadUnits)
		{
			if (not IsValid(SquadUnit) || not SquadUnit->IsUnitAlive())
			{
				continue;
			}
			FSquadMovePreviewUnit& PreviewUnit = OutUnits.AddDefaulted_GetRef();
			PreviewUnit.SquadUnit = SquadUnit;
			PreviewUnit.SquadIndex = SquadIndex;
			FSquadMovePlannerUnit& PlannerUnit = OutRequest.Units.AddDefaulted_GetRef();
			PlannerUnit.SquadIndex = SquadIndex;
			PlannerUnit.Location = SquadUnit->GetActorLocation();
			LocationSum += PlannerUnit.Location;
		}
	}
	return OutUnits.IsEmpty() ? FVector::ZeroVector : LocationSum / static_cast<float>(OutUnits.Num());
}

void USquadMovePreviewComponent::GatherAvailableCoverPoints(
	const TArray<FSquadMovePreviewUnit>& Units,
	FSquadMovePlanRequest& InOutRequest) const
{
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	if (not IsValid(CoverSubsystem))
	{
		return;
	}
	CoverSubsystem->NetCopy_WantCoverPoints();
	TSet<const ASquadUnit*> PlannedUnits;
	PlannedUnits.Reserve(Units.Num());
	for (const FSquadMovePreviewUnit& PreviewUnit : Units)
	{
		PlannedUnits.Add(PreviewUnit.SquadUnit.Get());
	}
	// One spatial-grid query around the cursor; the planner ranks the handful of points it returns.
	InOutRequest.CoverPoints = CoverSubsystem->FindCoverPointsInRadius(
		InOutRequest.Anchor,
		FSquadMovePlanner::GetCoverQueryRadius(InOutRequest));
	const UClimbableRuinSubsystem* const Ruins = World->GetSubsystem<UClimbableRuinSubsystem>();
	FVector FloorPlace = InOutRequest.Anchor;
	SquadMovePreviewPrivate::TryProjectForSoldier(
		Units, InOutRequest.Anchor, SquadMovePreviewPrivate::NavigationProjectionExtent, FloorPlace);
	// The planner measures flat: without this, half the squad would take the cover right above or below the clicked floor.
	InOutRequest.CoverPoints.RemoveAll([Ruins, &FloorPlace](const FRTSCoverPoint& CoverPoint)
	{
		return IsValid(Ruins) && Ruins->GetIsOnOtherFloor(FloorPlace, CoverPoint.Location);
	});
	InOutRequest.TakenTrenchSteps.Reset();
	for (int32 CoverPointIndex = InOutRequest.CoverPoints.Num() - 1; CoverPointIndex >= 0; --CoverPointIndex)
	{
		const ASquadUnit* ReservingUnit =
			CoverSubsystem->GetCoverReservationOwner(InOutRequest.CoverPoints[CoverPointIndex].PointId);
		if (not IsValid(ReservingUnit) || PlannedUnits.Contains(ReservingUnit))
		{
			continue;
		}
		// A trench step somebody else holds still connects the trench for the spread along it.
		if (InOutRequest.CoverPoints[CoverPointIndex].CoverType == ERTSCoverType::TrenchStandUp)
		{
			InOutRequest.TakenTrenchSteps.Add(InOutRequest.CoverPoints[CoverPointIndex]);
		}
		InOutRequest.CoverPoints.RemoveAt(CoverPointIndex);
	}
	const ASquadUnit* LeadSoldier = Units.IsEmpty() ? nullptr : Units[0].SquadUnit.Get();
	// Soldiers outside the selection already use up room around thin obstacles; the planner gets what is left.
	for (int32 CoverPointIndex = InOutRequest.CoverPoints.Num() - 1; CoverPointIndex >= 0; --CoverPointIndex)
	{
		FRTSCoverPoint& CoverPoint = InOutRequest.CoverPoints[CoverPointIndex];
		const ARTSTrenchModification* Position = CoverPoint.Emplacement.Get();
		if (IsValid(Position) && (not IsValid(LeadSoldier) || Position->GetIsManned() ||
			Position->GetOwningPlayerOfPosition() != LeadSoldier->GetOwningPlayer()))
		{
			CoverPoint.Emplacement.Reset();
			CoverPoint.bIsEmplacementOperatorSlot = false;
		}
		if (CoverPoint.ThinObstacleId == 0)
		{
			continue;
		}
		const int32 RoomLeft = static_cast<int32>(CoverPoint.ThinObstacleCapacity) -
			CoverSubsystem->GetThinObstacleReservationCount(CoverPoint.ThinObstacleId, nullptr, &PlannedUnits);
		if (RoomLeft <= 0)
		{
			InOutRequest.CoverPoints.RemoveAt(CoverPointIndex);
			continue;
		}
		CoverPoint.ThinObstacleCapacity = static_cast<uint8>(RoomLeft);
	}
}

FVector USquadMovePreviewComponent::ResolveFacing(
	const bool bFacingChosenByPlayer,
	const FVector& Facing,
	const FVector& UnitsCentre,
	const FVector& Anchor)
{
	const FVector ChosenFacing = Facing.GetSafeNormal2D();
	if (bFacingChosenByPlayer && not ChosenFacing.IsNearlyZero())
	{
		return ChosenFacing;
	}
	// Without an arrow the squads face the way they walk, which is also where the player is looking.
	const FVector WalkDirection = Anchor - UnitsCentre;
	if (WalkDirection.SizeSquared2D() >
		FMath::Square(SquadMovePreviewPrivate::MinimumDistanceForAutomaticFacing))
	{
		M_LastAutomaticFacing = WalkDirection.GetSafeNormal2D();
	}
	return M_LastAutomaticFacing;
}

void USquadMovePreviewComponent::ProjectRegularPositionsToNavigation(
	const FVector& FloorPlace,
	const TArray<FSquadMovePreviewUnit>& Units,
	FSquadMovePlan& InOutPlan) const
{
	const UWorld* const World = GetWorld();
	const UClimbableRuinSubsystem* const Ruins = IsValid(World) ? World->GetSubsystem<UClimbableRuinSubsystem>() : nullptr;
	TArray<FVector> FreePlaces;
	const bool bIsUpstairs = IsValid(Ruins) && Ruins->GetIsUpstairs(FloorPlace);
	if (bIsUpstairs)
	{
		for (FVector& SquadAnchor : InOutPlan.SquadAnchors)
		{
			SquadAnchor = FloorPlace;
		}
		FreePlaces = SquadMovePreviewPrivate::GatherPlacesOnFloor(*Ruins, Units, FloorPlace);
	}
	constexpr float RoomPerSoldier = 80.0f;
	const auto TakePlace = [&FreePlaces](const FVector& Taken)
	{
		FreePlaces.RemoveAll([&Taken](const FVector& Place)
		{
			return FVector::DistSquared2D(Place, Taken) < FMath::Square(RoomPerSoldier);
		});
	};
	for (const FSquadUnitPlannedPosition& Position : InOutPlan.UnitPositions)
	{
		if (Position.GetIsCover())
		{
			TakePlace(Position.CoverPoint.Location);
		}
	}
	for (FSquadUnitPlannedPosition& Position : InOutPlan.UnitPositions)
	{
		if (Position.Type == ESquadPlannedPositionType::RegularStanding && bIsUpstairs)
		{
			if (FreePlaces.IsEmpty())
			{
				// A full floor: they crowd around the click rather than walk off the edge.
				Position.Location = FloorPlace;
				continue;
			}
			const FVector Wanted = Position.Location;
			Position.Location = *Algo::MinElementBy(FreePlaces, [&Wanted](const FVector& Place)
			{
				return FVector::DistSquared2D(Place, Wanted);
			});
			// Copied: taking the place changes the list.
			const FVector Taken = Position.Location;
			TakePlace(Taken);
			continue;
		}
		// Cover points already are navigation points; only the formation slots were computed on a flat plane.
		if (Position.Type == ESquadPlannedPositionType::RegularStanding)
		{
			Position.Location = ProjectToNavigation(Position.Location);
		}
	}
}

FVector USquadMovePreviewComponent::ProjectToNavigation(const FVector& Location) const
{
	const UWorld* const World = GetWorld();
	const UClimbableRuinSubsystem* const Ruins = IsValid(World) ? World->GetSubsystem<UClimbableRuinSubsystem>() : nullptr;
	// Already put on the soldiers' navmesh; the default one would pull it down to the street.
	if (IsValid(Ruins) && Ruins->GetIsUpstairs(Location))
	{
		return Location;
	}
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	FNavLocation ProjectedLocation;
	if (IsValid(NavigationSystem) && NavigationSystem->ProjectPointToNavigation(
		Location,
		ProjectedLocation,
		SquadMovePreviewPrivate::NavigationProjectionExtent))
	{
		return ProjectedLocation.Location;
	}
	return Location;
}

uint32 USquadMovePreviewComponent::BuildSelectionHash(const TArray<ASquadController*>& Squads) const
{
	uint32 SelectionHash = GetTypeHash(Squads.Num());
	for (const ASquadController* SquadController : Squads)
	{
		SelectionHash = HashCombine(SelectionHash, GetTypeHash(SquadController));
		SelectionHash = HashCombine(
			SelectionHash,
			GetTypeHash(IsValid(SquadController) ? SquadController->GetSquadUnitsCount() : 0));
	}
	return SelectionHash;
}

void USquadMovePreviewComponent::UpdateDragSpread(const FSquadMovePreviewInput& Input)
{
	if (not Input.bFacingChosenByPlayer)
	{
		M_DragSpread = FSquadMovePreviewDragSpread();
		return;
	}
	M_DragSpread.Anchor = Input.ChosenAnchorLocation;
	// Without a cursor hit the arrow keeps the length it had.
	if (Input.bCursorHit)
	{
		M_DragSpread.DragLength = FVector::Dist2D(Input.ChosenAnchorLocation, Input.CursorLocation);
	}
}

float USquadMovePreviewComponent::GetTrenchSpreadDragLengthForOrder(
	const bool bFacingChosenByPlayer,
	const FVector& MoveLocation) const
{
	const bool bDragBelongsToOrder = bFacingChosenByPlayer && M_DragSpread.DragLength > 0.0f &&
		FVector::DistSquared2D(M_DragSpread.Anchor, MoveLocation) <=
		FMath::Square(SquadMovePreviewPrivate::DragSpreadAnchorTolerance);
	return bDragBelongsToOrder ? M_DragSpread.DragLength : 0.0f;
}

void USquadMovePreviewComponent::HidePreview()
{
	M_RefreshState.bHasPlan = false;
	M_CurrentPlan.Reset();
	M_CurrentPlanUnits.Reset();
	M_Stances.Hide();
}

bool USquadMovePreviewComponent::TryIssuePlannedMove(
	const TArray<ASquadController*>& SelectedSquads,
	const FVector& MoveLocation,
	const bool bFacingChosenByPlayer,
	const FRotator& ChosenRotation,
	const bool bQueueCommand,
	uint32& OutIssuedCommandCount,
	const bool bAttackMove)
{
	OutIssuedCommandCount = 0;
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	if (not IsValid(CoverSettings) || not CoverSettings->bM_EnableSquadMovePreview)
	{
		return false;
	}
	// Orders are given in the name of the controller this component belongs to.
	ACPPController* IssuingController = Cast<ACPPController>(GetOwner());
	if (not IsValid(IssuingController))
	{
		RTSFunctionLibrary::ReportError(
			"USquadMovePreviewComponent::TryIssuePlannedMove - the owner is not an ACPPController.");
		return false;
	}
	// Planned again for the exact order location, so the order never depends on how recent the preview was. An
	// arrow drag plans from the arrow's foot, as the preview did, rather than from the navmesh-projected click.
	const float TrenchSpreadDragLength = GetTrenchSpreadDragLengthForOrder(bFacingChosenByPlayer, MoveLocation);
	const FVector PlanAnchor = TrenchSpreadDragLength > 0.0f ? M_DragSpread.Anchor : MoveLocation;
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSPlayerCommand Intent;
		Intent.Type = ERTSPlayerCommandType::MoveSquadsPlanned;
		Intent.Location = PlanAnchor;
		Intent.CustomType = int32(M_FormationShape);
		Intent.SetFlag(RTSPlayerCommandFlags::ResetQueue, not bQueueCommand);
		Intent.SetFlag(RTSPlayerCommandFlags::AttackMove, bAttackMove);
		Intent.SetFlag(RTSPlayerCommandFlags::ForceFinalRotation, bFacingChosenByPlayer);
		if (TrenchSpreadDragLength > 0)
		{
			Intent.OrderPath.Add(PlanAnchor + ChosenRotation.Vector() * TrenchSpreadDragLength);
		}
		for (auto* const Squad : SelectedSquads)
		{
			auto& Unit = Intent.Units.AddDefaulted_GetRef();
			Unit.Unit.Actor = Squad;
			Unit.Rotation = ChosenRotation;
		}
		FRTSPlayerCommandResult Pending;
		FRTSPlayerCommandRouter::Submit(*IssuingController, Intent, Pending);
		OutIssuedCommandCount = Pending.PendingId ? SelectedSquads.Num() : 0;
		return true;
	}
	TArray<FSquadMovePreviewUnit> PlannedUnits;
	FSquadMovePlan Plan;
	if (not BuildPlanForSquads(
		SelectedSquads,
		PlanAnchor,
		bFacingChosenByPlayer,
		ChosenRotation.Vector(),
		PlannedUnits,
		Plan,
		TrenchSpreadDragLength))
	{
		return false;
	}

	TArray<TArray<FSquadUnitPlannedDestination>> DestinationsPerSquad;
	DestinationsPerSquad.SetNum(SelectedSquads.Num());
	for (int32 UnitIndex = 0; UnitIndex < PlannedUnits.Num(); ++UnitIndex)
	{
		FSquadUnitPlannedDestination& Destination =
			DestinationsPerSquad[PlannedUnits[UnitIndex].SquadIndex].AddDefaulted_GetRef();
		Destination.SquadUnit = PlannedUnits[UnitIndex].SquadUnit;
		Destination.Position = Plan.UnitPositions[UnitIndex];
	}

	// One command is reused for every squad: each squad is submitted on its own, in selection order.
	FRTSPlayerCommand MoveCommand;
	MoveCommand.Type = ERTSPlayerCommandType::MoveSquadsPlanned;
	MoveCommand.Location = MoveLocation;
	MoveCommand.SetFlag(RTSPlayerCommandFlags::ResetQueue, not bQueueCommand);
	MoveCommand.SetFlag(RTSPlayerCommandFlags::AttackMove, bAttackMove);
	MoveCommand.SetFlag(RTSPlayerCommandFlags::ForceFinalRotation, bFacingChosenByPlayer);
	FRTSPlayerCommandResult MoveResult;

	for (int32 SquadIndex = 0; SquadIndex < SelectedSquads.Num(); ++SquadIndex)
	{
		MoveCommand.Units.Reset();
		FRTSPlayerCommandUnit& CommandUnit = MoveCommand.Units.AddDefaulted_GetRef();
		CommandUnit.Unit.Actor = SelectedSquads[SquadIndex];
		CommandUnit.Location = ProjectToNavigation(Plan.SquadAnchors[SquadIndex]);
		CommandUnit.Rotation = Plan.SquadFacings[SquadIndex].Rotation();
		MoveCommand.SoldierDestinations = MoveTemp(DestinationsPerSquad[SquadIndex]);
		CommandUnit.FirstSoldierDestination = 0;
		CommandUnit.NumSoldierDestinations = MoveCommand.SoldierDestinations.Num();
		FRTSPlayerCommandRouter::Submit(*IssuingController, MoveCommand, MoveResult);
		OutIssuedCommandCount += MoveResult.NumAccepted;
	}
	return true;
}
