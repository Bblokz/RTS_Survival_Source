#include "RTSOrderExecutor.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/Formation/FormationMovement.h"
#include "RTS_Survival/Player/Formation/FormationDragLineLayout.h"
#include "RTS_Survival/Player/Formation/FormationDragPath.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"

namespace RTSOrderFormation
{
	float Length(const FRTSOrderIntent& Order)
	{
		return Order.Anchors.IsEmpty() ? 0.f : float(FVector::Dist2D(Order.Point, Order.Anchors[0]));
	}

	bool Project(UWorld& World, FVector& Point)
	{
		auto* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const FVector Extent(150, 150, 500);
		FNavLocation Projected;
		if (not Navigation || not Navigation->ProjectPointToNavigation(Point, Projected, Extent))
		{
			return false;
		}
		Point = Projected.Location;
		return true;
	}
}

bool FRTSOrderExecutor::PlanMovement()
{
	auto* const Seat = ARTSSeatAuthority::Find(&World);
	if (not Seat)
	{
		return false;
	}
	TArray<ASquadController*> Squads;
	TArray<ASelectablePawnMaster*> Pawns;
	TArray<ASelectableActorObjectsMaster*> Buildings;
	for (const auto& Unit : Command.Units)
	{
		if (auto* const Squad = Cast<ASquadController>(Unit.Unit.Resolve()))
		{
			Squads.Add(Squad);
			continue;
		}
		auto* const Pawn = Cast<ASelectablePawnMaster>(Unit.Unit.Resolve());
		if (not Pawn)
		{
			return false;
		}
		Pawns.Add(Pawn);
	}
	auto* const Planner = NewObject<UFormationController>(Seat);
	Planner->M_CurrentFormation = EFormation(Order.Subtype);
	if (Command.HasFlag(RTSPlayerCommandFlags::ForceFinalRotation))
	{
		Planner->SetPlayerRotationOverride(Command.Rotation);
	}
	if (Order.Anchors.IsEmpty())
	{
		Planner->BuildFormationSlotsAtLocation(Command.Location, Squads, Pawns, Buildings);
	}
	else
	{
		FFormationDragPath Front;
		const FFormationArrowDrag Drag{Command.Location, Command.Rotation, RTSOrderFormation::Length(Order)};
		Planner->BuildFormationSlotsForArrowDrag(Drag, Squads, Pawns, Buildings, Front);
	}
	for (auto& Unit : Command.Units)
	{
		auto* const Actor = Unit.Unit.Resolve();
		auto* const Component = Actor ? Actor->FindComponentByClass<URTSComponent>() : nullptr;
		if (not Component)
		{
			return false;
		}
		Unit.Location = Planner->UseFormationPosition(Component, Unit.Rotation, Actor);
		if (not RTSOrderFormation::Project(World, Unit.Location))
		{
			return false;
		}
	}
	return true;
}

bool FRTSOrderExecutor::PlanSquads()
{
	auto* const Seat = ARTSSeatAuthority::Find(&World);
	if (not Seat)
	{
		return false;
	}
	TArray<ASquadController*> Squads;
	for (const auto& Unit : Command.Units)
	{
		auto* const Squad = Cast<ASquadController>(Unit.Unit.Resolve());
		if (not Squad)
		{
			return false;
		}
		Squads.Add(Squad);
	}
	if (not USquadMovePreviewComponent::GetCanPlanForSquads(Squads))
	{
		return false;
	}
	auto* const Planner = NewObject<USquadMovePreviewComponent>(Seat);
	Planner->SetFormationShape(EFormation(Order.Subtype));
	TArray<FSquadMovePreviewUnit> Members;
	FSquadMovePlan Plan;
	if (not Planner->BuildPlanForSquads(Squads, Command.Location, Command.HasFlag(RTSPlayerCommandFlags::ForceFinalRotation),
		Command.Rotation.Vector(), Members, Plan, RTSOrderFormation::Length(Order))
		|| Plan.SquadAnchors.Num() != Squads.Num() || Plan.SquadFacings.Num() != Squads.Num()
		|| Members.Num() != Plan.UnitPositions.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < Squads.Num(); ++Index)
	{
		auto& Unit = Command.Units[Index];
		Unit.Location = Plan.SquadAnchors[Index];
		if (not RTSOrderFormation::Project(World, Unit.Location))
		{
			return false;
		}
		Unit.Rotation = Plan.SquadFacings[Index].Rotation();
		Unit.FirstSoldierDestination = Command.SoldierDestinations.Num();
		for (int32 Member = 0; Member < Members.Num(); ++Member)
		{
			if (Members[Member].SquadIndex == Index)
			{
				auto& Destination = Command.SoldierDestinations.AddDefaulted_GetRef();
				Destination.SquadUnit = Members[Member].SquadUnit;
				Destination.Position = Plan.UnitPositions[Member];
				++Unit.NumSoldierDestinations;
			}
		}
	}
	return true;
}
