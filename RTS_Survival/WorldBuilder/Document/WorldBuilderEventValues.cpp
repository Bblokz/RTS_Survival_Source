// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEventValues.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderActionWalk.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderOwnIds.h"
#include "WorldBuilderStatementTable.h"
#include "WorldBuilderTrigger.h"
#include "WorldBuilderVariable.h"
#include "WorldBuilderVariableText.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEventValues"

namespace WorldBuilderEventValuesPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using FValues = TArray<FWorldBuilderEventValue>;

	constexpr int32 Cause = WorldBuilderFields::Cause;
	constexpr int32 Attacker = WorldBuilderFields::Attacker;

	FWorldBuilderEventValue MakeUnit(const int32 Key, const FText& Name, const FText& NameInLine)
	{
		constexpr bool bIsPlace = false;
		return {Key, bIsPlace, Name, NameInLine};
	}

	FWorldBuilderEventValue MakePlace(const int32 Key, const FText& Name, const FText& NameInLine)
	{
		constexpr bool bIsPlace = true;
		return {Key, bIsPlace, Name, NameInLine};
	}

	FWorldBuilderEventValue MakeAttacker()
	{
		return MakeUnit(Attacker, LOCTEXT("Attacker", "Attacker"), LOCTEXT("AttackerInLine", "the attacker"));
	}

	FWorldBuilderEventValue MakePlaceOfAttacker()
	{
		return MakePlace(Attacker, LOCTEXT("AttackerPlace", "Place of the attacker"),
		                 LOCTEXT("AttackerPlaceInLine", "the place of the attacker"));
	}

	FWorldBuilderEventValue MakePicked(const bool bIsPlace)
	{
		return bIsPlace
			       ? MakePlace(WorldBuilderFields::Picked, LOCTEXT("PickedPlace", "Place of this round's unit"),
			                   LOCTEXT("PickedPlaceInLine", "the place of this round's unit"))
			       : MakeUnit(WorldBuilderFields::Picked, LOCTEXT("Picked", "Unit of this round"), LOCTEXT("PickedInLine", "the unit of this round"));
	}

	FWorldBuilderEventValue MakeGeneral(const int32 Key, const bool bIsPlace)
	{
		if (Key == WorldBuilderFields::Picked)
		{
			return MakePicked(bIsPlace);
		}
		if (Key == Attacker)
		{
			return bIsPlace ? MakePlaceOfAttacker() : MakeAttacker();
		}
		return bIsPlace
			       ? MakePlace(Cause, LOCTEXT("CausePlace", "Place of the unit that set this off"),
			                   LOCTEXT("CausePlaceInLine", "the place of the unit that set this off"))
			       : MakeUnit(Cause, LOCTEXT("Cause", "Unit that set this off"), LOCTEXT("CauseInLine", "the unit that set this off"));
	}

	void AddUnitValues(TMap<EKind, FValues>& All)
	{
		All.Add(EKind::UnitsEnter, {
			MakeUnit(Cause, LOCTEXT("Entered", "Units that entered"), LOCTEXT("EnteredInLine", "the units that entered")),
			MakePlace(Cause, LOCTEXT("EnteredPlace", "Place of the units that entered"),
			          LOCTEXT("EnteredPlaceInLine", "the place of the units that entered"))});
		All.Add(EKind::UnitsLeave, {
			MakeUnit(Cause, LOCTEXT("Left", "Units that left"), LOCTEXT("LeftInLine", "the units that left")),
			MakePlace(Cause, LOCTEXT("LeftPlace", "Place of the units that left"),
			          LOCTEXT("LeftPlaceInLine", "the place of the units that left"))});
		All.Add(EKind::ForceArrived, {
			MakeUnit(Cause, LOCTEXT("Arrived", "Units that arrived"), LOCTEXT("ArrivedInLine", "the units that arrived")),
			MakePlace(Cause, LOCTEXT("ArrivedPlace", "Place of the units that arrived"),
			          LOCTEXT("ArrivedPlaceInLine", "the place of the units that arrived"))});
		All.Add(EKind::VehicleDugOut, {
			MakeUnit(Cause, LOCTEXT("DugOut", "Dug out vehicle"), LOCTEXT("DugOutInLine", "the dug out vehicle")),
			MakePlace(Cause, LOCTEXT("DugOutPlace", "Place of the dug out vehicle"),
			          LOCTEXT("DugOutPlaceInLine", "the place of the dug out vehicle"))});
		All.Add(EKind::SquadEntersBuilding, {
			MakeUnit(Cause, LOCTEXT("Garrison", "Squad in the building"), LOCTEXT("GarrisonInLine", "the squad in the building")),
			MakePlace(Cause, LOCTEXT("GarrisonPlace", "Place of the building"), LOCTEXT("GarrisonPlaceInLine", "the place of the building"))});
		All.Add(EKind::CraneTaken, {
			MakePlace(Cause, LOCTEXT("CranePlace", "Place of the supply crane"), LOCTEXT("CranePlaceInLine", "the place of the supply crane"))});
		All.Add(EKind::CaptureTaken, {
			MakePlace(Cause, LOCTEXT("CapturePlace", "Place of the capture"), LOCTEXT("CapturePlaceInLine", "the place of the capture"))});
	}

	void AddFightValues(TMap<EKind, FValues>& All)
	{
		All.Add(EKind::BaseAttacked, {
			MakeUnit(Cause, LOCTEXT("Attacked", "Attacked building"), LOCTEXT("AttackedInLine", "the attacked building")), MakeAttacker(),
			MakePlace(Cause, LOCTEXT("AttackedPlace", "Place of the attack"), LOCTEXT("AttackedPlaceInLine", "the place of the attack")),
			MakePlaceOfAttacker()});
		All.Add(EKind::TargetDestroyed, {
			MakeUnit(Cause, LOCTEXT("Destroyed", "Destroyed unit or building"), LOCTEXT("DestroyedInLine", "the destroyed unit or building")),
			MakeAttacker(),
			MakePlace(Cause, LOCTEXT("DestroyedPlace", "Place of the destruction"),
			          LOCTEXT("DestroyedPlaceInLine", "the place of the destruction")),
			MakePlaceOfAttacker()});
		All.Add(EKind::TargetWeakened, {
			MakeUnit(Cause, LOCTEXT("Weakened", "Weakened unit or building"), LOCTEXT("WeakenedInLine", "the weakened unit or building")),
			MakeAttacker(),
			MakePlace(Cause, LOCTEXT("WeakenedPlace", "Place of the weakened unit"),
			          LOCTEXT("WeakenedPlaceInLine", "the place of the weakened unit")),
			MakePlaceOfAttacker()});
		// A unit that fights has often fired first, so nobody has attacked it yet.
		All.Add(EKind::TargetFights, {
			MakeUnit(Cause, LOCTEXT("Fighting", "Unit that fights"), LOCTEXT("FightingInLine", "the unit that fights")),
			MakePlace(Cause, LOCTEXT("FightingPlace", "Place of the fight"), LOCTEXT("FightingPlaceInLine", "the place of the fight"))});
	}

	/** The events about any unit. */
	void AddAnyValues(TMap<EKind, FValues>& All)
	{
		All.Add(EKind::AnyLost, {
			MakeUnit(Cause, LOCTEXT("Lost", "Destroyed unit"), LOCTEXT("LostInLine", "the destroyed unit")), MakeAttacker(),
			MakePlace(Cause, LOCTEXT("DestroyedPlace", "Place of the destruction"),
			          LOCTEXT("DestroyedPlaceInLine", "the place of the destruction")),
			MakePlaceOfAttacker()});
		All.Add(EKind::AnyAttacked, {
			MakeUnit(Cause, LOCTEXT("AttackedUnit", "Attacked unit"), LOCTEXT("AttackedUnitInLine", "the attacked unit")), MakeAttacker(),
			MakePlace(Cause, LOCTEXT("AttackedUnitPlace", "Place of the attacked unit"),
			          LOCTEXT("AttackedUnitPlaceInLine", "the place of the attacked unit")),
			MakePlaceOfAttacker()});
		All.Add(EKind::AnyEnters, {
			MakeUnit(Cause, LOCTEXT("OneEntered", "Unit that entered"), LOCTEXT("OneEnteredInLine", "the unit that entered")),
			MakePlace(Cause, LOCTEXT("OneEnteredPlace", "Place of the unit that entered"),
			          LOCTEXT("OneEnteredPlaceInLine", "the place of the unit that entered"))});
		All.Add(EKind::AnyLeaves, {
			MakeUnit(Cause, LOCTEXT("OneLeft", "Unit that left"), LOCTEXT("OneLeftInLine", "the unit that left")),
			MakePlace(Cause, LOCTEXT("OneLeftPlace", "Place of the unit that left"),
			          LOCTEXT("OneLeftPlaceInLine", "the place of the unit that left"))});
	}

	/** The events about what the players do. Research has neither a unit nor a place. */
	void AddDeedValues(TMap<EKind, FValues>& All)
	{
		All.Add(EKind::BuildingBuilt, {
			MakeUnit(Cause, LOCTEXT("Built", "Building"), LOCTEXT("BuiltInLine", "the building")),
			MakePlace(Cause, LOCTEXT("GarrisonPlace", "Place of the building"), LOCTEXT("GarrisonPlaceInLine", "the place of the building"))});
		All.Add(EKind::UnitTrained, {
			MakeUnit(Cause, LOCTEXT("Trained", "Trained unit"), LOCTEXT("TrainedInLine", "the trained unit")),
			MakePlace(Cause, LOCTEXT("TrainedPlace", "Place of the trained unit"), LOCTEXT("TrainedPlaceInLine", "the place of the trained unit"))});
		All.Add(EKind::Scavenged, {
			MakeUnit(Cause, LOCTEXT("Scavenger", "Unit that scavenges"), LOCTEXT("ScavengerInLine", "the unit that scavenges")),
			MakePlace(Cause, LOCTEXT("FindPlace", "Place of the find"), LOCTEXT("FindPlaceInLine", "the place of the find"))});
		All.Add(EKind::StrikeCalled, {
			MakePlace(Cause, LOCTEXT("StrikePlace", "Place of the strike"), LOCTEXT("StrikePlaceInLine", "the place of the strike"))});
	}

	/** While a unit is still in training, there is only the building that trains it. */
	FValues MakeInTraining()
	{
		return {MakeUnit(Cause, LOCTEXT("Trainer", "Building that trains"), LOCTEXT("TrainerInLine", "the building that trains")),
			MakePlace(Cause, LOCTEXT("TrainerPlace", "Place of the building that trains"),
			          LOCTEXT("TrainerPlaceInLine", "the place of the building that trains"))};
	}

	/** Several actions of one kind are told apart by a number. */
	FText NameWithNumber(const FText& Name, const int32 Number)
	{
		return Number <= 1 ? Name : FText::Format(LOCTEXT("Numbered", "{0} {1}"), Name, Number);
	}

	/** @return The units and the place of an action that brings units, with the names of the first one of its kind. */
	FValues MakeOfAction(const EKind Action, const int32 Key)
	{
		switch (Action)
		{
		case EKind::SendForce: return {
			MakeUnit(Key, LOCTEXT("Sent", "Sent force"), LOCTEXT("SentInLine", "the sent force")),
			MakePlace(Key, LOCTEXT("SentPlace", "Place of the sent force"), LOCTEXT("SentPlaceInLine", "the place of the sent force"))};
		case EKind::FlyInUnits: return {
			MakeUnit(Key, LOCTEXT("Flown", "Flown in units"), LOCTEXT("FlownInLine", "the flown in units")),
			MakePlace(Key, LOCTEXT("FlownPlace", "Place of the flown in units"), LOCTEXT("FlownPlaceInLine", "the place of the flown in units"))};
		case EKind::DeliverBuilding: return {
			MakeUnit(Key, LOCTEXT("Delivered", "Delivered building"), LOCTEXT("DeliveredInLine", "the delivered building")),
			MakePlace(Key, LOCTEXT("DeliveredPlace", "Place of the delivered building"),
			          LOCTEXT("DeliveredPlaceInLine", "the place of the delivered building"))};
		default: return {
			MakeUnit(Key, LOCTEXT("Made", "Created units"), LOCTEXT("MadeInLine", "the created units")),
			MakePlace(Key, LOCTEXT("MadePlace", "Place of the created units"), LOCTEXT("MadePlaceInLine", "the place of the created units"))};
		}
	}

	/** @return The how manieth of its kind an action is in the trigger. */
	int32 CountOfKind(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Action)
	{
		int32 Number = 0;
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			for (const FWorldBuilderStatement& Each : Trigger.GetStatements(List.Role, List.Part))
			{
				Number += Each.Kind == Action.Kind ? 1 : 0;
				if (&Each == &Action)
				{
					return Number;
				}
			}
		}
		return Number;
	}

	/** @return Whether what this action brings is there for a line, as far as the If/Then/Else around the two decide. */
	bool GetIsBefore(const TArray<FWorldBuilderStatement>& Actions, const int32 Action, const int32 Line)
	{
		return Action < Line && not WorldBuilderBlocks::GetAreApart(Actions, Action, Line);
	}

	/** @return Whether a line stands in this loop, so that it has a unit in each round. */
	bool GetIsInLoop(const TArray<FWorldBuilderStatement>& Actions, const int32 Opener, const int32 Line)
	{
		return Line > Opener && Line < WorldBuilderBlocks::Find(Actions, Opener).End;
	}

	/**
	 * @return Whether a line can come without the action having brought units: it is off, comes later, brings a number that can be 0,
	 * or is in a part of an If that the line is not in.
	 */
	bool GetCanBeSkipped(const TArray<FWorldBuilderStatement>& Actions, const int32 Action, const int32 Line)
	{
		if (not Actions[Action].bIsEnabled || not Actions[Action].Numbers.IsEmpty() || not GetIsBefore(Actions, Action, Line))
		{
			return true;
		}
		const TArray<WorldBuilderBlocks::FLinePlace> Places = WorldBuilderBlocks::ListPlaces(Actions);
		for (int32 At = Action; Places[At].Block != INDEX_NONE; At = Places[At].Block)
		{
			const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, Places[At].Block);
			const int32 End = Places[At].Area == WorldBuilderBlocks::EArea::Then ? Block.Else : Block.End;
			if (Line < End)
			{
				return false;
			}
			if (not WorldBuilderBlocks::GetSurelyRepeats(Actions, Block.If))
			{
				return true;
			}
		}
		return false;
	}

	/** Follows whether the units just created are there for sure. An action that brings a number that can be 0 can leave nobody. */
	class FJustCreatedWalk final : public TWorldBuilderActionWalk<bool>
	{
	public:
		FJustCreatedWalk(const TArray<FWorldBuilderStatement>& Actions, const int32 User)
			: TWorldBuilderActionWalk(Actions)
			, M_User(User)
		{
		}

		/** @return Whether the units can be missing at the line of the user, in any of its turns. */
		bool GetCanMiss()
		{
			constexpr bool bAreThere = true;
			(void)WalkAll(not bAreThere);
			return bM_CanMiss;
		}

	protected:
		virtual void Look(const int32 Line, const bool& bAreThere) override { bM_CanMiss |= Line == M_User && not bAreThere; }
		virtual bool Join(const bool& bOne, const bool& bOther) const override { return bOne && bOther; }

		virtual void Pass(const int32 Line, bool& bAreThere) override
		{
			const EKind Kind = M_Actions[Line].Kind;
			bAreThere = Kind == EKind::CreateUnits || Kind == EKind::SendForce ? M_Actions[Line].Numbers.IsEmpty() : bAreThere;
		}

		virtual bool GetLooksInside(const WorldBuilderBlocks::FBlock& Block) const override
		{
			return M_User > Block.If && M_User < Block.End;
		}

		virtual FState PassLoop(const WorldBuilderBlocks::FBlock& Block, const bool& bStart) override
		{
			const FEnds First = WalkRound(Block, bStart);
			FState End = JoinWays(First.Through, First.NextRound);
			FState After = First.Left;
			const bool bIsOnce = GetIsCounted(Block.If) && M_Actions[Block.If].Number <= 1;
			if (bStart && not bIsOnce && End.IsSet() && not End.GetValue())
			{
				// What the round before has left is different from what was above the loop.
				const FEnds Later = WalkRound(Block, End.GetValue());
				End = JoinWays(End, JoinWays(Later.Through, Later.NextRound));
				After = JoinWays(After, Later.Left);
			}
			After = M_Actions[Block.If].Kind == EKind::RepeatForever ? After : JoinWays(After, End);
			return GetCanBeNone(Block.If) ? JoinWays(After, bStart) : After;
		}

	private:
		int32 M_User = INDEX_NONE;
		bool bM_CanMiss = false;
	};

	/** @return Whether an order to "the units just created" can come when the last action that creates units has brought none. */
	bool GetCanMissJustCreated(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement* const User)
	{
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			const TArray<FWorldBuilderStatement>& Lines = Trigger.GetStatements(List.Role, List.Part);
			const int32 Line = Lines.IndexOfByPredicate([User](const FWorldBuilderStatement& Each) { return &Each == User; });
			if (Line != INDEX_NONE)
			{
				return FJustCreatedWalk(Lines, Line).GetCanMiss();
			}
		}
		return false;
	}

	/** @return Whether an action that is on empties a variable. */
	bool GetIsEmptied(const FWorldBuilderMission& Mission, const int32 VariableId)
	{
		return Algo::AnyOf(Mission.Triggers, [VariableId](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.bIsEnabled && Trigger.GetHasAction(EKind::ForgetVariable, EWorldBuilderField::Variable, VariableId);
		});
	}

	const FWorldBuilderEventValue* Find(const FValues& Values, const int32 Key, const bool bIsPlace)
	{
		return Values.FindByPredicate([Key, bIsPlace](const FWorldBuilderEventValue& Value)
		{
			return Value.Key == Key && Value.bIsPlace == bIsPlace;
		});
	}

	/** @return The event of the trigger that gives the value, the first one of its kind; null when none or more kinds do. */
	const FWorldBuilderStatement* FindOnlyGiver(const FWorldBuilderTrigger& Trigger, const int32 Key, const bool bIsPlace)
	{
		const FWorldBuilderStatement* Giver = nullptr;
		for (const FWorldBuilderStatement& Event : Trigger.Events)
		{
			if (not Event.bIsEnabled || not WorldBuilderEventValues::GetGives(Event.Kind, Key, bIsPlace))
			{
				continue;
			}
			if (Giver && &WorldBuilderEventValues::ListOfEvent(*Giver) != &WorldBuilderEventValues::ListOfEvent(Event))
			{
				return nullptr;
			}
			Giver = Giver ? Giver : &Event;
		}
		return Giver;
	}
}

