// Copyright (C) Bas Blokzijl - All rights reserved.

// Films as the player sees them: their names, the tool that makes them, and the action that plays them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerClipboard.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderFilmListTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FWorldBuilderShot MakeShot(const int32 Film, const TCHAR* const Caption = TEXT(""), const float Seconds = 4.f)
	{
		FWorldBuilderShot Shot;
		Shot.Flight = Film;
		Shot.Caption = Caption;
		Shot.Seconds = Seconds;
		return Shot;
	}

	TArray<int32> ListFilmOfShots(const TArray<FWorldBuilderShot>& Shots)
	{
		TArray<int32> Films;
		for (const FWorldBuilderShot& Shot : Shots)
		{
			Films.Add(Shot.Flight);
		}
		return Films;
	}

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		FString GetSentence(const FWorldBuilderStatement& Line) const
		{
			return WorldBuilderStatementTexts::GetSentence(*Map, Catalog, Line).ToString();
		}

		void Undo()
		{
			History.Undo(*Map, Map->Terrain);
			Editor.CheckSelection();
		}

		TSharedRef<FWorldBuilderDocument> Map;
		const UWorldBuilderCatalog& Catalog;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmNameTest, "RTS.WorldBuilder.FilmNames", WorldBuilderFilmListTestsPrivate::Flags)

