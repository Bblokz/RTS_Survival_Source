// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderOwnedUnits.h"
#include "WorldBuilderUnitRules.h"

// "The unit that set this off": what the events of the triggers were about, for the actions that come after them.

namespace WorldBuilderTriggerCausesPrivate
{
	using EKind = EWorldBuilderStatementKind;
	// A force can count as arrived when its plane takes off; on the largest map it flies for a while.
	constexpr double FirstUnitSeconds = 120.0;
	// Who hit it before that is not who destroys it now.
	constexpr double AttackerSeconds = 10.0;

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
	const TOptional<FVector2D> Place = FindPlaceOfEvent(Event);
	const bool bIsKnown = M_Causes.Contains(Known);
	if (Units.IsEmpty() && bIsKnown)
	{
		// Who gave it the last hit has just become known.
		NoteAttacker(Known);
		return Known;
	}
	if (Units.IsEmpty() && not Place)
	{
		return INDEX_NONE;
	}
	const int32 Number = bIsKnown ? Known : --M_LastSent;
	NoteUnits(Number, Units, GetIsCauseOfEnemy(Event));
	FCause& Cause = M_Causes[Number];
	Cause.bIsPlaceFixed = Event.Kind == EWorldBuilderStatementKind::SquadEntersBuilding;
	Cause.Place = Units.IsEmpty() || Cause.bIsPlaceFixed ? Place : Cause.Place;
	if (Event.Kind == EWorldBuilderStatementKind::ForceArrived)
	{
		const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Event.TargetKey);
		Cause.Force = Event.TargetKey;
		Cause.NextUnit = Arrived ? Arrived->Num() : 0;
		Cause.LastUnitSeconds = M_SentUnits[Number].GiveUpSeconds;
	}
	NoteAttacker(Number);
	return Number;
}

void FWorldBuilderTriggerWorld::NoteUnits(const int32 Number, const TArray<AActor*>& Units, const bool bIsEnemy)
{
	FCause& Cause = M_Causes.FindOrAdd(Number);
	if (not Units.IsEmpty())
	{
		Cause.Place = GetPlaceOf(*Units[0]);
		Cause.Name = GetNameOfUnit(*Units[0]);
		Cause.Seen = See(*Units[0]);
	}
	Cause.Victims.Reset();
	for (AActor* const Unit : Units)
	{
		Cause.Victims.Add(TObjectKey<AActor>(Unit));
	}
	M_Mission.M_Actors.FindOrAdd(Number) = TArray<TWeakObjectPtr<AActor>>(Units);
	FWorldBuilderSentUnits& Sent = M_SentUnits.FindOrAdd(Number);
	Sent.Key = Number;
	Sent.bIsEnemy = bIsEnemy;
	Sent.GiveUpSeconds = M_Mission.GetWorld()->GetTimeSeconds() + (Units.IsEmpty()
		? WorldBuilderTriggerCausesPrivate::FirstUnitSeconds : FWorldBuilderWaitingAttack::LastUnitSeconds);
}

void FWorldBuilderTriggerWorld::NoteAttacker(const int32 Number)
{
	const URTSCombatPingSubsystem* const Hits = M_Mission.GetWorld()->GetSubsystem<URTSCombatPingSubsystem>();
	const URTSCombatPingSubsystem::FAttack* Latest = nullptr;
	for (int32 Index = 0; IsValid(Hits) && Index < M_Causes[Number].Victims.Num(); ++Index)
	{
		const URTSCombatPingSubsystem::FAttack* const Attack = Hits->FindLastAttack(M_Causes[Number].Victims[Index]);
		const bool bIsLater = Attack && (not Latest || Attack->M_MatchSeconds > Latest->M_MatchSeconds);
		Latest = bIsLater ? Attack : Latest;
	}
	if (not Latest || M_Mission.GetWorld()->GetTimeSeconds() - Latest->M_MatchSeconds > WorldBuilderTriggerCausesPrivate::AttackerSeconds)
	{
		ForgetCause(M_Causes[Number].Attacker);
		M_Causes[Number].Attacker = INDEX_NONE;
		return;
	}
	AActor* const Attacker = Latest->M_Attacker.Get();
	const bool bIsAlive = RTSFunctionLibrary::RTSIsValid(Attacker);
	if (not bIsAlive && not Latest->M_AttackerPlace)
	{
		return;
	}
	if (M_Causes[Number].Attacker == INDEX_NONE)
	{
		M_Causes[Number].Attacker = --M_LastSent;
	}
	const int32 AttackerNumber = M_Causes[Number].Attacker;
	NoteUnits(AttackerNumber, bIsAlive ? TArray<AActor*>{Attacker} : TArray<AActor*>(),
	          Latest->M_AttackerPlayer == M_Mission.GetEnemyPlayer());
	if (not bIsAlive)
	{
		FCause& Dead = M_Causes[AttackerNumber];
		Dead.Place = Latest->M_AttackerPlace;
		Dead.Name = Latest->M_AttackerName;
		Dead.Seen = SeeType(Latest->M_AttackerUnit);
		Dead.Seen->Player = Latest->M_AttackerPlayer;
		Dead.Seen->Unit.Position = *Latest->M_AttackerPlace;
	}
}

