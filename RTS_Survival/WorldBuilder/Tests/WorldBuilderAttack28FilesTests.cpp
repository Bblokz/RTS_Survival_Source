// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Math/RandomStream.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderOldFiles.h"

namespace WorldBuilderAttack28FilesPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadMeshesMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
	constexpr bool bFinal = true;
	constexpr bool bPreview = false;
	constexpr float InitialMinutes = 4.f;

	struct FTestFolder
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WorldBuilder")
			/ (TEXT("Attack28Files-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));

		~FTestFolder()
		{
			constexpr bool bMustExist = false;
			constexpr bool bRemoveContents = true;
			(void)IFileManager::Get().DeleteDirectory(*Path, bMustExist, bRemoveContents);
		}
	};

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(TEXT("The old bridge"), TEXT("Highlands"),
			WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("GrassCastle"))});
		return Map;
	}

	UWorldBuilderEditor& BindEditor(const TSharedRef<FWorldBuilderDocument>& Map)
	{
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>(GetTransientPackage());
		UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>(GetTransientPackage());
		Terrain->GetMutableData() = Map->Terrain;
		Editor.*TerrainMember = Terrain;
		Editor.*StageMember = NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
		Editor.*RoadMeshesMember = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
		Editor.*DocumentMember = Map.ToSharedPtr();
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		Editor.GetMission().Begin(*Map, *Catalog, [&Editor](FWorldBuilderEdit&& Edit)
		{
			constexpr bool bMayMirror = true;
			(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
		});
		return Editor;
	}

	void AddTimedObjective(FWorldBuilderMissionEditor& Mission)
	{
		Mission.AddObjective();
		Mission.SetObjectiveKind(EWorldBuilderObjectiveKind::Survive);
		Mission.SetObjectiveMinutes(InitialMinutes, bFinal);
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(const FWorldBuilderDocument& Map)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Map.ToBytes(), Error);
	}

	void ExpectRecoveredTime(FAutomationTestBase& Test, FWorldBuilderRecovery& Recovery, const float ExpectedMinutes)
	{
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Recovered = WorldBuilderMapLibrary::Load(Recovery.GetFilePath(), Error);
		if (Test.TestTrue(TEXT("The recovery file opens with the timed objective"), Recovered.IsValid()
		                  && Recovered->Mission.Objectives.Num() == 1))
		{
			Test.TestEqual(TEXT("The recovered objective has the committed time"), Recovered->Mission.Objectives[0].Minutes,
			               ExpectedMinutes);
		}
	}

	void TakeTimerStep(UWorldBuilderEditor& Editor, const FRandomStream& Random, TArray<float>& Times, int32& Position)
	{
		constexpr int32 Undo = 0;
		constexpr int32 Redo = 1;
		constexpr int32 Write = 2;
		const int32 Turn = Random.RandRange(Undo, Write);
		if (Turn == Undo && Position > 0)
		{
			Editor.Undo();
			--Position;
			return;
		}
		if (Turn == Redo && Times.IsValidIndex(Position + 1))
		{
			Editor.Redo();
			++Position;
			return;
		}
		constexpr float MinuteStep = 1.f;
		const float ChangedMinutes = Times[Position] + MinuteStep;
		Times.SetNum(Position + 1);
		Position = Times.Add(ChangedMinutes);
		Editor.GetMission().SetObjectiveMinutes(ChangedMinutes, bFinal);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilesUndoKeepsTriggerLineTest,
	"RTS.WorldBuilder.Attack28.FilesUndoKeepsTriggerLine", WorldBuilderAttack28FilesPrivate::Flags)

bool FWorldBuilderAttack28FilesUndoKeepsTriggerLineTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilesPrivate;
	using EKind = EWorldBuilderStatementKind;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	FWorldBuilderTriggerEditor& Triggers = Editor.GetMission().GetTriggers();
	constexpr int32 OnePlaceUp = -1;
	if (not TestTrue(TEXT("The wait is selected and moved before the briefing message"), Triggers.AddTrigger()
	                 && Triggers.AddStatement(EKind::ShowMessage) && Triggers.AddStatement(EKind::Wait)
	                 && Triggers.MoveSelected(OnePlaceUp)))
	{
		return false;
	}
	Editor.Undo();
	const FWorldBuilderStatement* const Selected = Triggers.GetLine();
	TestTrue(TEXT("Undo moves the selected wait back below the message and keeps it selected"), Selected && Selected->Kind == EKind::Wait);
	if (not TestTrue(TEXT("Delete removes the selected action"), Triggers.DeleteSelected()))
	{
		return false;
	}
	TestFalse(TEXT("Deleting the wait after Undo starts a new branch and leaves no Redo"), Editor.GetHistory().GetCanRedo());
	const TSharedPtr<FWorldBuilderDocument> Opened = Reopen(*Map);
	return TestTrue(TEXT("The reopened trigger still shows its briefing message and contains no wait"), Opened.IsValid()
	                && Opened->Mission.Triggers.Num() == 1 && Opened->Mission.Triggers[0].Actions.Num() == 1
	                && Opened->Mission.Triggers[0].Actions[0].Kind == EKind::ShowMessage);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilesAutosaveIgnoresSliderRoundTripTest,
	"RTS.WorldBuilder.Attack28.FilesAutosaveIgnoresSliderRoundTrip", WorldBuilderAttack28FilesPrivate::Flags)

