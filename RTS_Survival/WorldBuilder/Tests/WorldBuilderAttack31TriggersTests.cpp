// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"

namespace WorldBuilderAttack31TriggersPrivate
{
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, CatalogMember, UWorldBuilderEditor, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, StageCatalogMember, AWorldBuilderObjectStage, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, StageTerrainMember, AWorldBuilderObjectStage, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderEditor>, EditorMember, UW_WorldBuilder, M_Editor);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstRow = 0;
	const FVector2D RegionPosition(-9000.0, 3000.0);
	const FWorldBuilderStatementPlace FirstEvent{ERole::Event, FirstRow};

	/** Connects the editor and return button without a landscape, viewport or player controller. */
	struct FBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 31 Triggers"), TEXT("Tester"), WorldBuilderLimits::SmallMapComponents);
		const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>();
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>();
		UW_WorldBuilder& Widget = *NewObject<UW_WorldBuilder>();

		FBuilder()
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>();
			constexpr int32 Quads = 32;
			Terrain->GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
			AWorldBuilderObjectStage* const Stage = NewObject<AWorldBuilderObjectStage>();
			Stage->*StageCatalogMember = &Catalog;
			Stage->*StageTerrainMember = Terrain;
			Editor.*DocumentMember = Map.ToSharedPtr();
			Editor.*CatalogMember = &Catalog;
			Editor.*TerrainMember = Terrain;
			Editor.*StageMember = Stage;
			Editor.*RoadsMember = NewObject<AWorldBuilderRoadMeshes>();
			Widget.*EditorMember = &Editor;
			Editor.GetSettings().Tool = EWorldBuilderTool::Triggers;
			Editor.GetMission().Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
			});
		}

		FWorldBuilderTriggerEditor& Commands() const
		{
			return Editor.GetMission().GetTriggers();
		}

		int32 ClickForRegion() const
		{
			FWorldBuilderMissionEditor& Mission = Editor.GetMission();
			Mission.PressPoint(RegionPosition);
			Mission.ReleasePoint();
			return Mission.GetSelectedPointKey();
		}
	};

	bool EnableRegionMirror(UWorldBuilderEditor& Editor)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
		Options.Way = EWorldBuilderMirrorWay::Flip;
		Options.Side = EWorldBuilderMirrorSide::South;
		Options.bHeights = false;
		Options.bPaint = false;
		Options.bObjects = false;
		Options.bFog = false;
		Options.bLamps = false;
		Options.bForces = true;
		Editor.ChooseMirrorOptions(Options);
		constexpr bool bEnable = true;
		return Editor.SetIsMirrorOn(bEnable).IsEmpty() && Editor.GetIsMirrorOn();
	}

	bool CheckReturnAfterEventMove(FAutomationTestBase& Test, const bool bRedo)
	{
		const FBuilder Builder;
		FWorldBuilderTriggerEditor& Commands = Builder.Commands();
		if (not Test.TestTrue(TEXT("The trigger has separate events for entering and leaving a region"),
		                      Commands.AddTrigger() && Commands.AddStatement(EKind::UnitsEnter) && Commands.AddStatement(EKind::UnitsLeave)))
		{
			return false;
		}
		Commands.SelectStatement(FirstEvent);
		constexpr int32 Down = 1;
		if (not Test.TestTrue(TEXT("The player moves the entering event below the leaving event"), Commands.MoveSelected(Down)))
		{
			return false;
		}
		if (bRedo)
		{
			Builder.Editor.Undo();
		}
		Builder.Widget.MakeForTrigger(EField::Region);
		if (bRedo)
		{
			Builder.Editor.Redo();
		}
		else
		{
			Builder.Editor.Undo();
		}
		const FWorldBuilderStatementPlace ExpectedPlace = bRedo ? FWorldBuilderStatementPlace{ERole::Event, FirstRow + Down} : FirstEvent;
		if (not Test.TestTrue(TEXT("The editor selection follows the entering event when history moves it"), Commands.GetPlace() == ExpectedPlace
		                      && Commands.GetLine() && Commands.GetLine()->Kind == EKind::UnitsEnter))
		{
			return false;
		}
		const int32 Region = Builder.ClickForRegion();
		if (not Test.TestTrue(TEXT("The player creates a region before going back"), Builder.Map->Mission.FindRegion(Region) != nullptr))
		{
			return false;
		}
		Builder.Widget.ReturnToTrigger();
		const FWorldBuilderStatement* const Selected = Commands.GetStatement();
		const bool bReturned = Test.TestTrue(TEXT("Back to the trigger selects the entering event and assigns the new region to it"),
		                                    Selected && Selected->Kind == EKind::UnitsEnter && Selected->GetKey(EField::Region) == Region);
		const FWorldBuilderTrigger* const Trigger = Commands.GetTrigger();
		const FWorldBuilderStatement* const Leaving = Trigger ? Trigger->Events.FindByPredicate([](const FWorldBuilderStatement& Event)
		{
			return Event.Kind == EKind::UnitsLeave;
		}) : nullptr;
		const bool bIsUnchanged = Test.TestTrue(TEXT("The leaving event keeps its original empty region"),
		                                       Leaving && Leaving->GetKey(EField::Region) == INDEX_NONE);
		return bReturned && bIsUnchanged;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TriggersReturnAfterHistoryMovesEventTest,
	"RTS.WorldBuilder.Attack31.TriggersReturnAfterHistoryMovesEvent", WorldBuilderAttack31TriggersPrivate::Flags)

