// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderUnitOrders.h"

#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/UObjectIterator.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderTriggerWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderOrders, Log, All);

namespace WorldBuilderUnitOrdersPrivate
{
	using EOrder = EWorldBuilderUnitOrder;
	using EStep = EWorldBuilderOrderStep;

	constexpr bool bAtOnce = true;
	// Units of one order spread out around the place, and others can stand in their way.
	constexpr double ThereCm = 4000.0;
	constexpr double AtGoalCm = 1000.0;
	constexpr double BuildingCm = 10000.0;
	// A unit of the enemy that cannot get to its place goes on with its next order.
	constexpr double PatienceSeconds = 5.0;
	// Formations wait on the way for those who are behind.
	constexpr double MarchPatienceSeconds = 60.0;

	/** @return The commands of a unit that is alive, or null. */
	ICommands* GetCommands(AActor* const Unit)
	{
		return RTSFunctionLibrary::RTSIsValid(Unit) ? Cast<ICommands>(Unit) : nullptr;
	}

	FRotator GetFacing(const FVector& From, const FVector& To)
	{
		return FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X)), 0.0);
	}

	/** Who has dug in has no orders to move until the pit is left. */
	void LeavePit(ICommands& Commands)
	{
		if (Commands.HasAbility(EAbilityID::IdBreakCover))
		{
			(void)Commands.BreakCover(bAtOnce);
		}
	}

	bool GetIsOfPlace(const EOrder Kind)
	{
		return Kind == EOrder::Attack || Kind == EOrder::Move || Kind == EOrder::Retreat || Kind == EOrder::Patrol;
	}
}

EWorldBuilderOrderStep FWorldBuilderOrderState::Decide() const
{
	using namespace WorldBuilderUnitOrdersPrivate;
	const bool bIsPatient = IdleSeconds < (bIsMarch ? MarchPatienceSeconds : PatienceSeconds);
	if (Kind == EOrder::AttackTarget)
	{
		if (not bHasFoe)
		{
			return bIsFoeComing ? EStep::Wait : EStep::Next;
		}
		if (bIsFoeGone)
		{
			return EStep::Again;
		}
		// It has stopped in front of what it cannot reach or harm.
		return not bIsEnemy ? EStep::GiveUp : bIsPatient ? EStep::Wait : bHasNext ? EStep::Next : EStep::Again;
	}
	if (not GetIsOfPlace(Kind) || bIsThere)
	{
		return EStep::Next;
	}
	return not bIsEnemy ? EStep::GiveUp : bIsPatient ? EStep::Wait : EStep::Next;
}

bool FWorldBuilderOrderState::GetIsHeldUp(const EAbilityID Active) const
{
	const bool bTurns = Active == EAbilityID::IdRotateTowards;
	if (Kind == EWorldBuilderUnitOrder::AttackTarget)
	{
		return bTurns && bIsFoeGone;
	}
	const bool bMoves = Active == EAbilityID::IdMove || Active == EAbilityID::IdReverseMove || Active == EAbilityID::IdRetreat;
	return (bTurns || bMoves) && bIsAtGoal && not bIsMarch && WorldBuilderUnitOrdersPrivate::GetIsOfPlace(Kind);
}

FWorldBuilderUnitOrders::FWorldBuilderUnitOrders(UWorldBuilderMissionSubsystem& Mission)
	: M_Mission(Mission)
{
}

void FWorldBuilderUnitOrders::Give(const TArray<AActor*>& Units, const FWorldBuilderGivenOrder& Order, const bool bIsEnemy)
{
	if (M_LogLimit.TryTake(M_Mission.GetWorld()->GetTimeSeconds()))
	{
		UE_LOG(LogWorldBuilderOrders, Display, TEXT("RTS_CUSTOM_MISSION %d units get order %d"), Units.Num(), static_cast<int32>(Order.Kind));
	}
	const bool bIsMarch = bIsEnemy && not Order.bIsAfter && Order.Kind == EWorldBuilderUnitOrder::Attack;
	TArray<AActor*> Marching;
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if (not WorldBuilderUnitOrdersPrivate::GetCommands(Units[Index]))
		{
			continue;
		}
		FWorldBuilderGivenOrder Own = Order;
		// Those who go into a building all look for one from the same place.
		const bool bSpreads = WorldBuilderUnitOrdersPrivate::GetIsOfPlace(Order.Kind) && not bIsMarch;
		Own.Place += bSpreads ? FVector2D(EnemyPlacement::GetRingSpreadOffset(Index)) : FVector2D::ZeroVector;
		if (TakeOrder(*Units[Index], Own, bIsEnemy, bIsMarch) && bIsMarch)
		{
			Marching.Add(Units[Index]);
		}
	}
	if (not Marching.IsEmpty())
	{
		March(Marching, Order.Place);
	}
}