const TArray<FWorldBuilderEventValue>& WorldBuilderEventValues::List(const EWorldBuilderStatementKind Event)
{
	using namespace WorldBuilderEventValuesPrivate;
	static const TMap<EKind, FValues> All = []
	{
		TMap<EKind, FValues> Made;
		AddUnitValues(Made);
		AddFightValues(Made);
		AddAnyValues(Made);
		AddDeedValues(Made);
		return Made;
	}();
	static const FValues Nothing;
	const FValues* const Found = All.Find(Event);
	return Found ? *Found : Nothing;
}

const TArray<FWorldBuilderEventValue>& WorldBuilderEventValues::ListOfEvent(const FWorldBuilderStatement& Event)
{
	using namespace WorldBuilderEventValuesPrivate;
	static const FValues InTraining = MakeInTraining();
	const bool bIsInTraining = Event.Kind == EKind::UnitTrained && Event.Stage != EWorldBuilderStage::Finished;
	return bIsInTraining ? InTraining : List(Event.Kind);
}

TArray<FWorldBuilderEventValue> WorldBuilderEventValues::ListOf(const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderEventValuesPrivate;
	TArray<FWorldBuilderEventValue> Values;
	for (const FWorldBuilderStatement& Event : Trigger.Events)
	{
		for (const FWorldBuilderEventValue& Value : Event.bIsEnabled ? ListOfEvent(Event) : FValues())
		{
			if (not Find(Values, Value.Key, Value.bIsPlace))
			{
				Values.Add(Describe(&Trigger, Value.Key, Value.bIsPlace));
			}
		}
	}
	// Units before places, and what happened before who did it.
	Values.StableSort([](const FWorldBuilderEventValue& Left, const FWorldBuilderEventValue& Right)
	{
		return Left.bIsPlace == Right.bIsPlace ? Left.Key < Right.Key : Right.bIsPlace;
	});
	return Values;
}

