// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTrigger.h"

#include "Algo/AnyOf.h"
#include "Algo/Transform.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderEventValues.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderObjectiveTrigger.h"
#include "WorldBuilderOwnIds.h"
#include "WorldBuilderPossibility.h"
#include "WorldBuilderStatementTable.h"
#include "WorldBuilderTriggerIndex.h"
#include "WorldBuilderVariableText.h"

namespace WorldBuilderTriggersPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using EPart = EWorldBuilderTriggerPart;
	using ERole = EWorldBuilderStatementRole;

	constexpr FWorldBuilderStatementList Lists[] = {
		{EPart::Main, ERole::Event}, {EPart::Main, ERole::Condition}, {EPart::Main, ERole::Action},
		{EPart::Complete, ERole::Condition}, {EPart::Complete, ERole::Action},
		{EPart::Fail, ERole::Condition}, {EPart::Fail, ERole::Action}
	};

	constexpr EPart Parts[] = {EPart::Main, EPart::Complete, EPart::Fail};

	/** @return Whether a statement has something that older games do not know. */
	bool GetIsNew(const FWorldBuilderStatement& Statement)
	{
		bool bIsNew = Statement.Kind >= EKind::VariableReaches || not WorldBuilderVariableTexts::ListIds(Statement.Text).IsEmpty();
		const FWorldBuilderStatement& Usual = WorldBuilderStatements::Get(Statement.Kind).Default;
		for (const FWorldBuilderFieldInfo& Info : WorldBuilderStatements::Get(Statement.Kind).Fields)
		{
			bIsNew |= WorldBuilderFields::GetIsCause(Info.Field, Statement.GetKey(Info.Field));
			bIsNew |= Info.Field == EField::Compare && Statement.Compare == EWorldBuilderCompare::Exactly;
			bIsNew |= Info.Field == EField::Line && Statement.Line >= EWorldBuilderTriggerLine::NewBuilding;
			bIsNew |= Info.bIsLater && Statement.GetChoice(Info.Field) != Usual.GetChoice(Info.Field);
		}
		return bIsNew;
	}

	/** @return Whether a statement has something that came with version 11 of the file. */
	bool GetIsOfValueGame(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement)
	{
		bool bIsNew = Statement.Kind >= EKind::SetSwitchVariable || Statement.OrderTiming != EWorldBuilderOrderTiming::Instead
			|| Statement.Place.Type > EWorldBuilderSearchType::OneUnit;
		WorldBuilderStatements::ForEachExtra(Statement, [&bIsNew](EField) { bIsNew = true; });
		WorldBuilderEventValues::ForEachIn(Statement, [&bIsNew](const int32 Key, bool)
		{
			bIsNew |= Key == WorldBuilderFields::Attacker;
		});
		WorldBuilderStatements::ForEachField(Statement, [&bIsNew, &Statement](const FWorldBuilderFieldInfo& Info)
		{
			bIsNew |= WorldBuilderFields::GetIsOfVariable(Info.Field, Statement.GetKey(Info.Field));
		});
		const TArray<int32> Ids = WorldBuilderVariableTexts::ListIds(Statement.Text);
		bIsNew |= Algo::AnyOf(Ids, [](const int32 Id) { return WorldBuilderVariableTexts::GetEventKey(Id) != INDEX_NONE; });
		// Older games know nothing about what these events give.
		const bool bUsesCause = WorldBuilderEventValues::GetUses(Statement, WorldBuilderFields::Cause, true)
			|| WorldBuilderEventValues::GetUses(Statement, WorldBuilderFields::Cause, false);
		return bIsNew || (bUsesCause && Algo::AnyOf(Trigger.Events, [](const FWorldBuilderStatement& Event)
		{
			return Event.Kind == EKind::CraneTaken || Event.Kind == EKind::CaptureTaken || Event.Kind == EKind::SquadEntersBuilding;
		}));
	}

	/** @return Whether an order goes to something else than a force of the enemy; older games gave orders to nobody else. */
	bool GetOrdersOthers(const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Statement)
	{
		const bool bIsOrder = WorldBuilderStatements::Get(Statement.Kind).FindField(EField::Attackers) != nullptr;
		const int32 Key = Statement.TargetKey;
		if (not bIsOrder || Key == INDEX_NONE || Key == WorldBuilderFields::JustCreated || WorldBuilderFields::GetIsOfMatch(EField::Attackers, Key))
		{
			return false;
		}
		const FWorldBuilderGroup* const Force = Mission.FindGroup(Key);
		return not Force || Force->GetIsOwn();
	}

	/** Knows what the lines of the triggers can name. Every letter that the player types asks this for all lines of the map. */
	class FPresent
	{
	public:
		explicit FPresent(const FWorldBuilderMission& Mission)
			: M_NumObjectives(Mission.Objectives.Num())
		{
			for (const FWorldBuilderPoint& Point : Mission.Points)
			{
				M_Points.FindOrAdd(Point.Key, Point.GetIsRegion());
			}
			for (const FWorldBuilderVariable& Variable : Mission.Variables)
			{
				M_Variables.FindOrAdd(Variable.Id, Variable.Type);
			}
			Algo::Transform(Mission.Triggers, M_Triggers, &FWorldBuilderTrigger::Id);
			Algo::Transform(Mission.TriggerFolders, M_Folders, &FWorldBuilderTriggerFolder::Id);
		}

		bool GetHasFolder(const int32 Id) const { return M_Folders.Contains(Id); }

		bool GetHas(const EField Field, const int32 Key) const
		{
			if (WorldBuilderFields::GetIsVariable(Field) || WorldBuilderFields::GetIsOfVariable(Field, Key))
			{
				return GetHasVariable(Field, Key);
			}
			switch (Field)
			{
			case EField::Region:
			case EField::SearchRegion: return M_Points.FindRef(Key);
			case EField::Place:
			case EField::SecondPoint:
			case EField::NearPoint:
			case EField::ElsePlace: return WorldBuilderFields::GetIsValue(Field, Key) || M_Points.Contains(Key);
			case EField::Objective: return Key >= 0 && Key < M_NumObjectives;
			case EField::Trigger: return M_Triggers.Contains(Key);
			// The document knows the objects; it looks for these itself.
			default: return true;
			}
		}

	private:
		bool GetHasVariable(const EField Field, const int32 Key) const
		{
			const bool bIsValue = not WorldBuilderFields::GetIsVariable(Field);
			const EWorldBuilderVariableType* const Type = M_Variables.Find(bIsValue ? WorldBuilderFields::GetVariableOf(Key) : Key);
			return Type && (bIsValue ? WorldBuilderVariables::GetGives(Field, *Type) : WorldBuilderVariables::GetFits(Field, *Type));
		}

		int32 M_NumObjectives = 0;
		// Whether each point is a region.
		TMap<int32, bool> M_Points;
		TMap<int32, EWorldBuilderVariableType> M_Variables;
		TSet<int32> M_Triggers;
		TSet<int32> M_Folders;
	};

	/** @return Whether a statement came with version 7 of the file. */
	bool GetIsOfFilmGame(const FWorldBuilderStatement& Statement)
	{
		const bool bIsNewStrike = Statement.Kind == EKind::CallStrike && Statement.Strike >= EWorldBuilderStrike::Minefield;
		return bIsNewStrike || Statement.Kind >= EKind::FlyCamera;
	}
}