bool FWorldBuilderUnitOrders::TakeOrder(AActor& Actor, const FWorldBuilderGivenOrder& Order, const bool bIsEnemy, const bool bIsMarch)
{
	const auto GetIsLater = [&Order](const FWorldBuilderGivenOrder& Each) { return Each.Number > Order.Number; };
	FUnit* const Known = M_Units.FindByPredicate([&Actor](const FUnit& Each) { return Each.Actor == &Actor; });
	if (Known && Order.bIsAfter)
	{
		// The first one is on its way already.
		int32 Place = 1;
		while (Place < Known->Orders.Num() && not GetIsLater(Known->Orders[Place]))
		{
			++Place;
		}
		Known->Orders.Insert(Order, Place);
		return false;
	}
	const TArray<FWorldBuilderGivenOrder> Later = Known ? Known->Orders.FilterByPredicate(GetIsLater) : TArray<FWorldBuilderGivenOrder>();
	if (Later.ContainsByPredicate([](const FWorldBuilderGivenOrder& Each) { return not Each.bIsAfter; }))
	{
		// It took so long that another order has replaced it by now.
		return false;
	}
	FUnit& Unit = Known ? *Known : M_Units.AddDefaulted_GetRef();
	Unit = FUnit();
	Unit.Actor = &Actor;
	Unit.Orders = {Order};
	Unit.Orders.Append(Later);
	Unit.bIsEnemy = bIsEnemy;
	Unit.bIsMarch = bIsMarch;
	Unit.bHasStarted = bIsMarch;
	if (bIsMarch)
	{
		Actor.Tags.AddUnique(SkirmishUnitOrders::MissionOrderTag);
	}
	if (not bIsMarch && not Order.bIsAfter)
	{
		Start(Unit);
	}
	return true;
}

void FWorldBuilderUnitOrders::Advance()
{
	for (int32 Index = M_Units.Num() - 1; Index >= 0; --Index)
	{
		if (not AdvanceUnit(M_Units[Index]))
		{
			M_Entering.Remove(M_Units[Index].Actor);
			if (AActor* const Unit = M_Units[Index].Actor.Get())
			{
				// The enemy may use it for its own plans again.
				Unit->Tags.Remove(SkirmishUnitOrders::MissionOrderTag);
			}
			M_Units.RemoveAt(Index);
		}
	}
}

bool FWorldBuilderUnitOrders::GetIsAttacked(const int32 FoeKey) const
{
	return M_Units.ContainsByPredicate([FoeKey](const FUnit& Unit)
	{
		return Unit.Orders.ContainsByPredicate([FoeKey](const FWorldBuilderGivenOrder& Order) { return Order.FoeKey == FoeKey; });
	});
}

void FWorldBuilderUnitOrders::Replace(const AActor& Old, AActor& New)
{
	FUnit* const Unit = M_Units.FindByPredicate([&Old](const FUnit& Each) { return Each.Actor == &Old; });
	if (not Unit)
	{
		return;
	}
	M_Entering.Remove(Unit->Actor);
	Unit->Actor = &New;
	if (Old.Tags.Contains(SkirmishUnitOrders::MissionOrderTag))
	{
		New.Tags.AddUnique(SkirmishUnitOrders::MissionOrderTag);
	}
}

bool FWorldBuilderUnitOrders::GetIsBusy(FUnit& Unit, ICommands& Commands) const
{
	if (Commands.GetIsUnitIdle())
	{
		Unit.HeldUpSince.Reset();
		return false;
	}
	Unit.IdleSince.Reset();
	constexpr double NotIdle = 0.0;
	if (not Unit.bHasStarted || not GetState(Unit, NotIdle).GetIsHeldUp(Commands.GetActiveCommandID()))
	{
		Unit.HeldUpSince.Reset();
		return true;
	}
	const double Seconds = M_Mission.GetWorld()->GetTimeSeconds();
	Unit.HeldUpSince = Unit.HeldUpSince.Get(Seconds);
	return Seconds - Unit.HeldUpSince.GetValue() < WorldBuilderUnitOrdersPrivate::PatienceSeconds;
}

