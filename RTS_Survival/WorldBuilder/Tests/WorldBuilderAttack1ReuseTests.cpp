// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 1: what a copied line or trigger names after things were deleted, their numbers were used again, or the copy went
// to another map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerClipboard.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack1ReusePrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using EHolds = EWorldBuilderVariableType;

	constexpr int32 PointsId = 1;
	constexpr int32 FirstMaker = 1;
	const FName OldUnit(TEXT("test_unit"));
	const FName NewUnit(TEXT("test_enemy"));

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		for (const FName Id : {OldUnit, NewUnit})
		{
			FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
			Unit.Id = Id;
			Unit.bIsForPlayer = Id == OldUnit;
		}
		return *Catalog;
	}

	/** @return A mission with one region and a variable for numbers. */
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		FWorldBuilderPoint& Region = Map->Mission.Points.AddDefaulted_GetRef();
		Region.Key = Map->TakeKey();
		Region.Name = TEXT("Mill");
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(WorldBuilderMissionLimits::NewRegionCm, WorldBuilderMissionLimits::NewRegionCm);
		Map->Mission.Variables = {{PointsId, TEXT("Points"), EHolds::Number, 3}};
		return Map;
	}

	/** A builder on a map, as the trigger screen has it. */
	struct FAttackBuilder
	{
		FAttackBuilder(const TSharedRef<FWorldBuilderDocument>& InMap, const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard)
			: Map(InMap)
			, Catalog(MakeCatalog())
		{
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			Editor.GetTriggers().UseClipboard(Clipboard, Map);
		}

		FWorldBuilderTriggerEditor& Commands() { return Editor.GetTriggers(); }

		void CopyAction(const int32 Trigger, const int32 Line)
		{
			Commands().SelectTrigger(Trigger);
			Commands().SelectStatement({ERole::Action, Line});
			Commands().Copy();
		}

		TSharedRef<FWorldBuilderDocument> Map;
		const UWorldBuilderCatalog& Catalog;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	/** @return A gift of which the size is a calculated number with one step. */
	FWorldBuilderStatement MakeGift(const FWorldBuilderStatement& Source)
	{
		FWorldBuilderStatement Gift = WorldBuilderStatements::Make(EKind::GiveResource);
		WorldBuilderNumbers::Add(Gift, EField::Amount, {EField::Amount, EWorldBuilderOperation::Plus, Source});
		return Gift;
	}

	FWorldBuilderStatement MakeRunsOf(const int32 Trigger)
	{
		FWorldBuilderStatement Source = WorldBuilderStatements::Make(EKind::NumberOfRuns);
		Source.TriggerId = Trigger;
		return Source;
	}

	/** @return The source of the first step of the last action, or an empty statement when there is none. */
	FWorldBuilderStatement GetLastSource(const FWorldBuilderTrigger* const Trigger)
	{
		const bool bHasStep = Trigger && not Trigger->Actions.IsEmpty() && not Trigger->Actions.Last().Numbers.IsEmpty();
		return bHasStep ? Trigger->Actions.Last().Numbers[0].Source : FWorldBuilderStatement();
	}

	FWorldBuilderStatement MakeUnits(const FName Unit, const int32 RegionKey, const int32 OwnId)
	{
		FWorldBuilderStatement Units = WorldBuilderStatements::Make(EKind::CreateUnits);
		Units.UnitId = Unit;
		Units.PointKey = RegionKey;
		Units.EventId = OwnId;
		return Units;
	}

	/** @return A trigger that creates units and sends exactly those to the region. */
	FWorldBuilderTrigger MakeAmbush(const int32 Id, const int32 RegionKey)
	{
		FWorldBuilderStatement Order = WorldBuilderStatements::Make(EKind::OrderAttack);
		Order.PointKey = RegionKey;
		Order.TargetKey = WorldBuilderFields::GetKeyOfMade(FirstMaker);
		return WorldBuilderTriggerTestParts::MakeTrigger(Id, {WorldBuilderStatements::Make(EKind::MatchStarts)},
		                                                 {MakeUnits(OldUnit, RegionKey, FirstMaker), Order});
	}
}