int32 FWorldBuilderTriggerWorld::GetAttackerOf(const int32 Cause) const
{
	const FCause* const Known = M_Causes.Find(Cause);
	return Known ? Known->Attacker : INDEX_NONE;
}

int32 FWorldBuilderTriggerWorld::HoldUnits(const int32 Key)
{
	using namespace WorldBuilderTriggerCausesPrivate;
	const FWorldBuilderSentUnits* const Found = M_SentUnits.Find(Key);
	if (not Found)
	{
		return INDEX_NONE;
	}
	const FWorldBuilderSentUnits Sent = *Found;
	const int32 Number = --M_LastSent;
	if (const FCause* const Known = M_Causes.Find(Key))
	{
		FCause Copy = *Known;
		Copy.bIsForgotten = false;
		// The one that it came from takes its attacker along when it goes.
		Copy.Attacker = INDEX_NONE;
		const TArray<TWeakObjectPtr<AActor>> Units = M_Mission.M_Actors.FindRef(Key);
		M_Mission.M_Actors.Add(Number, Units);
		M_Causes.Add(Number, Copy);
	}
	else
	{
		FCause& Cause = M_Causes.Add(Number);
		Cause.Force = Sent.Key;
		Cause.NextUnit = Sent.FirstUnit;
		Cause.LastUnitSeconds = M_Mission.GetWorld()->GetTimeSeconds() + FirstUnitSeconds;
	}
	FWorldBuilderSentUnits& Held = M_SentUnits.Add(Number, Sent);
	Held.Key = Number;
	Held.FirstUnit = 0;
	AdvanceCause(Number, M_Causes[Number]);
	return Number;
}

int32 FWorldBuilderTriggerWorld::HoldMade(const int32 Units)
{
	const int32 Number = HoldUnits(Units);
	FCause* const Cause = M_Causes.Find(Number);
	const FWorldBuilderGroup* const Force = Cause ? M_Mission.M_Document->Mission.FindGroup(Cause->Force) : nullptr;
	if (not Force)
	{
		return Number;
	}
	Cause->Expected = Force->GetUnitCount();
	// Its own time counts from now, so it can come much later.
	const FTimerHandle* const Timer = M_Mission.M_SendTimerHandles.Find(Cause->Force);
	const float Delay = Timer ? M_Mission.GetWorld()->GetTimerManager().GetTimerRemaining(*Timer) : 0.f;
	Cause->LastUnitSeconds += FMath::Max(Delay, 0.f);
	return Number;
}

EWorldBuilderUnitsState FWorldBuilderTriggerWorld::GetStateOf(const int32 Units) const
{
	const FCause* const Cause = M_Causes.Find(Units);
	if (not Cause)
	{
		return EWorldBuilderUnitsState::Nobody;
	}
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Units);
	const int32 Count = Arrived ? Arrived->Num() : 0;
	// A force of the map comes in its own way, which only tells how many there will be.
	const bool bIsForce = Cause->Force > INDEX_NONE;
	const TArray<TWeakObjectPtr<AActor>>* const Source = M_Mission.M_Actors.Find(Cause->Force);
	// The triggers look before this list grows, so what has just arrived is not in it yet.
	const bool bIsUnseen = Source && Cause->NextUnit < Source->Num();
	const bool bIsMissing = bIsUnseen || (bIsForce ? Count < Cause->Expected : M_Mission.GetIsPending(Cause->Force));
	const bool bCanCome = bIsMissing && M_Mission.GetWorld()->GetTimeSeconds() < Cause->LastUnitSeconds;
	if (Count == 0)
	{
		return bCanCome ? EWorldBuilderUnitsState::Coming : EWorldBuilderUnitsState::Nobody;
	}
	// Orders that belong to their arrival come first.
	const bool bIsReady = not bCanCome && Cause->ReadyLooks >= FWorldBuilderWaitingAttack::LooksUntilOrder;
	return bIsReady ? EWorldBuilderUnitsState::Ready : EWorldBuilderUnitsState::Coming;
}