bool FWorldBuilderUnitOrders::AdvanceUnit(FUnit& Unit)
{
	using namespace WorldBuilderUnitOrdersPrivate;
	ICommands* const Commands = GetCommands(Unit.Actor.Get());
	if (not Commands)
	{
		return false;
	}
	if (GetIsBusy(Unit, *Commands))
	{
		return true;
	}
	const double Seconds = M_Mission.GetWorld()->GetTimeSeconds();
	Unit.IdleSince = Unit.IdleSince.Get(Seconds);
	const double IdleSeconds = Seconds - Unit.IdleSince.GetValue();
	if (not Unit.bHasStarted)
	{
		// It waits for orders that are not from here. A wave of the enemy can pause between two points of its route.
		if (not Unit.bIsEnemy || IdleSeconds >= PatienceSeconds)
		{
			Start(Unit);
		}
		return true;
	}
	const bool bIsShortPatrol = Unit.Orders[0].Kind == EOrder::Patrol && Unit.Orders.Num() == 1
		&& FVector2D::Distance(Unit.PatrolStart, Unit.Orders[0].Place) < ThereCm;
	if (bIsShortPatrol && IdleSeconds < PatienceSeconds)
	{
		// Both ends count as reached all the time, so without a rest it would get a new order at every look.
		return true;
	}
	const EWorldBuilderOrderStep Step = GetState(Unit, IdleSeconds).Decide();
	if (Step != EWorldBuilderOrderStep::Wait)
	{
		UE_LOG(LogWorldBuilderOrders, Display, TEXT("RTS_CUSTOM_MISSION %s stops order %d at %s, step %d, %d orders, busy with %d"), *Unit.Actor->GetName(),
			static_cast<int32>(Unit.Orders[0].Kind), *FWorldBuilderTriggerWorld::GetPlaceOf(*Unit.Actor).ToString(),
			static_cast<int32>(Step), Unit.Orders.Num(), static_cast<int32>(Commands->GetActiveCommandID()));
	}
	switch (Step)
	{
	case EWorldBuilderOrderStep::GiveUp: return false;
	case EWorldBuilderOrderStep::Again:
		Start(Unit);
		return true;
	case EWorldBuilderOrderStep::Next: break;
	default: return true;
	}
	if (Unit.Orders.Num() == 1 && Unit.Orders[0].Kind == EWorldBuilderUnitOrder::Patrol)
	{
		Unit.bGoesBack = not Unit.bGoesBack;
		Unit.IdleSince.Reset();
		Unit.HeldUpSince.Reset();
		Send(*Unit.Actor, Unit.bGoesBack ? Unit.PatrolStart : Unit.Orders[0].Place, EWorldBuilderUnitOrder::Attack);
		return true;
	}
	Unit.Orders.RemoveAt(0);
	if (Unit.Orders.IsEmpty())
	{
		return false;
	}
	Start(Unit);
	return true;
}

FWorldBuilderOrderState FWorldBuilderUnitOrders::GetState(const FUnit& Unit, const double IdleSeconds) const
{
	using namespace WorldBuilderUnitOrdersPrivate;
	const FWorldBuilderGivenOrder& Order = Unit.Orders[0];
	FWorldBuilderOrderState State;
	State.Kind = Order.Kind;
	State.bIsEnemy = Unit.bIsEnemy;
	State.bIsMarch = Unit.bIsMarch;
	State.bHasNext = Unit.Orders.Num() > 1;
	State.IdleSeconds = IdleSeconds;
	const FVector2D Goal = Unit.bGoesBack ? Unit.PatrolStart : Order.Place;
	const double DistanceCm = FVector2D::Distance(FWorldBuilderTriggerWorld::GetPlaceOf(*Unit.Actor), Goal);
	State.bIsThere = DistanceCm < ThereCm;
	State.bIsAtGoal = DistanceCm < AtGoalCm;
	if (Order.Kind == EWorldBuilderUnitOrder::AttackTarget)
	{
		State.bIsFoeGone = not RTSFunctionLibrary::RTSIsValid(Unit.Foe.Get());
		State.bHasFoe = GetCommands(Unit.Actor.Get())->HasAbility(EAbilityID::IdAttack) && not ListFoes(*Unit.Actor, Order.FoeKey).IsEmpty();
		State.bIsFoeComing = GetCommands(Unit.Actor.Get())->HasAbility(EAbilityID::IdAttack) && M_Mission.GetIsPending(Order.FoeKey);
	}
	return State;
}