bool FWorldBuilderTriggerFolder::operator==(const FWorldBuilderTriggerFolder& Other) const
{
	// The engine compares strings without looking at capitals.
	return Id == Other.Id && Name.Equals(Other.Name, ESearchCase::CaseSensitive);
}

TConstArrayView<FWorldBuilderStatementList> FWorldBuilderTrigger::GetLists()
{
	return WorldBuilderTriggersPrivate::Lists;
}

TArray<FWorldBuilderStatement>& FWorldBuilderTrigger::GetStatements(const EWorldBuilderStatementRole Role,
                                                                    const EWorldBuilderTriggerPart Part)
{
	if (Role == EWorldBuilderStatementRole::Event)
	{
		return Events;
	}
	const bool bIsAction = Role == EWorldBuilderStatementRole::Action;
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete: return bIsAction ? Complete.Actions : Complete.Conditions;
	case EWorldBuilderTriggerPart::Fail: return bIsAction ? Fail.Actions : Fail.Conditions;
	default: return bIsAction ? Actions : Conditions;
	}
}

const TArray<FWorldBuilderStatement>& FWorldBuilderTrigger::GetStatements(const EWorldBuilderStatementRole Role,
                                                                          const EWorldBuilderTriggerPart Part) const
{
	return const_cast<FWorldBuilderTrigger*>(this)->GetStatements(Role, Part);
}