TArray<FWorldBuilderEventValue> WorldBuilderEventValues::ListOfAction(const FWorldBuilderTrigger& Trigger,
                                                                      const FWorldBuilderStatement& Action)
{
	using namespace WorldBuilderEventValuesPrivate;
	if (Action.Kind == EKind::RepeatForUnits)
	{
		constexpr bool bIsPlace = true;
		return {MakePicked(not bIsPlace), MakePicked(bIsPlace)};
	}
	if (not WorldBuilderStatements::GetBringsUnits(Action.Kind))
	{
		return {};
	}
	FValues Values = MakeOfAction(Action.Kind, WorldBuilderFields::GetKeyOfMade(WorldBuilderOwnIds::Get(Trigger, Action)));
	const int32 Number = CountOfKind(Trigger, Action);
	for (FWorldBuilderEventValue& Value : Values)
	{
		Value.Name = NameWithNumber(Value.Name, Number);
		Value.NameInLine = NameWithNumber(Value.NameInLine, Number);
	}
	return Values;
}

TArray<FWorldBuilderEventValue> WorldBuilderEventValues::ListMade(const FWorldBuilderTrigger& Trigger)
{
	TArray<FWorldBuilderEventValue> Values;
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		for (const FWorldBuilderStatement& Statement : Trigger.GetStatements(List.Role, List.Part))
		{
			Values.Append(ListOfAction(Trigger, Statement));
		}
	}
	return Values;
}