void FWorldBuilderUnitOrders::Start(FUnit& Unit)
{
	using namespace WorldBuilderUnitOrdersPrivate;
	AActor& Actor = *Unit.Actor;
	ICommands& Commands = *GetCommands(&Actor);
	const FWorldBuilderGivenOrder& Order = Unit.Orders[0];
	Unit.bHasStarted = true;
	Unit.bIsMarch = false;
	Unit.bGoesBack = false;
	Unit.IdleSince.Reset();
	Unit.HeldUpSince.Reset();
	M_Entering.Remove(&Actor);
	if (Unit.bIsEnemy)
	{
		Actor.Tags.AddUnique(SkirmishUnitOrders::MissionOrderTag);
		TakeFromFormations(Actor);
	}
	if (Order.Kind != EOrder::DigIn && Order.Kind != EOrder::Stop)
	{
		LeavePit(Commands);
	}
	switch (Order.Kind)
	{
	case EOrder::Patrol:
		Unit.PatrolStart = FWorldBuilderTriggerWorld::GetPlaceOf(Actor);
		Send(Actor, Order.Place, EOrder::Attack);
		break;
	case EOrder::AttackTarget:
		Unit.Foe = AttackFoe(Actor, Order.FoeKey);
		break;
	case EOrder::Enter:
		EnterBuilding(Actor, Order.Place);
		break;
	case EOrder::Stop:
		(void)Commands.StopCommand();
		break;
	case EOrder::DigIn:
		if (Commands.HasAbility(EAbilityID::IdDigIn))
		{
			(void)Commands.DigIn(bAtOnce);
		}
		break;
	default:
		Send(Actor, Order.Place, Order.Kind);
		break;
	}
}

void FWorldBuilderUnitOrders::March(const TArray<AActor*>& Units, const FVector2D& Place) const
{
	for (AActor* const Unit : Units)
	{
		if (ICommands* const Commands = WorldBuilderUnitOrdersPrivate::GetCommands(Unit))
		{
			WorldBuilderUnitOrdersPrivate::LeavePit(*Commands);
		}
	}
	AEnemyController* const Enemy = FRTS_Statics::GetEnemyControllerForPlayer(&M_Mission, M_Mission.GetEnemyPlayer());
	if (IsValid(Enemy))
	{
		(void)Enemy->SendUnitsToAttackLocation(Units, M_Mission.GetStandingPlace(Place), FAttackMoveWaveSettings());
	}
}

void FWorldBuilderUnitOrders::TakeFromFormations(AActor& Unit) const
{
	const AEnemyController* const Enemy = FRTS_Statics::GetEnemyControllerForPlayer(&M_Mission, M_Mission.GetEnemyPlayer());
	if (not IsValid(Enemy))
	{
		return;
	}
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Vehicles;
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		Squads.Add(Squad);
	}
	if (ATankMaster* const Vehicle = Cast<ATankMaster>(&Unit))
	{
		Vehicles.Add(Vehicle);
	}
	if (UEnemyFormationController* const Formations = Enemy->GetEnemyFormationController(); IsValid(Formations))
	{
		(void)Formations->RemoveUnitsFromAnyFormation(Squads, Vehicles);
	}
	if (UEnemyDirectControlComponent* const DirectControl = Enemy->GetEnemyDirectControlComponent(); IsValid(DirectControl))
	{
		DirectControl->DeregisterDirectControlUnits({&Unit});
	}
}

void FWorldBuilderUnitOrders::Send(AActor& Unit, const FVector2D& Goal, const EWorldBuilderUnitOrder Kind) const
{
	using namespace WorldBuilderUnitOrdersPrivate;
	ICommands& Commands = *GetCommands(&Unit);
	constexpr float NoStop = 0.f;
	const FVector Start(FWorldBuilderTriggerWorld::GetPlaceOf(Unit), Unit.GetActorLocation().Z);
	const FVector End = M_Mission.GetStandingPlace(Goal);
	// One order is one path, and a path cannot be longer than the search for it. Planes need none.
	const TArray<FVector> Route = Unit.IsA<AAircraftMaster>() ? TArray<FVector>{End}
		: FEnemyAttackRoute::BuildLeggedRoute(&M_Mission, Start, End, EnemyAttackRouteConstants::DefaultMaxLegLength, NoStop);
	FVector Last = Start;
	for (int32 Index = 0; Index < Route.Num(); ++Index)
	{
		const FRotator Facing = GetFacing(Last, Route[Index]);
		const bool bIsFirst = Index == 0;
		ECommandQueueError Error = ECommandQueueError::AbilityNotAllowed;
		if (bIsFirst && Kind == EOrder::Retreat)
		{
			Error = Unit.IsA<ASquadController>() ? Commands.RetreatToLocation(Route[Index], bAtOnce)
				: Commands.ReverseUnitToLocation(Route[Index], bAtOnce);
		}
		if (Kind == EOrder::Attack)
		{
			Error = Commands.AttackMoveToLocation(Route[Index], bIsFirst, Facing);
		}
		if (Error != ECommandQueueError::NoError)
		{
			// Also for units that have no order of their own to attack or go back.
			(void)Commands.MoveToLocation(Route[Index], bIsFirst, Facing);
		}
		Last = Route[Index];
	}
}