bool FWorldBuilderTrigger::GetNeedsAll(const EWorldBuilderTriggerPart Part) const
{
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete: return Complete.bNeedsAllConditions;
	case EWorldBuilderTriggerPart::Fail: return Fail.bNeedsAllConditions;
	default: return bNeedsAllConditions;
	}
}

void FWorldBuilderTrigger::SetNeedsAll(const EWorldBuilderTriggerPart Part, const bool bNeedsAll)
{
	switch (Part)
	{
	case EWorldBuilderTriggerPart::Complete:
		Complete.bNeedsAllConditions = bNeedsAll;
		break;
	case EWorldBuilderTriggerPart::Fail:
		Fail.bNeedsAllConditions = bNeedsAll;
		break;
	default:
		bNeedsAllConditions = bNeedsAll;
		break;
	}
}

void FWorldBuilderTrigger::ForEachStatement(const TFunctionRef<void(FWorldBuilderStatement&)> Visitor)
{
	for (const FWorldBuilderStatementList& List : GetLists())
	{
		for (FWorldBuilderStatement& Statement : GetStatements(List.Role, List.Part))
		{
			Visitor(Statement);
		}
	}
}

bool FWorldBuilderTrigger::GetHasAction(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field, const int32 Key) const
{
	return Algo::AnyOf(WorldBuilderTriggersPrivate::Parts, [&](const EWorldBuilderTriggerPart Part)
	{
		return GetHasActionIn(Part, Kind, Field, Key);
	});
}

bool FWorldBuilderTrigger::GetHasActionIn(const EWorldBuilderTriggerPart Part, const EWorldBuilderStatementKind Kind,
                                          const EWorldBuilderField Field, const int32 Key) const
{
	const TArray<FWorldBuilderStatement>& Listed = GetStatements(EWorldBuilderStatementRole::Action, Part);
	for (int32 Index = 0; bIsEnabled && Key != INDEX_NONE && Index < Listed.Num(); ++Index)
	{
		const bool bIsNamed = Listed[Index].Kind == Kind && Listed[Index].GetKey(Field) == Key;
		if (bIsNamed && WorldBuilderBlocks::GetIsLive(Listed, Index))
		{
			return true;
		}
	}
	return false;
}

int32 FWorldBuilderTrigger::GetActionNumber(const EWorldBuilderTriggerPart Part, const int32 Index)
{
	return static_cast<int32>(Part) * WorldBuilderTriggerLimits::MaxActions + Index;
}

const FWorldBuilderStatement* FWorldBuilderTrigger::FindAction(const int32 Number) const
{
	const int32 Part = Number / WorldBuilderTriggerLimits::MaxActions;
	if (Number < 0 || Part >= static_cast<int32>(EWorldBuilderTriggerPart::Count))
	{
		return nullptr;
	}
	const TArray<FWorldBuilderStatement>& Listed = GetStatements(EWorldBuilderStatementRole::Action, static_cast<EWorldBuilderTriggerPart>(Part));
	const int32 Index = Number % WorldBuilderTriggerLimits::MaxActions;
	return Listed.IsValidIndex(Index) ? &Listed[Index] : nullptr;
}

