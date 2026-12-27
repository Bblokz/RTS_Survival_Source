// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerChoices.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderGroupTexts.h"
#include "WorldBuilderStatementTexts.h"
#include "WorldBuilderTriggerEditor.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerChoices"

namespace WorldBuilderTriggerChoicesPrivate
{
	using EField = EWorldBuilderField;

	FWorldBuilderTriggerChoice DescribePoint(const FWorldBuilderPoint& Point)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Point.Key;
		const bool bHasName = not Point.Name.TrimStartAndEnd().IsEmpty();
		Choice.Name = bHasName ? FText::FromString(Point.Name) : LOCTEXT("UnnamedPoint", "Unnamed point");
		Choice.Place = Point.Position;
		return Choice;
	}

	FWorldBuilderTriggerChoice DescribeGroup(const FWorldBuilderDocument& Document, const FWorldBuilderGroup& Group)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Group.Key;
		Choice.Name = WorldBuilderTriggerChoices::GetGroupName(Document.Mission, Group.Key);
		Choice.Owner = WorldBuilderOwners::GetName(WorldBuilderOwnedObjects::GetOwner(Document, Group), Document.Header.Type);
		Choice.Place = Group.Position;
		return Choice;
	}

	FWorldBuilderTriggerChoice DescribeObject(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                          const FWorldBuilderObject& Object)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Object.Key;
		const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
		Choice.Name = Entry ? Entry->DisplayName : FText::FromName(Object.CatalogId);
		Choice.Owner = WorldBuilderOwners::GetName(WorldBuilderOwnedObjects::GetOwner(Document, Catalog, Object), Document.Header.Type);
		Choice.Place = Object.Position;
		return Choice;
	}

	FWorldBuilderTriggerChoice DescribeObjective(const FWorldBuilderMission& Mission, const int32 Index)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Index;
		Choice.Name = FText::Format(LOCTEXT("ObjectiveName", "Objective {0}: {1}"), Index + 1,
		                            WorldBuilderObjectiveTexts::GetTitle(Mission, Index));
		return Choice;
	}

	/** Things that only the match knows. @param Trigger Gives them their names; may be null. */
	FWorldBuilderTriggerChoice DescribeOfMatch(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger* const Trigger,
	                                           const EField Field, const int32 Key)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Key;
		if (WorldBuilderFields::GetIsJustCreated(Field, Key))
		{
			Choice.Name = LOCTEXT("JustCreated", "The units just created");
			Choice.NameInLine = LOCTEXT("JustCreatedInLine", "the units just created");
			return Choice;
		}
		const bool bIsPlace = WorldBuilderFields::GetIsPlace(Field);
		if (not WorldBuilderFields::GetIsOfVariable(Field, Key))
		{
			const FWorldBuilderEventValue Value = WorldBuilderEventValues::Describe(Trigger, Key, bIsPlace);
			Choice.Name = Value.Name;
			Choice.NameInLine = Value.NameInLine;
			return Choice;
		}
		const FWorldBuilderVariable& Variable = *WorldBuilderVariables::Find(Mission.Variables, WorldBuilderFields::GetVariableOf(Key));
		Choice.Name = FText::FromString(Variable.Name);
		if (bIsPlace && Variable.Type == EWorldBuilderVariableType::Unit)
		{
			Choice.NameInLine = FText::Format(LOCTEXT("PlaceOfVariableInLine", "the place of {0}"), Choice.Name);
			Choice.Name = FText::Format(LOCTEXT("PlaceOfVariable", "Place of {0}"), Choice.Name);
		}
		return Choice;
	}

	/** What has a name and nothing else. */
	FWorldBuilderTriggerChoice DescribeName(const int32 Key, const FText& Name)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Key;
		Choice.Name = Name;
		return Choice;
	}

	FText GetUnnamedTrigger(const int32 Id)
	{
		return FText::Format(LOCTEXT("UnnamedTrigger", "Trigger {0}"),
		                     FText::AsNumber(Id, &FNumberFormattingOptions::DefaultNoGrouping()));
	}

	bool GetFitsGroup(const FWorldBuilderGroup& Group, const EField Field)
	{
		switch (Field)
		{
		case EField::Target:
		case EField::AnyUnits:
		case EField::ElseTarget:
		case EField::Attackers:
		case EField::ElseAttackers:
		case EField::Foe:
		case EField::PlacedUnit: return true;
		case EField::Force: return Group.GetHasTiming();
		case EField::Route: return Group.GetHasTiming() || Group.GetHasWay();
		default: return false;
		}
	}

	/** @return The key by which a line can name a variable in this field, or INDEX_NONE. */
	int32 GetKeyFor(const FWorldBuilderVariable& Variable, const EField Field)
	{
		return WorldBuilderVariables::GetFits(Field, Variable.Type) ? Variable.Id : INDEX_NONE;
	}

	bool GetFitsVariable(const FWorldBuilderMission& Mission, const EField Field, const int32 Key)
	{
		const bool bIsValue = not WorldBuilderFields::GetIsVariable(Field);
		const FWorldBuilderVariable* const Variable =
			WorldBuilderVariables::Find(Mission.Variables, bIsValue ? WorldBuilderFields::GetVariableOf(Key) : Key);
		return Variable && (bIsValue ? WorldBuilderVariables::GetGives(Field, Variable->Type)
		                             : WorldBuilderVariables::GetFits(Field, Variable->Type));
	}

	/** @return Whether the trigger has the event with this number, or the action that brings the units of this key. */
	bool GetFitsOwn(const FWorldBuilderTrigger* const Trigger, const EField Field, const int32 Key)
	{
		const bool bIsEvent = Field == EField::Event;
		const int32 Id = bIsEvent ? Key : WorldBuilderFields::GetMadeOf(Key);
		return Id != INDEX_NONE && (not Trigger || WorldBuilderOwnIds::Find(*Trigger, Id, bIsEvent));
	}
}