TArray<FWorldBuilderEventValue> WorldBuilderEventValues::ListFor(const FWorldBuilderTrigger& Trigger, const EWorldBuilderStatementRole Role,
                                                                 const EWorldBuilderTriggerPart Part, const int32 Line)
{
	using namespace WorldBuilderEventValuesPrivate;
	TArray<FWorldBuilderEventValue> Values;
	if (Role == ERole::Event)
	{
		return Values;
	}
	Values = ListOf(Trigger);
	if (Role != ERole::Action)
	{
		return Values;
	}
	const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(Role, Part);
	for (int32 Index = 0; Index < FMath::Min(Line, Actions.Num()); ++Index)
	{
		const bool bIsForUnits = Actions[Index].Kind == EKind::RepeatForUnits;
		const bool bIsThere = bIsForUnits ? GetIsInLoop(Actions, Index, Line) : GetIsBefore(Actions, Index, Line);
		// In a loop inside another one it is the unit of the inner one.
		const bool bIsKnown = bIsForUnits && Find(Values, WorldBuilderFields::Picked, true);
		if (Actions[Index].bIsEnabled && bIsThere && not bIsKnown)
		{
			Values.Append(ListOfAction(Trigger, Actions[Index]));
		}
	}
	return Values;
}

bool WorldBuilderEventValues::GetFits(const EWorldBuilderField Field, const FWorldBuilderEventValue& Value)
{
	return WorldBuilderFields::GetIsValue(Field, Value.Key) && WorldBuilderFields::GetIsPlace(Field) == Value.bIsPlace;
}