bool FWorldBuilderTrigger::GetNames(const EWorldBuilderField Field, const int32 Key) const
{
	const auto GetIsNamed = [Field, Key](const FWorldBuilderStatement& Statement)
	{
		return WorldBuilderStatements::GetNames(Statement, Field, Key);
	};
	const bool bDecides = bIsForObjective && Field == EWorldBuilderField::Objective && Objective == Key;
	return Key != INDEX_NONE && (bDecides || Algo::AnyOf(GetLists(), [&](const FWorldBuilderStatementList& List)
	{
		return Algo::AnyOf(GetStatements(List.Role, List.Part), GetIsNamed);
	}));
}

bool FWorldBuilderTrigger::operator==(const FWorldBuilderTrigger& Other) const
{
	// The engine compares strings without looking at capitals.
	return Id == Other.Id && FolderId == Other.FolderId && bIsEnabled == Other.bIsEnabled && bIsInitiallyOn == Other.bIsInitiallyOn
		&& MaxRuns == Other.MaxRuns && PauseSeconds == Other.PauseSeconds && bNeedsAllConditions == Other.bNeedsAllConditions
		&& Events == Other.Events && Conditions == Other.Conditions && Actions == Other.Actions
		&& bIsForObjective == Other.bIsForObjective && Objective == Other.Objective && Complete == Other.Complete && Fail == Other.Fail
		&& Name.Equals(Other.Name, ESearchCase::CaseSensitive) && Comment.Equals(Other.Comment, ESearchCase::CaseSensitive);
}

int32 FWorldBuilderTrigger::GetLimit(const EWorldBuilderStatementRole Role)
{
	switch (Role)
	{
	case EWorldBuilderStatementRole::Event: return WorldBuilderTriggerLimits::MaxEvents;
	case EWorldBuilderStatementRole::Condition: return WorldBuilderTriggerLimits::MaxConditions;
	default: return WorldBuilderTriggerLimits::MaxActions;
	}
}

bool WorldBuilderTriggers::GetIsForceHeld(const FWorldBuilderMission& Mission, const int32 GroupKey)
{
	return Mission.Triggers.ContainsByPredicate([GroupKey](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.GetHasAction(EWorldBuilderStatementKind::SendForce, EWorldBuilderField::Force, GroupKey);
	});
}

bool WorldBuilderTriggers::GetStandsAtStart(const FWorldBuilderMission& Mission, const FWorldBuilderGroup& Group)
{
	return Group.GetCanBeTarget() && not GetIsForceHeld(Mission, Group.Key);
}

bool WorldBuilderTriggers::GetIsObjectiveHeld(const FWorldBuilderMission& Mission, const int32 Objective)
{
	const FWorldBuilderTrigger* const Decider = WorldBuilderObjectiveTriggers::FindFor(Mission, Objective);
	if (Decider && Decider->bIsEnabled)
	{
		// Its trigger starts it, at the earliest with the first look at the triggers.
		return true;
	}
	return Mission.Triggers.ContainsByPredicate([Objective](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.GetHasAction(EWorldBuilderStatementKind::StartObjective, EWorldBuilderField::Objective, Objective);
	});
}

bool WorldBuilderTriggers::GetCanObjectiveStart(const FWorldBuilderMission& Mission, const TArray<bool>& Possible,
                                                const int32 Objective)
{
	const FWorldBuilderTriggerIndex Index(Mission);
	return FWorldBuilderPossibility(Mission, Index, Possible).GetCanObjectiveStart(Objective);
}

bool WorldBuilderTriggers::GetIsPartPossible(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, const int32 Trigger,
                                             const EWorldBuilderTriggerPart Part)
{
	const int32 Place = static_cast<int32>(Part) * Mission.Triggers.Num() + Trigger;
	return Possible.IsValidIndex(Place) && Possible[Place];
}