bool FWorldBuilderAttack31TriggersReturnAfterHistoryMovesEventTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TriggersPrivate;
	constexpr bool bRedo = true;
	const bool bUndoPassed = CheckReturnAfterEventMove(*this, not bRedo);
	const bool bRedoPassed = CheckReturnAfterEventMove(*this, bRedo);
	return bUndoPassed && bRedoPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TriggersReturnToCalculatedSourceTest,
	"RTS.WorldBuilder.Attack31.TriggersReturnToCalculatedSource", WorldBuilderAttack31TriggersPrivate::Flags)

bool FWorldBuilderAttack31TriggersReturnToCalculatedSourceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TriggersPrivate;
	const FBuilder Builder;
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	if (not TestTrue(TEXT("The player calculates a resource gift from the number of matching units"),
	                 Commands.AddTrigger() && Commands.AddStatement(EKind::GiveResource)
	                 && Commands.AddStep(EField::Amount, EKind::NumberOfMatching)))
	{
		return false;
	}
	const int32 SourceStep = Commands.GetStep();
	if (not TestTrue(TEXT("The open source offers a region for counting units"), SourceStep != INDEX_NONE
	                 && Commands.GetStatement() && WorldBuilderStatements::FindField(*Commands.GetStatement(), EField::SearchRegion)))
	{
		return false;
	}
	Builder.Widget.MakeForTrigger(EField::SearchRegion);
	const int32 Region = Builder.ClickForRegion();
	if (not TestTrue(TEXT("The player creates a region for the calculation"), Builder.Map->Mission.FindRegion(Region) != nullptr))
	{
		return false;
	}
	Builder.Widget.ReturnToTrigger();
	TestEqual(TEXT("Back to the trigger reopens the calculated source"), Commands.GetStep(), SourceStep);
	const FWorldBuilderStatement* const Gift = Commands.GetLine();
	return TestTrue(TEXT("The calculation counts units only in the newly made region"), Gift && Gift->Numbers.IsValidIndex(SourceStep)
	                && Gift->Numbers[SourceStep].Source.GetKey(EField::SearchRegion) == Region);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TriggersReturnUsesPlacedRegionTest,
	"RTS.WorldBuilder.Attack31.TriggersReturnUsesPlacedRegion", WorldBuilderAttack31TriggersPrivate::Flags)

bool FWorldBuilderAttack31TriggersReturnUsesPlacedRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TriggersPrivate;
	const FBuilder Builder;
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	if (not TestTrue(TEXT("The player opens the region tool from a Reveal region action with mirroring on"),
	                 EnableRegionMirror(Builder.Editor) && Commands.AddTrigger() && Commands.AddStatement(EKind::RevealRegion)))
	{
		return false;
	}
	Builder.Widget.MakeForTrigger(EField::Region);
	const int32 Region = Builder.ClickForRegion();
	constexpr int32 OriginalAndTwin = 2;
	if (not TestTrue(TEXT("One click makes the selected region and its twin"), Builder.Map->Mission.FindRegion(Region)
	                 && Builder.Map->Mission.Points.Num() == OriginalAndTwin))
	{
		return false;
	}
	Builder.Widget.ReturnToTrigger();
	const FWorldBuilderStatement* const Reveal = Commands.GetStatement();
	return TestTrue(TEXT("The action reveals the region the player placed on the map"), Reveal && Reveal->GetKey(EField::Region) == Region);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31TriggersNegatedWaitCheckTest,
	"RTS.WorldBuilder.Attack31.TriggersNegatedWaitCheck", WorldBuilderAttack31TriggersPrivate::Flags)

bool FWorldBuilderAttack31TriggersNegatedWaitCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31TriggersPrivate;
	const FBuilder Builder;
	FWorldBuilderTriggerEditor& Commands = Builder.Commands();
	if (not TestTrue(TEXT("A trigger at match start asks whether no wait took too long before showing a message"),
	                 Commands.AddTrigger() && Commands.AddStatement(EKind::MatchStarts) && Commands.AddStatement(EKind::IfBlock)
	                 && Commands.AddStatement(EKind::WaitRanOut)))
	{
		return false;
	}
	const FWorldBuilderStatementPlace ConditionPlace = Commands.GetPlace();
	Commands.EditStatement(FText::FromString(TEXT("Invert the condition")), [](FWorldBuilderStatement& Line)
	{
		Line.bIsNegated = true;
	});
	if (not TestTrue(TEXT("The then branch has an action"), Commands.AddStatement(EKind::ShowMessage)))
	{
		return false;
	}
	Commands.EditStatement(FText::FromString(TEXT("Write the message")), [](FWorldBuilderStatement& Line)
	{
		Line.Text = TEXT("The route is clear.");
	});
	const int32 TriggerId = Commands.GetSelectedTrigger();
	const TArray<FWorldBuilderTriggerIssue> Issues = WorldBuilderTriggerCheck::Find(*Builder.Map, Builder.Catalog);
	return TestTrue(TEXT("The check does not say the negated timeout condition is never true when there was no wait"),
	                not Issues.ContainsByPredicate([ConditionPlace, TriggerId](const FWorldBuilderTriggerIssue& Issue)
	{
		return Issue.TriggerId == TriggerId && Issue.Place == ConditionPlace && Issue.Short.ToString().Contains(TEXT("never true"));
	}));
}

#endif