bool WorldBuilderEventValues::GetGives(const EWorldBuilderStatementKind Event, const int32 Key, const bool bIsPlace)
{
	return WorldBuilderEventValuesPrivate::Find(List(Event), Key, bIsPlace) != nullptr;
}

FWorldBuilderEventValue WorldBuilderEventValues::Describe(const FWorldBuilderTrigger* const Trigger, const int32 Key, const bool bIsPlace)
{
	using namespace WorldBuilderEventValuesPrivate;
	const int32 Made = WorldBuilderFields::GetMadeOf(Key);
	if (Made != INDEX_NONE)
	{
		constexpr bool bIsEvent = false;
		const FWorldBuilderStatement* const Action = Trigger ? WorldBuilderOwnIds::Find(*Trigger, Made, bIsEvent) : nullptr;
		const FValues Values = Action ? ListOfAction(*Trigger, *Action) : MakeOfAction(EKind::CreateUnits, Key);
		return *Find(Values, Key, bIsPlace);
	}
	const FWorldBuilderStatement* const Giver = Trigger ? FindOnlyGiver(*Trigger, Key, bIsPlace) : nullptr;
	return Giver ? *Find(ListOfEvent(*Giver), Key, bIsPlace) : MakeGeneral(Key, bIsPlace);
}