TArray<AActor*> FWorldBuilderUnitOrders::ListFoes(const AActor& Unit, const int32 FoeKey) const
{
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	TArray<AActor*> Foes;
	for (AActor* const Actor : M_Mission.GetActors(FoeKey))
	{
		if (ASquadController* const Squad = Cast<ASquadController>(Actor))
		{
			Foes.Append(Squad->GetSquadUnitsChecked());
			continue;
		}
		Foes.Add(Actor);
	}
	Foes.RemoveAll([Player](AActor* const Foe)
	{
		return not RTSFunctionLibrary::RTSIsValid(Foe) || not FRTSPlayers::IsActorHostileToPlayer(Foe, Player);
	});
	return Foes;
}

AActor* FWorldBuilderUnitOrders::AttackFoe(AActor& Unit, const int32 FoeKey) const
{
	const FVector2D Place = FWorldBuilderTriggerWorld::GetPlaceOf(Unit);
	AActor* Closest = nullptr;
	double ClosestCm = TNumericLimits<double>::Max();
	for (AActor* const Foe : ListFoes(Unit, FoeKey))
	{
		const double Distance = FVector2D::Distance(Place, FVector2D(Foe->GetActorLocation()));
		Closest = Distance < ClosestCm ? Foe : Closest;
		ClosestCm = FMath::Min(Distance, ClosestCm);
	}
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (Closest && Commands->HasAbility(EAbilityID::IdAttack))
	{
		(void)Commands->AttackActor(Closest, WorldBuilderUnitOrdersPrivate::bAtOnce);
	}
	return Closest;
}

UCargo* FWorldBuilderUnitOrders::FindRoom(AActor& Squad, const FVector2D& Place) const
{
	const ASquadController* const Controller = Cast<ASquadController>(&Squad);
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(&Squad);
	UCargo* Closest = nullptr;
	double ClosestCm = WorldBuilderUnitOrdersPrivate::BuildingCm;
	for (TObjectIterator<UCargo> Each; IsValid(Controller) && Each; ++Each)
	{
		AActor* const Building = Each->GetOwner();
		if (Each->GetWorld() != M_Mission.GetWorld() || not IsValid(Building) || not FWorldBuilderTriggerWorld::GetIsBuilding(*Building))
		{
			continue;
		}
		int32 Coming = 0;
		for (const auto& Entering : M_Entering)
		{
			Coming += Entering.Value == *Each ? 1 : 0;
		}
		// Only an empty building is sure to have room for more than one squad.
		const bool bIsPromised = Coming > 0 && (not Each->GetIsEmpty() || Coming >= Each->GetMaxSquadsSupported());
		const bool bHasRoom = not bIsPromised && Each->GetIsEnabledAndVacant() && Each->GetCanFitSquadPure(Controller);
		const bool bIsHostile = Each->HasHostileOccupant(Player) || FRTSPlayers::IsActorHostileToPlayer(Building, Player);
		const double Distance = FVector2D::Distance(Place, FVector2D(Building->GetActorLocation()));
		if (bHasRoom && not bIsHostile && Distance < ClosestCm)
		{
			Closest = *Each;
			ClosestCm = Distance;
		}
	}
	return Closest;
}

void FWorldBuilderUnitOrders::EnterBuilding(AActor& Unit, const FVector2D& Place)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	UCargo* const Room = Commands->HasAbility(EAbilityID::IdEnterCargo) ? FindRoom(Unit, Place) : nullptr;
	if (not IsValid(Room))
	{
		UE_LOG(LogWorldBuilderOrders, Display, TEXT("RTS_CUSTOM_MISSION %s finds no building with room"), *Unit.GetName());
		return;
	}
	M_Entering.Add(&Unit, Room);
	(void)Commands->EnterCargo(Room->GetOwner(), WorldBuilderUnitOrdersPrivate::bAtOnce);
}