bool FWorldBuilderAttack28FilesAutosaveIgnoresSliderRoundTripTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilesPrivate;
	const FTestFolder Folder;
	FWorldBuilderRecovery Recovery(Folder.Path);
	FWorldBuilderAutosave Autosave;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	FWorldBuilderMissionEditor& Mission = Editor.GetMission();
	AddTimedObjective(Mission);
	constexpr double StartTime = 0.0;
	constexpr double Due = StartTime + FWorldBuilderAutosave::IntervalSeconds;
	constexpr double NextFrame = 0.125;
	constexpr float PreviewMinutes = 9.f;
	Autosave.Tick(Editor, Recovery, StartTime);
	Mission.SetObjectiveMinutes(PreviewMinutes, bPreview);
	Autosave.Tick(Editor, Recovery, Due);
	Recovery.FinishWriting();
	Mission.SetObjectiveMinutes(InitialMinutes, bPreview);
	Mission.SetObjectiveMinutes(InitialMinutes, bFinal);
	TestEqual(TEXT("Releasing the slider at its starting point keeps the objective's time"), Map->Mission.Objectives[0].Minutes,
	          InitialMinutes);
	Autosave.Tick(Editor, Recovery, Due + NextFrame);
	Recovery.FinishWriting();
	ExpectRecoveredTime(*this, Recovery, InitialMinutes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilesHistoryCountsTimelineStorageTest,
	"RTS.WorldBuilder.Attack28.FilesHistoryCountsTimelineStorage", WorldBuilderAttack28FilesPrivate::Flags)

bool FWorldBuilderAttack28FilesHistoryCountsTimelineStorageTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilesPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Mission;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	Mission.Begin(*Map, *Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderFilmEditor& Film = Mission.GetFilms();
	if (not TestTrue(TEXT("The player adds two separate flags in the timeline"), Film.AddMarker(EWorldBuilderMarkerColor::Red)
	                 && Film.AddMarker(EWorldBuilderMarkerColor::Blue)))
	{
		return false;
	}
	const FWorldBuilderEdit* const Edit = History.Undo(*Map, Map->Terrain);
	if (not TestTrue(TEXT("Undo restores the first flag and has both versions of the timeline"), Edit && Edit->MissionBefore.IsSet()
	                 && Edit->MissionAfter.IsSet() && Map->Mission.FilmMarkers.Num() == 1))
	{
		return false;
	}
	const int64 MarkerStorage = Edit->MissionBefore->FilmMarkers.GetAllocatedSize() + Edit->MissionAfter->FilmMarkers.GetAllocatedSize();
	return TestTrue(TEXT("The undo memory budget includes at least the storage for both copies of the flags"),
	                Edit->GetMemoryBytes() >= MarkerStorage);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28FilesRecoveryFollowsHistoryBranchTest,
	"RTS.WorldBuilder.Attack28.FilesRecoveryFollowsHistoryBranch", WorldBuilderAttack28FilesPrivate::Flags)

bool FWorldBuilderAttack28FilesRecoveryFollowsHistoryBranchTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28FilesPrivate;
	const FTestFolder Folder;
	FWorldBuilderRecovery Recovery(Folder.Path);
	FWorldBuilderAutosave Autosave;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	AddTimedObjective(Editor.GetMission());
	TArray<float> Times = {InitialMinutes};
	int32 Position = 0;
	constexpr int32 Seed = 28471;
	constexpr int32 Turns = 16;
	constexpr int32 SaveEvery = 4;
	const FRandomStream Random(Seed);
	double Now = 0.0;
	for (int32 Turn = 1; Turn <= Turns; ++Turn)
	{
		TakeTimerStep(Editor, Random, Times, Position);
		TestEqual(FString::Printf(TEXT("After edit, Undo or Redo %d, the objective shows the expected time"), Turn),
		          Map->Mission.Objectives[0].Minutes, Times[Position]);
		Autosave.Tick(Editor, Recovery, Now);
		if (Turn % SaveEvery == 0)
		{
			Now += FWorldBuilderAutosave::IntervalSeconds;
			Autosave.Tick(Editor, Recovery, Now);
			Recovery.FinishWriting();
			ExpectRecoveredTime(*this, Recovery, Times[Position]);
		}
	}
	return true;
}

#endif