int32 WorldBuilderEventValues::FindFirst(const FWorldBuilderTrigger& Trigger, const EWorldBuilderField Field)
{
	const TArray<FWorldBuilderEventValue> Values = ListOf(Trigger);
	const FWorldBuilderEventValue* const Found = Values.FindByPredicate([Field](const FWorldBuilderEventValue& Value)
	{
		return GetFits(Field, Value);
	});
	return Found ? Found->Key : INDEX_NONE;
}

TArray<int32> WorldBuilderEventValues::ListEventsWithout(const FWorldBuilderTrigger& Trigger, const int32 Key, const bool bIsPlace)
{
	TArray<int32> Events;
	// What an action has brought has nothing to do with the events.
	const bool bIsOfEvent = WorldBuilderFields::GetMadeOf(Key) == INDEX_NONE && Key != WorldBuilderFields::Picked;
	for (int32 Index = 0; bIsOfEvent && Index < Trigger.Events.Num(); ++Index)
	{
		if (Trigger.Events[Index].bIsEnabled && not GetGives(Trigger.Events[Index].Kind, Key, bIsPlace))
		{
			Events.Add(Index);
		}
	}
	return Events;
}

bool WorldBuilderEventValues::GetIsRunByOther(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger)
{
	return Algo::AnyOf(Mission.Triggers, [&Trigger](const FWorldBuilderTrigger& Other)
	{
		return Other.GetHasAction(EWorldBuilderStatementKind::RunTrigger, EWorldBuilderField::Trigger, Trigger.Id);
	});
}

