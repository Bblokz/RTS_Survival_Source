// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderOwnedUnits.h"

// "The unit that set this off": what the events of the triggers were about, for the actions that come after them.

namespace WorldBuilderTriggerCausesPrivate
{
	using EKind = EWorldBuilderStatementKind;
	// A force can count as arrived when its plane takes off; on the largest map it flies for a while.
	constexpr double FirstUnitSeconds = 120.0;


	/** @return The squad of a soldier; every other unit and building is itself. */
	AActor* GetWhole(AActor* const Unit)
	{
		const ASquadUnit* const Soldier = Cast<ASquadUnit>(Unit);
		return IsValid(Soldier) ? Soldier->GetSquadControllerChecked() : Unit;
	}
}

FVector2D FWorldBuilderTriggerWorld::GetPlaceOf(AActor& Unit)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad))
	{
		return FVector2D(Unit.GetActorLocation());
	}
	for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
	{
		if (RTSFunctionLibrary::RTSIsValid(Soldier))
		{
			return FVector2D(Soldier->GetActorLocation());
		}
	}
	return FVector2D(Squad->GetActorLocation());
}

int32 FWorldBuilderTriggerWorld::NoteCause(const FWorldBuilderStatement& Event, const int32 Known)
{
	const TArray<AActor*> Units = ListCause(Event);
	const bool bIsKnown = M_Causes.Contains(Known);
	const bool bCanHaveUnits = Event.Kind == EWorldBuilderStatementKind::ForceArrived
		|| Event.Kind == EWorldBuilderStatementKind::TargetDestroyed
		|| Event.Kind == EWorldBuilderStatementKind::TargetWeakened;
	if (Units.IsEmpty() && (bIsKnown || not bCanHaveUnits))
	{
		return bIsKnown ? Known : INDEX_NONE;
	}
	const int32 Number = bIsKnown ? Known : --M_LastSent;
	FCause& Cause = M_Causes.FindOrAdd(Number);
	Cause.Place = Units.IsEmpty() ? FindPlaceOnMap(Event.TargetKey) : GetPlaceOf(*Units[0]);
	M_Mission.M_Actors.FindOrAdd(Number) = TArray<TWeakObjectPtr<AActor>>(Units);
	FWorldBuilderSentUnits& Sent = M_SentUnits.FindOrAdd(Number);
	Sent.Key = Number;
	Sent.bIsEnemy = GetIsCauseOfEnemy(Event);
	Sent.GiveUpSeconds = M_Mission.GetWorld()->GetTimeSeconds() + (Units.IsEmpty()
		? WorldBuilderTriggerCausesPrivate::FirstUnitSeconds : FWorldBuilderWaitingAttack::LastUnitSeconds);
	if (Event.Kind == EWorldBuilderStatementKind::ForceArrived)
	{
		const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Event.TargetKey);
		Cause.Force = Event.TargetKey;
		Cause.NextUnit = Arrived ? Arrived->Num() : 0;
		Cause.LastUnitSeconds = Sent.GiveUpSeconds;
	}
	return Number;
}

void FWorldBuilderTriggerWorld::ForgetCause(const int32 Cause)
{
	if (FCause* const Known = M_Causes.Find(Cause))
	{
		Known->bIsForgotten = true;
	}
}

TArray<AActor*> FWorldBuilderTriggerWorld::ListCause(const FWorldBuilderStatement& Event) const
{
	using namespace WorldBuilderTriggerCausesPrivate;
	TArray<AActor*> Units;
	switch (Event.Kind)
	{
	case EKind::UnitsEnter:
	case EKind::UnitsLeave:
		Units = ListUnitsIn(Event.PointKey, Event.Side);
		break;
	case EKind::TargetDestroyed:
	case EKind::TargetWeakened:
	case EKind::TargetFights:
		Units = M_Mission.GetActors(Event.TargetKey);
		break;
	case EKind::ForceArrived:
		Units = ListArrived(Event.TargetKey);
		break;
	case EKind::BaseAttacked:
		Units.Add(GetWhole(FindHitInBase(Event.Bases)));
		break;
	case EKind::VehicleDugOut:
		Units.Add(FindDugOut(Event.PointKey, Event.Side));
		break;
	default:
		break;
	}
	Units.RemoveAll([](AActor* const Unit) { return not RTSFunctionLibrary::RTSIsValid(Unit); });
	return Units;
}

TArray<AActor*> FWorldBuilderTriggerWorld::ListUnitsIn(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	TArray<AActor*> Found;
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&M_Mission);
	if (not Region || not IsValid(Units))
	{
		return Found;
	}
	const auto AddWhenInside = [Region, &Found](AActor* const Unit)
	{
		if (RTSFunctionLibrary::RTSIsValid(Unit) && Region->GetContains(FVector2D(Unit->GetActorLocation())))
		{
			Found.AddUnique(WorldBuilderTriggerCausesPrivate::GetWhole(Unit));
		}
	};
	for (const uint8 Player : ListPlayers(Side))
	{
		for (ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayer(Player))
		{
			AddWhenInside(Soldier);
		}
		for (ATankMaster* const Vehicle : Units->GetPlayerTanks(Player))
		{
			AddWhenInside(Vehicle);
		}
	}
	return Found;
}

TArray<AActor*> FWorldBuilderTriggerWorld::ListArrived(const int32 Force) const
{
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Force);
	if (not Arrived)
	{
		// What another part of the match has made stands on the map from the start, and never comes a second time.
		return M_Mission.GetActors(Force);
	}
	TArray<AActor*> Units;
	for (int32 Index = M_Mission.M_ArrivalStarts.FindRef(Force); Index < Arrived->Num(); ++Index)
	{
		Units.Add((*Arrived)[Index].Get());
	}
	return Units;
}

