// Copyright (C) Bas Blokzijl - All rights reserved.

// Dragging in the list of the trigger screen: the commands behind it, and which place belongs to the cursor.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTriggerDrag.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderTriggerDragTestsPrivate
{
	namespace Drag = WorldBuilderTriggerDrag;

	constexpr int32 NoId = INDEX_NONE;
	constexpr int32 FullFolder = 1;
	constexpr int32 OtherFolder = 2;
	constexpr int32 EmptyFolder = 3;
	constexpr int32 Gone = 77;

	/**
	 * @brief An editor of a map with seven triggers, three folders and three variables. In FullFolder are the triggers 2, 4 and 7,
	 * in OtherFolder is 5, and 1, 3 and 6 are in no folder.
	 */
	struct FDragMap
	{
		FDragMap()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			for (const int32 Folder : {NoId, FullFolder, NoId, FullFolder, OtherFolder, NoId, FullFolder})
			{
				const int32 Id = Map->Mission.Triggers.Num() + 1;
				Map->Mission.Triggers.Add_GetRef(WorldBuilderTriggerTestParts::MakeTrigger(Id, {}, {})).FolderId = Folder;
			}
			for (const int32 Id : {FullFolder, OtherFolder, EmptyFolder})
			{
				Map->Mission.TriggerFolders.Add({Id, FString::Printf(TEXT("Folder %d"), Id)});
				Map->Mission.Variables.Add({Id, FString::Printf(TEXT("Variable %d"), Id)});
			}
			Before = Map->Mission;
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		FWorldBuilderTriggerEditor& Commands() { return Editor.GetTriggers(); }
		const FWorldBuilderMission& Mission() const { return Map->Mission; }
		bool Drop(const Drag::FItem& Item, const Drag::FTarget& Target) { return Drag::Drop(Commands(), Mission(), Item, Target); }

		/** @return Whether one step of undo brings back the map from before the test, and the only one there was. */
		bool GetIsOneStep()
		{
			const bool bIsOne = History.GetUndoCount() == 1;
			History.Undo(*Map, Map->Terrain);
			return bIsOne && Mission() == Before;
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderMission Before;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	template <typename ItemType>
	TArray<int32> ListIds(const TArray<ItemType>& Items)
	{
		TArray<int32> Ids;
		for (const ItemType& Item : Items)
		{
			Ids.Add(Item.Id);
		}
		return Ids;
	}

	TArray<int32> ListFolder(const FWorldBuilderMission& Mission, const int32 FolderId)
	{
		return ListIds(Mission.Triggers.FilterByPredicate([FolderId](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.FolderId == FolderId;
		}));
	}

	/** @return Whether all triggers but the moved one are in the same order and folders as before. */
	bool GetAreOthersSame(const FDragMap& Test, const int32 Moved)
	{
		const auto ListOthers = [Moved](const FWorldBuilderMission& Mission)
		{
			return Mission.Triggers.FilterByPredicate([Moved](const FWorldBuilderTrigger& Trigger) { return Trigger.Id != Moved; });
		};
		return ListOthers(Test.Mission()) == ListOthers(Test.Before);
	}

	constexpr float RowHeight = 30.f;
	constexpr float GapHeight = 12.f;

	/** Rows like those that the screen makes. */
	struct FRowList
	{
		void Add(const Drag::EKind Kind, const int32 Id, const int32 FolderId = NoId, const float Height = RowHeight)
		{
			const float Top = Rows.IsEmpty() ? 0.f : Rows.Last().GetBottom();
			Rows.Add({{Kind, Id}, FolderId, Top, Height});
		}

		TArray<Drag::FRow> Rows;
	};

	/**
	 * @return From the top: a note, FullFolder (30) with the triggers 2 (60) and 4 (90), OtherFolder (120), the triggers 1 (150)
	 * and 3 (180), a gap (210), a heading (222) and the variables 1 (252) and 2 (282), which end at 312.
	 */
	TArray<Drag::FRow> MakeRows()
	{
		FRowList List;
		List.Add(Drag::EKind::Other, NoId);
		List.Add(Drag::EKind::Folder, FullFolder);
		List.Add(Drag::EKind::Trigger, 2, FullFolder);
		List.Add(Drag::EKind::Trigger, 4, FullFolder);
		List.Add(Drag::EKind::Folder, OtherFolder);
		List.Add(Drag::EKind::Trigger, 1);
		List.Add(Drag::EKind::Trigger, 3);
		List.Add(Drag::EKind::Other, NoId, NoId, GapHeight);
		List.Add(Drag::EKind::Other, NoId);
		List.Add(Drag::EKind::Variable, 1);
		List.Add(Drag::EKind::Variable, 2);
		return List.Rows;
	}

	/** @return Whether the target is this one, marked by a line at this height. */
	bool GetIsLine(const Drag::FTarget& Target, const Drag::EPlace Place, const int32 Id, const int32 FolderId, const float MarkTop)
	{
		return Target.Place == Place && Target.Id == Id && Target.FolderId == FolderId && Target.MarkTop == MarkTop
			&& Target.MarkHeight == 0.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragOrderTest, "RTS.WorldBuilder.TriggerDrag.Order",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	FDragMap Up;
	TestTrue(TEXT("Up"), Up.Commands().PlaceTrigger(7, FullFolder, 2)
	         && ListFolder(Up.Mission(), FullFolder) == TArray<int32>({7, 2, 4}));
	TestTrue(TEXT("The others stay after a move up"), GetAreOthersSame(Up, 7));
	TestTrue(TEXT("The moved one is chosen"), Up.Commands().GetFocus() == EWorldBuilderTriggerFocus::Trigger
	         && Up.Commands().GetSelectedTrigger() == 7);
	TestTrue(TEXT("Up is one step of undo"), Up.GetIsOneStep());
	FDragMap Down;
	TestTrue(TEXT("Down"), Down.Commands().PlaceTrigger(2, FullFolder, 7)
	         && ListFolder(Down.Mission(), FullFolder) == TArray<int32>({4, 2, 7}));
	TestTrue(TEXT("The others stay after a move down"), GetAreOthersSame(Down, 2));
	TestTrue(TEXT("Down is one step of undo"), Down.GetIsOneStep());
	FDragMap End;
	TestTrue(TEXT("To the end"), End.Commands().PlaceTrigger(1, NoId, NoId) && ListFolder(End.Mission(), NoId) == TArray<int32>({3, 6, 1}));
	TestTrue(TEXT("The others stay after a move to the end"), GetAreOthersSame(End, 1));
	TestTrue(TEXT("The end is one step of undo"), End.GetIsOneStep());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragFolderTest, "RTS.WorldBuilder.TriggerDrag.IntoFolders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragFolderTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	FDragMap Into;
	TestTrue(TEXT("Into a folder, at its end"), Into.Commands().PlaceTrigger(1, FullFolder, NoId)
	         && ListFolder(Into.Mission(), FullFolder) == TArray<int32>({2, 4, 7, 1})
	         && ListFolder(Into.Mission(), NoId) == TArray<int32>({3, 6}));
	TestTrue(TEXT("The others stay after a move into a folder"), GetAreOthersSame(Into, 1));
	TestTrue(TEXT("Into a folder is one step of undo"), Into.GetIsOneStep());
	FDragMap Between;
	TestTrue(TEXT("Between two of a folder"), Between.Commands().PlaceTrigger(6, FullFolder, 4)
	         && ListFolder(Between.Mission(), FullFolder) == TArray<int32>({2, 6, 4, 7}) && GetAreOthersSame(Between, 6));
	FDragMap First;
	TestTrue(TEXT("Into an empty folder"), First.Commands().PlaceTrigger(3, EmptyFolder, NoId)
	         && ListFolder(First.Mission(), EmptyFolder) == TArray<int32>({3}) && GetAreOthersSame(First, 3));
	TestTrue(TEXT("Into an empty folder is one step of undo"), First.GetIsOneStep());
	FDragMap Out;
	TestTrue(TEXT("Out of a folder, to the top"), Out.Commands().PlaceTrigger(4, NoId, 1)
	         && ListFolder(Out.Mission(), NoId) == TArray<int32>({4, 1, 3, 6})
	         && ListFolder(Out.Mission(), FullFolder) == TArray<int32>({2, 7}));
	TestTrue(TEXT("The others stay after a move out of a folder"), GetAreOthersSame(Out, 4));
	TestTrue(TEXT("Out of a folder is one step of undo"), Out.GetIsOneStep());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragNothingTest, "RTS.WorldBuilder.TriggerDrag.NoChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragNothingTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	FDragMap Test;
	FWorldBuilderTriggerEditor& Commands = Test.Commands();
	Commands.SelectTrigger(5);
	// There are triggers of other folders between these two.
	TestFalse(TEXT("Already in front of it"), Commands.PlaceTrigger(2, FullFolder, 4));
	TestFalse(TEXT("Already the last of its folder"), Commands.PlaceTrigger(7, FullFolder, NoId));
	TestFalse(TEXT("Already the only one of its folder"), Commands.PlaceTrigger(5, OtherFolder, NoId));
	TestFalse(TEXT("In front of itself"), Commands.PlaceTrigger(2, FullFolder, 2));
	TestFalse(TEXT("In front of one of another folder"), Commands.PlaceTrigger(1, FullFolder, 5));
	TestFalse(TEXT("An unknown trigger"), Commands.PlaceTrigger(Gone, FullFolder, NoId));
	TestFalse(TEXT("No trigger"), Commands.PlaceTrigger(NoId, NoId, NoId));
	TestFalse(TEXT("An unknown folder"), Commands.PlaceTrigger(1, Gone, NoId));
	TestFalse(TEXT("In front of an unknown trigger"), Commands.PlaceTrigger(1, FullFolder, Gone));
	TestFalse(TEXT("A folder in front of itself"), Commands.PlaceFolder(FullFolder, FullFolder));
	TestFalse(TEXT("A folder that is there already"), Commands.PlaceFolder(FullFolder, OtherFolder));
	TestFalse(TEXT("The last folder to the end"), Commands.PlaceFolder(EmptyFolder, NoId));
	TestFalse(TEXT("An unknown folder to the end"), Commands.PlaceFolder(Gone, NoId));
	TestFalse(TEXT("A folder in front of an unknown one"), Commands.PlaceFolder(FullFolder, Gone));
	TestFalse(TEXT("A variable that is there already"), Commands.PlaceVariable(1, 2));
	TestFalse(TEXT("The last variable to the end"), Commands.PlaceVariable(3, NoId));
	TestFalse(TEXT("An unknown variable"), Commands.PlaceVariable(Gone, NoId));
	TestFalse(TEXT("A variable in front of an unknown one"), Commands.PlaceVariable(1, Gone));
	TestTrue(TEXT("Nothing changed and nothing can be undone"), Test.Mission() == Test.Before && not Test.History.GetCanUndo());
	TestEqual(TEXT("The chosen trigger stays chosen"), Commands.GetSelectedTrigger(), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragOtherListsTest, "RTS.WorldBuilder.TriggerDrag.FoldersAndVariables",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragOtherListsTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	FDragMap Folders;
	TestTrue(TEXT("A folder up"), Folders.Commands().PlaceFolder(EmptyFolder, FullFolder)
	         && ListIds(Folders.Mission().TriggerFolders) == TArray<int32>({EmptyFolder, FullFolder, OtherFolder}));
	TestTrue(TEXT("The folder is chosen"), Folders.Commands().GetFocus() == EWorldBuilderTriggerFocus::Folder
	         && Folders.Commands().GetSelectedFolder() == EmptyFolder);
	TestTrue(TEXT("The triggers stay in their folders"), Folders.Mission().Triggers == Folders.Before.Triggers);
	TestTrue(TEXT("A folder up is one step of undo"), Folders.GetIsOneStep());
	FDragMap Down;
	TestTrue(TEXT("A folder down"), Down.Commands().PlaceFolder(FullFolder, EmptyFolder)
	         && ListIds(Down.Mission().TriggerFolders) == TArray<int32>({OtherFolder, FullFolder, EmptyFolder}));
	TestTrue(TEXT("A folder to the end"), Down.Commands().PlaceFolder(OtherFolder, NoId)
	         && ListIds(Down.Mission().TriggerFolders) == TArray<int32>({FullFolder, EmptyFolder, OtherFolder}));
	FDragMap Variables;
	TestTrue(TEXT("A variable to the end"), Variables.Commands().PlaceVariable(1, NoId)
	         && ListIds(Variables.Mission().Variables) == TArray<int32>({2, 3, 1}));
	const FWorldBuilderVariable* const Chosen = Variables.Commands().GetVariable();
	TestTrue(TEXT("The variable is chosen"), Chosen && Chosen->Id == 1);
	TestTrue(TEXT("A variable to the end is one step of undo"), Variables.GetIsOneStep());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragDropTest, "RTS.WorldBuilder.TriggerDrag.Drops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragDropTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	using Drag::EKind;
	using Drag::EPlace;
	FDragMap Behind;
	// Also with a search that hides trigger 4: the folder of the line counts, and what follows it in the map.
	TestTrue(TEXT("Behind a trigger"), Behind.Drop({EKind::Trigger, 1}, {EPlace::Behind, 2})
	         && ListFolder(Behind.Mission(), FullFolder) == TArray<int32>({2, 1, 4, 7}));
	FDragMap Last;
	TestTrue(TEXT("Behind the last trigger of a folder"), Last.Drop({EKind::Trigger, 1}, {EPlace::Behind, 7})
	         && ListFolder(Last.Mission(), FullFolder) == TArray<int32>({2, 4, 7, 1}));
	FDragMap Before;
	TestTrue(TEXT("Before a trigger"), Before.Drop({EKind::Trigger, 5}, {EPlace::Before, 3})
	         && ListFolder(Before.Mission(), NoId) == TArray<int32>({1, 5, 3, 6}));
	FDragMap End;
	TestTrue(TEXT("Into a folder"), End.Drop({EKind::Trigger, 1}, {EPlace::End, NoId, OtherFolder})
	         && ListFolder(End.Mission(), OtherFolder) == TArray<int32>({5, 1}));
	FDragMap Lists;
	TestTrue(TEXT("Behind a folder"), Lists.Drop({EKind::Folder, FullFolder}, {EPlace::Behind, OtherFolder})
	         && ListIds(Lists.Mission().TriggerFolders) == TArray<int32>({OtherFolder, FullFolder, EmptyFolder}));
	TestTrue(TEXT("Before a variable"), Lists.Drop({EKind::Variable, 3}, {EPlace::Before, 1})
	         && ListIds(Lists.Mission().Variables) == TArray<int32>({3, 1, 2}));
	FDragMap Nothing;
	TestFalse(TEXT("Behind itself"), Nothing.Drop({EKind::Trigger, 4}, {EPlace::Behind, 4}));
	TestFalse(TEXT("Before itself"), Nothing.Drop({EKind::Trigger, 4}, {EPlace::Before, 4}));
	TestFalse(TEXT("Behind the one before it"), Nothing.Drop({EKind::Trigger, 4}, {EPlace::Behind, 2}));
	TestFalse(TEXT("Behind a trigger that is gone"), Nothing.Drop({EKind::Trigger, 4}, {EPlace::Behind, Gone}));
	TestFalse(TEXT("A folder behind itself"), Nothing.Drop({EKind::Folder, FullFolder}, {EPlace::Behind, FullFolder}));
	TestFalse(TEXT("Nowhere"), Nothing.Drop({EKind::Trigger, 4}, {}));
	TestFalse(TEXT("Nothing"), Nothing.Drop({}, {EPlace::Behind, 2}));
	TestFalse(TEXT("None of these can be undone"), Nothing.History.GetCanUndo());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragTargetTest, "RTS.WorldBuilder.TriggerDrag.Targets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragTargetTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	using Drag::EKind;
	using Drag::EPlace;
	const TArray<Drag::FRow> Rows = MakeRows();
	const auto Find = [&Rows](const EKind Kind, const float Place) { return Drag::FindTarget(Rows, Kind, Place); };
	TestTrue(TEXT("The upper half of a trigger"), GetIsLine(Find(EKind::Trigger, 160.f), EPlace::Before, 1, NoId, 150.f));
	TestTrue(TEXT("The lower half of a trigger"), GetIsLine(Find(EKind::Trigger, 170.f), EPlace::Behind, 1, NoId, 180.f));
	TestTrue(TEXT("The upper half in a folder"), GetIsLine(Find(EKind::Trigger, 65.f), EPlace::Before, 2, FullFolder, 60.f));
	TestTrue(TEXT("The lower half in a folder"), GetIsLine(Find(EKind::Trigger, 115.f), EPlace::Behind, 4, FullFolder, 120.f));
	const Drag::FTarget Into = Find(EKind::Trigger, 130.f);
	TestTrue(TEXT("The line of a folder"), Into.Place == EPlace::End && Into.FolderId == OtherFolder && Into.MarkTop == 120.f
	         && Into.MarkHeight == RowHeight);
	// The gap, the heading, a variable and the empty space.
	for (const float Below : {215.f, 240.f, 260.f, 900.f})
	{
		TestTrue(FString::Printf(TEXT("Below the triggers: %.0f"), Below),
		         GetIsLine(Find(EKind::Trigger, Below), EPlace::End, NoId, NoId, 210.f));
	}
	for (const float Above : {-5.f, 10.f})
	{
		TestTrue(FString::Printf(TEXT("Above the triggers: %.0f"), Above), Find(EKind::Trigger, Above).Place == EPlace::None
		         && Find(EKind::Folder, Above).Place == EPlace::None && Find(EKind::Variable, Above).Place == EPlace::None);
	}

	TestTrue(TEXT("The upper half of an open folder"), GetIsLine(Find(EKind::Folder, 65.f), EPlace::Before, FullFolder, NoId, 30.f));
	TestTrue(TEXT("The lower half of an open folder"), GetIsLine(Find(EKind::Folder, 100.f), EPlace::Behind, FullFolder, NoId, 120.f));
	TestTrue(TEXT("The upper half of a closed folder"), GetIsLine(Find(EKind::Folder, 125.f), EPlace::Before, OtherFolder, NoId, 120.f));
	TestTrue(TEXT("A folder on a trigger in none"), GetIsLine(Find(EKind::Folder, 160.f), EPlace::Behind, OtherFolder, NoId, 150.f));
	TestTrue(TEXT("A folder on the empty space"), GetIsLine(Find(EKind::Folder, 900.f), EPlace::Behind, OtherFolder, NoId, 150.f));

	TestTrue(TEXT("The upper half of a variable"), GetIsLine(Find(EKind::Variable, 255.f), EPlace::Before, 1, NoId, 252.f));
	TestTrue(TEXT("The lower half of a variable"), GetIsLine(Find(EKind::Variable, 275.f), EPlace::Behind, 1, NoId, 282.f));
	TestTrue(TEXT("A variable on the empty space"), GetIsLine(Find(EKind::Variable, 900.f), EPlace::Behind, 2, NoId, 312.f));
	TestTrue(TEXT("A variable on the heading"), Find(EKind::Variable, 240.f).Place == EPlace::None);
	TestTrue(TEXT("A variable on a trigger"), Find(EKind::Variable, 100.f).Place == EPlace::None);
	TestTrue(TEXT("An empty list"), Drag::FindTarget({}, EKind::Trigger, 10.f).Place == EPlace::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDragScrollTest, "RTS.WorldBuilder.TriggerDrag.Scroll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDragScrollTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerDragTestsPrivate;
	constexpr float View = 800.f;
	const auto GetSpeed = [](const float Place) { return Drag::GetScrollSpeed(Place, View); };
	TestEqual(TEXT("In the middle"), GetSpeed(View * 0.5f), 0.f);
	TestTrue(TEXT("Up at the top"), GetSpeed(20.f) < 0.f);
	TestTrue(TEXT("Down at the bottom"), GetSpeed(View - 20.f) > 0.f);
	TestTrue(TEXT("Faster at the very edge"), GetSpeed(View - 1.f) > GetSpeed(View - 20.f));
	TestEqual(TEXT("There is a limit"), GetSpeed(View * 3.f), GetSpeed(View * 2.f));
	constexpr float Unknown = 0.f;
	TestEqual(TEXT("Before the first frame"), Drag::GetScrollSpeed(10.f, Unknown), 0.f);
	return true;
}

#endif
