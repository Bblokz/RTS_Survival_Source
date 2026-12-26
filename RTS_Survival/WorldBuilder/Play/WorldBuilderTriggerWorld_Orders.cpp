// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "WorldBuilderMissionSubsystem.h"

// Who gets the orders of triggers, and when: units that are not there yet get them once they can take them.

namespace WorldBuilderOrdersPrivate
{
	TOptional<EWorldBuilderUnitOrder> GetOrder(const EWorldBuilderStatementKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderStatementKind::OrderAttack: return EWorldBuilderUnitOrder::Attack;
		case EWorldBuilderStatementKind::OrderRetreat: return EWorldBuilderUnitOrder::Retreat;
		case EWorldBuilderStatementKind::OrderDigIn: return EWorldBuilderUnitOrder::DigIn;
		case EWorldBuilderStatementKind::OrderMove: return EWorldBuilderUnitOrder::Move;
		case EWorldBuilderStatementKind::OrderPatrol: return EWorldBuilderUnitOrder::Patrol;
		case EWorldBuilderStatementKind::OrderAttackTarget: return EWorldBuilderUnitOrder::AttackTarget;
		case EWorldBuilderStatementKind::OrderEnter: return EWorldBuilderUnitOrder::Enter;
		case EWorldBuilderStatementKind::OrderStop: return EWorldBuilderUnitOrder::Stop;
		default: return {};
		}
	}

	bool GetNeedsPlace(const EWorldBuilderUnitOrder Order)
	{
		return Order != EWorldBuilderUnitOrder::DigIn && Order != EWorldBuilderUnitOrder::Stop && Order != EWorldBuilderUnitOrder::AttackTarget;
	}
}

bool FWorldBuilderTriggerWorld::TryOrder(const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderOrdersPrivate;
	const TOptional<EWorldBuilderUnitOrder> Kind = GetOrder(Statement.Kind);
	if (not Kind)
	{
		return false;
	}
	const TOptional<FVector2D> Place = FindPlace(Statement.PointKey);
	if (Place || not GetNeedsPlace(*Kind))
	{
		const bool bIsAfter = Statement.OrderTiming == EWorldBuilderOrderTiming::After;
		OrderUnits(Statement.TargetKey, {*Kind, Place.Get(FVector2D::ZeroVector), Statement.FoeKey, bIsAfter});
	}
	return true;
}

TOptional<FWorldBuilderSentUnits> FWorldBuilderTriggerWorld::FindComing(const int32 Force) const
{
	// How long a plane or the first drop can take.
	constexpr double FirstUnitSeconds = 120.0;
	const FTimerHandle* const Timer = M_Mission.M_SendTimerHandles.Find(Force);
	const float Delay = Timer ? M_Mission.GetWorld()->GetTimerManager().GetTimerRemaining(*Timer) : 0.f;
	const bool bIsComing = M_Mission.GetIsPending(Force) || Delay > 0.f;
	if (not bIsComing || M_Mission.CountArrived(Force) > 0)
	{
		return {};
	}
	FWorldBuilderSentUnits Coming;
	Coming.Key = Force;
	Coming.bIsEnemy = GetIsOfEnemy(Force);
	Coming.GiveUpSeconds = M_Mission.GetWorld()->GetTimeSeconds() + FMath::Max(Delay, 0.f) + FirstUnitSeconds;
	return Coming;
}

void FWorldBuilderTriggerWorld::OrderUnits(const int32 Key, const FWorldBuilderGivenOrder& Given)
{
	FWorldBuilderGivenOrder Order = Given;
	Order.Number = ++M_LastOrder;
	const FWorldBuilderSentUnits* const Known = M_SentUnits.Find(Key);
	const TOptional<FWorldBuilderSentUnits> Sent = Known ? TOptional<FWorldBuilderSentUnits>(*Known) : FindComing(Key);
	if (not Sent)
	{
		M_UnitOrders.Give(M_Mission.GetActors(Key), Order, GetIsOfEnemy(Key));
		return;
	}
	if (not Order.bIsAfter)
	{
		// The last order counts. Those of the same force that came before have their own.
		M_WaitingAttacks.RemoveAll([Sent](const FWorldBuilderWaitingAttack& Waiting) {
			return Waiting.GetUnits().Key == Sent->Key && Waiting.GetUnits().FirstUnit == Sent->FirstUnit;
		});
	}
	// Orders of the same units become ready in the order in which they were given.
	M_WaitingAttacks.Emplace(*Sent, Order);
}

int32 FWorldBuilderTriggerWorld::FindEndOf(const FWorldBuilderSentUnits& Sent) const
{
	int32 End = MAX_int32;
	for (const TPair<int32, FWorldBuilderSentUnits>& Other : M_SentUnits)
	{
		const bool bIsLater = Other.Value.Key == Sent.Key && Other.Value.FirstUnit > Sent.FirstUnit;
		End = bIsLater ? FMath::Min(End, Other.Value.FirstUnit) : End;
	}
	return End;
}

void FWorldBuilderTriggerWorld::AdvanceOrder(FWorldBuilderWaitingAttack& Waiting)
{
	const FWorldBuilderSentUnits& Sent = Waiting.GetUnits();
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Sent.Key);
	const int32 End = Arrived ? FMath::Min(Arrived->Num(), FindEndOf(Sent)) : 0;
	TArray<bool> IsReady;
	for (int32 Index = Sent.FirstUnit; Index < End; ++Index)
	{
		const AActor* const Unit = (*Arrived)[Index].Get();
		const ASquadController* const Squad = Cast<ASquadController>(Unit);
		IsReady.Add(IsValid(Unit) && (not IsValid(Squad) || Squad->GetIsSquadFullyLoaded()));
	}
	TArray<AActor*> Units;
	for (const int32 Index : Waiting.Look(IsReady, M_Mission.GetWorld()->GetTimeSeconds()))
	{
		if (AActor* const Unit = (*Arrived)[Sent.FirstUnit + Index].Get())
		{
			Units.Add(Unit);
		}
	}
	if (not Units.IsEmpty())
	{
		M_UnitOrders.Give(Units, Waiting.GetOrder(), Sent.bIsEnemy);
	}
}