TArray<FWorldBuilderTriggerChoice> WorldBuilderTriggerChoices::List(const FWorldBuilderDocument& Document,
                                                                    const UWorldBuilderCatalog& Catalog,
                                                                    const EWorldBuilderField Field,
                                                                    const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	TArray<int32> Keys;
	const bool bIsPoint = WorldBuilderFields::GetIsRegion(Field) || WorldBuilderFields::GetIsPlace(Field);
	const bool bIsGroup = WorldBuilderFields::GetIsTarget(Field) || Field == EField::Force || Field == EField::Route
		|| WorldBuilderFields::GetIsAttackers(Field);
	for (int32 Index = 0; bIsPoint && Index < Mission.Points.Num(); ++Index)
	{
		Keys.Add(Mission.Points[Index].Key);
	}
	for (int32 Index = 0; bIsGroup && Index < Mission.Groups.Num(); ++Index)
	{
		Keys.Add(Mission.Groups[Index].Key);
	}
	const bool bIsObject = WorldBuilderFields::GetIsTarget(Field) || WorldBuilderFields::GetIsAttackers(Field);
	for (int32 Index = 0; bIsObject && Index < Document.Objects.Num(); ++Index)
	{
		Keys.Add(Document.Objects[Index].Key);
	}
	for (int32 Index = 0; Field == EField::Objective && Index < Mission.Objectives.Num(); ++Index)
	{
		Keys.Add(Index);
	}
	for (int32 Index = 0; Field == EField::Trigger && Index < Mission.Triggers.Num(); ++Index)
	{
		Keys.Add(Mission.Triggers[Index].Id);
	}
	for (int32 Index = 0; WorldBuilderFields::GetIsVariable(Field) && Index < Mission.Variables.Num(); ++Index)
	{
		Keys.Add(GetKeyFor(Mission.Variables[Index], Field));
	}
	for (int32 Index = 0; Field == EField::Event && Trigger && Index < Trigger->Events.Num(); ++Index)
	{
		Keys.Add(WorldBuilderOwnIds::Get(*Trigger, Trigger->Events[Index]));
	}
	for (int32 Number = 1; Field == EField::Film && Number <= WorldBuilderShotLimits::MaxFlight; ++Number)
	{
		Keys.Add(Number);
	}
	TArray<FWorldBuilderTriggerChoice> Choices;
	if (Field == EField::SearchRegion)
	{
		Choices.Add(Get(Document, Catalog, Field, INDEX_NONE, Trigger));
	}
	for (const int32 Key : Keys)
	{
		if (GetFits(Document, Catalog, Field, Key, Trigger))
		{
			Choices.Add(Get(Document, Catalog, Field, Key, Trigger));
		}
	}
	if (Field == EField::Attackers)
	{
		// Last, so a new line begins with something of the map when there is one.
		Choices.Add(Get(Document, Catalog, Field, WorldBuilderFields::JustCreated));
	}
	return Choices;
}