TArray<bool> WorldBuilderTriggers::ListPossible(const FWorldBuilderMission& Mission)
{
	const FWorldBuilderTriggerIndex Index(Mission);
	return FWorldBuilderPossibility(Mission, Index).GetList();
}

const FWorldBuilderTrigger* WorldBuilderTriggers::Find(const FWorldBuilderMission& Mission, const int32 Id)
{
	return Mission.Triggers.FindByPredicate([Id](const FWorldBuilderTrigger& Trigger) { return Trigger.Id == Id; });
}

int32 WorldBuilderTriggers::GetFreeId(const FWorldBuilderMission& Mission)
{
	TSet<int32> Taken;
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Taken.Add(Trigger.Id);
	}
	int32 Id = 1;
	while (Taken.Contains(Id))
	{
		++Id;
	}
	return Id;
}

int32 WorldBuilderTriggers::GetFreeFolderId(const FWorldBuilderMission& Mission)
{
	int32 Id = 1;
	while (Mission.TriggerFolders.ContainsByPredicate([Id](const FWorldBuilderTriggerFolder& Folder) { return Folder.Id == Id; }))
	{
		++Id;
	}
	return Id;
}

void WorldBuilderTriggers::ForEachKey(FWorldBuilderMission& Mission,
                                      const TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor)
{
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Trigger.ForEachStatement([&Visitor](FWorldBuilderStatement& Statement)
		{
			WorldBuilderStatements::ForEachKey(Statement, Visitor);
		});
		if (Trigger.bIsForObjective)
		{
			Visitor(EWorldBuilderField::Objective, Trigger.Objective);
		}
	}
	for (FWorldBuilderVariable& Variable : Mission.Variables)
	{
		if (Variable.StartKey != INDEX_NONE)
		{
			Visitor(Variable.Type == EWorldBuilderVariableType::Point ? EWorldBuilderField::Place : EWorldBuilderField::Target,
			        Variable.StartKey);
		}
	}
}

void WorldBuilderTriggers::ForgetObjective(FWorldBuilderMission& Mission, const int32 Objective)
{
	ForEachKey(Mission, [Objective](const EWorldBuilderField Field, int32& Key)
	{
		if (Field != EWorldBuilderField::Objective)
		{
			return;
		}
		Key = Key == Objective ? INDEX_NONE : Key - (Key > Objective ? 1 : 0);
	});
}

bool WorldBuilderTriggers::GetNeedsNewGame(const FWorldBuilderMission& Mission)
{
	// Older games refuse a longer list as damaged.
	constexpr int32 MostActionsBefore = 30;
	return not Mission.Variables.IsEmpty() || Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			const TArray<FWorldBuilderStatement>& Listed = Trigger.GetStatements(List.Role, List.Part);
			return Listed.Num() > MostActionsBefore || Algo::AnyOf(Listed, WorldBuilderTriggersPrivate::GetIsNew);
		});
	});
}

bool WorldBuilderTriggers::GetNeedsNewestGame(const FWorldBuilderMission& Mission)
{
	return Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), [](const FWorldBuilderStatement& Statement)
			{
				const bool bIsFreezeStrike = Statement.Kind == EWorldBuilderStatementKind::CallStrike
					&& Statement.Strike == EWorldBuilderStrike::FreezeStrike;
				return bIsFreezeStrike || Statement.Kind >= EWorldBuilderStatementKind::PlayAmbience;
			});
		});
	});
}