/** @brief Two lines about one variable must still be about one variable after a paste on a map that has the name for something else. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1SameNameTest, "RTS.WorldBuilder.Attack1.PasteSameNameOtherType",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1SameNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	using namespace WorldBuilderTriggerTestParts;
	const TSharedRef<FWorldBuilderDocument> From = MakeMap();
	const TArray<FWorldBuilderStatement> Copied = {MakeStatement(EKind::SetVariable, PointsId), MakeStatement(EKind::ChangeVariable, PointsId)};
	const auto PasteOn = [&](const TSharedRef<FWorldBuilderDocument>& To, TArray<FWorldBuilderStatement>& OutLines)
	{
		FWorldBuilderTriggerClipboard Clipboard;
		Clipboard.EnterMap(From);
		Clipboard.Take(Copied, From->Mission, INDEX_NONE);
		Clipboard.EnterMap(To);
		OutLines = Clipboard.GetLines();
		return Clipboard.FitVariables(To->Mission.Variables, OutLines);
	};
	TArray<FWorldBuilderStatement> Lines;
	const TSharedRef<FWorldBuilderDocument> Plain = MakeMap();
	Plain->Mission.Variables.Reset();
	TestEqual(TEXT("On a map without variables both lines need one new variable"), PasteOn(Plain, Lines).Num(), 1);

	const TSharedRef<FWorldBuilderDocument> To = MakeMap();
	To->Mission.Variables = {{PointsId, TEXT("Points"), EHolds::YesNo, 0}};
	const TArray<FWorldBuilderVariable> Added = PasteOn(To, Lines);
	TestEqual(TEXT("\"Set Points\" and \"Add to Points\" need one new variable on a map where Points is a yes/no variable"), Added.Num(), 1);
	if (TestEqual(TEXT("Both lines are still there"), Lines.Num(), Copied.Num()))
	{
		TestEqual(FString::Printf(TEXT("Both pasted lines are about the same variable; now the first is about %d and the second about %d"),
		                          Lines[0].VariableId, Lines[1].VariableId), Lines[1].VariableId, Lines[0].VariableId);
	}
	return true;
}

/** @brief A calculated number in a copied line may not begin to read a new variable that got the number of the deleted one. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OldVariableTest, "RTS.WorldBuilder.Attack1.CopyNumberOfDeletedVariable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OldVariableTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	using namespace WorldBuilderTriggerTestParts;
	FAttackBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	Builder.Map->Mission.Triggers = {MakeTrigger(1, {}, {MakeGift(MakeStatement(EKind::NumberInVariable, PointsId))})};
	Builder.CopyAction(1, 0);
	Commands.SelectTrigger(1);
	Commands.Paste();
	TestEqual(TEXT("While the variable is there a pasted number still reads it"), GetLastSource(Commands.GetTrigger()).VariableId, PointsId);

	Commands.SelectVariable(PointsId);
	Commands.DeleteSelected();
	const TArray<FWorldBuilderVariable>& Variables = Builder.Map->Mission.Variables;
	TestEqual(TEXT("The variable is deleted"), Variables.Num(), 0);
	Commands.AddVariable();
	if (Variables.Num() != 1 || Variables[0].Id != PointsId)
	{
		// Nothing to confuse when numbers are not used again.
		return true;
	}
	Commands.SelectTrigger(1);
	TestTrue(TEXT("The line can still be pasted"), Commands.Paste());
	TestEqual(FString::Printf(TEXT("The pasted number read \"Points\", which is deleted, so it must be empty and not read the new variable \"%s\""),
	                          *Variables[0].Name), GetLastSource(Commands.GetTrigger()).VariableId, static_cast<int32>(INDEX_NONE));
	return true;
}

/** @brief The same for "Runs of a trigger" and a new trigger with the number of the deleted one. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OldTriggerTest, "RTS.WorldBuilder.Attack1.CopyNumberOfDeletedTrigger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OldTriggerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	using namespace WorldBuilderTriggerTestParts;
	constexpr int32 Counted = 2;
	FAttackBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	Builder.Map->Mission.Triggers = {MakeTrigger(1, {}, {MakeGift(MakeRunsOf(Counted))}), MakeTrigger(Counted, {}, {})};
	Builder.CopyAction(1, 0);
	Commands.SelectTrigger(Counted);
	Commands.DeleteSelected();
	TestEqual(TEXT("The counted trigger is deleted"), Builder.Map->Mission.Triggers.Num(), 1);
	Commands.AddTrigger();
	if (Commands.GetSelectedTrigger() != Counted)
	{
		// Nothing to confuse when numbers are not used again.
		return true;
	}
	Commands.SelectTrigger(1);
	TestTrue(TEXT("The line can still be pasted"), Commands.Paste());
	TestEqual(TEXT("The pasted number counted the runs of a deleted trigger, so it must be empty and not count those of the new trigger"),
	          GetLastSource(Commands.GetTrigger()).TriggerId, static_cast<int32>(INDEX_NONE));
	return true;
}

/** @brief A duplicate of a trigger that counts its own runs must count the runs of the duplicate. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1DuplicateRunsTest, "RTS.WorldBuilder.Attack1.DuplicateCountsItself",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1DuplicateRunsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	using namespace WorldBuilderTriggerTestParts;
	FAttackBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	Builder.Map->Mission.Triggers = {MakeTrigger(1, {}, {MakeStatement(EKind::TurnTriggerOff, 1), MakeGift(MakeRunsOf(1))})};
	Commands.SelectTrigger(1);
	TestTrue(TEXT("The trigger is duplicated"), Commands.Duplicate());
	const FWorldBuilderTrigger* const Copy = Commands.GetTrigger();
	if (not Copy || Copy->Id == 1 || Copy->Actions.IsEmpty())
	{
		AddError(TEXT("The duplicate is not the chosen trigger, so this test cannot look at it"));
		return false;
	}
	TestEqual(TEXT("\"Turn off this trigger\" means the duplicate"), Copy->Actions[0].TriggerId, Copy->Id);
	TestEqual(TEXT("\"Runs of this trigger\" in a number means the duplicate too, not the original"), GetLastSource(Copy).TriggerId, Copy->Id);
	return true;
}

/** @brief The same on another map, where the old number belongs to a trigger that has nothing to do with it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OtherMapRunsTest, "RTS.WorldBuilder.Attack1.PasteOnOtherMapCountsItself",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OtherMapRunsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	using namespace WorldBuilderTriggerTestParts;
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FAttackBuilder From(MakeMap(), Clipboard);
	From.Map->Mission.Triggers = {MakeTrigger(1, {}, {MakeGift(MakeRunsOf(1))})};
	From.Commands().SelectTrigger(1);
	TestTrue(TEXT("The trigger is copied"), From.Commands().Copy());

	FAttackBuilder To(MakeMap(), Clipboard);
	To.Map->Mission.Triggers = {MakeTrigger(1, {}, {})};
	TestTrue(TEXT("It is pasted on the other map"), To.Commands().Paste());
	const FWorldBuilderTrigger* const Pasted = To.Commands().GetTrigger();
	if (not Pasted || Pasted->Id == 1)
	{
		AddError(TEXT("The pasted trigger is not the chosen one, so this test cannot look at it"));
		return false;
	}
	TestEqual(TEXT("\"Runs of this trigger\" means the pasted trigger, not the trigger of the other map with its old number"),
	          GetLastSource(Pasted).TriggerId, Pasted->Id);
	return true;
}

/** @brief An order for the units of a deleted action may not go to the units of a later action. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OldMakerTest, "RTS.WorldBuilder.Attack1.PasteOrderAfterItsUnitsAreGone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OldMakerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	FAttackBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	const int32 RegionKey = Builder.Map->Mission.Points[0].Key;
	Builder.Map->Mission.Triggers = {MakeAmbush(1, RegionKey)};
	Builder.CopyAction(1, 1);
	Commands.SelectStatement({ERole::Action, 0});
	Commands.DeleteSelected();
	const FWorldBuilderTrigger* Trigger = Commands.GetTrigger();
	if (not Trigger || Trigger->Actions.Num() != 1)
	{
		AddError(TEXT("Deleting the action that creates units did not leave exactly the order"));
		return false;
	}
	TestEqual(TEXT("The order itself is empty once its units are gone"), Trigger->Actions[0].TargetKey, static_cast<int32>(INDEX_NONE));

	Commands.EditTrigger(FText::GetEmpty(), [RegionKey](FWorldBuilderTrigger& Changed)
	{
		Changed.Actions.Insert(MakeUnits(NewUnit, RegionKey, INDEX_NONE), 0);
	});
	Commands.SelectStatement({ERole::Action, 1});
	TestTrue(TEXT("The order can be pasted"), Commands.Paste());
	Trigger = Commands.GetTrigger();
	const FWorldBuilderStatement Pasted = Trigger ? Trigger->Actions.Last() : FWorldBuilderStatement();
	TestEqual(TEXT("The pasted order was for units that are gone, so it must be empty and not order the other units that came later"),
	          Pasted.TargetKey, static_cast<int32>(INDEX_NONE));
	return true;
}

/** @brief A new trigger with the number of a deleted one is not the trigger that the lines were copied from. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OldHomeTest, "RTS.WorldBuilder.Attack1.PasteOrderIntoTriggerWithOldNumber",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OldHomeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1ReusePrivate;
	FAttackBuilder Builder(MakeMap(), MakeShared<FWorldBuilderTriggerClipboard>());
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	const int32 RegionKey = Builder.Map->Mission.Points[0].Key;
	Builder.Map->Mission.Triggers = {MakeAmbush(1, RegionKey)};
	Builder.CopyAction(1, 1);
	Commands.SelectTrigger(1);
	Commands.DeleteSelected();
	TestEqual(TEXT("The trigger is deleted"), Builder.Map->Mission.Triggers.Num(), 0);
	Commands.AddTrigger();
	if (Commands.GetSelectedTrigger() != 1)
	{
		// Nothing to confuse when numbers are not used again.
		return true;
	}
	Commands.EditTrigger(FText::GetEmpty(), [RegionKey](FWorldBuilderTrigger& Changed)
	{
		Changed.Actions = {MakeUnits(NewUnit, RegionKey, INDEX_NONE)};
	});
	TestTrue(TEXT("The order can be pasted"), Commands.Paste());
	const FWorldBuilderTrigger* const Trigger = Commands.GetTrigger();
	const FWorldBuilderStatement Pasted = Trigger && not Trigger->Actions.IsEmpty() ? Trigger->Actions.Last() : FWorldBuilderStatement();
	TestTrue(TEXT("The order was pasted at the end"), Pasted.Kind == EKind::OrderAttack);
	TestEqual(TEXT("The order was for units of a deleted trigger, so it must be empty and not order the units of the new trigger"),
	          Pasted.TargetKey, static_cast<int32>(INDEX_NONE));
	return true;
}

#endif