bool WorldBuilderEventValues::GetCanBeUnknown(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger, const int32 Key,
                                              const bool bIsPlace, const FWorldBuilderStatement* const User)
{
	using namespace WorldBuilderEventValuesPrivate;
	if (Key == WorldBuilderFields::JustCreated && not bIsPlace)
	{
		return GetCanMissJustCreated(Trigger, User);
	}
	const int32 Made = WorldBuilderFields::GetMadeOf(Key);
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		const TArray<FWorldBuilderStatement>& Lines = Trigger.GetStatements(List.Role, List.Part);
		const int32 Action = Lines.IndexOfByPredicate([&Trigger, Made](const FWorldBuilderStatement& Each)
		{
			return Made != INDEX_NONE && WorldBuilderStatements::GetBringsUnits(Each.Kind) && WorldBuilderOwnIds::Get(Trigger, Each) == Made;
		});
		if (Action != INDEX_NONE)
		{
			const int32 Line = User ? Lines.IndexOfByPredicate([User](const FWorldBuilderStatement& Each) { return &Each == User; }) : INDEX_NONE;
			return GetCanBeSkipped(Lines, Action, Line == INDEX_NONE ? Lines.Num() : Line);
		}
	}
	if (Key == WorldBuilderFields::Picked)
	{
		// Every round has a unit, and no other line may name it.
		return false;
	}
	const int32 VariableId = WorldBuilderFields::GetVariableOf(Key);
	if (VariableId != INDEX_NONE)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Mission.Variables, VariableId);
		return Variable && (Variable->GetStartsEmpty() || GetIsEmptied(Mission, VariableId));
	}
	if (Key == WorldBuilderFields::Attacker)
	{
		// An action can destroy or weaken what no unit has attacked.
		return true;
	}
	return not ListEventsWithout(Trigger, Key, bIsPlace).IsEmpty() || GetIsRunByOther(Mission, Trigger);
}

