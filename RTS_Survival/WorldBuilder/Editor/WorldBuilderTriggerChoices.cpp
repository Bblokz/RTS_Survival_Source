// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerChoices.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderGroupTexts.h"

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
		const EWorldBuilderOwner Player = Group.bForSecondPlayer ? EWorldBuilderOwner::Player2 : EWorldBuilderOwner::Player1;
		Choice.Owner = WorldBuilderOwners::GetName(Group.GetIsOwn() ? Player : EWorldBuilderOwner::Enemy, Document.Header.Type);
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

	/** Things that only the match knows. */
	FWorldBuilderTriggerChoice DescribeOfMatch(const EField Field, const int32 Key)
	{
		FWorldBuilderTriggerChoice Choice;
		Choice.Key = Key;
		if (WorldBuilderFields::GetIsJustCreated(Field, Key))
		{
			Choice.Name = LOCTEXT("JustCreated", "The units just created");
			Choice.NameInLine = LOCTEXT("JustCreatedInLine", "the units just created");
			return Choice;
		}
		switch (Field)
		{
		case EField::Place:
			Choice.Name = LOCTEXT("PlaceOfCause", "The place of the unit that set this off");
			Choice.NameInLine = LOCTEXT("PlaceOfCauseInLine", "the place of the unit that set this off");
			break;
		case EField::Attackers:
			Choice.Name = LOCTEXT("AttackersCause", "The units that set this off");
			Choice.NameInLine = LOCTEXT("AttackersCauseInLine", "the units that set this off");
			break;
		default:
			Choice.Name = LOCTEXT("Cause", "The unit that set this off");
			Choice.NameInLine = LOCTEXT("CauseInLine", "the unit that set this off");
			break;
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

	bool GetFitsGroup(const FWorldBuilderGroup& Group, const EField Field)
	{
		switch (Field)
		{
		case EField::Target: return true;
		case EField::Force: return Group.GetHasTiming();
		case EField::Attackers: return not Group.GetIsOwn();
		default: return false;
		}
	}
}

TArray<FWorldBuilderTriggerChoice> WorldBuilderTriggerChoices::List(const FWorldBuilderDocument& Document,
                                                                    const UWorldBuilderCatalog& Catalog,
                                                                    const EWorldBuilderField Field)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	TArray<int32> Keys;
	const bool bIsPoint = Field == EField::Region || Field == EField::Place;
	const bool bIsGroup = Field == EField::Target || Field == EField::Force || Field == EField::Attackers;
	for (int32 Index = 0; bIsPoint && Index < Mission.Points.Num(); ++Index)
	{
		Keys.Add(Mission.Points[Index].Key);
	}
	for (int32 Index = 0; bIsGroup && Index < Mission.Groups.Num(); ++Index)
	{
		Keys.Add(Mission.Groups[Index].Key);
	}
	for (int32 Index = 0; Field == EField::Target && Index < Document.Objects.Num(); ++Index)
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
	for (int32 Index = 0; Field == EField::Variable && Index < Mission.Variables.Num(); ++Index)
	{
		Keys.Add(Mission.Variables[Index].Id);
	}
	TArray<FWorldBuilderTriggerChoice> Choices;
	for (const int32 Key : Keys)
	{
		if (GetFits(Document, Catalog, Field, Key))
		{
			Choices.Add(Get(Document, Catalog, Field, Key));
		}
	}
	if (Field == EField::Attackers)
	{
		// Last, so a new line begins with a force of the map when there is one.
		Choices.Add(Get(Document, Catalog, Field, WorldBuilderFields::JustCreated));
	}
	return Choices;
}

bool WorldBuilderTriggerChoices::GetOffersCause(const FWorldBuilderTrigger& Trigger, const EWorldBuilderStatementKind Kind,
                                                const EWorldBuilderField Field)
{
	return WorldBuilderStatements::Get(Kind).GetCanNameCause(Field)
		&& Algo::AnyOf(Trigger.Events, [](const FWorldBuilderStatement& Event)
		{
			return Event.bIsEnabled && WorldBuilderStatements::Get(Event.Kind).bGivesCause;
		});
}

bool WorldBuilderTriggerChoices::GetFits(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                         const EWorldBuilderField Field, const int32 Key)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	if (WorldBuilderFields::GetIsOfMatch(Field, Key))
	{
		return true;
	}
	switch (Field)
	{
	case EField::Region: return Mission.FindRegion(Key) != nullptr;
	case EField::Place: return Mission.FindPoint(Key) != nullptr;
	case EField::Objective: return Mission.Objectives.IsValidIndex(Key);
	case EField::Trigger: return WorldBuilderTriggers::Find(Mission, Key) != nullptr;
	case EField::Variable: return WorldBuilderVariables::Find(Mission.Variables, Key) != nullptr;
	default: break;
	}
	if (const FWorldBuilderGroup* const Group = Mission.FindGroup(Key))
	{
		return GetFitsGroup(*Group, Field);
	}
	return Field == EField::Target && WorldBuilderOwnedObjects::GetCanBeTarget(Document, Catalog, Key);
}

FWorldBuilderTriggerChoice WorldBuilderTriggerChoices::Get(const FWorldBuilderDocument& Document,
                                                           const UWorldBuilderCatalog& Catalog, const EWorldBuilderField Field,
                                                           const int32 Key)
{
	using namespace WorldBuilderTriggerChoicesPrivate;
	const FWorldBuilderMission& Mission = Document.Mission;
	if (not GetFits(Document, Catalog, Field, Key))
	{
		return FWorldBuilderTriggerChoice();
	}
	if (WorldBuilderFields::GetIsOfMatch(Field, Key))
	{
		return DescribeOfMatch(Field, Key);
	}
	if (Field == EField::Objective)
	{
		return DescribeObjective(Mission, Key);
	}
	if (Field == EField::Trigger)
	{
		return DescribeName(Key, GetTriggerName(Mission, Key));
	}
	if (Field == EField::Variable)
	{
		return DescribeName(Key, FText::FromString(WorldBuilderVariables::Find(Mission.Variables, Key)->Name));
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
	const bool bHasName = Trigger && not Trigger->Name.TrimStartAndEnd().IsEmpty();
	return bHasName ? FText::FromString(Trigger->Name) : FText::Format(LOCTEXT("UnnamedTrigger", "Trigger {0}"), Id);
}

#undef LOCTEXT_NAMESPACE
