// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerCheck.h"

#include "Algo/AnyOf.h"
#include "Algo/Find.h"
#include "Algo/ForEach.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderPossibility.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "WorldBuilderCallCheck.h"
#include "WorldBuilderCallTimes.h"
#include "WorldBuilderLineCheck.h"
#include "WorldBuilderObjectiveTriggerCheck.h"
#include "WorldBuilderOwnedObjectCheck.h"
#include "WorldBuilderStatementTexts.h"
#include "WorldBuilderTriggerChoices.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerCheck"

namespace WorldBuilderTriggerCheckPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	/** What every step of the check looks at, and where it writes. */
	/** Questions about a region for which the check has to look at every object of the map. */
	enum class EAsked : uint8
	{
		FirstPlayer,
		SecondPlayer,
		Crane,
		Buried,
		Capture,
		Resources
	};

	struct FTriggerCheck
	{
		const FWorldBuilderDocument& Document;
		const UWorldBuilderCatalog& Catalog;
		const FWorldBuilderTriggerIndex& Index;
		const FWorldBuilderPossibility& Possibility;
		// By place in the list of the map: whether each can happen, and whether it can at every difficulty.
		TArray<bool> Possible;
		TArray<bool> Sure;
		TArray<FWorldBuilderTriggerIssue>& Issues;
		// What was asked before, by the key of the region.
		mutable TMap<TPair<int32, EAsked>, bool> Answers;

		const FWorldBuilderMission& Mission() const { return Document.Mission; }

		/** @return The answer, for which it only looks once. */
		bool Ask(const FWorldBuilderPoint& Region, const EAsked Asked, const TFunctionRef<bool()> Look) const
		{
			const TPair<int32, EAsked> Question(Region.Key, Asked);
			const bool* const Known = Answers.Find(Question);
			return Known ? *Known : Answers.Add(Question, Look());
		}

		void Add(const int32 TriggerId, const FText& Text, const bool bIsError) const
		{
			FWorldBuilderTriggerIssue& Found = Issues.AddDefaulted_GetRef();
			Found.TriggerId = TriggerId;
			Found.Issue.Text = Text;
			Found.Issue.bIsError = bIsError;
			Found.Short = Text;
		}

		/** @param Text Does not name the trigger. */
		void AddFor(const FWorldBuilderTrigger& Trigger, const FText& Text, const bool bIsError,
		            const FWorldBuilderStatementPlace& Place = FWorldBuilderStatementPlace()) const
		{
			const FText Name = WorldBuilderTriggerChoices::GetTriggerName(Trigger);
			const FText Named = WorldBuilderObjectiveTriggerCheck::NamePart(Trigger, Place, Text);
			Add(Trigger.Id, FText::Format(LOCTEXT("OfTrigger", "Trigger \"{0}\": {1}"), Name, Named), bIsError);
			Issues.Last().Short = Named;
			Issues.Last().Place = Place;
		}
	};

	constexpr bool bError = true;
	constexpr bool bAdvice = false;
	// The one that players capture, in the catalog.
	const FName SupplyCrane(TEXT("supply_crane"));
	const FName BuriedVehicles[] = {
		TEXT("buried_flak_luchs"), TEXT("buried_panzer_iv"), TEXT("buried_stug"), TEXT("buried_wespe")
	};
	constexpr EWorldBuilderTriggerPart AllParts[] = {
		EWorldBuilderTriggerPart::Main, EWorldBuilderTriggerPart::Complete, EWorldBuilderTriggerPart::Fail
	};

	/** @return Whether the thing is on the map at this difficulty; the list of triggers knows whether one sends it. */
	bool GetIsTargetAt(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const int32 Key,
	                   const ERTSGameDifficulty Difficulty)
	{
		const FWorldBuilderGroup* const Group = Document.Mission.FindGroup(Key);
		return Group ? Group->GetUnitCount() > 0 && Group->GetComesAt(Difficulty)
		             : WorldBuilderOwnedObjects::GetCanBeTarget(Document, Catalog, Key);
	}

	/** @return The mission in which nothing waits for forces that stay away at this difficulty. */
	FWorldBuilderMission WithTargetsAt(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                   const ERTSGameDifficulty Difficulty)
	{
		FWorldBuilderMission Mission = Document.Mission;
		const auto KeepSure = [&Document, &Catalog, Difficulty](FWorldBuilderStatement& Statement)
		{
			WorldBuilderStatements::ForEachKey(Statement, [&](const EField Field, int32& Key)
			{
				const bool bIsWatched = (Field == EField::Target || Field == EField::Force) && not WorldBuilderFields::GetIsOfMatch(Field, Key);
				Key = bIsWatched && not GetIsTargetAt(Document, Catalog, Key, Difficulty) ? INDEX_NONE : Key;
			});
		};
		for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			Algo::ForEach(Trigger.Events, KeepSure);
			for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
			{
				// Among the actions stand the conditions of an If, a wait or a loop.
				Algo::ForEachIf(Trigger.GetStatements(List.Role, List.Part), [](const FWorldBuilderStatement& Each)
				{
					return not Each.bIsNegated && WorldBuilderStatements::Get(Each.Kind).Role == EWorldBuilderStatementRole::Condition;
				}, KeepSure);
			}
		}
		return Mission;
	}

	/** Reports every field of a line that misses its value. @return Whether there was none. */
	bool CheckFields(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	                 const FWorldBuilderStatementPlace& Place)
	{
		const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Statement.Kind);
		bool bIsComplete = true;
		WorldBuilderStatements::ForEachField(Statement, [&](const FWorldBuilderFieldInfo& Field)
		{
			if (WorldBuilderStatementTexts::GetIsMissing(Check.Document, Check.Catalog, Statement, Field.Field, &Trigger))
			{
				bIsComplete = false;
				Check.AddFor(Trigger, FText::Format(LOCTEXT("Missing", "\"{0}\" has no value for \"{1}\"."), Info.Name, Field.Label),
				             bError, Place);
			}
		});
		return bIsComplete;
	}

	bool GetAsksSecond(const FWorldBuilderStatement& Statement)
	{
		const bool bIsForSecond = WorldBuilderStatements::Get(Statement.Kind).FindField(EField::Side)
			&& Statement.Side == EWorldBuilderTriggerSide::SecondPlayer;
		return bIsForSecond || (WorldBuilderStatements::FindField(Statement, EField::SearchSide)
			&& Statement.Place.Side == EWorldBuilderTriggerSide::SecondPlayer);
	}

	/** Finds lines that say something odd although nothing is missing. */
	void CheckMeaning(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	                  const FWorldBuilderStatementPlace& Place)
	{
		const bool bCountsSecond = Statement.Numbers.ContainsByPredicate([](const FWorldBuilderNumberStep& Step)
		{
			return GetAsksSecond(Step.Source);
		});
		// Without another base the field has no value at all, which is reported already.
		const bool bHasBase = not WorldBuilderStatementTexts::GetIsMissing(Check.Document, Check.Catalog, Statement, EField::Bases);
		const bool bHasSecondPoint = WorldBuilderStatements::FindField(Statement, EField::SecondPoint) != nullptr;
		if (bHasSecondPoint && Statement.PointKey == Statement.Place.SecondKey && Statement.PointKey != INDEX_NONE)
		{
			Check.AddFor(Trigger, LOCTEXT("SamePoints", "The line begins and ends at the same point."), bAdvice, Place);
		}
		if ((GetAsksSecond(Statement) || bCountsSecond)
			&& Check.Document.Header.Type != EWorldBuilderMapType::Coop)
		{
			Check.AddFor(Trigger, LOCTEXT("NoSecondPlayer", "The second player is only there on co-op maps."), bAdvice, Place);
		}
		const bool bAsksEnemyBase = Statement.Kind == EKind::BaseAttacked
			&& (Statement.Bases & WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Enemy)) != 0;
		if (bAsksEnemyBase && bHasBase && not Check.Document.GetHasEnemyBase())
		{
			Check.AddFor(Trigger, LOCTEXT("NoEnemyBase", "The enemy has no base on this map."), bAdvice, Place);
		}
		if ((Statement.Kind == EKind::SetEnemyIncome || Statement.Kind == EKind::SetEnemyArmyLimit) && not Check.Document.GetHasEnemyBase())
		{
			Check.AddFor(Trigger, LOCTEXT("NoEnemyBase", "The enemy has no base on this map."), bAdvice, Place);
		}
		if (Statement.Kind == EKind::EveryMinutes && not Trigger.GetCanRunAgain())
		{
			Check.AddFor(Trigger, LOCTEXT("RunsOnce", "Waits for something that comes again and again, but its maximum number of "
			                              "runs is 1."), bAdvice, Place);
		}
		if (Statement.Kind == EKind::MatchStarts && not Trigger.bIsInitiallyOn)
		{
			Check.AddFor(Trigger, LOCTEXT("OffAtStart", "The trigger is off when the match starts, so this does not set it off."), bAdvice, Place);
		}
		const bool bNamesOther = Statement.Kind == EKind::RunTrigger || Statement.Kind == EKind::TurnTriggerOn;
		const FWorldBuilderTrigger* const Other = bNamesOther ? WorldBuilderTriggers::Find(Check.Mission(), Statement.TriggerId) : nullptr;
		if (Other && not Other->bIsEnabled)
		{
			Check.AddFor(Trigger, FText::Format(LOCTEXT("OtherDisabled", "\"{0}\" is disabled, so this does nothing."),
			                                    WorldBuilderTriggerChoices::GetTriggerName(*Other)), bAdvice, Place);
			return;
		}
		const FWorldBuilderTrigger* const Called = Statement.Kind == EKind::RunTrigger
			                                           ? WorldBuilderTriggers::Find(Check.Mission(), Statement.TriggerId) : nullptr;
		if (Called && Called->bIsForObjective)
		{
			Check.AddFor(Trigger, LOCTEXT("RunsObjective", "The trigger of an objective cannot be run. Start the objective instead."), bError,
			             Place);
		}
		else if (Called && FWorldBuilderCallCheck::GetComesTooSoon(*Called, Trigger, Place))
		{
			const double Seconds = FWorldBuilderCallCheck::GetBusySeconds(*Called);
			const FText Text = Seconds < WorldBuilderCallTimes::Endless
				? LOCTEXT("TooSoon", "\"{0}\" cannot run again within {1} s, so it skips this call.")
				: LOCTEXT("NeverThrough", "\"{0}\" never ends, so it skips this call.");
			Check.AddFor(Trigger, FText::Format(Text, WorldBuilderTriggerChoices::GetTriggerName(*Called), FText::AsNumber(Seconds)), bAdvice,
			             Place);
		}
	}

	/** A strike that its side does not have, and what only works with one player. */
	void CheckAbilities(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	                    const FWorldBuilderStatementPlace& Place)
	{
		const bool bIsSoviet = Statement.Side == EWorldBuilderTriggerSide::Enemy
			&& not WorldBuilderEnemyFactions::GetIsGerman(Check.Mission().EnemyAI.Faction);
		if (Statement.Kind == EKind::CallStrike && not WorldBuilderStrikes::GetHasArmy(Statement.Strike, bIsSoviet))
		{
			Check.AddFor(Trigger, LOCTEXT("NoSuchStrike", "The enemy does not have this strike."), bError, Place);
		}
		if (Statement.Kind == EKind::GrantStrike && not WorldBuilderStrikes::GetCanBeGiven(Statement.Strike))
		{
			Check.AddFor(Trigger, LOCTEXT("NoButton", "There is no button for the freeze strike: call it with a trigger."), bError, Place);
		}
		if (Statement.Kind == EKind::GrantStrike && Check.Document.Header.Type != EWorldBuilderMapType::Mission)
		{
			Check.AddFor(Trigger, LOCTEXT("OnlyMissions", "This action only works on mission maps."), bAdvice, Place);
		}
	}

	/** A player who starts in the region makes the trigger happen at once. */
	void CheckRegionAtStart(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Event,
	                        const FWorldBuilderStatementPlace& Place)
	{
		const TArray<FWorldBuilderStart>& Starts = Check.Document.Header.Starts;
		const FWorldBuilderPoint* const Region = Check.Mission().FindRegion(Event.PointKey);
		const bool bIsForPlayers = Event.Kind == EKind::UnitsEnter && Event.Side != EWorldBuilderTriggerSide::Enemy;
		if (not bIsForPlayers || not Trigger.bIsInitiallyOn || not Region || Starts.IsEmpty())
		{
			return;
		}
		const bool bAsksFirst = Event.Side != EWorldBuilderTriggerSide::SecondPlayer;
		const bool bAsksSecond = Event.Side != EWorldBuilderTriggerSide::FirstPlayer
			&& Check.Document.Header.Type == EWorldBuilderMapType::Coop && Starts.IsValidIndex(1);
		const auto GetIsThere = [&Check, &Starts, Region](const int32 Start, const EWorldBuilderOwner Player)
		{
			return Region->GetContains(Starts[Start].Position) || Check.Ask(*Region, Start == 0 ? EAsked::FirstPlayer : EAsked::SecondPlayer, [&]
			{
				return WorldBuilderOwnedObjectCheck::GetHasUnitIn(Check.Document, Check.Catalog, *Region, MakeArrayView(&Player, 1));
			});
		};
		if ((bAsksFirst && GetIsThere(0, EWorldBuilderOwner::Player1)) || (bAsksSecond && GetIsThere(1, EWorldBuilderOwner::Player2)))
		{
			Check.AddFor(Trigger, LOCTEXT("EnteredAtStart", "A player starts inside the region, so it happens at once."), bAdvice, Place);
		}
	}

	/** Nobody can capture or use up what is not there. */
	void CheckObjectsIn(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	                    const FWorldBuilderStatementPlace& Place)
	{
		const FWorldBuilderPoint* const Region = Check.Mission().FindRegion(Statement.PointKey);
		const auto Demand = [&](const EAsked Asked, const FText& Problem, const TFunctionRef<bool(FName)> GetFits)
		{
			const bool bHasOne = Region && Check.Ask(*Region, Asked, [&]
			{
				return Check.Document.Objects.ContainsByPredicate([&](const FWorldBuilderObject& Object)
				{
					return Region->GetContains(Object.Position) && GetFits(Object.CatalogId);
				});
			});
			if (Region && not bHasOne)
			{
				// That nobody holds what is not there is true, but it says nothing.
				Check.AddFor(Trigger, Problem, Statement.bIsNegated ? bAdvice : bError, Place);
			}
		};
		switch (Statement.Kind)
		{
		case EKind::CraneTaken:
		case EKind::CraneIsHeld:
			Demand(EAsked::Crane, LOCTEXT("NoCrane", "There is no supply crane in the region."), [](const FName Id) { return Id == SupplyCrane; });
			return;
		case EKind::VehicleDugOut:
			Demand(EAsked::Buried, LOCTEXT("NoBuried", "There is no buried vehicle in the region."), [](const FName Id)
			{
				return Algo::Find(BuriedVehicles, Id) != nullptr;
			});
			return;
		case EKind::CaptureTaken:
		case EKind::CaptureIsHeld:
			Demand(EAsked::Capture, LOCTEXT("NoCapture", "There is nothing to capture in the region."), [&Check](const FName Id)
			{
				const FWorldBuilderCatalogEntry* const Entry = Check.Catalog.FindEntry(Id);
				return Entry && Entry->Category == EWorldBuilderCategory::CapturePoints && Id != SupplyCrane
					&& not Algo::Find(BuriedVehicles, Id);
			});
			return;
		case EKind::ResourcesUsedUp:
		case EKind::ResourcesRunLow:
		case EKind::ResourcesAreUsedUp:
		case EKind::ResourcesAreLow:
			Demand(EAsked::Resources, LOCTEXT("NoResources", "There are no resources in the region."), [&Check](const FName Id)
			{
				const FWorldBuilderCatalogEntry* const Entry = Check.Catalog.FindEntry(Id);
				return Entry && Entry->Category == EWorldBuilderCategory::Resources;
			});
			return;
		default:
			return;
		}
	}

	/** Lights and fog that the map maker has placed. */
	void CheckLooksIn(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	                  const FWorldBuilderStatementPlace& Place)
	{
		const bool bIsForLamps = Statement.Kind == EKind::TurnLightsOn || Statement.Kind == EKind::TurnLightsOff;
		const bool bIsForFog = Statement.Kind == EKind::ShowFog || Statement.Kind == EKind::RemoveFog;
		const FWorldBuilderPoint* const Region = Check.Mission().FindRegion(Statement.PointKey);
		if (not Region || (not bIsForLamps && not bIsForFog))
		{
			return;
		}
		const auto GetIsIn = [Region](const auto& Each) { return Region->GetContains(Each.Position); };
		if (bIsForLamps && not Check.Document.Lamps.ContainsByPredicate(GetIsIn))
		{
			Check.AddFor(Trigger, LOCTEXT("NoLamps", "There are no lights in the region."), bAdvice, Place);
		}
		if (bIsForFog && not Check.Document.Fog.ContainsByPredicate(GetIsIn))
		{
			Check.AddFor(Trigger, LOCTEXT("NoFog", "There is no local fog in the region."), bAdvice, Place);
		}
	}

	bool GetIsOrder(const EKind Kind) { return WorldBuilderStatements::Get(Kind).FindField(EField::Attackers) != nullptr; }

	/** @return Whether a unit or force of the map belongs to the enemy, or nothing for what only the match knows. */
	TOptional<bool> GetIsOfEnemy(const FTriggerCheck& Check, const int32 Key)
	{
		if (const FWorldBuilderGroup* const Force = Check.Mission().FindGroup(Key))
		{
			return not Force->GetIsOwn();
		}
		const FWorldBuilderObject* const Object = Check.Document.FindObject(Key);
		return Object ? WorldBuilderOwnedObjects::GetOwner(Check.Document, Check.Catalog, *Object) == EWorldBuilderOwner::Enemy : TOptional<bool>();
	}

	/** Nobody shoots at their own side. */
	void CheckFoe(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	              const FWorldBuilderStatementPlace& Place)
	{
		const TOptional<bool> IsEnemy = GetIsOfEnemy(Check, Statement.TargetKey);
		if (Statement.Kind == EKind::OrderAttackTarget && IsEnemy && IsEnemy == GetIsOfEnemy(Check, Statement.FoeKey))
		{
			Check.AddFor(Trigger, LOCTEXT("SameSide", "The target is on the side of those who attack it, so they do nothing."), bAdvice, Place);
		}
	}

	/** An order to the units just created needs an action above it that brings some. */
	void CheckJustCreated(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const EWorldBuilderTriggerPart Part)
	{
		const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(EWorldBuilderStatementRole::Action, Part);
		bool bHasUnits = false;
		for (int32 Index = 0; Index < Actions.Num(); ++Index)
		{
			const FWorldBuilderStatement& Action = Actions[Index];
			if (not WorldBuilderBlocks::GetIsLive(Actions, Index))
			{
				continue;
			}
			bHasUnits |= Action.Kind == EKind::CreateUnits || Action.Kind == EKind::SendForce;
			const bool bAsksForThem = (GetIsOrder(Action.Kind) || Action.Kind == EKind::SetUnitVariable)
				&& WorldBuilderFields::GetIsJustCreated(EField::Attackers, Action.TargetKey);
			if (bAsksForThem && not bHasUnits)
			{
				Check.AddFor(Trigger, LOCTEXT("NothingCreated", "Uses the units just created, but no action above it creates units or "
				                              "sends a force."), bAdvice, {EWorldBuilderStatementRole::Action, Index, Part});
				return;
			}
		}
	}

	/** The same place as the action before needs such an action. */
	void CheckSamePlace(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const EWorldBuilderTriggerPart Part)
	{
		const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(EWorldBuilderStatementRole::Action, Part);
		for (int32 Line = 0; Line < Actions.Num(); ++Line)
		{
			const bool bAsksForIt = Actions[Line].Place.Kind == EWorldBuilderPlaceKind::SameAsBefore
				&& WorldBuilderStatements::GetHasPlace(Actions[Line].Kind) && WorldBuilderBlocks::GetIsLive(Actions, Line);
			if (bAsksForIt && not WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, Line))
			{
				Check.AddFor(Trigger, LOCTEXT("NoPlaceBefore", "Uses the same place as the action before, but no action above it has a place."),
				             bError, {EWorldBuilderStatementRole::Action, Line, Part});
			}
		}
	}

	bool GetHasEnabled(const TArray<FWorldBuilderStatement>& Statements)
	{
		return Algo::AnyOf(Statements, &FWorldBuilderStatement::bIsEnabled);
	}

	/** @return Whether the match looks at an action that fits; also one in an If/Then/Else. */
	bool GetHasLiveAction(const TArray<FWorldBuilderStatement>& Actions, const TFunctionRef<bool(const FWorldBuilderStatement&)> GetFits)
	{
		for (int32 Line = 0; Line < Actions.Num(); ++Line)
		{
			if (GetFits(Actions[Line]) && WorldBuilderBlocks::GetIsLive(Actions, Line))
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsRealAction(const FWorldBuilderStatement& Statement)
	{
		return WorldBuilderStatements::Get(Statement.Kind).Role == EWorldBuilderStatementRole::Action
			&& not WorldBuilderBlocks::GetIsMark(Statement.Kind);
	}

	/** @return Whether the line has all its values. */
	bool CheckLine(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement,
	               const FWorldBuilderStatementPlace& Place)
	{
		const bool bIsComplete = CheckFields(Check, Trigger, Statement, Place);
		CheckMeaning(Check, Trigger, Statement, Place);
		CheckAbilities(Check, Trigger, Statement, Place);
		CheckRegionAtStart(Check, Trigger, Statement, Place);
		CheckObjectsIn(Check, Trigger, Statement, Place);
		CheckLooksIn(Check, Trigger, Statement, Place);
		CheckFoe(Check, Trigger, Statement, Place);
		for (const FWorldBuilderLineProblem& Problem : WorldBuilderLineCheck::Find(Check.Mission(), Check.Index, Trigger, Place))
		{
			Check.AddFor(Trigger, Problem.Text, Problem.bIsError, Place);
		}
		return bIsComplete;
	}

	/** @return Whether every line that is on has all its values. */
	bool CheckLines(const FTriggerCheck& Check, const FWorldBuilderTrigger& Trigger)
	{
		bool bIsComplete = true;
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			const TArray<FWorldBuilderStatement>& Statements = Trigger.GetStatements(List.Role, List.Part);
			for (int32 Index = 0; Index < Statements.Num(); ++Index)
			{
				if (WorldBuilderBlocks::GetIsLive(Statements, Index))
				{
					bIsComplete &= CheckLine(Check, Trigger, Statements[Index], {List.Role, Index, List.Part});
				}
			}
		}
		return bIsComplete;
	}

	void CheckTrigger(const FTriggerCheck& Check, const int32 Index)
	{
		const FWorldBuilderTrigger& Trigger = Check.Mission().Triggers[Index];
		const bool bIsComplete = CheckLines(Check, Trigger);
		for (const EWorldBuilderTriggerPart Part : AllParts)
		{
			CheckJustCreated(Check, Trigger, Part);
			CheckSamePlace(Check, Trigger, Part);
		}
		if (Trigger.bIsForObjective)
		{
			for (const FWorldBuilderObjectiveTriggerProblem& Problem :
			     WorldBuilderObjectiveTriggerCheck::Find(Check.Mission(), Index, Check.Possible, Check.Sure, bIsComplete))
			{
				Check.AddFor(Trigger, Problem.Text, Problem.bIsError, Problem.Place);
			}
			return;
		}
		const bool bHasCause = GetHasEnabled(Trigger.Events) || not Check.Index.FindCauses(EKind::RunTrigger, Trigger.Id).IsEmpty();
		if (not bHasCause)
		{
			Check.AddFor(Trigger, LOCTEXT("NoEvent", "There is no event, and no other trigger runs it."), bError);
		}
		if (not GetHasLiveAction(Trigger.Actions, GetIsRealAction))
		{
			Check.AddFor(Trigger, LOCTEXT("NoAction", "There is no action."), bError);
		}
		if (not bIsComplete || not bHasCause || Check.Sure[Index])
		{
			return;
		}
		if (Check.Possible[Index])
		{
			Check.AddFor(Trigger, LOCTEXT("NotAlways", "May never happen, because its force does not come at every difficulty."), bAdvice);
			return;
		}
		Check.AddFor(Trigger, LOCTEXT("Impossible", "Can never happen: nothing turns it on, or it waits for a force, objective or trigger "
		                              "that never comes."), bError);
	}

	/** @return Whether a match can go in another way at another difficulty. */
	bool GetDependsOnDifficulty(const FWorldBuilderMission& Mission)
	{
		const auto GetAsks = [](const FWorldBuilderStatement& Statement) { return Statement.Kind == EKind::DifficultyIsAtLeast; };
		return Algo::AnyOf(Mission.Groups, [](const FWorldBuilderGroup& Group) { return not Group.GetComesAt(ERTSGameDifficulty::NewToRTS); })
			|| Algo::AnyOf(Mission.Triggers, [&GetAsks](const FWorldBuilderTrigger& Trigger)
			{
				return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&](const FWorldBuilderStatementList& List)
				{
					return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), GetAsks);
				});
			});
	}

	/** What can happen at every difficulty, by any trigger: one can do it when it is hard, and another one when it is not. */
	struct FAlways
	{
		// By place in the list of the map.
		TArray<bool> ObjectiveStarts;
		TArray<bool> ObjectiveIsCompleted;
		bool bCanTriggerWin = true;
	};

	FAlways FindAlways(const FTriggerCheck& Check)
	{
		FAlways Always;
		Always.ObjectiveStarts.Init(true, Check.Mission().Objectives.Num());
		Always.ObjectiveIsCompleted = Always.ObjectiveStarts;
		const ERTSGameDifficulty Last = GetDependsOnDifficulty(Check.Mission()) ? ERTSGameDifficulty::Ironman : ERTSGameDifficulty::NewToRTS;
		for (uint8 Each = 0; Each <= static_cast<uint8>(Last); ++Each)
		{
			const ERTSGameDifficulty Difficulty = static_cast<ERTSGameDifficulty>(Each);
			const FWorldBuilderMission Mission = WithTargetsAt(Check.Document, Check.Catalog, Difficulty);
			const FWorldBuilderPossibility Possibility(Mission, Check.Index, Difficulty);
			Always.bCanTriggerWin &= Possibility.GetIsCausedBy(EKind::WinMatch, FWorldBuilderTriggerIndex::AnyKey);
			for (int32 Index = 0; Index < Always.ObjectiveStarts.Num(); ++Index)
			{
				Always.ObjectiveStarts[Index] &= Possibility.GetCanObjectiveStart(Index);
				Always.ObjectiveIsCompleted[Index] &= Possibility.GetCanObjectiveEnd(Index, true);
			}
		}
		return Always;
	}

	/** @return Whether a trigger decides an objective, and the remarks about that trigger say nothing about when it completes it. */
	bool GetSeemsCompleted(const FTriggerCheck& Check, const int32 Objective)
	{
		const int32 Decider = Check.Index.FindDecider(Objective);
		return Decider != INDEX_NONE && Check.Mission().Triggers[Decider].bIsEnabled
			&& WorldBuilderTriggers::GetIsPartPossible(Check.Mission(), Check.Sure, Decider, EWorldBuilderTriggerPart::Complete);
	}

	/** Objectives that may never start, or never be completed. */
	void CheckObjectives(const FTriggerCheck& Check, const FAlways& Always)
	{
		const TArray<FWorldBuilderObjective>& Objectives = Check.Mission().Objectives;
		for (int32 Index = 0; Index < Objectives.Num(); ++Index)
		{
			const bool bIsError = not Always.bCanTriggerWin && not Objectives[Index].bIsBonus;
			if (not Always.ObjectiveStarts[Index])
			{
				Check.Add(INDEX_NONE, FText::Format(LOCTEXT("NeverStarts", "Objective {0} may never start: it needs a trigger that happens "
				                                            "at every difficulty."), Index + 1), bIsError);
				continue;
			}
			if (not Always.ObjectiveIsCompleted[Index] && GetSeemsCompleted(Check, Index))
			{
				Check.Add(INDEX_NONE, FText::Format(LOCTEXT("NeverCompleted", "Objective {0} may never be completed: its trigger does not get "
				                                            "to \"Complete Objective\" at every difficulty."), Index + 1), bIsError);
			}
		}
	}

	/** Forces and objectives that wait for a trigger, and a mission that only a trigger wins. */
	void CheckHeld(const FTriggerCheck& Check)
	{
		const FWorldBuilderMission& Mission = Check.Mission();
		for (const FWorldBuilderGroup& Group : Mission.Groups)
		{
			if (not Check.Index.FindCauses(EKind::SendForce, Group.Key).IsEmpty()
				&& not Check.Possibility.GetIsCausedBy(EKind::SendForce, Group.Key))
			{
				Check.Add(INDEX_NONE, FText::Format(LOCTEXT("NeverSent", "{0} never comes: only triggers that cannot happen send it."),
				                                    WorldBuilderTriggerChoices::GetGroupName(Mission, Group.Key)), bError);
			}
		}
		const FAlways Always = FindAlways(Check);
		CheckObjectives(Check, Always);
		const bool bNeedsTrigger = Check.Document.Header.Type == EWorldBuilderMapType::Mission && not Mission.GetCanBeWon()
			&& Mission.GetIsWonByTrigger();
		if (bNeedsTrigger && not Always.bCanTriggerWin)
		{
			Check.Add(INDEX_NONE, LOCTEXT("MayNotBeWon", "The mission may never be won: it needs a trigger that wins it at every difficulty."),
			          bError);
		}
	}
}

