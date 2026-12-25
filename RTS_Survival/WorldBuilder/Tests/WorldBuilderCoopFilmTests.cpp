// Copyright (C) Bas Blokzijl - All rights reserved.

// Films in a co-op match without a level: how both PCs hear of them, and how long the host waits for the intro.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCoopIntro.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderIntro.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderCoopFilmTestsPrivate
{
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bFromHost = true;
	constexpr bool bHasBegun = true;

	/** @return How many films a PC plays after one look at the list of the host. */
	int32 CountNewFilms(FWorldBuilderShownReader& Reader, const FWorldBuilderShownActions& Host, const EKind Kind)
	{
		int32 Count = 0;
		Reader.Read(Host.GetAll(), bFromHost, [&Count, Kind](const FWorldBuilderShownAction&, const bool bIsOld)
		{
			Count += not bIsOld || WorldBuilderTriggerEffects::GetStaysVisible(Kind) ? 1 : 0;
		});
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCoopFilmShownTest, "RTS.WorldBuilder.CoopFilmShown", WorldBuilderCoopFilmTestsPrivate::Flags)

bool FWorldBuilderCoopFilmShownTest::RunTest(const FString&)
{
	using namespace WorldBuilderCoopFilmTestsPrivate;
	for (const EKind Kind : {EKind::FlyCamera, EKind::ShowTitle})
	{
		TestTrue(TEXT("Both players see it"), WorldBuilderTriggerEffects::GetIsShown(Kind));
		TestFalse(TEXT("It passes"), WorldBuilderTriggerEffects::GetStaysVisible(Kind));

		FWorldBuilderShownActions Host;
		FWorldBuilderShownReader Player;
		TestEqual(TEXT("Nothing at the start"), CountNewFilms(Player, Host, Kind), 0);
		Host.Add(0, 0, WorldBuilderTriggerEffects::GetStaysVisible(Kind), 1.0);
		TestEqual(TEXT("Who is there sees it"), CountNewFilms(Player, Host, Kind), 1);
		TestEqual(TEXT("Only once"), CountNewFilms(Player, Host, Kind), 0);
		FWorldBuilderShownReader Late;
		TestEqual(TEXT("Who comes later does not"), CountNewFilms(Late, Host, Kind), 0);
		Host.Add(0, 0, WorldBuilderTriggerEffects::GetStaysVisible(Kind), 2.0);
		TestEqual(TEXT("A trigger that repeats plays it again"), CountNewFilms(Player, Host, Kind), 1);
		TestEqual(TEXT("Then for the late one too"), CountNewFilms(Late, Host, Kind), 1);
		Host.ForgetOld(2.0 + FWorldBuilderShownActions::KeepSeconds + 1.0);
		TestTrue(TEXT("The host forgets it"), Host.GetAll().IsEmpty());
	}

	FWorldBuilderStatement Title = WorldBuilderTriggerTestParts::MakeStatement(EKind::ShowTitle);
	Title.Text = TEXT("Village ") + WorldBuilderVariableTexts::MakeMark(1);
	FWorldBuilderShownAction Shown;
	Shown.Words = {TEXT("7")};
	TestEqual(TEXT("The word of the host stands in the title"), WorldBuilderTriggerEffects::Fill(Title, Shown).Text, FString(TEXT("Village 7")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCoopFilmToolTest, "RTS.WorldBuilder.CoopFilmTool", WorldBuilderCoopFilmTestsPrivate::Flags)

bool FWorldBuilderCoopFilmToolTest::RunTest(const FString&)
{
	TestTrue(TEXT("Missions have films"), WorldBuilderTools::Get(EWorldBuilderMapType::Mission).Contains(EWorldBuilderTool::Intro));
	TestTrue(TEXT("Co-op maps too"), WorldBuilderTools::Get(EWorldBuilderMapType::Coop).Contains(EWorldBuilderTool::Intro));
	TestFalse(TEXT("Skirmish maps do not"), WorldBuilderTools::Get(EWorldBuilderMapType::Skirmish).Contains(EWorldBuilderTool::Intro));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCoopIntroTest, "RTS.WorldBuilder.CoopIntro", WorldBuilderCoopFilmTestsPrivate::Flags)

bool FWorldBuilderCoopIntroTest::RunTest(const FString&)
{
	using namespace WorldBuilderCoopFilmTestsPrivate;
	constexpr double Start = 100.0;
	constexpr float ShotSeconds = 4.f;
	constexpr double MostSpareSeconds = 5.0;
	FWorldBuilderShot Shot;
	Shot.Seconds = ShotSeconds;
	const TArray<FMissionCameraTourShot> Tour = WorldBuilderIntro::MakeTour({Shot, Shot}, [](const FVector2D&) { return 0.0; });
	const float Length = WorldBuilderIntro::GetTourSeconds(Tour);
	TestTrue(TEXT("The way back to the player's view counts"), Length > ShotSeconds * Tour.Num());

	FWorldBuilderCoopIntroClock Clock;
	TestFalse(TEXT("Not over before it begins"), Clock.GetHasBegun() || Clock.GetIsOver(Start));
	Clock.Begin(Start, Length);
	TestTrue(TEXT("It has begun"), Clock.GetHasBegun());
	TestFalse(TEXT("The match waits until the last shot has ended"), Clock.GetIsOver(Start + Length));
	TestTrue(TEXT("But no longer, whatever the other PC does"), Clock.GetIsOver(Start + Length + MostSpareSeconds));

	FWorldBuilderCoopIntroReader Player;
	TestFalse(TEXT("The host has said nothing"), Player.GetBeginsNow(not bFromHost, not bHasBegun));
	TestFalse(TEXT("The intro has not begun"), Player.GetBeginsNow(bFromHost, not bHasBegun));
	TestTrue(TEXT("It begins"), Player.GetBeginsNow(bFromHost, bHasBegun));
	TestFalse(TEXT("Once"), Player.GetBeginsNow(bFromHost, bHasBegun));
	FWorldBuilderCoopIntroReader Late;
	TestFalse(TEXT("Who comes later waits for the host"), Late.GetBeginsNow(not bFromHost, not bHasBegun));
	TestFalse(TEXT("And has missed the intro"), Late.GetBeginsNow(bFromHost, bHasBegun));
	TestFalse(TEXT("For good"), Late.GetBeginsNow(bFromHost, bHasBegun));
	return true;
}

#endif