void WorldBuilderEventValues::ForEachIn(const FWorldBuilderStatement& Statement,
                                        const TFunctionRef<void(int32 Key, bool bIsPlace)> Visitor)
{
	const auto GetIsValue = [](const EWorldBuilderField Field, const int32 Key)
	{
		return WorldBuilderFields::GetIsValue(Field, Key) || WorldBuilderFields::GetIsOfVariable(Field, Key);
	};
	WorldBuilderStatements::ForEachField(Statement, [&](const FWorldBuilderFieldInfo& Info)
	{
		const int32 Key = Statement.GetKey(Info.Field);
		if (GetIsValue(Info.Field, Key))
		{
			Visitor(Key, WorldBuilderFields::GetIsPlace(Info.Field));
		}
	});
	for (const int32 Id : WorldBuilderVariableTexts::ListIds(Statement.Text))
	{
		const int32 EventKey = WorldBuilderVariableTexts::GetEventKey(Id);
		constexpr bool bIsPlace = false;
		Visitor(EventKey != INDEX_NONE ? EventKey : WorldBuilderFields::GetKeyOfVariable(Id), bIsPlace);
	}
}

bool WorldBuilderEventValues::GetUses(const FWorldBuilderStatement& Statement, const int32 Key, const bool bIsPlace)
{
	bool bIsUsed = false;
	ForEachIn(Statement, [&bIsUsed, Key, bIsPlace](const int32 Named, const bool bNamesPlace)
	{
		bIsUsed |= Named == Key && bNamesPlace == bIsPlace;
	});
	WorldBuilderStatements::ForEachExtra(Statement, [&](const EWorldBuilderField Field)
	{
		const bool bIsKey = WorldBuilderFields::GetIsMapKey(Field) && Statement.GetKey(Field) == Key;
		bIsUsed |= bIsKey && WorldBuilderFields::GetIsPlace(Field) == bIsPlace;
	});
	return bIsUsed;
}

int32 WorldBuilderEventValues::CountUses(const FWorldBuilderTrigger& Trigger, const int32 Key, const bool bIsPlace)
{
	int32 Uses = 0;
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		for (const FWorldBuilderStatement& Statement : Trigger.GetStatements(List.Role, List.Part))
		{
			Uses += GetUses(Statement, Key, bIsPlace) ? 1 : 0;
		}
	}
	return Uses;
}

#undef LOCTEXT_NAMESPACE
