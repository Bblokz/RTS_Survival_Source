// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on long lists: the rows that are made while the player scrolls, and dragging while a search hides a part of the
// triggers. Both are compared with a simple list that has everything.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderRowWindow.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTriggerDrag.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack13RowsPrivate
{
	namespace Drag = WorldBuilderTriggerDrag;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 NoId = INDEX_NONE;

	// ------------------------------------------------------------------------------------------------ Scrolling

	// What the list takes for the visible part before it was drawn.
	constexpr float ViewHeight = 900.f;
	constexpr float Nearly = 0.5f;

	/** A list with rows of different heights, and where each of them should stand. */
	struct FLongList
	{
		UWidgetTree& Tree;
		UScrollBox& Body;
		TSharedRef<SWidget> Slate;
		FWorldBuilderRowWindow Window;
		TArray<float> Tops;
		TArray<float> Heights;
		float Total = 0.f;
		// The rows that are there now, from the top.
		TArray<int32> Made;

		FLongList()
			: Tree(*NewObject<UWidgetTree>(GetTransientPackage()))
			, Body(*Tree.ConstructWidget<UScrollBox>())
			// Without this the scroll box always says that it stands at the top.
			, Slate(Body.TakeWidget())
		{
		}

		void Fill(FRandomStream& Random, const int32 Count, const int32 Chosen)
		{
			constexpr float Lowest = 18.f;
			constexpr float Highest = 64.f;
			Window.Reset();
			Tops.Reset();
			Heights.Reset();
			Total = 0.f;
			for (int32 Row = 0; Row < Count; ++Row)
			{
				Tops.Add(Total);
				Heights.Add(Random.FRandRange(Lowest, Highest));
				Total += Heights.Last();
				Window.AddRow(Heights.Last(), [this, Row]
				{
					Made.Add(Row);
					Body.AddChild(Tree.ConstructWidget<USizeBox>());
				}, Row == Chosen);
			}
		}

		void Build()
		{
			Made.Reset();
			Window.Build(Body, Tree);
		}

		/** @return Where the visible part begins; a scroll box that is drawn does not go past the end of its list. */
		float GetStart() const { return FMath::Clamp(Body.GetScrollOffset(), 0.f, FMath::Max(Total - ViewHeight, 0.f)); }

		/** @return What is wrong with the rows that are there now, or nothing. */
		FString FindProblem() const
		{
			float Top = 0.f;
			int32 Next = 0;
			for (const UWidget* const Child : Body.GetAllChildren())
			{
				if (const USpacer* const Space = Cast<USpacer>(Child))
				{
					Top += static_cast<float>(Space->GetSize().Y);
					continue;
				}
				const int32 Row = Made.IsValidIndex(Next) ? Made[Next] : INDEX_NONE;
				++Next;
				if (Row == INDEX_NONE || not FMath::IsNearlyEqual(Tops[Row], Top, Nearly))
				{
					return FString::Printf(TEXT("row %d stands at %.1f"), Row, Top);
				}
				Top += Heights[Row];
			}
			if (not FMath::IsNearlyEqual(Top, Total, Nearly))
			{
				return FString::Printf(TEXT("the list is %.1f high instead of %.1f"), Top, Total);
			}
			for (int32 Row = 0; Row < Tops.Num(); ++Row)
			{
				const bool bIsSeen = Tops[Row] < GetStart() + ViewHeight && Tops[Row] + Heights[Row] > GetStart();
				if (bIsSeen && not Made.Contains(Row))
				{
					return FString::Printf(TEXT("row %d is not there while the list stands at %.1f"), Row, GetStart());
				}
			}
			return Window.GetNeedsBuild(Body) ? FString(TEXT("it wants to be built again at once")) : FString();
		}
	};

	// ------------------------------------------------------------------------------------------------ Dragging

	constexpr float RowHeight = 30.f;
	constexpr int32 FolderCount = 3;
	constexpr int32 TriggerCount = 12;

	/** @return The triggers in the rows from top to bottom. */
	TArray<int32> ListTriggers(const TArray<Drag::FRow>& Rows)
	{
		TArray<int32> Ids;
		for (const Drag::FRow& Row : Rows)
		{
			if (Row.Item.Kind == Drag::EKind::Trigger)
			{
				Ids.Add(Row.Item.Id);
			}
		}
		return Ids;
	}

	/** @return The triggers after a drop as the mark in the list promises it: at the line, or below the others of the marked folder. */
	TArray<int32> ListPromised(const TArray<Drag::FRow>& Rows, const int32 Moved, const Drag::FTarget& Target)
	{
		const bool bIsFolder = Target.MarkHeight > 0.f;
		TArray<int32> Above;
		TArray<int32> Below;
		bool bIsPastFolder = false;
		for (const Drag::FRow& Row : Rows)
		{
			const bool bIsOfFolder = Row.FolderId == Target.FolderId || (Row.Item.Kind == Drag::EKind::Folder && Row.Item.Id == Target.FolderId);
			bIsPastFolder |= bIsFolder && Row.Top > Target.MarkTop && not bIsOfFolder;
			const bool bIsAbove = bIsFolder ? not bIsPastFolder : Row.Top < Target.MarkTop;
			if (Row.Item.Kind == Drag::EKind::Trigger && Row.Item.Id != Moved)
			{
				(bIsAbove ? Above : Below).Add(Row.Item.Id);
			}
		}
		Above.Add(Moved);
		Above.Append(Below);
		return Above;
	}

	FString Write(const TArray<int32>& Ids)
	{
		return FString::JoinBy(Ids, TEXT(" "), [](const int32 Id) { return FString::FromInt(Id); });
	}

	/** A map with triggers in random folders, of which a search hides some. */
	struct FDragList
	{
		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderMissionEditor Editor;
		TSet<int32> Hidden;

		explicit FDragList(FRandomStream& Random)
			: Map(FWorldBuilderDocument::MakeNew(TEXT("WBAttack13"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			constexpr float ShareHidden = 0.4f;
			Map->Header.Type = EWorldBuilderMapType::Mission;
			for (int32 Id = 1; Id <= FolderCount; ++Id)
			{
				Map->Mission.TriggerFolders.Add({Id, FString::Printf(TEXT("Folder %d"), Id)});
			}
			const bool bIsSearching = Random.RandRange(0, 1) == 1;
			for (int32 Id = 1; Id <= TriggerCount; ++Id)
			{
				const int32 Folder = Random.RandRange(0, FolderCount);
				Map->Mission.Triggers.Add_GetRef(WorldBuilderTriggerTestParts::MakeTrigger(Id, {}, {})).FolderId = Folder == 0 ? NoId : Folder;
				if (bIsSearching && Random.FRand() < ShareHidden)
				{
					Hidden.Add(Id);
				}
			}
			Editor.Begin(*Map, *NewObject<UWorldBuilderCatalog>(GetTransientPackage()), [](FWorldBuilderEdit&&) {});
		}

		/** @return Those of a folder that the list shows. */
		TArray<int32> ListSeen(const int32 FolderId) const
		{
			TArray<int32> Seen;
			for (const FWorldBuilderTrigger& Trigger : Map->Mission.Triggers)
			{
				if (Trigger.FolderId == FolderId && not Hidden.Contains(Trigger.Id))
				{
					Seen.Add(Trigger.Id);
				}
			}
			return Seen;
		}

		/** @return The rows of the list: the folders with their triggers, and then the triggers in no folder. */
		TArray<Drag::FRow> MakeRows() const
		{
			TArray<Drag::FRow> Rows;
			const auto Add = [&Rows](const Drag::EKind Kind, const int32 Id, const int32 FolderId)
			{
				Rows.Add({{Kind, Id}, FolderId, Rows.Num() * RowHeight, RowHeight});
			};
			for (const FWorldBuilderTriggerFolder& Folder : Map->Mission.TriggerFolders)
			{
				const TArray<int32> Seen = ListSeen(Folder.Id);
				if (Seen.IsEmpty() && not Hidden.IsEmpty())
				{
					// A search leaves no empty folders.
					continue;
				}
				Add(Drag::EKind::Folder, Folder.Id, NoId);
				for (const int32 Id : Seen)
				{
					Add(Drag::EKind::Trigger, Id, Folder.Id);
				}
			}
			for (const int32 Id : ListSeen(NoId))
			{
				Add(Drag::EKind::Trigger, Id, NoId);
			}
			return Rows;
		}

		/** Drags one of the triggers in the list to a random height. @return What is wrong afterwards, or nothing. */
		FString DropSomewhere(FRandomStream& Random)
		{
			const TArray<Drag::FRow> Rows = MakeRows();
			const TArray<int32> Before = ListTriggers(Rows);
			if (Before.IsEmpty())
			{
				return FString();
			}
			const int32 Moved = Before[Random.RandRange(0, Before.Num() - 1)];
			const float Place = Random.FRandRange(0.f, Rows.Last().GetBottom() + RowHeight);
			const Drag::FTarget Target = Drag::FindTarget(Rows, Drag::EKind::Trigger, Place);
			(void)Drag::Drop(Editor.GetTriggers(), Map->Mission, {Drag::EKind::Trigger, Moved}, Target);
			const TArray<int32> After = ListTriggers(MakeRows());
			const TArray<int32> Promised = ListPromised(Rows, Moved, Target);
			const int32 Folder = WorldBuilderTriggers::Find(Map->Mission, Moved)->FolderId;
			if (After == Promised && Folder == Target.FolderId)
			{
				return FString();
			}
			return FString::Printf(TEXT(": %d of [%s] with %d hidden goes to [%s] in folder %d; expected [%s] in folder %d"), Moved,
			                       *Write(Before), Hidden.Num(), *Write(After), Folder, *Write(Promised), Target.FolderId);
		}
	};
}

/**
 * A mission with hundreds of triggers: the list only makes the rows near the visible part. The player scrolls far, searches so
 * that the list gets short, and jumps to a trigger that is out of view. No row is missing, and none stands at a wrong place.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13RowWindowTest, "RTS.WorldBuilder.Attack13.ALongListHasEveryRowThatIsInView",
	WorldBuilderAttack13RowsPrivate::Flags)

bool FWorldBuilderAttack13RowWindowTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13RowsPrivate;
	if (not FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Not run: a scroll box needs Slate"));
		return true;
	}
	constexpr int32 Seed = 1303;
	constexpr int32 Rounds = 40;
	constexpr int32 MostRows = 500;
	constexpr float PastTheEnd = 1.3f;
	FRandomStream Random(Seed);
	FLongList List;
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		const int32 Count = Random.RandRange(1, Round % 2 == 0 ? MostRows : MostRows / 5);
		const int32 Chosen = Random.RandRange(0, Count - 1);
		const FString Where = FString::Printf(TEXT("Seed %d, round %d, %d rows"), Seed, Round, Count);
		// The offset of the last list stays, also when it is past the end of this one.
		List.Fill(Random, Count, Chosen);
		List.Build();
		const FString AfterFilling = List.FindProblem();
		List.Body.SetScrollOffset(Random.FRandRange(0.f, List.Total * PastTheEnd));
		if (List.Window.GetNeedsBuild(List.Body))
		{
			List.Build();
		}
		const FString AfterScrolling = List.FindProblem();
		List.Window.ShowChosen(List.Body);
		if (List.Window.GetNeedsBuild(List.Body))
		{
			List.Build();
		}
		const FString AfterJumping = List.FindProblem();
		const bool bIsInView = List.Tops[Chosen] >= List.GetStart() - Nearly
			&& List.Tops[Chosen] + List.Heights[Chosen] <= List.GetStart() + ViewHeight + Nearly;
		const bool bIsRight = AfterFilling.IsEmpty() && AfterScrolling.IsEmpty() && AfterJumping.IsEmpty() && bIsInView;
		if (not TestTrue(FString::Printf(TEXT("%s: new list \"%s\", scrolled \"%s\", jumped to row %d \"%s\", which is in view: %d"), *Where,
		                                 *AfterFilling, *AfterScrolling, Chosen, *AfterJumping, bIsInView), bIsRight))
		{
			return false;
		}
	}
	return true;
}

/**
 * The player drags triggers while a search hides others, over folders, triggers and the empty space below. The trigger lands
 * where the list drew the line, in the folder in which the line stood.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13DragTest, "RTS.WorldBuilder.Attack13.ADraggedTriggerLandsAtTheMark",
	WorldBuilderAttack13RowsPrivate::Flags)

bool FWorldBuilderAttack13DragTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13RowsPrivate;
	constexpr int32 Seed = 1304;
	constexpr int32 Maps = 60;
	constexpr int32 DropsPerMap = 12;
	FRandomStream Random(Seed);
	for (int32 Map = 0; Map < Maps; ++Map)
	{
		FDragList List(Random);
		for (int32 Drop = 0; Drop < DropsPerMap; ++Drop)
		{
			const FString Problem = List.DropSomewhere(Random);
			if (not TestTrue(FString::Printf(TEXT("Seed %d, map %d, drop %d%s"), Seed, Map, Drop, *Problem), Problem.IsEmpty()))
			{
				return false;
			}
		}
	}
	return true;
}

#endif