bool FWorldBuilderFilmNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmListTestsPrivate;
	const TArray<FWorldBuilderShot> Shots = {
		MakeShot(0, TEXT("Hello")), MakeShot(2, TEXT(" Enemy reinforcements ")), MakeShot(1), MakeShot(2, TEXT("Later"), 8.f)
	};
	TestEqual(TEXT("The first caption names a film"), WorldBuilderFilmList::GetName(Shots, 2).ToString(), FString(TEXT("Enemy reinforcements")));
	TestEqual(TEXT("Without one it has a number"), WorldBuilderFilmList::GetName(Shots, 1).ToString(), FString(TEXT("Film 1")));
	TestEqual(TEXT("The intro is the intro"), WorldBuilderFilmList::GetName(Shots, 0).ToString(), FString(TEXT("Intro")));
	const TArray<FWorldBuilderFilmInfo> Films = WorldBuilderFilmList::List(Shots);
	if (not TestEqual(TEXT("Two films, and not the intro"), Films.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("By number"), Films[0].Number == 1 && Films[1].Number == 2);
	TestEqual(TEXT("What the trigger shows"), WorldBuilderFilmList::GetSummary(Films[1]).ToString(),
	          FString(TEXT("Enemy reinforcements \u00B7 2 shots \u00B7 12 s")));
	TestEqual(TEXT("One shot"), WorldBuilderFilmList::GetSummary(Films[0]).ToString(), FString(TEXT("Film 1 \u00B7 1 shot \u00B7 4 s")));

	FWorldBuilderMission Mission;
	Mission.Shots = Shots;
	FWorldBuilderStatement Fly = MakeStatement(EKind::FlyCamera);
	Fly.SetKey(EField::Film, 3);
	Mission.Triggers = {MakeTrigger(1, {}, {Fly})};
	TestEqual(TEXT("A film that a trigger still names is not used for another one"), WorldBuilderFilmList::FindFree(Mission), 4);
	for (int32 Film = 4; Film <= WorldBuilderShotLimits::MaxFlight; ++Film)
	{
		Mission.Shots.Add(MakeShot(Film));
	}
	TestEqual(TEXT("Unless there is no other"), WorldBuilderFilmList::FindFree(Mission), 3);
	Mission.Shots.Add(MakeShot(3));
	TestEqual(TEXT("All in use"), WorldBuilderFilmList::FindFree(Mission), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmToolTest, "RTS.WorldBuilder.FilmTool", WorldBuilderFilmListTestsPrivate::Flags)

bool FWorldBuilderFilmToolTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmListTestsPrivate;
	FBench Bench;
	FWorldBuilderMissionEditor& Editor = Bench.Editor;
	const TArray<FWorldBuilderShot>& Shots = Bench.Map->Mission.Shots;
	const FWorldBuilderView View;
	TestEqual(TEXT("It opens on the intro"), Editor.GetOpenFilm(), 0);
	Editor.AddShot(View);
	Editor.AddShot(View);
	TestEqual(TEXT("A new film"), Editor.StartFilm(), 1);
	TestTrue(TEXT("It is open and has no shots"), Editor.GetOpenFilm() == 1 && not Editor.GetShot() && Shots.Num() == 2);
	Editor.AddShot(View);
	Editor.AddShot(View);
	TestTrue(TEXT("New shots go to the open film"), ListFilmOfShots(Shots) == TArray<int32>({0, 0, 1, 1}) && Editor.GetSelectedShot() == 3);
	Editor.OpenFilm(0);
	TestNull(TEXT("Opening a film chooses no shot"), Editor.GetShot());
	Editor.AddShot(View);
	TestTrue(TEXT("The new shot is the last of its film"), ListFilmOfShots(Shots) == TArray<int32>({0, 0, 0, 1, 1}) && Editor.GetSelectedShot() == 2);
	Bench.Undo();
	TestTrue(TEXT("After undo a shot of the same film is chosen"), Editor.GetOpenFilm() == 0 && Editor.GetSelectedShot() == 1);
	Editor.SelectShot(2);
	TestEqual(TEXT("A shot opens its film"), Editor.GetOpenFilm(), 1);
	Editor.RemoveShot(2);
	TestTrue(TEXT("Then the next shot of the film is chosen"), Editor.GetSelectedShot() == 2 && Shots[2].Flight == 1);
	Editor.RemoveShot(2);
	TestTrue(TEXT("The empty film stays open"), Editor.GetOpenFilm() == 1 && not Editor.GetShot() && ListFilmOfShots(Shots) == TArray<int32>({0, 0}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFieldTest, "RTS.WorldBuilder.FilmField", WorldBuilderFilmListTestsPrivate::Flags)

bool FWorldBuilderFilmFieldTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmListTestsPrivate;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	FWorldBuilderTriggerEditor& Commands = Bench.Editor.GetTriggers();
	Commands.AddTrigger();
	Commands.AddStatement(EKind::FlyCamera);
	TestEqual(TEXT("Without films the action names none"), Commands.GetStatement()->GetKey(EField::Film), static_cast<int32>(INDEX_NONE));
	TestTrue(TEXT("That shows"), WorldBuilderStatementTexts::GetIsMissing(*Bench.Map, Bench.Catalog, *Commands.GetStatement(), EField::Film));
	Mission.Shots = {MakeShot(0), MakeShot(4, TEXT("The bridge"))};
	TestEqual(TEXT("Only films can be chosen"), WorldBuilderTriggerChoices::List(*Bench.Map, Bench.Catalog, EField::Film).Num(), 1);
	Commands.AddStatement(EKind::FlyCamera);
	TestEqual(TEXT("A new action takes the first film"), Commands.GetStatement()->GetKey(EField::Film), 4);
	TestEqual(TEXT("The line names the film"), Bench.GetSentence(*Commands.GetStatement()), FString(TEXT("Fly the camera: The bridge")));

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	WorldBuilderTriggerFile::Serialize(Writer, Mission);
	FWorldBuilderMission Read;
	FMemoryReader Reader(Bytes);
	WorldBuilderTriggerFile::Serialize(Reader, Read);
	TestTrue(TEXT("It comes back from the file"), not Reader.IsError() && Read.Triggers == Mission.Triggers);

	FWorldBuilderTriggerClipboard Clipboard;
	Clipboard.EnterMap(Bench.Map);
	Clipboard.Take({*Commands.GetStatement(), MakeMessage(TEXT("Test"))}, Mission, INDEX_NONE);
	Clipboard.Follow(Mission);
	TestEqual(TEXT("A copy on the same map keeps the film"), Clipboard.GetLines()[0].GetKey(EField::Film), 4);
	const FBench Other;
	Clipboard.EnterMap(Other.Map);
	TestTrue(TEXT("On another map the line has no film"), Clipboard.GetLines()[0].GetKey(EField::Film) == INDEX_NONE
	         && Clipboard.GetLines()[0].bIsEnabled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerForLineTest, "RTS.WorldBuilder.TriggerForLine", WorldBuilderFilmListTestsPrivate::Flags)

bool FWorldBuilderTriggerForLineTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmListTestsPrivate;
	FBench Bench;
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	FWorldBuilderTriggerEditor& Commands = Bench.Editor.GetTriggers();
	Commands.AddTrigger();
	const int32 First = Commands.GetSelectedTrigger();
	TestFalse(TEXT("A line without a trigger in it"), Commands.AddTriggerForLine());
	Commands.AddStatement(EKind::RunTrigger);
	const FWorldBuilderMission Before = Mission;
	const FWorldBuilderStatementPlace Place = Commands.GetPlace();
	TestTrue(TEXT("The line gets a trigger"), Commands.AddTriggerForLine() && Mission.Triggers.Num() == 2);
	TestTrue(TEXT("The line stays chosen"), Commands.GetSelectedTrigger() == First && Commands.GetPlace() == Place);
	TestEqual(TEXT("It names the new trigger"), Commands.GetStatement()->TriggerId, Mission.Triggers[1].Id);
	Bench.Undo();
	TestTrue(TEXT("Both are one step of undo"), Mission == Before);
	return true;
}

#endif
