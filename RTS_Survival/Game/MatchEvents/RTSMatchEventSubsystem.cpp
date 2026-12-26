// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMatchEventSubsystem.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSMatchEventsPrivate
{
	constexpr double SecondsBetweenHits = 5.0;
	// Above this many units the old hits are forgotten.
	constexpr int32 MaxHitUnits = 512;
}

bool URTSMatchEventSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

URTSMatchEventSubsystem* URTSMatchEventSubsystem::FindOnHost(const UObject* const Context)
{
	const UWorld* const World = IsValid(Context) ? Context->GetWorld() : nullptr;
	URTSMatchEventSubsystem* const Events = IsValid(World) ? World->GetSubsystem<URTSMatchEventSubsystem>() : nullptr;
	return IsValid(Events) && not FRTSNetRole::GetIsConnectedClient(World) ? Events : nullptr;
}

URTSMatchEventSubsystem* URTSMatchEventSubsystem::FindHeard(const UObject* const Context)
{
	URTSMatchEventSubsystem* const Events = FindOnHost(Context);
	return IsValid(Events) && Events->OnMatchEvent.IsBound() ? Events : nullptr;
}

void URTSMatchEventSubsystem::ReportLost(AActor& Unit, const FVector& Place)
{
	URTSMatchEventSubsystem* const Events = FindHeard(&Unit);
	if (not IsValid(Events))
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::UnitLost;
	Event.Unit = &Unit;
	Event.Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	Event.Place = Place;
	Events->OnMatchEvent.Broadcast(Event);
}

void URTSMatchEventSubsystem::ReportHit(AActor& Unit)
{
	URTSMatchEventSubsystem* const Events = FindHeard(&Unit);
	if (not IsValid(Events))
	{
		return;
	}
	const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Unit);
	AActor* const Whole = IsValid(Soldier) ? Soldier->GetSquadControllerChecked() : &Unit;
	if (not IsValid(Whole) || not Events->GetIsNewHit(*Whole))
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::UnitHit;
	Event.Unit = Whole;
	Event.Player = FRTSPlayers::GetOwningPlayerOfActor(Whole);
	Event.Place = Unit.GetActorLocation();
	Events->OnMatchEvent.Broadcast(Event);
}

void URTSMatchEventSubsystem::HandleReplaced(const AActor& Old, const AActor& New)
{
	double LastHit = 0.0;
	if (M_LastHitSeconds.RemoveAndCopyValue(TObjectKey<AActor>(&Old), LastHit))
	{
		double& Last = M_LastHitSeconds.FindOrAdd(TObjectKey<AActor>(&New), LastHit);
		Last = FMath::Max(Last, LastHit);
	}
}

bool URTSMatchEventSubsystem::GetIsNewHit(const AActor& Unit)
{
	using namespace RTSMatchEventsPrivate;
	const double Now = GetWorld()->GetTimeSeconds();
	const TObjectKey<AActor> Key(&Unit);
	const double* const Last = M_LastHitSeconds.Find(Key);
	if (Last && Now - *Last < SecondsBetweenHits)
	{
		return false;
	}
	if (not Last && M_LastHitSeconds.Num() >= MaxHitUnits)
	{
		M_LastHitSeconds = M_LastHitSeconds.FilterByPredicate([Now](const TPair<TObjectKey<AActor>, double>& Hit)
		{
			return Now - Hit.Value < SecondsBetweenHits;
		});
	}
	M_LastHitSeconds.Add(Key, Now);
	return true;
}

void URTSMatchEventSubsystem::ReportBuilding(AActor& Building, const ERTSMatchEventStage Stage)
{
	// Without a listener it still remembers what is under construction: one can come before the building is finished.
	URTSMatchEventSubsystem* const Events = FindOnHost(&Building);
	if (not IsValid(Events) || not Events->GetIsNewStage(Building, Stage) || not Events->OnMatchEvent.IsBound())
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::Building;
	Event.Stage = Stage;
	Event.Unit = &Building;
	Event.Player = FRTSPlayers::GetOwningPlayerOfActor(&Building);
	Event.Place = Building.GetActorLocation();
	Events->OnMatchEvent.Broadcast(Event);
}

bool URTSMatchEventSubsystem::GetIsNewStage(const AActor& Building, const ERTSMatchEventStage Stage)
{
	const TObjectKey<AActor> Key(&Building);
	if (Stage == ERTSMatchEventStage::Started)
	{
		const bool bIsNew = not M_Built.Contains(Key) && not M_InConstruction.Contains(Key);
		if (bIsNew)
		{
			M_InConstruction.Add(Key);
		}
		return bIsNew;
	}
	const bool bWasStarted = M_InConstruction.Remove(Key) > 0;
	if (bWasStarted && Stage == ERTSMatchEventStage::Finished)
	{
		M_Built.Add(Key);
	}
	return bWasStarted;
}

void URTSMatchEventSubsystem::ReportTraining(AActor* const Trainer, const FTrainingOption& Option, const ERTSMatchEventStage Stage,
                                             AActor* const Unit)
{
	URTSMatchEventSubsystem* const Events = FindHeard(Trainer);
	if (not IsValid(Events))
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::Training;
	Event.Stage = Stage;
	Event.Unit = IsValid(Unit) ? Unit : Trainer;
	Event.Player = FRTSPlayers::GetOwningPlayerOfActor(Trainer);
	Event.Place = Event.Unit->GetActorLocation();
	Event.Option = Option;
	Events->OnMatchEvent.Broadcast(Event);
}

void URTSMatchEventSubsystem::ReportResearch(const UObject& Context, const ETechnology Technology, const ERTSMatchEventStage Stage,
                                             const int32 Player)
{
	URTSMatchEventSubsystem* const Events = FindHeard(&Context);
	if (not IsValid(Events))
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::Research;
	Event.Stage = Stage;
	Event.Player = Player;
	Event.Technology = Technology;
	Events->OnMatchEvent.Broadcast(Event);
}

void URTSMatchEventSubsystem::ReportScavenging(const AActor& Find, AActor* const Scavenger, const ERTSMatchEventStage Stage,
                                               const int32 Player)
{
	URTSMatchEventSubsystem* const Events = FindHeard(&Find);
	if (not IsValid(Events))
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::Scavenging;
	Event.Stage = Stage;
	Event.Unit = IsValid(Scavenger) ? Scavenger : nullptr;
	Event.Player = Player;
	Event.Place = Find.GetActorLocation();
	Events->OnMatchEvent.Broadcast(Event);
}

void URTSMatchEventSubsystem::ReportStrike(const UObject& Context, const EGlobalAbility Ability, const int32 Player, const FVector& Place)
{
	URTSMatchEventSubsystem* const Events = FindHeard(&Context);
	if (not IsValid(Events))
	{
		return;
	}
	FRTSMatchEvent Event;
	Event.Kind = ERTSMatchEventKind::Strike;
	Event.Player = Player;
	Event.Place = Place;
	Event.Ability = Ability;
	Events->OnMatchEvent.Broadcast(Event);
}
