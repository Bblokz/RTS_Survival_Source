// Copyright (C) Bas Blokzijl - All rights reserved.

// Camera flights, titles, the text of the end screen, crates, given strikes and capture points in triggers, and what a map
// keeps for them, without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderStrikeAbilities.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderFilmTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using EType = EWorldBuilderFieldType;
	using ESide = EWorldBuilderTriggerSide;
	using EStrike = EWorldBuilderStrike;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 RegionKey = 11;
	constexpr int32 Seed = 1945;
	constexpr float LookSeconds = 2.f;
	constexpr int32 OldVersion = 4;
	constexpr int32 AtmosphereVersion = 6;
	constexpr int32 FilmVersion = 7;
	constexpr int32 TitleLength = 40;
	constexpr int32 EndTextLength = 120;
	const FVector2D RegionPlace(9000.0, 9000.0);

	// Everything that came with version 7, in the order of the enum.
	constexpr EKind First = EKind::FlyCamera;
	constexpr EKind Last = EKind::CaptureIsHeld;

	TArray<FWorldBuilderStatementInfo> ListFilmKinds()
	{
		return WorldBuilderStatements::GetAll().FilterByPredicate([](const FWorldBuilderStatementInfo& Info)
		{
			return Info.Kind >= First && Info.Kind <= Last;
		});
	}

	/** A match in which the test does the capturing. */
	class FCaptureWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Captures = 0;
		bool bIsHeld = false;
		TArray<FWorldBuilderStatement> Done;

		virtual int32 CountUnitsIn(int32, ESide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, ESide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 CountCaptures(const int32 Key, const ESide Asked) const override
		{
			return Key == RegionKey && Asked == ESide::Players ? Captures : 0;
		}
		virtual bool GetHoldsCapture(const int32 Key, const ESide Asked) const override
		{
			return Key == RegionKey && Asked == ESide::Players && bIsHeld;
		}
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			return INDEX_NONE;
		}
	};

	/** @return Whether a trigger with this condition runs at the start. */
	bool GetRunsAtStart(FCaptureWorld& World, const FWorldBuilderStatement& Condition)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		Trigger.Conditions = {Condition};
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		Runner.Advance(LookSeconds);
		return Runner.GetRuns(0) > 0;
	}

	FWorldBuilderMission MakeRegionMission()
	{
		FWorldBuilderMission Mission;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = RegionKey;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(1000.0, 1000.0);
		Region.Position = RegionPlace;
		return Mission;
	}

	/** @return Whether the bytes were read without a problem. */
	bool ReadTriggers(FWorldBuilderMission& Written, FWorldBuilderMission& OutRead)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::Serialize(Writer, Written);
		OutRead = MakeRegionMission();
		FMemoryReader Reader(Bytes);
		WorldBuilderTriggerFile::Serialize(Reader, OutRead);
		return not Reader.IsError() && Reader.AtEnd();
	}

	/** Gives a field a value that a new statement does not have. */
	void MakeFieldUnusual(FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Field)
	{
		switch (WorldBuilderFields::GetType(Field.Field))
		{
		case EType::Key:
			Statement.SetKey(Field.Field, Field.Field == EField::Film ? WorldBuilderShotLimits::MaxFlight : RegionKey);
			return;
		case EType::Number:
			Statement.SetNumber(Field.Field, FMath::IsNearlyEqual(Statement.GetNumber(Field.Field), Field.Max) ? Field.Min : Field.Max);
			return;
		case EType::Text:
			Statement.EditText(Field.Field) = Field.Field == EField::DateText ? TEXT("April 1945") : TEXT("The last bridge");
			return;
		case EType::Choice:
			Statement.SetChoice(Field.Field, Field.Field == EField::Side ? static_cast<uint8>(ESide::SecondPlayer)
				: static_cast<uint8>(WorldBuilderFields::GetChoiceCount(Field.Field) - 1));
			return;
		default:
			return;
		}
	}

	FWorldBuilderStatement MakeUnusualFilm(const FWorldBuilderStatementInfo& Info)
	{
		FWorldBuilderStatement Statement = MakeStatement(Info.Kind);
		for (const FWorldBuilderFieldInfo& Field : Info.Fields)
		{
			MakeFieldUnusual(Statement, Field);
		}
		return Statement;
	}

	/** @return A mission of one trigger with this statement in the list where it belongs. */
	FWorldBuilderMission MakeMissionOf(const FWorldBuilderStatement& Statement)
	{
		FWorldBuilderMission Mission = MakeRegionMission();
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {}, {});
		Trigger.GetStatements(WorldBuilderStatements::Get(Statement.Kind).Role).Add(Statement);
		Mission.Triggers = {Trigger};
		return Mission;
	}

	int32 ReadVersionOf(const FWorldBuilderDocument& Document)
	{
		const TArray<uint8> File = Document.ToBytes();
		// Behind the four letters of the kind of file.
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}

	TSharedRef<FWorldBuilderDocument> MakeEmptyMission()
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), ComponentsPerSide);
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		Document->Header.Type = EWorldBuilderMapType::Mission;
		return Document;
	}

	TSharedPtr<FWorldBuilderDocument> ReadMapAgain(const FWorldBuilderDocument& Document)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
	}

	FWorldBuilderShot MakeShotOf(const int32 Flight)
	{
		FWorldBuilderShot Shot;
		Shot.Flight = Flight;
		return Shot;
	}

	TArray<int32> ListFlights(const TArray<FWorldBuilderShot>& Shots)
	{
		TArray<int32> Flights;
		for (const FWorldBuilderShot& Shot : Shots)
		{
			Flights.Add(Shot.Flight);
		}
		return Flights;
	}

	/** @return How many errors the map check has for a line, and how many pieces of advice. */
	FIntPoint JudgeFilmLine(FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderStatement& Line)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		Trigger.GetStatements(WorldBuilderStatements::Get(Line.Kind).Role) = {Line};
		Document.Mission.Triggers = {Trigger};
		FIntPoint Found = FIntPoint::ZeroValue;
		for (const FWorldBuilderTriggerIssue& Each : WorldBuilderTriggerCheck::Find(Document, Catalog))
		{
			const bool bIsAboutLine = Each.TriggerId == 1 && Each.Place.Index != INDEX_NONE;
			Found.X += bIsAboutLine && Each.Issue.bIsError ? 1 : 0;
			Found.Y += bIsAboutLine && not Each.Issue.bIsError ? 1 : 0;
		}
		return Found;
	}

	const FIntPoint Good(0, 0);
	const FIntPoint OneError(1, 0);
	const FIntPoint OneAdvice(0, 1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmRunTest, "RTS.WorldBuilder.FilmRuns", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderFilmRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	TArray<FWorldBuilderStatement> Actions;
	for (const FWorldBuilderStatementInfo& Info : ListFilmKinds())
	{
		if (Info.Role == EWorldBuilderStatementRole::Action)
		{
			Actions.Add(MakeUnusualFilm(Info));
		}
	}
	constexpr int32 NewActions = 5;
	TestEqual(TEXT("Every new action"), Actions.Num(), NewActions);
	FCaptureWorld World;
	FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed);
	Runner.Advance(LookSeconds);
	TestTrue(TEXT("The match gets each of them as it stands in the map"), World.Done == Actions);

	for (const EKind Kind : {EKind::SetEndText, EKind::LoseMatch})
	{
		TestTrue(TEXT("Both players read why the match ended"), WorldBuilderTriggerEffects::GetIsShown(Kind)
		         && WorldBuilderTriggerEffects::GetStaysVisible(Kind));
	}
	for (const EKind Kind : {EKind::DropCrate, EKind::GrantStrike})
	{
		TestFalse(TEXT("Not sent to the other player"), WorldBuilderTriggerEffects::GetIsShown(Kind));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCaptureAskTest, "RTS.WorldBuilder.CaptureAsks", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderCaptureAskTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	FCaptureWorld World;
	FWorldBuilderStatement Held = MakeStatement(EKind::CaptureIsHeld, RegionKey);
	TestFalse(TEXT("Nobody holds it"), GetRunsAtStart(World, Held));
	World.bIsHeld = true;
	TestTrue(TEXT("The players hold it"), GetRunsAtStart(World, Held));
	Held.bIsNegated = true;
	TestFalse(TEXT("The opposite"), GetRunsAtStart(World, Held));
	Held.bIsNegated = false;
	Held.Side = ESide::Enemy;
	TestFalse(TEXT("The enemy does not"), GetRunsAtStart(World, Held));

	FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::CaptureTaken, RegionKey)}, {MakeStatement(EKind::WinMatch)});
	Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
	FCaptureWorld Match;
	FWorldBuilderTriggerRunner Runner({Trigger}, Match, Seed);
	TArray<int32> Runs;
	for (const bool bIsTaken : {false, true, true, false, true})
	{
		Match.Captures += bIsTaken ? 1 : 0;
		Runner.Advance(LookSeconds);
		Runs.Add(Runner.GetRuns(0));
	}
	TestTrue(TEXT("Once for each capture"), Runs == TArray<int32>({0, 1, 2, 2, 3}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileTest, "RTS.WorldBuilder.FilmFile", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderFilmFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	constexpr float FarTooMuch = 1.0e6f;
	FWorldBuilderMission Loaded;
	for (const FWorldBuilderStatementInfo& Info : ListFilmKinds())
	{
		const FString Name = Info.Name.ToString();
		FWorldBuilderMission Mission = MakeMissionOf(MakeUnusualFilm(Info));
		TestTrue(Name + TEXT(" comes back with every value"), ReadTriggers(Mission, Loaded) && Loaded.Triggers == Mission.Triggers);
		TestTrue(Name + TEXT(" is not for older games"), WorldBuilderTriggers::GetNeedsFilmGame(Mission));
		const FWorldBuilderFieldInfo* const Number = Info.Fields.FindByPredicate([](const FWorldBuilderFieldInfo& Field)
		{
			return WorldBuilderFields::GetType(Field.Field) == EType::Number;
		});
		for (const float Odd : {FarTooMuch, -FarTooMuch})
		{
			if (not Number)
			{
				continue;
			}
			FWorldBuilderStatement Statement = MakeStatement(Info.Kind);
			Statement.SetNumber(Number->Field, Odd);
			Mission = MakeMissionOf(Statement);
			const bool bIsRead = ReadTriggers(Mission, Loaded) && Loaded.Triggers.Num() == 1;
			const float Kept = bIsRead ? Loaded.Triggers[0].GetStatements(Info.Role)[0].GetNumber(Number->Field) : Odd;
			TestTrue(FString::Printf(TEXT("%s: %f is in its limits"), *Name, Kept), Kept >= Number->Min && Kept <= Number->Max);
		}
	}

	FWorldBuilderStatement Title = MakeStatement(EKind::ShowTitle);
	Title.Text = FString::ChrN(EndTextLength, TEXT('a'));
	Title.DateText = FString::ChrN(EndTextLength, TEXT('b'));
	FWorldBuilderStatement End = MakeStatement(EKind::SetEndText);
	End.Text = FString::ChrN(2 * EndTextLength, TEXT('c'));
	FWorldBuilderStatement Gift = MakeStatement(EKind::GrantStrike);
	Gift.Side = ESide::Enemy;
	FWorldBuilderMission Mission = MakeRegionMission();
	Mission.Triggers = {MakeTrigger(1, {}, {Title, End, Gift})};
	if (not TestTrue(TEXT("Long texts are read"), ReadTriggers(Mission, Loaded) && Loaded.Triggers.Num() == 1))
	{
		return false;
	}
	const TArray<FWorldBuilderStatement>& Actions = Loaded.Triggers[0].Actions;
	TestEqual(TEXT("A title fits on the screen"), Actions[0].Text.Len(), TitleLength);
	TestEqual(TEXT("Its second line too"), Actions[0].DateText.Len(), TitleLength);
	TestEqual(TEXT("The end screen has room for its words"), Actions[1].Text.Len(), EndTextLength);
	TestTrue(TEXT("Only players get a button"), Actions[2].Side != ESide::Enemy);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmMapTest, "RTS.WorldBuilder.FilmMap", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderFilmMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	constexpr int32 ShotsBefore = 8;
	const TSharedRef<FWorldBuilderDocument> Map = MakeEmptyMission();
	Map->Mission.Shots.SetNum(ShotsBefore);
	TestEqual(TEXT("An intro of eight shots is for older games too"), ReadVersionOf(*Map), OldVersion);
	Map->Mission.Shots.AddDefaulted();
	TestEqual(TEXT("A longer one is not"), ReadVersionOf(*Map), FilmVersion);
	Map->Mission.Shots = {MakeShotOf(0), MakeShotOf(2), MakeShotOf(0), MakeShotOf(WorldBuilderShotLimits::MaxFlight)};
	TestEqual(TEXT("A flight is not"), ReadVersionOf(*Map), FilmVersion);
	TSharedPtr<FWorldBuilderDocument> Loaded = ReadMapAgain(*Map);
	TestTrue(TEXT("Each shot keeps its flight"), Loaded.IsValid() && Loaded->Mission.Shots == Map->Mission.Shots);
	Map->Mission.Shots[1].Flight = 200;
	Map->Mission.Shots[3].Flight = -3;
	Loaded = ReadMapAgain(*Map);
	TestTrue(TEXT("An odd flight becomes one that there is"), Loaded.IsValid()
	         && ListFlights(Loaded->Mission.Shots) == TArray<int32>({0, WorldBuilderShotLimits::MaxFlight, 0, 0}));

	Map->Mission = MakeRegionMission();
	FWorldBuilderGroup& Drop = Map->Mission.Groups.AddDefaulted_GetRef();
	Drop.Key = Map->TakeKey();
	Drop.Type = EWorldBuilderGroupType::AirDrop;
	TestEqual(TEXT("An air drop that stays is for older games too"), ReadVersionOf(*Map), OldVersion);
	Drop.Route.SetNum(WorldBuilderMissionLimits::MinPatrolPoints);
	Drop.Route[1].Position = RegionPlace;
	TestEqual(TEXT("One that patrols is not"), ReadVersionOf(*Map), FilmVersion);
	Loaded = ReadMapAgain(*Map);
	TestTrue(TEXT("Its stops come back"), Loaded.IsValid() && Loaded->Mission.Groups == Map->Mission.Groups);

	const auto ReadVersionWith = [](const EStrike Strike)
	{
		const TSharedRef<FWorldBuilderDocument> Other = MakeEmptyMission();
		FWorldBuilderStatement Call = MakeStatement(EKind::CallStrike, RegionKey);
		Call.Strike = Strike;
		Other->Mission = MakeMissionOf(Call);
		return ReadVersionOf(*Other);
	};
	TestEqual(TEXT("The freeze strike keeps its version"), ReadVersionWith(EStrike::FreezeStrike), AtmosphereVersion);
	for (const EStrike Strike : {EStrike::Minefield, EStrike::FlareCurtain, EStrike::FireBarrage, EStrike::Paratroopers})
	{
		TestEqual(TEXT("A new strike"), ReadVersionWith(Strike), FilmVersion);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClockTest, "RTS.WorldBuilder.FilmClock", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderFilmClockTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	constexpr float Length = 6.f;
	constexpr bool bIsLast = true;
	FWorldBuilderFilmClock Clock;
	TestTrue(TEXT("The first film"), Clock.TryAsk(0.0));
	TestTrue(TEXT("One of the same moment comes after it"), Clock.TryAsk(0.5));
	TestFalse(TEXT("It may wait for the screen"), Clock.GetIsTooLate(5.0));
	TestTrue(TEXT("But not for long"), Clock.GetIsTooLate(11.0));
	Clock.Begin(1.0, Length);
	TestTrue(TEXT("A later one waits for its turn"), Clock.TryAsk(4.0));
	TestFalse(TEXT("It plays"), Clock.GetRunsTooLong(1.0 + Length));
	TestTrue(TEXT("The screen comes back, whatever happens"), Clock.GetRunsTooLong(1.0 + Length + 11.0));
	Clock.End(7.0, not bIsLast);
	TestTrue(TEXT("The fourth in a row"), Clock.TryAsk(8.0));
	TestFalse(TEXT("The fifth is left out"), Clock.TryAsk(8.5));
	TestFalse(TEXT("It has just begun to wait"), Clock.GetIsTooLate(16.0));
	Clock.Begin(8.0, Length);
	Clock.End(14.0, bIsLast);
	TestFalse(TEXT("The player gets some time"), Clock.TryAsk(15.0));
	TestTrue(TEXT("Then another film may come"), Clock.TryAsk(20.0));
	Clock.Begin(20.0, Length);
	Clock.End(26.0, bIsLast);
	TestTrue(TEXT("A title right after a flight is no repetition yet"), Clock.TryAsk(27.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderStrikeTableTest, "RTS.WorldBuilder.StrikeTable", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderStrikeTableTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	for (int32 Index = 0; Index < WorldBuilderFields::GetChoiceCount(EField::Strike); ++Index)
	{
		const EStrike Strike = static_cast<EStrike>(Index);
		if (Strike == EStrike::FreezeStrike)
		{
			TestFalse(TEXT("The freeze strike is no ability"), WorldBuilderStrikes::GetCanBeGiven(Strike));
			continue;
		}
		TestTrue(TEXT("The players can get it"), WorldBuilderStrikes::GetCanBeGiven(Strike) && WorldBuilderStrikes::GetHasArmy(Strike, false));
		for (const bool bIsSoviet : {false, true})
		{
			const EGlobalAbility Type = WorldBuilderStrikeAbilities::Get(Strike, bIsSoviet);
			const bool bHasOne = Type != EGlobalAbility::GA_None;
			const FString What = FString::Printf(TEXT("Strike %d of %s"), Index, bIsSoviet ? TEXT("the Soviets") : TEXT("the Germans"));
			TestEqual(What + TEXT(": the builder offers what the match can do"), WorldBuilderStrikes::GetHasArmy(Strike, bIsSoviet), bHasOne);
			TestTrue(What + TEXT(": the game has the ability"), not bHasOne || IsValid(WorldBuilderStrikeAbilities::Copy(Type)));
			const UGlobalAbility* const Copied = bHasOne ? WorldBuilderStrikeAbilities::Copy(Type) : nullptr;
			TestTrue(What + TEXT(": it knows what it is, for the second PC"), not Copied || Copied->GetAbilityType() == Type);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmCheckTest, "RTS.WorldBuilder.FilmCheck", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderFilmCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	const FName Bunker(TEXT("test_bunker"));
	const TSharedRef<FWorldBuilderDocument> Map = MakeEmptyMission();
	Map->Mission = MakeRegionMission();
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
	Entry.Id = Bunker;
	Entry.Category = EWorldBuilderCategory::CapturePoints;
	const auto TestLine = [&](const TCHAR* const What, const FWorldBuilderStatement& Line, const FIntPoint& Expected)
	{
		const FIntPoint Found = JudgeFilmLine(*Map, *Catalog, Line);
		TestTrue(FString::Printf(TEXT("%s: %d errors, %d advice"), What, Found.X, Found.Y), Found == Expected);
	};

	FWorldBuilderStatement Fly = MakeStatement(EKind::FlyCamera);
	Fly.Number = 2;
	Map->Mission.Shots = {MakeShotOf(0), MakeShotOf(1)};
	TestLine(TEXT("A flight without shots"), Fly, OneError);
	Map->Mission.Shots.Add(MakeShotOf(2));
	TestLine(TEXT("A flight"), Fly, Good);
	Map->Header.Type = EWorldBuilderMapType::Coop;
	TestLine(TEXT("A flight for two players"), Fly, Good);
	FWorldBuilderStatement Title = MakeStatement(EKind::ShowTitle);
	Title.Text = TEXT("The last bridge");
	Title.DateText = TEXT("April 1945");
	TestLine(TEXT("A title for two players"), Title, Good);
	TestLine(TEXT("A button for two players"), MakeStatement(EKind::GrantStrike), OneAdvice);
	Map->Header.Type = EWorldBuilderMapType::Mission;

	FWorldBuilderStatement Call = MakeStatement(EKind::CallStrike, RegionKey);
	Call.Strike = EStrike::FireBarrage;
	TestLine(TEXT("Fire of a player"), Call, Good);
	Call.Side = ESide::Enemy;
	TestLine(TEXT("Fire of the enemy"), Call, OneError);
	Call.Strike = EStrike::Paratroopers;
	TestLine(TEXT("Paratroopers of the enemy"), Call, Good);
	FWorldBuilderStatement Gift = MakeStatement(EKind::GrantStrike);
	TestLine(TEXT("A button for a strike"), Gift, Good);
	Gift.Strike = EStrike::FreezeStrike;
	TestLine(TEXT("A button for the freeze strike"), Gift, OneError);
	TestLine(TEXT("A crate without a place"), MakeStatement(EKind::DropCrate), OneError);
	TestLine(TEXT("A crate"), MakeStatement(EKind::DropCrate, RegionKey), Good);
	TestLine(TEXT("An end without words"), MakeStatement(EKind::SetEndText), OneError);

	for (const EKind Kind : {EKind::CaptureTaken, EKind::CaptureIsHeld})
	{
		const FWorldBuilderStatement Line = MakeStatement(Kind, RegionKey);
		Map->Objects.Reset();
		FWorldBuilderObject& Object = Map->Objects.AddDefaulted_GetRef();
		Object.Position = RegionPlace;
		Object.CatalogId = TEXT("supply_crane");
		TestLine(TEXT("A crane is no capture point"), Line, OneError);
		Object.CatalogId = Bunker;
		TestLine(TEXT("A bunker"), Line, Good);
		Object.Position = -RegionPlace;
		TestLine(TEXT("A bunker somewhere else"), Line, OneError);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmEditTest, "RTS.WorldBuilder.FilmEdit", WorldBuilderFilmTestsPrivate::Flags)

bool FWorldBuilderFilmEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeEmptyMission();
	Map->Mission = MakeRegionMission();
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Map, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	Commands.AddTrigger();
	const TArray<FWorldBuilderStatementInfo> Kinds = ListFilmKinds();
	TestEqual(TEXT("All of them"), Kinds.Num(), static_cast<int32>(Last) - static_cast<int32>(First) + 1);
	for (const FWorldBuilderStatementInfo& Info : Kinds)
	{
		const FString Name = Info.Name.ToString();
		if (not TestTrue(Name + TEXT(" can be added"), Commands.AddStatement(Info.Kind) && Commands.GetStatement()->Kind == Info.Kind))
		{
			continue;
		}
		TestFalse(Name + TEXT(" is found by other words"), WorldBuilderStatements::GetSearchWords(Info.Kind).IsEmpty());
		const FString Line = WorldBuilderStatementTexts::GetSentence(*Map, Catalog, *Commands.GetStatement()).ToString();
		TestTrue(Line + TEXT(" has all its values"), not Line.IsEmpty() && not Line.Contains(TEXT("{")));
	}

	Map->Mission.Shots = {MakeShotOf(0), MakeShotOf(1), MakeShotOf(0), MakeShotOf(1)};
	TestEqual(TEXT("The shots of flight 1"), WorldBuilderShots::ListFlight(Map->Mission.Shots, 1).Num(), 2);
	TestTrue(TEXT("Flight 2 has none"), WorldBuilderShots::ListFlight(Map->Mission.Shots, 2).IsEmpty());
	TestEqual(TEXT("The shot before it in the flight"), Editor.FindShotBefore(3), 1);
	TestEqual(TEXT("The first of a flight has none"), Editor.FindShotBefore(1), static_cast<int32>(INDEX_NONE));
	Map->Mission.Shots[3].Caption = TEXT("Late");
	Editor.MoveShotUp(3);
	TestTrue(TEXT("A shot moves within its flight"), Map->Mission.Shots[1].Caption == TEXT("Late") && Editor.GetSelectedShot() == 1
	         && ListFlights(Map->Mission.Shots) == TArray<int32>({0, 1, 0, 1}));
	Editor.AddShot(FWorldBuilderView());
	TestTrue(TEXT("A new shot joins the flight of the selected one"),
	         ListFlights(Map->Mission.Shots) == TArray<int32>({0, 1, 1, 0, 1}) && Editor.GetSelectedShot() == 2);
	return true;
}

#endif
