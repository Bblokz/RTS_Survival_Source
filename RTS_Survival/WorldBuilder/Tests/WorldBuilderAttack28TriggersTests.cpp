// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"

namespace WorldBuilderAttack28TriggersPrivate
{
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstRow = 0;
	constexpr int32 SecondRow = 1;
	constexpr int32 SingleItem = 1;
	constexpr int32 PairCount = 2;
	constexpr int32 Down = 1;
	constexpr bool bFinal = true;
	const FText EditLabel = FText::FromString(TEXT("Edit the selected field"));

	/** In-memory document and the mission commands and history used by the trigger screen. */
	struct FBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 28"), TEXT("Tester"), WorldBuilderLimits::SmallMapComponents);
		UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;

		explicit FBuilder(const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard = MakeShared<FWorldBuilderTriggerClipboard>())
		{
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Editor.Begin(*Document, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			Commands().UseClipboard(Clipboard, Document);
		}

		FWorldBuilderTriggerEditor& Commands() { return Editor.GetTriggers(); }

		bool ApplyHistory(const bool bUndo)
		{
			Editor.FinishEdit();
			const FWorldBuilderEdit* const Edit = bUndo ? History.Undo(*Document, Document->Terrain) : History.Redo(*Document, Document->Terrain);
			if (not Edit)
			{
				return false;
			}
			Editor.CheckSelection((bUndo ? Edit->MissionAfter : Edit->MissionBefore).GetPtrOrNull());
			return true;
		}
	};

	void SetLineKey(FWorldBuilderTriggerEditor& Commands, const EField Field, const int32 Key)
	{
		Commands.EditStatement(EditLabel, [Field, Key](FWorldBuilderStatement& Line) { Line.SetKey(Field, Key); });
	}

	bool AddMessage(FWorldBuilderTriggerEditor& Commands, const FString& Words)
	{
		if (not Commands.AddStatement(EKind::ShowMessage))
		{
			return false;
		}
		Commands.EditStatement(EditLabel, [&Words](FWorldBuilderStatement& Line) { Line.Text = Words; });
		return true;
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(FAutomationTestBase& Test, const FBuilder& Builder)
	{
		FText Error;
		TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Builder.Document->ToBytes(), Error);
		Test.TestTrue(FString::Printf(TEXT("The saved map opens (%s)"), *Error.ToString()), Opened.IsValid());
		return Opened;
	}

	bool CopyWholeTrigger(FBuilder& Builder, const int32 TriggerId)
	{
		Builder.Commands().SelectTrigger(TriggerId);
		return Builder.Commands().Copy();
	}

