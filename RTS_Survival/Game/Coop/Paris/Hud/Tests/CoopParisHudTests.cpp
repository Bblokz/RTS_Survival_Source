// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Coop/Paris/Hud/CoopParisHudModel.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Coop/Paris/Hud/CoopParisCueQueue.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"

#if WITH_DEV_AUTOMATION_TESTS

// Expected texts are those of Tools/ParisMap/cinema/stages.json.
namespace CoopParisHudTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 MetroSeconds = 20;

	FCoopParisStageText Make(const ECoopParisStage Stage, const FCoopParisSnapshot& Snapshot, const int64 Now = 1000)
	{
		return CoopParisHudModel::MakeStageText(Stage, {INVTEXT("Title"), INVTEXT("Text")}, Snapshot, Now, MetroSeconds);
	}

	FCoopParisCueRow MakeCue(const uint16 Cue, const uint16 Serial, const int64 At, const uint8 Audience = 3)
	{
		FCoopParisCueRow Row;
		Row.Cue = Cue;
		Row.Serial = Serial;
		Row.At = At;
		Row.Audience = Audience;
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudCrownTextTest, "RTS.Coop.Paris.Hud.CrownTexts", CoopParisHudTests::Flags)
bool FCoopParisHudCrownTextTest::RunTest(const FString&)
{
	using namespace CoopParisHudTests;
	FCoopParisSnapshot Snapshot;
	Snapshot.Hold = 0.601f;
	TestEqual(TEXT("No crown"), Make(ECoopParisStage::ThreeCrowns, Snapshot).Description.ToString(),
		FString(TEXT("Soviet hold: 61%\nTake two crowns to bring the hold down.")));
	Snapshot.PlayerFlags = 1;
	TestEqual(TEXT("One crown"), Make(ECoopParisStage::ThreeCrowns, Snapshot).Description.ToString(),
		FString(TEXT("Soviet hold: 61%\nCrowns: 1/3 (Tower). Take one more to bring the hold down.")));
	Snapshot.PlayerFlags = 7;
	Snapshot.Swallowed = CoopParis::Bit(ECoopParisCrown::Arc);
	Snapshot.SovietHeadquartersGoneAt = 500;
	TestEqual(TEXT("Swallowed, and the HQ is gone"), Make(ECoopParisStage::ThreeCrowns, Snapshot).Description.ToString(),
		FString(TEXT("Soviet hold: 61%\nCrowns: 2/3 (Tower, Invalides)\n"
			"The Purple Death covers the Arc de Triomphe. Clear it to use that crown.\nSoviet HQ destroyed: hold -25%")));
	TestFalse(TEXT("The HQ is news for 10 s"),
		Make(ECoopParisStage::ThreeCrowns, Snapshot, 10500).Description.ToString().Contains(TEXT("destroyed")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudStageTextTest, "RTS.Coop.Paris.Hud.StageTexts", CoopParisHudTests::Flags)
bool FCoopParisHudStageTextTest::RunTest(const FString&)
{
	using namespace CoopParisHudTests;
	FCoopParisSnapshot Snapshot;
	TestEqual(TEXT("A quiet HQ keeps its text"), Make(ECoopParisStage::KeepHQs, Snapshot).Description.ToString(), FString(TEXT("Text")));
	Snapshot.AttackedHeadquarters = 2;
	Snapshot.HeadquartersPercent[1] = 43;
	TestEqual(TEXT("North is attacked"), Make(ECoopParisStage::KeepHQs, Snapshot).Description.ToString(),
		FString(TEXT("The north bank HQ is under attack: 43%")));
	Snapshot.Nests[1] = {ECoopParisNestPhase::Warned, ECoopParisCrown::Invalides, 13001, 255};
	TestEqual(TEXT("Warning"), Make(ECoopParisStage::NestSecond, Snapshot).Description.ToString(),
		FString(TEXT("Keep infantry away from the shaft at Les Invalides: 13 s")));
	Snapshot.Nests[1].Phase = ECoopParisNestPhase::Alive;
	TestEqual(TEXT("Alive"), Make(ECoopParisStage::NestSecond, Snapshot).Title.ToString(),
		FString(TEXT("Kill the nest at Les Invalides")));
	TestFalse(TEXT("Unknown health is left out"),
		Make(ECoopParisStage::NestSecond, Snapshot).Description.ToString().Contains(TEXT("Nest:")));
	Snapshot.Nests[1].HealthPercent = 80;
	TestTrue(TEXT("Known health"),
		Make(ECoopParisStage::NestSecond, Snapshot).Description.ToString().EndsWith(TEXT("Nest: 80%")));
	TestFalse(TEXT("A nest without roots does not name them"),
		Make(ECoopParisStage::NestSecond, Snapshot).Description.ToString().Contains(TEXT("roots")));
	Snapshot.Nests[1].Roots = 3;
	TestTrue(TEXT("Standing roots"),
		Make(ECoopParisStage::NestSecond, Snapshot).Description.ToString().Contains(TEXT("Cut them first: 3 left")));
	Snapshot.Nests[0] = {ECoopParisNestPhase::Dead, ECoopParisCrown::Tower, 0, 0};
	TestEqual(TEXT("Dead"), Make(ECoopParisStage::NestFirst, Snapshot).Description.ToString(), FString(TEXT("The Tower is clear.")));
	Snapshot.Metro = ECoopParisMetroState::Opening;
	Snapshot.MetroHeldMs = 7900;
	TestEqual(TEXT("The door"), Make(ECoopParisStage::LastMetro, Snapshot).Description.ToString(),
		FString(TEXT("Opening the door: 7/20 s")));
	Snapshot.LivingArteries = 5;
	TestEqual(TEXT("Arteries"), Make(ECoopParisStage::MotherNest, Snapshot).Description.ToString(),
		FString(TEXT("Shoot the soft part halfway along each artery.\nStill alive: 2")));
	Snapshot.LivingArteries = 0;
	TestEqual(TEXT("Heart of unknown health"), Make(ECoopParisStage::MotherNest, Snapshot).Description.ToString(),
		FString(TEXT("It lies under the Tower.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudPlateFadeTest, "RTS.Coop.Paris.Hud.PlateFades", CoopParisHudTests::Flags)
bool FCoopParisHudPlateFadeTest::RunTest(const FString&)
{
	constexpr ECoopParisStage Stage = ECoopParisStage::NestFirst;
	FCoopParisSnapshot Snapshot;
	ECoopParisStageState& State = Snapshot.Stages[static_cast<int32>(Stage) - 1];
	FCoopParisPlateFades Fades;
	Fades.Step(Snapshot, 0);
	TestEqual(TEXT("Hidden"), Fades.GetOpacity(Stage, 0), 0.f);
	State = ECoopParisStageState::Active;
	Fades.Step(Snapshot, 100);
	TestEqual(TEXT("Active"), Fades.GetOpacity(Stage, 100), 1.f);
	State = ECoopParisStageState::Completed;
	Fades.Step(Snapshot, 1000);
	TestEqual(TEXT("Stays to be read"), Fades.GetOpacity(Stage, 5000), 1.f);
	TestEqual(TEXT("Fades"), Fades.GetOpacity(Stage, 5400), 0.5f, 0.01f);
	TestEqual(TEXT("Gone"), Fades.GetOpacity(Stage, 6000), 0.f);
	FCoopParisPlateFades Returning;
	Returning.Step(Snapshot, 1000);
	TestEqual(TEXT("A returning guest does not see old plates"), Returning.GetOpacity(Stage, 1000), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudLineTest, "RTS.Coop.Paris.Hud.LinesAndMarks", CoopParisHudTests::Flags)
bool FCoopParisHudLineTest::RunTest(const FString&)
{
	FCoopParisMap Map;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		Map.Nests[Index] = FVector(Index, 1, 0);
		Map.WeakSpots[Index] = FVector(Index, 2, 0);
	}
	FCoopParisSnapshot Snapshot;
	Snapshot.Phase = ECoopParisPhase::Crowns;
	Snapshot.LivingArteries = 7;
	TestTrue(TEXT("Nothing at first"), CoopParisHudModel::MakeMarks(Snapshot, Map).IsEmpty());
	Snapshot.Nests[0] = {ECoopParisNestPhase::Warned, ECoopParisCrown::Arc, 30000, 255};
	constexpr int32 MetroSeconds = 20;
	const TArray<FCoopParisStateLine> Warned = CoopParisHudModel::MakeStateLines(Snapshot, 10500, MetroSeconds);
	TestTrue(TEXT("One line with the seconds"), Warned.Num() == 1 && Warned[0].Value.ToString() == TEXT("opens in 20 s"));
	const TArray<FCoopParisMark> Marks = CoopParisHudModel::MakeMarks(Snapshot, Map);
	TestTrue(TEXT("The shaft shakes"), Marks.Num() == 1 && Marks[0].Icon == EMinimapIconType::IncomingWaveBadge
		&& Marks[0].Location == FVector(1, 1, 0));
	Snapshot.Nests[0].Phase = ECoopParisNestPhase::Dead;
	Snapshot.Phase = ECoopParisPhase::MotherNest;
	Snapshot.LivingArteries = 5;
	Snapshot.Metro = ECoopParisMetroState::Found;
	TestEqual(TEXT("Station, two arteries and the heart"), CoopParisHudModel::MakeMarks(Snapshot, Map).Num(), 4);
	Snapshot.Metro = ECoopParisMetroState::Opening;
	Snapshot.MetroHeldMs = 7900;
	const TArray<FCoopParisStateLine> Lines = CoopParisHudModel::MakeStateLines(Snapshot, 14000, MetroSeconds);
	TestTrue(TEXT("Dead nest, metro door and arteries"), Lines.Num() == 3 && Lines[0].Look == ECoopParisLineLook::Done
		&& Lines[1].Value.ToString() == TEXT("7/20 s") && Lines[2].Value.ToString() == TEXT("1/3"));
	Snapshot.Metro = ECoopParisMetroState::Freed;
	TestEqual(TEXT("No station once it is free"), CoopParisHudModel::MakeMarks(Snapshot, Map).Num(), 3);
	Snapshot.NextSurgeAt = 20000;
	TestEqual(TEXT("Dead nest, arteries and surge"), CoopParisHudModel::MakeStateLines(Snapshot, 14000, MetroSeconds).Num(), 3);
	TestEqual(TEXT("No surge line once it has come"), CoopParisHudModel::MakeStateLines(Snapshot, 20000, MetroSeconds).Num(), 2);
	Snapshot.Result = ECoopParisResult::Victory;
	TestTrue(TEXT("Nothing after the end"), CoopParisHudModel::MakeStateLines(Snapshot, 14000, MetroSeconds).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudBarTest, "RTS.Coop.Paris.Hud.BarAndResult", CoopParisHudTests::Flags)
bool FCoopParisHudBarTest::RunTest(const FString&)
{
	FCoopParisSnapshot Snapshot;
	TestFalse(TEXT("Hidden while the columns arrive"), CoopParisHudModel::MakeBar(Snapshot, false).bIsShown);
	Snapshot.Phase = ECoopParisPhase::Crowns;
	Snapshot.PlayerFlags = 6;
	Snapshot.SovietFlags = 1;
	Snapshot.Swallowed = 4;
	Snapshot.AttackedCrowns = 3;
	Snapshot.Loss = 1.f;
	Snapshot.Hold = 0.0004f;
	FCoopParisBar Bar = CoopParisHudModel::MakeBar(Snapshot, false);
	TestTrue(TEXT("Shown"), Bar.bIsShown);
	TestEqual(TEXT("Never 0% too early"), Bar.Percent, 1);
	TestTrue(TEXT("Tower is Soviet"), Bar.Crowns[0] == ECoopParisCrownLook::Soviets);
	TestTrue(TEXT("Arc is ours"), Bar.Crowns[1] == ECoopParisCrownLook::Players);
	TestTrue(TEXT("Invalides is swallowed"), Bar.Crowns[2] == ECoopParisCrownLook::Swallowed);
	TestEqual(TEXT("Only our crowns raise an alarm"), static_cast<int32>(Bar.Attacked), 2);
	TestFalse(TEXT("Hidden during a film"), CoopParisHudModel::MakeBar(Snapshot, true).bIsShown);
	Snapshot.Hold = 0.5f;
	Snapshot.Swallowed = 0;
	Snapshot.PlayerFlags = 7;
	TestTrue(TEXT("Three crowns"), CoopParisHudModel::MakeBar(Snapshot, false).Speed == ECoopParisHoldSpeed::FallingFast);
	TestFalse(TEXT("No result while running"), CoopParisHudModel::GetShowsResult(Snapshot, false));
	Snapshot.Result = ECoopParisResult::Defeat;
	Snapshot.LostHeadquarters = 1;
	TestFalse(TEXT("Not over the last film"), CoopParisHudModel::GetShowsResult(Snapshot, true));
	TestTrue(TEXT("After it"), CoopParisHudModel::GetShowsResult(Snapshot, false));
	TestEqual(TEXT("South fell"), CoopParisHudModel::MakeResultText(Snapshot).Description.ToString(),
		FString(TEXT("The south bank HQ was destroyed.")));
	Snapshot.Result = ECoopParisResult::HostLeft;
	TestTrue(TEXT("A host who left ends any film"), CoopParisHudModel::GetShowsResult(Snapshot, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudCrownNewsTest, "RTS.Coop.Paris.Hud.CrownNews", CoopParisHudTests::Flags)
bool FCoopParisHudCrownNewsTest::RunTest(const FString&)
{
	const uint8 Arc = CoopParis::Bit(ECoopParisCrown::Arc);
	const uint8 Tower = CoopParis::Bit(ECoopParisCrown::Tower);
	FCoopParisSnapshot Snapshot;
	FCoopParisCrownNews News;
	Snapshot.PlayerFlags = Arc | Tower;
	News.Step(Snapshot, 1000, false);
	Snapshot.PlayerFlags = Tower;
	News.Step(Snapshot, 2000, true);
	TestEqual(TEXT("Not during a film"), static_cast<int32>(News.GetLost(Snapshot, 2000)), 0);
	News.Step(Snapshot, 3000, false);
	TestEqual(TEXT("After it"), static_cast<int32>(News.GetLost(Snapshot, 3000)), static_cast<int32>(Arc));
	TestTrue(TEXT("The card names it"), CoopParisHudModel::MakeStageText(ECoopParisStage::ThreeCrowns, {}, Snapshot, 3000,
		CoopParisHudTests::MetroSeconds, Arc).Description.ToString().Contains(TEXT("Lost: Arc")));
	TestEqual(TEXT("Old after 15 s"), static_cast<int32>(News.GetLost(Snapshot, 18000)), 0);
	Snapshot.Swallowed = Arc;
	TestEqual(TEXT("Overgrown has its own line"), static_cast<int32>(News.GetLost(Snapshot, 4000)), 0);
	Snapshot.Swallowed = 0;
	Snapshot.PlayerFlags = Arc | Tower;
	TestEqual(TEXT("Taken back"), static_cast<int32>(News.GetLost(Snapshot, 4000)), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudRootsLineTest, "RTS.Coop.Paris.Hud.RootsLineWaits", CoopParisHudTests::Flags)
bool FCoopParisHudRootsLineTest::RunTest(const FString&)
{
	using namespace CoopParisHudTests;
	constexpr uint16 Roots = 52;
	constexpr bool Speaking = true;
	// The cold mortar's warning speaks from 0 to 14 s; it does not come from this queue.
	FCoopParisCueQueue Queue;
	Queue.Receive({MakeCue(2, 1, 1000), MakeCue(Roots, 2, 2000)}, 2000, 1, Speaking);
	TestFalse(TEXT("The mortar's warning is not cut off"), Queue.Take(2000, Speaking, false).IsSet());
	TestFalse(TEXT("Nor later"), Queue.Take(13900, Speaking, false).IsSet());
	TestEqual(TEXT("Then the roots, which waited 12 s"), static_cast<int32>(Queue.Take(14000, false, false).Get(0)), 52);
	Queue.Receive({MakeCue(Roots, 3, 27000)}, 27000, 1, false);
	TestFalse(TEXT("No reminder right after it"), Queue.Take(27000, false, false).IsSet());
	Queue.Receive({MakeCue(Roots, 4, 40000)}, 40000, 1, false);
	TestEqual(TEXT("A later one is heard"), static_cast<int32>(Queue.Take(40000, false, false).Get(0)), 52);

	FCoopParisCueQueue Order;
	Order.Receive({MakeCue(2, 1, 0), MakeCue(39, 2, 0), MakeCue(Roots, 3, 0)}, 0, 1, Speaking);
	TestEqual(TEXT("Urgent ones first"), static_cast<int32>(Order.Take(100, false, false).Get(0)), 39);
	TestEqual(TEXT("Then the roots"), static_cast<int32>(Order.Take(200, false, false).Get(0)), 52);
	TestEqual(TEXT("Then the ordinary ones"), static_cast<int32>(Order.Take(300, false, false).Get(0)), 2);

	FCoopParisCueQueue Twice;
	Twice.Receive({MakeCue(Roots, 1, 0)}, 0, 1, Speaking);
	Twice.Receive({MakeCue(Roots, 2, 25000)}, 25000, 1, Speaking);
	TestEqual(TEXT("Its reminder renews it"), static_cast<int32>(Twice.Take(50000, false, false).Get(0)), 52);
	TestFalse(TEXT("And is not said again"), Twice.Take(50100, false, false).IsSet());

	FCoopParisCueQueue Late;
	Late.Receive({MakeCue(Roots, 1, 0), MakeCue(Roots, 2, 0)}, 0, 1, Speaking);
	TestFalse(TEXT("Too late after 30 s"), Late.Take(30100, false, false).IsSet());
	Late.Receive({MakeCue(Roots, 3, 31000)}, 31000, 1, Speaking);
	Late.Forget(Roots);
	TestFalse(TEXT("Left out once no nest has roots"), Late.Take(32000, false, false).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisHudCueQueueTest, "RTS.Coop.Paris.Hud.CueQueue", CoopParisHudTests::Flags)
bool FCoopParisHudCueQueueTest::RunTest(const FString&)
{
	using namespace CoopParisHudTests;
	FCoopParisCueQueue Queue;
	// 26 waits behind (3), 2 is next (2), 29 only fills a silence (4), 71 is for player 2 only.
	Queue.Receive({MakeCue(26, 1, 0), MakeCue(2, 2, 0), MakeCue(29, 3, 0), MakeCue(71, 4, 0, 2)}, 0, 1, false);
	TestEqual(TEXT("The nearer one first"), static_cast<int32>(Queue.Take(0, false, false).Get(0)), 2);
	TestFalse(TEXT("The next one waits"), Queue.Take(1000, true, false).IsSet());
	Queue.Receive({MakeCue(2, 2, 0), MakeCue(39, 5, 1000)}, 1000, 1, true);
	TestEqual(TEXT("An urgent one cuts it off"), static_cast<int32>(Queue.Take(1000, true, false).Get(0)), 39);
	Queue.Receive({MakeCue(59, 6, 1500)}, 1500, 1, true);
	TestFalse(TEXT("But not another urgent one"), Queue.Take(1500, true, false).IsSet());
	TestFalse(TEXT("Nothing starts in a film"), Queue.Take(2000, false, true).IsSet());
	TestEqual(TEXT("Urgent lines may be late"), static_cast<int32>(Queue.Take(20000, false, false).Get(0)), 59);
	TestFalse(TEXT("Others may not"), Queue.Take(20000, false, false).IsSet());
	FCoopParisCueQueue Returning;
	Returning.Receive({MakeCue(39, 1, 0), MakeCue(2, 2, 19000)}, 20000, 1, false);
	TestEqual(TEXT("A returning guest only hears fresh lines"), static_cast<int32>(Returning.Take(20000, false, false).Get(0)), 2);
	TestFalse(TEXT("And no old ones"), Returning.Take(20000, false, false).IsSet());
	return true;
}

#endif