bool FWorldBuilderTriggerWorld::GetHasLoaded(const AActor* const Unit)
{
	const ASquadController* const Squad = Cast<ASquadController>(Unit);
	return not IsValid(Unit) || (Unit->HasActorBegunPlay() && (not IsValid(Squad) || Squad->GetIsSquadFullyLoadedAndInitialized()));
}

int32 FWorldBuilderTriggerWorld::HoldPlace(const int32 Key)
{
	const TOptional<FVector2D> Place = FindPlace(Key);
	if (not Place)
	{
		return INDEX_NONE;
	}
	const int32 Number = --M_LastSent;
	M_Causes.Add(Number).Place = Place;
	return Number;
}

FString FWorldBuilderTriggerWorld::GetNameOfUnit(const AActor& Unit)
{
	const URTSComponent* const Info = Unit.FindComponentByClass<URTSComponent>();
	bool bHasName = false;
	const FString Name = IsValid(Info) ? Info->GetDisplayName(bHasName) : FString();
	return bHasName ? Name : FString();
}

bool FWorldBuilderTriggerWorld::GetIsPoint(const int32 Key) const
{
	return M_Mission.M_Document->Mission.FindPoint(Key) != nullptr;
}

TOptional<FString> FWorldBuilderTriggerWorld::GetNameOf(const int32 Key) const
{
	const auto MakeName = [](const FString& Name) { return Name.IsEmpty() ? TOptional<FString>() : TOptional<FString>(Name); };
	if (const FCause* const Cause = M_Causes.Find(Key))
	{
		return MakeName(Cause->Name);
	}
	const FWorldBuilderMission& Mission = M_Mission.M_Document->Mission;
	const FWorldBuilderPoint* const Point = Mission.FindPoint(Key);
	if (Point && not Point->Name.IsEmpty())
	{
		return Point->Name;
	}
	for (const AActor* const Unit : M_Mission.GetActors(Key))
	{
		if (IsValid(Unit))
		{
			return MakeName(GetNameOfUnit(*Unit));
		}
	}
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	const FWorldBuilderObject* const Object = M_Mission.M_Document->FindObject(Key);
	const FWorldBuilderCatalogEntry* const Entry = Object && IsValid(Catalog) ? Catalog->FindEntry(Object->CatalogId) : nullptr;
	return Entry ? MakeName(Entry->DisplayName.ToString()) : TOptional<FString>();
}

void FWorldBuilderTriggerWorld::ForgetCause(const int32 Cause)
{
	if (FCause* const Known = M_Causes.Find(Cause))
	{
		Known->bIsForgotten = true;
		if (FCause* const Attacker = M_Causes.Find(Known->Attacker))
		{
			Attacker->bIsForgotten = true;
		}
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
	case EKind::SquadEntersBuilding:
		Units.Add(FindSquadInBuilding(Event.PointKey, Event.Side).Value);
		break;
	default:
		break;
	}
	Units.RemoveAll([](AActor* const Unit) { return not RTSFunctionLibrary::RTSIsValid(Unit); });
	return Units;
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindPlaceOfEvent(const FWorldBuilderStatement& Event) const
{
	using namespace WorldBuilderTriggerCausesPrivate;
	const auto GetPlace = [](const AActor* const Actor)
	{
		return IsValid(Actor) ? TOptional<FVector2D>(FVector2D(Actor->GetActorLocation())) : TOptional<FVector2D>();
	};
	switch (Event.Kind)
	{
	case EKind::ForceArrived:
	case EKind::TargetDestroyed:
	case EKind::TargetWeakened: return FindPlaceOnMap(Event.TargetKey);
	case EKind::SquadEntersBuilding: return GetPlace(FindSquadInBuilding(Event.PointKey, Event.Side).Key);
	case EKind::CraneTaken: return GetPlace(FindHeldCrane(Event.PointKey, Event.Side));
	case EKind::CaptureTaken: return FindLastCapture(Event.PointKey, Event.Side);
	default: return {};
	}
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
		if (WorldBuilderUnitRules::GetIsOnMap(Unit) && Region->GetContains(FVector2D(Unit->GetActorLocation())))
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
	case EKind::SquadEntersBuilding:
		return Event.Side == EWorldBuilderTriggerSide::Enemy;
	case EKind::BaseAttacked:
		return FindAttackedPlayer(Event.Bases) == M_Mission.GetEnemyPlayer();
	default:
		return GetIsOfEnemy(Event.TargetKey);
	}
}

