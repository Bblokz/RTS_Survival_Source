// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderUnitRules.h"

// Events about any unit, and about what the players do: the game tells each time that it happens, and the triggers look at all
// of it together a moment later.

namespace WorldBuilderTriggerHappenedPrivate
{
	using EKind = EWorldBuilderStatementKind;
	// More than this in one look would only slow the match down.
	constexpr int32 MaxPerLook = 500;

	EKind GetStatementKind(const ERTSMatchEventKind Kind)
	{
		switch (Kind)
		{
		case ERTSMatchEventKind::UnitHit: return EKind::AnyAttacked;
		case ERTSMatchEventKind::Building: return EKind::BuildingBuilt;
		case ERTSMatchEventKind::Training: return EKind::UnitTrained;
		case ERTSMatchEventKind::Research: return EKind::TechResearched;
		case ERTSMatchEventKind::Scavenging: return EKind::Scavenged;
		case ERTSMatchEventKind::Strike: return EKind::StrikeCalled;
		default: return EKind::AnyLost;
		}
	}

	EWorldBuilderStage GetStage(const ERTSMatchEventStage Stage)
	{
		switch (Stage)
		{
		case ERTSMatchEventStage::Started: return EWorldBuilderStage::Started;
		case ERTSMatchEventStage::Cancelled: return EWorldBuilderStage::Cancelled;
		default: return EWorldBuilderStage::Finished;
		}
	}

	bool GetIsCrossing(const EKind Kind)
	{
		return Kind == EKind::AnyEnters || Kind == EKind::AnyLeaves;
	}

	/** @return Whether it is no unit of its own: a part of another one, or a plane that only comes by for a strike. */
	bool GetIsPart(const AActor& Unit)
	{
		const AAircraftMaster* const Plane = Cast<AAircraftMaster>(&Unit);
		const USelectionComponent* const Selection = IsValid(Plane) ? Plane->GetSelectionComponent() : nullptr;
		const bool bPassesBy = IsValid(Plane) && not (IsValid(Selection) && Selection->GetCanBeSelected());
		return bPassesBy || IsValid(Unit.GetParentActor());
	}
}

FWorldBuilderTriggerWorld::~FWorldBuilderTriggerWorld()
{
	if (URTSMatchEventSubsystem* const Events = M_MatchEvents.Get())
	{
		Events->OnMatchEvent.Remove(M_MatchEventHandle);
	}
}

void FWorldBuilderTriggerWorld::ListenToMatch()
{
	using namespace WorldBuilderTriggerHappenedPrivate;
	const TSet<EKind> OfMatch = {EKind::AnyLost, EKind::AnyAttacked, EKind::BuildingBuilt, EKind::UnitTrained, EKind::TechResearched,
		EKind::Scavenged, EKind::StrikeCalled};
	for (const FWorldBuilderTrigger& Trigger : M_Mission.M_Document->Mission.Triggers)
	{
		for (const FWorldBuilderStatement& Event : Trigger.Events)
		{
			if (GetIsCrossing(Event.Kind))
			{
				M_AskedKinds.Add(Event.Kind);
				M_Regions.Watch(Event.PointKey);
			}
			if (OfMatch.Contains(Event.Kind))
			{
				M_AskedKinds.Add(Event.Kind);
			}
		}
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			for (const FWorldBuilderStatement& Statement : Trigger.GetStatements(List.Role, List.Part))
			{
				if (Statement.Kind == EKind::UnitFits && Statement.TargetKey > INDEX_NONE)
				{
					M_LastSeen.FindOrAdd(Statement.TargetKey);
				}
			}
		}
	}
	URTSMatchEventSubsystem* const Events = M_Mission.GetWorld()->GetSubsystem<URTSMatchEventSubsystem>();
	if (IsValid(Events) && not M_AskedKinds.Intersect(OfMatch).IsEmpty())
	{
		M_MatchEvents = Events;
		M_MatchEventHandle = Events->OnMatchEvent.AddRaw(this, &FWorldBuilderTriggerWorld::NoteMatchEvent);
	}
}