bool WorldBuilderTriggers::GetNeedsFilmGame(const FWorldBuilderMission& Mission)
{
	// Older games refuse a longer list as damaged.
	constexpr int32 MostShotsBefore = 8;
	const bool bHasFlight = Mission.Shots.Num() > MostShotsBefore
		|| Algo::AnyOf(Mission.Shots, [](const FWorldBuilderShot& Shot) { return Shot.Flight != 0; });
	const bool bHasPatrolFromAir = Algo::AnyOf(Mission.Groups, [](const FWorldBuilderGroup& Group)
	{
		return Group.Type == EWorldBuilderGroupType::AirDrop && not Group.Route.IsEmpty();
	});
	return bHasFlight || bHasPatrolFromAir || Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), WorldBuilderTriggersPrivate::GetIsOfFilmGame);
		});
	});
}

bool WorldBuilderTriggers::GetNeedsLongListGame(const FWorldBuilderMission& Mission)
{
	return Mission.TriggerFolders.Num() > WorldBuilderTriggerLimits::MaxFoldersBefore
		|| FMath::Max(Mission.Triggers.Num(), Mission.Variables.Num()) > WorldBuilderTriggerLimits::MaxTriggersBefore;
}

bool WorldBuilderTriggers::GetNeedsPlaceGame(const FWorldBuilderMission& Mission)
{
	return Algo::AnyOf(Mission.Triggers, [](const FWorldBuilderTrigger& Trigger)
	{
		return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger](const FWorldBuilderStatementList& List)
		{
			return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), [](const FWorldBuilderStatement& Statement)
			{
				return Statement.Place.Kind != EWorldBuilderPlaceKind::Point && WorldBuilderStatements::GetHasPlace(Statement.Kind);
			});
		});
	});
}

bool WorldBuilderTriggers::GetNeedsValueGame(const FWorldBuilderMission& Mission)
{
	const bool bHasTypes = Algo::AnyOf(Mission.Variables, [](const FWorldBuilderVariable& Variable)
	{
		return Variable.Type != EWorldBuilderVariableType::Number;
	});
	return bHasTypes || Algo::AnyOf(Mission.Triggers, [&Mission](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.MaxRuns > 1 || Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Mission, &Trigger](const FWorldBuilderStatementList& List)
		{
			return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), [&Mission, &Trigger](const FWorldBuilderStatement& Statement)
			{
				return WorldBuilderTriggersPrivate::GetIsOfValueGame(Trigger, Statement)
					|| WorldBuilderTriggersPrivate::GetOrdersOthers(Mission, Statement);
			});
		});
	});
}

int64 WorldBuilderTriggers::GetMemoryBytes(const FWorldBuilderMission& Mission)
{
	int64 Bytes = Mission.Triggers.GetAllocatedSize() + Mission.Variables.GetAllocatedSize();
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Bytes += Trigger.Name.GetAllocatedSize() + Trigger.Comment.GetAllocatedSize();
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			const TArray<FWorldBuilderStatement>& Statements = Trigger.GetStatements(List.Role, List.Part);
			Bytes += Statements.GetAllocatedSize();
			for (const FWorldBuilderStatement& Statement : Statements)
			{
				Bytes += Statement.Text.GetAllocatedSize() + Statement.DateText.GetAllocatedSize() + Statement.ElseText.GetAllocatedSize();
				// The source of a calculated number is a whole statement again.
				Bytes += Statement.Numbers.GetAllocatedSize();
			}
		}
	}
	return Bytes;
}

void WorldBuilderTriggers::ForgetMissing(FWorldBuilderMission& Mission)
{
	const WorldBuilderTriggersPrivate::FPresent Present(Mission);
	ForEachKey(Mission, [&Present](const EWorldBuilderField Field, int32& Key)
	{
		Key = Present.GetHas(Field, Key) ? Key : WorldBuilderFields::GetLost(Field, Key);
	});
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		WorldBuilderOwnIds::ForgetMissing(Trigger);
		Trigger.ForEachStatement([&Mission](FWorldBuilderStatement& Statement)
		{
			WorldBuilderVariableTexts::ForgetMissing(Statement.Text, Mission.Variables);
		});
		Trigger.FolderId = Present.GetHasFolder(Trigger.FolderId) ? Trigger.FolderId : INDEX_NONE;
	}
}
