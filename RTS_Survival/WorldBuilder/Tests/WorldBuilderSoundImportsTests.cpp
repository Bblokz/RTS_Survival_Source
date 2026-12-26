// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"

namespace WorldBuilderSoundImportsTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = 0;
	constexpr int32 OtherFilm = 2;
	constexpr float Start = 4.f;
	constexpr float Later = 12.f;
	constexpr float PollSeconds = 0.001f;
	constexpr double WaitSeconds = 1.0;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FString Fixture(const TCHAR* const Name)
	{
		return FPaths::ProjectDir() / TEXT("Source/RTS_Survival/WorldBuilder/Tests/Sounds") / Name;
	}

	struct FBench
	{
		FBench()
			: Map(MakeMap())
		{
			Open(*Map);
		}

		static TSharedRef<FWorldBuilderDocument> MakeMap()
		{
			return FWorldBuilderDocument::MakeNew(TEXT("Sound imports"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		}

		void Open(FWorldBuilderDocument& Document)
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(Document, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				History.Add(MoveTemp(Edit));
			});
			Editor.GetFilms().SetHasMagnet(false);
			Imports.SetDocument(Document);
		}

		void Undo()
		{
			History.Undo(*Map, Map->Terrain);
			Editor.CheckSelection();
		}

		FWorldBuilderSoundImportsUpdate FinishBatch()
		{
			const double Deadline = FPlatformTime::Seconds() + WaitSeconds;
			FWorldBuilderSoundImportsUpdate Result;
			do
			{
				Result = Imports.Update(*Map, Editor);
				if (Result.bLinesChanged && (not Result.SelectedId.IsEmpty() || not Result.Messages.IsEmpty()))
				{
					return Result;
				}
				FPlatformProcess::SleepNoStats(PollSeconds);
			}
			while (Imports.GetIsImporting() && FPlatformTime::Seconds() < Deadline);
			return Result;
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
		FWorldBuilderSoundImports Imports;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsEmptyTest, "RTS.WorldBuilder.SoundImports.Empty",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsEmptyTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	TestTrue(TEXT("Closing the picker is silent"), Bench.Imports.Add({}, {}, {}, Intro).IsEmpty());
	TestFalse(TEXT("No files are waiting"), Bench.Imports.GetIsImporting());
	TestTrue(TEXT("The list stays empty"), Bench.Imports.GetLines().IsEmpty());
	TestFalse(TEXT("Dismissing an unknown line does nothing"), Bench.Imports.DismissFailure(INDEX_NONE));
	TestFalse(TEXT("There is no edit to undo"), Bench.History.GetCanUndo());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsOrderTest, "RTS.WorldBuilder.SoundImports.OrderAndUndo",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	const FString File = Fixture(TEXT("tone.wav"));
	const FString Other = Fixture(TEXT("tone_float.wav"));
	constexpr EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Voice;
	Bench.Imports.Add({File, Other}, Track, Start, Intro);
	Bench.Imports.Add({File}, Track, Later, Intro);
	TestEqual(TEXT("All chosen files appear while waiting"), Bench.Imports.GetLines().Num(), 3);
	const FWorldBuilderSoundImportsUpdate First = Bench.FinishBatch();
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	TestTrue(TEXT("The first drop finishes without a warning"), First.Messages.IsEmpty());
	if (not TestEqual(TEXT("The first drop adds two pieces together"), Mission.FilmClips.Num(), 2))
	{
		return false;
	}
	const FString FirstId = Mission.FilmClips[0].SoundId;
	TestTrue(TEXT("The next piece begins where the first ends"), FMath::IsNearlyEqual(Mission.FilmClips[1].Start, Mission.FilmClips[0].GetEnd()));
	TestTrue(TEXT("Both files use the drop row"), Mission.FilmClips[0].Track == Track && Mission.FilmClips[1].Track == Track);
	TestEqual(TEXT("The second file is chosen"), First.SelectedId, Mission.FilmClips[1].SoundId);
	TestTrue(TEXT("The next drop is still waiting"), Bench.Imports.GetIsImporting());

	const int32 Stored = Mission.OwnSounds.Num();
	const FWorldBuilderSoundImportsUpdate Second = Bench.FinishBatch();
	TestTrue(TEXT("Importing the same sound again is silent"), Second.Messages.IsEmpty());
	TestEqual(TEXT("The existing sound is chosen"), Second.SelectedId, FirstId);
	TestEqual(TEXT("It is stored only once"), Mission.OwnSounds.Num(), Stored);
	if (not TestEqual(TEXT("It still gets a piece"), Mission.FilmClips.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("The later drop keeps its time"), Mission.FilmClips.Last().Start, Later);
	TestTrue(TEXT("The trim window can reopen its file"), Bench.Imports.FindOrigin(FirstId).IsSet());
	Bench.Undo();
	TestEqual(TEXT("One undo removes just the later drop"), Mission.FilmClips.Num(), 2);
	Bench.Undo();
	TestTrue(TEXT("The earlier drop undoes both files together"), Mission.FilmClips.IsEmpty() && Mission.OwnSounds.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsFilmTest, "RTS.WorldBuilder.SoundImports.DropKeepsFilm",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsFilmTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	Bench.Imports.Add({Fixture(TEXT("tone.wav"))}, {}, Start, Intro);
	Bench.Editor.GetFilms().OpenFilm(OtherFilm);
	const FWorldBuilderSoundImportsUpdate Result = Bench.FinishBatch();
	TestFalse(TEXT("The sound is ready to choose"), Result.SelectedId.IsEmpty());
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	if (not TestEqual(TEXT("The drop adds one piece"), Clips.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("The piece goes into the film it was dropped on"), Clips[0].Film, Intro);
	TestEqual(TEXT("The player can keep working on the other film"), Bench.Editor.GetFilms().GetFilm(), OtherFilm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsMapTest, "RTS.WorldBuilder.SoundImports.ReloadDiscardsQueue",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	Bench.Imports.Add({Fixture(TEXT("tone.wav"))}, {}, Start, Intro);
	Bench.Imports.Update(*Bench.Map, Bench.Editor);
	TestTrue(TEXT("The original map has a file waiting"), Bench.Imports.GetIsImporting());
	const TSharedRef<FWorldBuilderDocument> Reopened = FBench::MakeMap();
	Reopened->Header.Id = Bench.Map->Header.Id;
	Bench.Open(*Reopened);
	Bench.Imports.Update(*Reopened, Bench.Editor);
	TestFalse(TEXT("Reloading clears the import queue even with the same map id"), Bench.Imports.GetIsImporting());
	TestTrue(TEXT("The reopened map has no sounds or pieces"), Reopened->Mission.OwnSounds.IsEmpty() && Reopened->Mission.FilmClips.IsEmpty());
	TestTrue(TEXT("There are no waiting lines from the old map"), Bench.Imports.GetLines().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsTimeTest, "RTS.WorldBuilder.SoundImports.NonFiniteDropTime",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsTimeTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	const float Times[] = {NaN, Infinity};
	for (const float Time : Times)
	{
		Bench.Imports.Add({Fixture(TEXT("tone.wav"))}, {}, Time, Intro);
		const FWorldBuilderSoundImportsUpdate Result = Bench.FinishBatch();
		TestTrue(TEXT("The player is told the piece could not be placed"), not Result.Messages.IsEmpty());
		TestFalse(TEXT("The imported sound can still be chosen"), Result.SelectedId.IsEmpty());
	}
	TestEqual(TEXT("The sound is available once in the map"), Bench.Map->Mission.OwnSounds.Num(), 1);
	TestTrue(TEXT("No invalid piece can appear on the timeline"), Bench.Map->Mission.FilmClips.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsBrokenTest, "RTS.WorldBuilder.SoundImports.DamagedFileLine",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsBrokenTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	IFileManager& Files = IFileManager::Get();
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("WorldBuilder");
	const FString Path = FPaths::CreateTempFilename(*Folder, TEXT("SoundImports_"), TEXT(".wav"));
	Files.MakeDirectory(*Folder, true);
	ON_SCOPE_EXIT
	{
		Files.Delete(*Path);
	};
	if (not TestTrue(TEXT("The damaged file was written"), FFileHelper::SaveStringToFile(TEXT("Incomplete wave file"), *Path)))
	{
		return false;
	}
	Bench.Imports.Add({Path}, {}, {}, Intro);
	const FWorldBuilderSoundImportsUpdate Result = Bench.FinishBatch();
	TestTrue(TEXT("The failed import gives the player a reason"), not Result.Messages.IsEmpty());
	TestTrue(TEXT("The broken sound never goes into the map"), Bench.Map->Mission.OwnSounds.IsEmpty());
	const TArray<FWorldBuilderSoundImportLine> Lines = Bench.Imports.GetLines();
	if (not TestEqual(TEXT("The failed file stays in the list"), Lines.Num(), 1))
	{
		return false;
	}
	TestFalse(TEXT("The failed row has a reason for its tooltip"), Lines[0].Error.IsEmpty());
	TestTrue(TEXT("Clicking the failed row dismisses it"), Bench.Imports.DismissFailure(Lines[0].Key));
	TestTrue(TEXT("The failed row goes away"), Bench.Imports.GetLines().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportsLimitTest, "RTS.WorldBuilder.SoundImports.FileLimit",
	WorldBuilderSoundImportsTestsPrivate::Flags)

bool FWorldBuilderSoundImportsLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportsTestsPrivate;
	FBench Bench;
	TArray<FString> Paths;
	constexpr int32 Limit = FWorldBuilderSoundImport::MaxFiles;
	constexpr int32 ExtraFiles = 3;
	for (int32 Index = 0; Index < Limit + ExtraFiles; ++Index)
	{
		Paths.Add(FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / FString::Printf(TEXT("Sound %d.wav"), Index));
	}
	Bench.Imports.Add(Paths, {}, {}, Intro);
	const TArray<FWorldBuilderSoundImportLine> Lines = Bench.Imports.GetLines();
	if (not TestEqual(TEXT("The list has room for the files and one warning"), Lines.Num(), Limit + 1))
	{
		return false;
	}
	TestFalse(TEXT("The overflow line has a reason"), Lines.Last().Error.IsEmpty());
	return true;
}

#endif