TArray<FWorldBuilderTriggerIssue> WorldBuilderTriggerCheck::Find(const FWorldBuilderDocument& Document,
                                                                 const UWorldBuilderCatalog& Catalog)
{
	using namespace WorldBuilderTriggerCheckPrivate;
	TArray<FWorldBuilderTriggerIssue> Issues;
	const FWorldBuilderTriggerIndex Index(Document.Mission);
	const FWorldBuilderPossibility Possibility(Document.Mission, Index);
	const FWorldBuilderMission SureMission = WithTargetsAt(Document, Catalog, ERTSGameDifficulty::NewToRTS);
	const FTriggerCheck Check = {
		Document, Catalog, Index, Possibility, Possibility.GetList(), FWorldBuilderPossibility(SureMission, Index).GetList(), Issues
	};
	const TArray<FWorldBuilderTrigger>& Triggers = Document.Mission.Triggers;
	const FWorldBuilderCallCheck Calls(Document.Mission, Index);
	for (int32 Place = 0; Place < Triggers.Num(); ++Place)
	{
		if (not Triggers[Place].bIsEnabled)
		{
			continue;
		}
		CheckTrigger(Check, Place);
		if (Calls.GetRunsItself(Triggers[Place]))
		{
			Check.AddFor(Triggers[Place], LOCTEXT("Loop", "Makes itself run again and again, without end."), bAdvice);
		}
	}
	CheckHeld(Check);
	return Issues;
}

void WorldBuilderTriggerCheck::Check(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                     TArray<FWorldBuilderIssue>& Issues)
{
	for (const FWorldBuilderTriggerIssue& Found : Find(Document, Catalog))
	{
		Issues.Add(Found.Issue);
	}
}

#undef LOCTEXT_NAMESPACE