void FWorldBuilderTriggerWorld::NoteMatchEvent(const FRTSMatchEvent& Event)
{
	using namespace WorldBuilderTriggerHappenedPrivate;
	const EKind Kind = GetStatementKind(Event.Kind);
	const bool bIsPart = IsValid(Event.Unit) && GetIsPart(*Event.Unit);
	// A loss never comes again, and the units on the map limit how many there can be.
	const bool bIsTooMuch = M_Coming.Num() >= MaxPerLook && Kind != EKind::AnyLost;
	if (not M_AskedKinds.Contains(Kind) || bIsTooMuch || bIsPart)
	{
		return;
	}
	FHappened& Happened = M_Coming.AddDefaulted_GetRef();
	Happened.Kind = Kind;
	Happened.Stage = GetStage(Event.Stage);
	Happened.Place = FVector2D(Event.Place);
	Happened.Technology = Event.Technology;
	Happened.Ability = Event.Ability;
	if (IsValid(Event.Unit))
	{
		const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(Event.Unit);
		Happened.Unit = Event.Unit;
		Happened.UnitKey = Event.Unit;
		Happened.Name = GetNameOfUnit(*Event.Unit);
		Happened.Seen = See(*Event.Unit);
		Happened.bIsFieldDefense = IsValid(Expansion) && Expansion->GetIsFieldDefense();
	}
	if (Kind == EKind::UnitTrained)
	{
		Happened.Seen = SeeType(Event.Option);
	}
	Happened.Seen.Player = Event.Player;
	Happened.Seen.Unit.Position = Happened.Place;
	Happened.Seen.Unit.HealthPercent = Kind == EKind::AnyLost ? 0.f : Happened.Seen.Unit.HealthPercent;
}

void FWorldBuilderTriggerWorld::HandleReplaced(const AActor& Old, AActor& New)
{
	const UWorld* const World = M_Mission.GetWorld();
	if (URTSCombatPingSubsystem* const Hits = World->GetSubsystem<URTSCombatPingSubsystem>(); IsValid(Hits))
	{
		Hits->HandleReplaced(Old, New);
	}
	if (URTSMatchEventSubsystem* const Events = World->GetSubsystem<URTSMatchEventSubsystem>(); IsValid(Events))
	{
		Events->HandleReplaced(Old, New);
	}
	M_Regions.Replace(&Old, &New);
	M_UnitOrders.Replace(Old, New);
	for (FHappened& Happened : M_Coming)
	{
		if (Happened.Unit == &Old)
		{
			Happened.Unit = &New;
			Happened.UnitKey = &New;
		}
	}
	for (TPair<int32, FCause>& Cause : M_Causes)
	{
		if (Cause.Value.Victims.Contains(&Old))
		{
			// Who hit it before stays known.
			Cause.Value.Victims.AddUnique(&New);
		}
	}
}

void FWorldBuilderTriggerWorld::BeginLook()
{
	LookAtRegions();
	M_Happened = MoveTemp(M_Coming);
	M_Coming.Reset();
}

bool FWorldBuilderTriggerWorld::GetIsStillLoading()
{
	if (bM_HasLoaded)
	{
		return false;
	}
	constexpr double LongestWaitSeconds = 5.0;
	const double Seconds = M_Mission.GetWorld()->GetTimeSeconds();
	M_LoadingEndSeconds = M_LoadingEndSeconds > 0.0 ? M_LoadingEndSeconds : Seconds + LongestWaitSeconds;
	bool bIsLoading = false;
	for (TActorIterator<ASquadController> Squad(M_Mission.GetWorld()); Squad && not bIsLoading; ++Squad)
	{
		bIsLoading = not GetHasLoaded(*Squad);
	}
	bM_HasLoaded = not bIsLoading || Seconds >= M_LoadingEndSeconds;
	return not bM_HasLoaded;
}