TArray<FWorldBuilderTriggerChoice> WorldBuilderTriggerChoices::ListOfMatch(const FWorldBuilderDocument& Document,
                                                                           const FWorldBuilderTrigger& Trigger,
                                                                           const FWorldBuilderStatementPlace& Place,
                                                                           const EWorldBuilderStatementKind Kind,
                                                                           const EWorldBuilderField Field)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	TArray<FWorldBuilderTriggerChoice> Choices;
	if (not WorldBuilderStatements::Get(Kind).GetCanNameCause(Field))
	{
		return Choices;
	}
	for (const FWorldBuilderEventValue& Value : WorldBuilderEventValues::ListFor(Trigger, Place.Role, Place.Part, Place.Index))
	{
		if (WorldBuilderEventValues::GetFits(Field, Value))
		{
			Choices.Add(DescribeOfMatch(Document.Mission, &Trigger, Field, Value.Key));
		}
	}
	for (const FWorldBuilderVariable& Variable : Document.Mission.Variables)
	{
		if (WorldBuilderVariables::GetGives(Field, Variable.Type))
		{
			Choices.Add(DescribeOfMatch(Document.Mission, &Trigger, Field, WorldBuilderFields::GetKeyOfVariable(Variable.Id)));
		}
	}
	return Choices;
}