bool FWorldBuilderTriggerWorld::GetIsCauseOfEnemy(const FWorldBuilderStatement& Event) const
{
	using namespace WorldBuilderTriggerCausesPrivate;
	switch (Event.Kind)
	{
	case EKind::UnitsEnter:
	case EKind::UnitsLeave:
	case EKind::VehicleDugOut:
		return Event.Side == EWorldBuilderTriggerSide::Enemy;
	case EKind::BaseAttacked:
		return FindAttackedPlayer(Event.Bases) == M_Mission.GetEnemyPlayer();
	default:
	{
		const FWorldBuilderGroup* const Force = M_Mission.M_Document->Mission.FindGroup(Event.TargetKey);
		const UWorldBuilderOwnedUnits* const Placed = M_Mission.GetOwnedUnits();
		const bool bIsPlacedEnemy = IsValid(Placed) && Placed->GetPlayerOf(Event.TargetKey) == M_Mission.GetEnemyPlayer();
		return Force ? not Force->GetIsOwn() : bIsPlacedEnemy;
	}
	}
}

void FWorldBuilderTriggerWorld::AdvanceCause(const int32 Number, FCause& Cause)
{
	TArray<TWeakObjectPtr<AActor>>& Units = M_Mission.M_Actors.FindOrAdd(Number);
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Cause.Force);
	const double Seconds = M_Mission.GetWorld()->GetTimeSeconds();
	const bool bCanGrow = Arrived && Seconds < Cause.LastUnitSeconds;
	if (bCanGrow && Units.IsEmpty() && Cause.NextUnit < Arrived->Num())
	{
		// The first one has landed, and the others come soon after it.
		Cause.LastUnitSeconds = Seconds + FWorldBuilderWaitingAttack::LastUnitSeconds;
	}
	for (; bCanGrow && Cause.NextUnit < Arrived->Num(); ++Cause.NextUnit)
	{
		Units.Add((*Arrived)[Cause.NextUnit]);
	}
	const TWeakObjectPtr<AActor>* const First = Units.FindByPredicate([](const TWeakObjectPtr<AActor>& Unit)
	{
		return RTSFunctionLibrary::RTSIsValid(Unit.Get());
	});
	if (First)
	{
		Cause.Place = GetPlaceOf(*First->Get());
	}
}

void FWorldBuilderTriggerWorld::AdvanceCauses()
{
	for (auto Each = M_Causes.CreateIterator(); Each; ++Each)
	{
		const int32 Number = Each.Key();
		const bool bIsNeeded = not Each.Value().bIsForgotten
			|| M_WaitingAttacks.ContainsByPredicate([Number](const FWorldBuilderWaitingAttack& Waiting)
			{
				return Waiting.GetUnits().Key == Number;
			})
			|| M_Promotions.ContainsByPredicate([Number](const FPromotion& Promotion) { return Promotion.TargetKey == Number; })
			|| M_Stops.ContainsByPredicate([Number](const FStop& Stop) { return Stop.TargetKey == Number; })
			|| M_Marks.ContainsByPredicate([Number](const FMark& Mark) { return Mark.TargetKey == Number; });
		if (bIsNeeded)
		{
			AdvanceCause(Number, Each.Value());
			continue;
		}
		M_Mission.M_Actors.Remove(Number);
		M_SentUnits.Remove(Number);
		Each.RemoveCurrent();
	}
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindPlace(const int32 PointKey) const
{
	if (const FCause* const Cause = M_Causes.Find(PointKey))
	{
		return Cause->Place;
	}
	const FWorldBuilderPoint* const Point = M_Mission.M_Document->Mission.FindPoint(PointKey);
	return Point ? TOptional<FVector2D>(Point->Position) : TOptional<FVector2D>();
}

FVector2D FWorldBuilderTriggerWorld::FindPlaceOnMap(const int32 TargetKey) const
{
	const FWorldBuilderDocument& Map = *M_Mission.M_Document;
	if (const FWorldBuilderObject* const Object = Map.FindObject(TargetKey))
	{
		return Object->Position;
	}
	const FWorldBuilderGroup* const Force = Map.Mission.FindGroup(TargetKey);
	return Force ? Force->Position : FVector2D::ZeroVector;
}

TArray<int32> FWorldBuilderTriggerWorld::ListNumbers(const FWorldBuilderStatement& Statement) const
{
	if (M_Causes.Contains(Statement.PointKey))
	{
		const FVector2D Place = M_Causes[Statement.PointKey].Place;
		return {FMath::RoundToInt32(Place.X), FMath::RoundToInt32(Place.Y)};
	}
	if (Statement.Kind == EWorldBuilderStatementKind::ShowRoute)
	{
		return ListRoute(Statement.TargetKey);
	}
	TArray<int32> Values;
	for (const int32 Id : WorldBuilderVariableTexts::ListIds(Statement.Text))
	{
		Values.Add(M_Mission.GetVariable(Id));
	}
	if (Statement.Kind == EWorldBuilderStatementKind::ShowCountdown || Statement.Kind == EWorldBuilderStatementKind::ChangeLight)
	{
		// Always the last one: WorldBuilderTriggerEffects::Show.
		Values.Add(FMath::CeilToInt32(Statement.Seconds));
	}
	return Values;
}