	TArray<int32> TriggerIds(const FWorldBuilderMission& Mission)
	{
		TArray<int32> Ids;
		for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			Ids.Add(Trigger.Id);
		}
		return Ids;
	}

	/** The amount is the current start value of a counter plus a fixed offset. */
	struct FGiftAmount
	{
		static constexpr int32 InitialCounter = 50;
		static constexpr int32 InitialOffset = 0;
		int32 Counter = InitialCounter;
		int32 Offset = InitialOffset;

		bool Matches(const FWorldBuilderMission& Mission) const
		{
			if (Mission.Variables.Num() != SingleItem || Mission.Triggers.Num() != SingleItem
			    || Mission.Triggers[FirstRow].Actions.Num() != SingleItem)
			{
				return false;
			}
			const FWorldBuilderVariable& Variable = Mission.Variables[FirstRow];
			const FWorldBuilderStatement& Action = Mission.Triggers[FirstRow].Actions[FirstRow];
			if (Action.Numbers.Num() != PairCount || Action.Numbers[FirstRow].Source.VariableId != Variable.Id)
			{
				return false;
			}
			const FWorldBuilderStatement Filled = WorldBuilderNumbers::Fill(Action, [&Variable](const FWorldBuilderStatement& Source)
			{
				return Source.Kind == EKind::NumberInVariable ? Variable.Start : Source.Value;
			});
			return Counter == Variable.Start && Offset == Action.Numbers[SecondRow].Source.Value && Filled.Amount == Counter + Offset;
		}
	};

	enum class EWalk : uint8
	{
		Undo,
		Redo,
		Counter,
		Offset
	};

	bool SetUpGift(FBuilder& Builder)
	{
		FWorldBuilderTriggerEditor& Commands = Builder.Commands();
		if (not Commands.AddVariable())
		{
			return false;
		}
		Commands.SetVariableStart(FGiftAmount::InitialCounter, bFinal);
		if (not (Commands.AddTrigger() && Commands.AddStatement(EKind::GiveResource) && Commands.AddStep(EField::Amount, EKind::NumberInVariable)
		         && Commands.AddStep(EField::Amount, EKind::FixedNumber)))
		{
			return false;
		}
		Commands.SetOperation(SecondRow, EWorldBuilderOperation::Plus);
		Commands.EditStatement(EditLabel, [](FWorldBuilderStatement& Step) { Step.Value = FGiftAmount::InitialOffset; });
		return true;
	}

	void EditGift(FBuilder& Builder, const FGiftAmount& After, const EWalk Move)
	{
		FWorldBuilderTriggerEditor& Commands = Builder.Commands();
		if (Move == EWalk::Counter)
		{
			Commands.SelectVariable(Builder.Document->Mission.Variables[FirstRow].Id);
			Commands.SetVariableStart(After.Counter, bFinal);
			return;
		}
		Commands.SelectTrigger(Builder.Document->Mission.Triggers[FirstRow].Id);
		Commands.SelectStatement({ERole::Action, FirstRow});
		Commands.SelectStep(SecondRow);
		Commands.EditStatement(EditLabel, [&After](FWorldBuilderStatement& Step) { Step.Value = After.Offset; });
	}

	bool ApplyWalkStep(FBuilder& Builder, TArray<FGiftAmount>& States, int32& Position, const EWalk Move)
	{
		if (Move == EWalk::Undo || Move == EWalk::Redo)
		{
			const bool bUndo = Move == EWalk::Undo;
			const int32 Next = Position + (bUndo ? -1 : 1);
			const bool bExpected = States.IsValidIndex(Next);
			Position = bExpected ? Next : Position;
			return Builder.ApplyHistory(bUndo) == bExpected;
		}
		FGiftAmount After = States[Position];
		int32& Field = Move == EWalk::Counter ? After.Counter : After.Offset;
		++Field;
		EditGift(Builder, After, Move);
		States.SetNum(++Position);
		States.Add(After);
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TriggersDeleteAfterUndoingMoveTest,
	"RTS.WorldBuilder.Attack28.TriggersDeleteAfterUndoingMove", WorldBuilderAttack28TriggersPrivate::Flags)