bool WorldBuilderTriggerChoices::GetOffersSamePlace(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
{
	for (int32 Above = FMath::Min(Line, Actions.Num()) - 1; Above >= 0; --Above)
	{
		if (Actions[Above].Kind == EWorldBuilderStatementKind::ElseBlock && WorldBuilderBlocks::FindAround(Actions, Above).End > Line)
		{
			// The line stands under this Else, so what stands under Then does not happen.
			Above = WorldBuilderBlocks::FindAround(Actions, Above).If;
			continue;
		}
		if (WorldBuilderStatements::GetHasPlace(Actions[Above].Kind) && WorldBuilderBlocks::GetIsLive(Actions, Above)
			&& Actions[Above].Kind != EWorldBuilderStatementKind::UnmarkPlace
			&& Actions[Above].Place.Kind != EWorldBuilderPlaceKind::SameAsBefore)
		{
			return true;
		}
	}
	return false;
}

bool WorldBuilderTriggerChoices::GetFits(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                         const EWorldBuilderField Field, const int32 Key, const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	if (WorldBuilderFields::GetIsVariable(Field) || WorldBuilderFields::GetIsOfVariable(Field, Key))
	{
		return GetFitsVariable(Mission, Field, Key);
	}
	if (Field == EField::Event || WorldBuilderFields::GetIsMade(Field, Key))
	{
		return GetFitsOwn(Trigger, Field, Key);
	}
	if (WorldBuilderFields::GetIsOfMatch(Field, Key))
	{
		return true;
	}
	switch (Field)
	{
	case EField::Region: return Mission.FindRegion(Key) != nullptr;
	case EField::SearchRegion: return Key == INDEX_NONE || Mission.FindRegion(Key) != nullptr;
	case EField::Place:
	case EField::SecondPoint:
	case EField::NearPoint:
	case EField::ElsePlace: return Mission.FindPoint(Key) != nullptr;
	case EField::Objective: return Mission.Objectives.IsValidIndex(Key);
	case EField::Trigger: return WorldBuilderTriggers::Find(Mission, Key) != nullptr;
	case EField::Film: return WorldBuilderFilmList::GetCanPlay(Mission.Shots, Key);
	default: break;
	}
	if (const FWorldBuilderGroup* const Group = Mission.FindGroup(Key))
	{
		return GetFitsGroup(*Group, Field);
	}
	return WorldBuilderFields::GetIsAttackers(Field) ? WorldBuilderOwnedObjects::GetTakesOrders(Document, Catalog, Key)
		: WorldBuilderFields::GetIsTarget(Field) && WorldBuilderOwnedObjects::GetCanBeTarget(Document, Catalog, Key);
}

FWorldBuilderTriggerChoice WorldBuilderTriggerChoices::Get(const FWorldBuilderDocument& Document,
                                                           const UWorldBuilderCatalog& Catalog, const EWorldBuilderField Field,
                                                           const int32 Key, const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	if (not GetFits(Document, Catalog, Field, Key, Trigger))
	{
		return FWorldBuilderTriggerChoice();
	}
	if (WorldBuilderFields::GetIsOfMatch(Field, Key))
	{
		return DescribeOfMatch(Mission, Trigger, Field, Key);
	}
	if (Field == EField::Event)
	{
		constexpr bool bIsEvent = true;
		const FWorldBuilderStatement* const Event = Trigger ? WorldBuilderOwnIds::Find(*Trigger, Key, bIsEvent) : nullptr;
		return DescribeName(Key, Event ? WorldBuilderStatementTexts::GetSentence(Document, Catalog, *Event, Trigger)
		                               : LOCTEXT("AnEvent", "An event"));
	}
	if (Field == EField::SearchRegion && Key == INDEX_NONE)
	{
		return DescribeName(Key, LOCTEXT("WholeMap", "The whole map"));
	}
	if (Field == EField::Objective)
	{
		return DescribeObjective(Mission, Key);
	}
	if (Field == EField::Trigger)
	{
		return DescribeName(Key, GetTriggerName(Mission, Key));
	}
	if (WorldBuilderFields::GetIsVariable(Field))
	{
		return DescribeName(Key, FText::FromString(WorldBuilderVariables::Find(Mission.Variables, Key)->Name));
	}
	if (Field == EField::Film)
	{
		return DescribeName(Key, WorldBuilderFilmList::GetName(Mission.Shots, Key));
	}
	if (const FWorldBuilderPoint* const Point = Mission.FindPoint(Key))
	{
		return DescribePoint(*Point);
	}
	const FWorldBuilderGroup* const Group = Mission.FindGroup(Key);
	return Group ? DescribeGroup(Document, *Group) : DescribeObject(Document, Catalog, *Document.FindObject(Key));
}

FText WorldBuilderTriggerChoices::GetGroupName(const FWorldBuilderMission& Mission, const int32 Key)
{
	const FWorldBuilderGroup* const Wanted = Mission.FindGroup(Key);
	if (not Wanted)
	{
		return FText();
	}
	int32 Number = 0;
	for (const FWorldBuilderGroup& Group : Mission.Groups)
	{
		Number += Group.Type == Wanted->Type ? 1 : 0;
		if (Group.Key == Key)
		{
			break;
		}
	}
	return FText::Format(LOCTEXT("GroupName", "{0} {1}"), WorldBuilderGroupTexts::GetTypeName(Wanted->Type), Number);
}

FText WorldBuilderTriggerChoices::GetTriggerName(const FWorldBuilderMission& Mission, const int32 Id)
{
	const FWorldBuilderTrigger* const Trigger = WorldBuilderTriggers::Find(Mission, Id);
	return Trigger ? GetTriggerName(*Trigger) : WorldBuilderTriggerChoicesPrivate::GetUnnamedTrigger(Id);
}

FText WorldBuilderTriggerChoices::GetTriggerName(const FWorldBuilderTrigger& Trigger)
{
	const bool bHasName = not Trigger.Name.TrimStartAndEnd().IsEmpty();
	return bHasName ? FText::FromString(Trigger.Name) : WorldBuilderTriggerChoicesPrivate::GetUnnamedTrigger(Trigger.Id);
}

#undef LOCTEXT_NAMESPACE