bool FWorldBuilderTriggerWorld::GetIsOfEnemy(const int32 TargetKey) const
{
	const FWorldBuilderGroup* const Force = M_Mission.M_Document->Mission.FindGroup(TargetKey);
	const UWorldBuilderOwnedUnits* const Placed = M_Mission.GetOwnedUnits();
	const bool bIsPlacedEnemy = IsValid(Placed) && Placed->GetPlayerOf(TargetKey) == M_Mission.GetEnemyPlayer();
	return Force ? not Force->GetIsOwn() : bIsPlacedEnemy;
}

void FWorldBuilderTriggerWorld::AdvanceCause(const int32 Number, FCause& Cause)
{
	TArray<TWeakObjectPtr<AActor>>& Units = M_Mission.M_Actors.FindOrAdd(Number);
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Cause.Force);
	const double Seconds = M_Mission.GetWorld()->GetTimeSeconds();
	const bool bCanGrow = Arrived && Seconds < Cause.LastUnitSeconds;
	const bool bIsForce = Cause.Force > INDEX_NONE;
	if (bCanGrow && bIsForce && Units.IsEmpty() && Cause.NextUnit < Arrived->Num())
	{
		// The first one has landed, and the others come soon after it.
		Cause.LastUnitSeconds = Seconds + FWorldBuilderWaitingAttack::LastUnitSeconds;
	}
	for (; bCanGrow && Cause.NextUnit < Arrived->Num(); ++Cause.NextUnit)
	{
		Units.Add((*Arrived)[Cause.NextUnit]);
		Cause.ReadyLooks = 0;
	}
	const bool bHaveLoaded = not Units.ContainsByPredicate([](const TWeakObjectPtr<AActor>& Unit) { return not GetHasLoaded(Unit.Get()); });
	Cause.ReadyLooks = bHaveLoaded && not Units.IsEmpty() ? Cause.ReadyLooks + 1 : 0;
	const TWeakObjectPtr<AActor>* const First = Units.FindByPredicate([](const TWeakObjectPtr<AActor>& Unit)
	{
		return RTSFunctionLibrary::RTSIsValid(Unit.Get());
	});
	if (First)
	{
		Cause.Place = Cause.bIsPlaceFixed ? Cause.Place : GetPlaceOf(*First->Get());
		Cause.Name = Cause.Name.IsEmpty() ? GetNameOfUnit(*First->Get()) : Cause.Name;
		// Once it is lost it stays as it was at the last look.
		Cause.Seen = See(*First->Get());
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
				return Waiting.GetUnits().Key == Number || Waiting.GetOrder().FoeKey == Number;
			})
			|| M_UnitOrders.GetIsAttacked(Number)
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
	if (PointKey == ChosenPlaceKey)
	{
		return M_ChosenPlace;
	}
	const FWorldBuilderPoint* const Point = M_Mission.M_Document->Mission.FindPoint(PointKey);
	// A variable for units can stand where a point does.
	return Point ? TOptional<FVector2D>(Point->Position) : FindPlaceOfUnit(PointKey);
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindPlaceOnMap(const int32 TargetKey) const
{
	const FWorldBuilderDocument& Map = *M_Mission.M_Document;
	if (const FWorldBuilderObject* const Object = Map.FindObject(TargetKey))
	{
		return Object->Position;
	}
	const FWorldBuilderGroup* const Force = Map.Mission.FindGroup(TargetKey);
	return Force ? TOptional<FVector2D>(Force->Position) : TOptional<FVector2D>();
}

TArray<int32> FWorldBuilderTriggerWorld::ListNumbers(const FWorldBuilderStatement& Statement) const
{
	if (WorldBuilderStatements::GetHasPlace(Statement.Kind))
	{
		// The other PC reads the action on its map, which does not say what an event or a variable stood for.
		const TOptional<FVector2D> Place = FindPlace(Statement.PointKey);
		if (not Place.IsSet())
		{
			return {};
		}
		TArray<int32> Numbers = {FMath::RoundToInt32(Place->X), FMath::RoundToInt32(Place->Y)};
		if (GetIsPoint(Statement.PointKey))
		{
			Numbers.Add(Statement.PointKey);
		}
		return Numbers;
	}
	if (Statement.Kind == EWorldBuilderStatementKind::ShowRoute)
	{
		return ListRoute(Statement.TargetKey);
	}
	TArray<int32> Values;
	if (Statement.Kind == EWorldBuilderStatementKind::ShowCountdown || Statement.Kind == EWorldBuilderStatementKind::ChangeLight)
	{
		Values.Add(FMath::CeilToInt32(Statement.Seconds));
	}
	return Values;
}