void FWorldBuilderTriggerWorld::LookAtRegions()
{
	using namespace WorldBuilderTriggerHappenedPrivate;
	if (M_Regions.GetIsEmpty() || GetIsStillLoading())
	{
		return;
	}
	FWorldBuilderPlace Everybody;
	Everybody.Side = EWorldBuilderTriggerSide::Everybody;
	TArray<TPair<FObjectKey, FVector2D>> Units;
	for (AActor* const Unit : ListActorsForSearch(Everybody))
	{
		Units.Add({FObjectKey(Unit), GetPlaceOf(*Unit)});
	}
	for (const FWorldBuilderRegionWatch::FCrossing& Crossing : M_Regions.Look(M_Mission.M_Document->Mission, Units))
	{
		AActor* const Unit = Cast<AActor>(Crossing.Unit.ResolveObjectPtr());
		// Who is destroyed there has not left.
		if (RTSFunctionLibrary::RTSIsValid(Unit))
		{
			NoteCrossing(Crossing.bEnters ? EKind::AnyEnters : EKind::AnyLeaves, Crossing.RegionKey, *Unit);
		}
	}
}

void FWorldBuilderTriggerWorld::NoteCrossing(const EWorldBuilderStatementKind Kind, const int32 RegionKey, AActor& Unit)
{
	if (not M_AskedKinds.Contains(Kind) || M_Coming.Num() >= WorldBuilderTriggerHappenedPrivate::MaxPerLook)
	{
		return;
	}
	FHappened& Happened = M_Coming.AddDefaulted_GetRef();
	Happened.Kind = Kind;
	Happened.RegionKey = RegionKey;
	Happened.Unit = &Unit;
	Happened.UnitKey = &Unit;
	Happened.Name = GetNameOfUnit(Unit);
	Happened.Seen = See(Unit);
	Happened.Place = Happened.Seen.Unit.Position;
}

TArray<int32> FWorldBuilderTriggerWorld::ListHappened(const FWorldBuilderStatement& Event, const bool bNotes)
{
	TArray<int32> Numbers;
	const FWorldBuilderHappenedRules Rules = MakeRules();
	for (const FHappened& Happened : M_Happened)
	{
		if (Rules.GetIsMeant(Event, Happened))
		{
			Numbers.Add(bNotes ? NoteHappened(Happened) : INDEX_NONE);
		}
	}
	return Numbers;
}

FWorldBuilderHappenedRules FWorldBuilderTriggerWorld::MakeRules() const
{
	const uint8 Enemy = static_cast<uint8>(M_Mission.GetEnemyPlayer());
	return FWorldBuilderHappenedRules(M_Mission.M_Document->Mission, UWorldBuilderCatalog::Get(), M_Mission.bM_IsCoop, Enemy);
}

int32 FWorldBuilderTriggerWorld::NoteHappened(const FHappened& Happened)
{
	using namespace WorldBuilderTriggerHappenedPrivate;
	if (Happened.Kind == EKind::TechResearched)
	{
		return INDEX_NONE;
	}
	const int32 Number = --M_LastSent;
	AActor* const Unit = Happened.Unit.Get();
	const bool bIsAlive = RTSFunctionLibrary::RTSIsValid(Unit);
	NoteUnits(Number, bIsAlive ? TArray<AActor*>{Unit} : TArray<AActor*>(), Happened.Seen.Player == M_Mission.GetEnemyPlayer());
	FCause& Cause = M_Causes[Number];
	Cause.Place = Happened.Place;
	// Of the wreck, or where the strike comes down.
	Cause.bIsPlaceFixed = Happened.Kind == EKind::Scavenged || Happened.Kind == EKind::StrikeCalled;
	Cause.Name = Happened.Name;
	const bool bIsTrainer = Happened.Kind == EKind::UnitTrained && Happened.Stage != EWorldBuilderStage::Finished;
	if (not bIsTrainer && not Happened.Unit.IsExplicitlyNull())
	{
		Cause.Seen = Happened.Seen;
	}
	if (Happened.Kind == EKind::AnyLost || Happened.Kind == EKind::AnyAttacked)
	{
		Cause.Victims = {Happened.UnitKey};
		NoteAttacker(Number);
	}
	return Number;
}