bool FWorldBuilderAttack28TriggersDeleteAfterUndoingMoveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TriggersPrivate;
	FBuilder Builder;
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	const FString Intro(TEXT("Hold this position"));
	const FString Alarm(TEXT("Enemy reinforcements have arrived"));
	if (not TestTrue(TEXT("The trigger has two distinct message actions"),
	                 Commands.AddTrigger() && AddMessage(Commands, Intro) && AddMessage(Commands, Alarm)))
	{
		return false;
	}
	Commands.SelectStatement({ERole::Action, FirstRow});
	if (not TestTrue(TEXT("The opening message can be moved down and the move undone"), Commands.MoveSelected(Down) && Builder.ApplyHistory(true)))
	{
		return false;
	}
	const FWorldBuilderTrigger* const Trigger = Commands.GetTrigger();
	if (not TestTrue(TEXT("Undo puts the opening message first again"), Trigger && Trigger->Actions.Num() == PairCount
	                 && Trigger->Actions[FirstRow].Text.Equals(Intro, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	const FWorldBuilderStatement* const Selected = Commands.GetLine();
	TestTrue(TEXT("Undo preserves the selected message or clears the selection"),
	         not Selected || Selected->Text.Equals(Intro, ESearchCase::CaseSensitive));
	if (Selected)
	{
		TestTrue(TEXT("Deleting the selected action removes the opening message"), Commands.DeleteSelected());
		TestTrue(TEXT("The unrelated reinforcement message survives Delete"),
		         Commands.GetTrigger()->Actions.ContainsByPredicate([&Alarm](const FWorldBuilderStatement& Line)
		         {
			         return Line.Text.Equals(Alarm, ESearchCase::CaseSensitive);
		         }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TriggersClipboardAfterDeletingCreatorTest,
	"RTS.WorldBuilder.Attack28.TriggersClipboardAfterDeletingCreator", WorldBuilderAttack28TriggersPrivate::Flags)

bool FWorldBuilderAttack28TriggersClipboardAfterDeletingCreatorTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TriggersPrivate;
	FBuilder Builder;
	FWorldBuilderUnitEntry& Squad = Builder.Catalog.Units.AddDefaulted_GetRef();
	Squad.Id = TEXT("attack28_squad");
	Squad.bIsForPlayer = true;
	Builder.Editor.PressPoint(FVector2D::ZeroVector);
	Builder.Editor.ReleasePoint();
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	if (not TestTrue(TEXT("The trigger creates units and then issues a stop order"),
	                 Commands.AddTrigger() && Commands.AddStatement(EKind::CreateUnits) && Commands.AddStatement(EKind::OrderStop)))
	{
		return false;
	}
	const FWorldBuilderTrigger& Trigger = *Commands.GetTrigger();
	const int32 CreatorId = WorldBuilderOwnIds::Get(Trigger, Trigger.Actions[FirstRow]);
	const int32 CreatorKey = WorldBuilderFields::GetKeyOfMade(CreatorId);
	SetLineKey(Commands, EField::Attackers, CreatorKey);
	if (not TestTrue(TEXT("The author can add another creation below the order"), Commands.AddStatement(EKind::CreateUnits)))
	{
		return false;
	}
	Commands.SelectStatement({ERole::Action, SecondRow});
	if (not TestTrue(TEXT("The copied order names the first creation"), Commands.GetLine()->TargetKey == CreatorKey && Commands.Copy()))
	{
		return false;
	}
	Commands.SelectStatement({ERole::Action, FirstRow});
	if (not TestTrue(TEXT("The first creation is deleted"), Commands.DeleteSelected()))
	{
		return false;
	}
	TestEqual(TEXT("The existing order loses its deleted target"), Commands.GetLine()->TargetKey, INDEX_NONE);
	Commands.SelectStatement({ERole::Action, SecondRow});
	if (not TestTrue(TEXT("The old order can be pasted after the remaining creation"), Commands.Paste()))
	{
		return false;
	}
	TestEqual(TEXT("The pasted order still has no target after its original creation was deleted"), Commands.GetLine()->TargetKey, INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TriggersRenamedImportedCounterTest,
	"RTS.WorldBuilder.Attack28.TriggersRenamedImportedCounter", WorldBuilderAttack28TriggersPrivate::Flags)

bool FWorldBuilderAttack28TriggersRenamedImportedCounterTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TriggersPrivate;
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FBuilder Source(Clipboard);
	FWorldBuilderTriggerEditor& From = Source.Commands();
	if (not TestTrue(TEXT("A trigger changes a counter on the source map"),
	                 From.AddVariable() && From.AddTrigger() && From.AddStatement(EKind::ChangeVariable)))
	{
		return false;
	}
	if (not TestTrue(TEXT("The trigger can be copied"), CopyWholeTrigger(Source, From.GetSelectedTrigger())))
	{
		return false;
	}
	FBuilder Destination(Clipboard);
	FWorldBuilderTriggerEditor& Here = Destination.Commands();
	if (not TestTrue(TEXT("The first pasted trigger brings over a counter"),
	                 Here.Paste() && Destination.Document->Mission.Variables.Num() == SingleItem))
	{
		return false;
	}
	const int32 CounterId = Destination.Document->Mission.Variables[FirstRow].Id;
	Here.SelectVariable(CounterId);
	Here.Rename(TEXT("Imported score"), bFinal);
	const bool bRenameReplayed = Destination.ApplyHistory(true) && Destination.ApplyHistory(false);
	TestTrue(TEXT("Undo and redo restore the local counter rename"),
	         bRenameReplayed && Destination.Document->Mission.Variables[FirstRow].Name.Equals(TEXT("Imported score"), ESearchCase::CaseSensitive));
	if (not TestTrue(TEXT("The same trigger can be pasted again from the clipboard"), Here.Paste()))
	{
		return false;
	}
	TestEqual(TEXT("The second paste still changes the same counter after its local rename"), Here.GetTrigger()->Actions[FirstRow].VariableId,
	          CounterId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TriggersFolderMoveKeepsOtherOrderTest,
	"RTS.WorldBuilder.Attack28.TriggersFolderMoveKeepsOtherOrder", WorldBuilderAttack28TriggersPrivate::Flags)

bool FWorldBuilderAttack28TriggersFolderMoveKeepsOtherOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TriggersPrivate;
	FBuilder Builder;
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	if (not TestTrue(TEXT("The map has a folder and its first trigger"), Commands.AddFolder() && Commands.AddTrigger()))
	{
		return false;
	}
	const int32 First = Commands.GetSelectedTrigger();
	const int32 Folder = Commands.GetTrigger()->FolderId;
	Commands.SelectNothing();
	if (not TestTrue(TEXT("An unfiled trigger comes after the first"), Commands.AddTrigger()))
	{
		return false;
	}
	const int32 Unfiled = Commands.GetSelectedTrigger();
	Commands.SelectFolder(Folder);
	if (not TestTrue(TEXT("A second trigger is added to the folder"), Commands.AddTrigger()))
	{
		return false;
	}
	const int32 Last = Commands.GetSelectedTrigger();
	Commands.SelectTrigger(First);
	if (not TestTrue(TEXT("The first trigger can move down in its folder"), Commands.MoveSelected(Down)))
	{
		return false;
	}
	const TArray<int32> KeyboardOrder = TriggerIds(Builder.Document->Mission);
	if (not TestTrue(TEXT("Undo restores the original order before trying the same move by dragging"), Builder.ApplyHistory(true)
	                 && TriggerIds(Builder.Document->Mission) == TArray<int32>{First, Unfiled, Last}
	                 && Commands.PlaceTrigger(First, Folder, INDEX_NONE)))
	{
		return false;
	}
	const TArray<int32> DragOrder = TriggerIds(Builder.Document->Mission);
	TestTrue(TEXT("Dragging the first trigger down keeps the relative order of the two stationary triggers"),
	         DragOrder == TArray<int32>{Unfiled, Last, First});
	TestTrue(TEXT("Moving the same trigger down by keyboard keeps the same execution order as dragging it down"), KeyboardOrder == DragOrder);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28TriggersCalculatedGiftHistoryTest,
	"RTS.WorldBuilder.Attack28.TriggersCalculatedGiftHistory", WorldBuilderAttack28TriggersPrivate::Flags)

namespace WorldBuilderAttack28TriggersPrivate
{
	bool CheckGiftHistory(FAutomationTestBase& Test, const int32 Seed)
	{
		FBuilder Builder;
		if (not Test.TestTrue(TEXT("A gift has a calculation with a counter and a fixed addend"), SetUpGift(Builder)))
		{
			return false;
		}
		Builder.History.Reset();
		const TArray<uint8> Before = Builder.Document->ToBytes();
		TArray<FGiftAmount> States = {FGiftAmount()};
		int32 Position = 0;
		constexpr int32 Steps = 36;
		constexpr int32 SaveEvery = 12;
		FRandomStream Random(Seed);
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const EWalk Move = static_cast<EWalk>(Random.RandRange(static_cast<int32>(EWalk::Undo), static_cast<int32>(EWalk::Offset)));
			const FString StepLabel = FString::Printf(TEXT("After step %d using seed %d"), Step, Seed);
			if (not Test.TestTrue(StepLabel + TEXT(", history accepts exactly the modeled steps"), ApplyWalkStep(Builder, States, Position, Move))
			    || not Test.TestTrue(StepLabel + TEXT(", the counter and gift agree with the model"),
			                         States[Position].Matches(Builder.Document->Mission)))
			{
				return false;
			}
			if (Step % SaveEvery == 0)
			{
				const TSharedPtr<FWorldBuilderDocument> Opened = Reopen(Test, Builder);
				Test.TestTrue(StepLabel + TEXT(", the reopened map gives the same amount"), Opened && States[Position].Matches(Opened->Mission));
			}
		}
		while (Builder.ApplyHistory(true))
		{
			--Position;
		}
		Test.TestEqual(TEXT("Undo returns to the start of the modeled history"), Position, 0);
		return Test.TestTrue(TEXT("Undoing all formula and counter edits restores the original map bytes"), Builder.Document->ToBytes() == Before);
	}
}

bool FWorldBuilderAttack28TriggersCalculatedGiftHistoryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28TriggersPrivate;
	constexpr int32 Seeds[] = {280407, 281119};
	bool bPassed = true;
	for (const int32 Seed : Seeds)
	{
		bPassed &= CheckGiftHistory(*this, Seed);
	}
	return bPassed;
}

#endif
