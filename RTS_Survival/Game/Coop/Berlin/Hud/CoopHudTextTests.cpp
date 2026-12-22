#include "CoopHudText.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

namespace CoopHudTextTests
{
	using StageId = EBerlinStage;
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FCoopHudText Authored{INVTEXT("Title"), INVTEXT("Rule.")};

	FCoopHudPlate Plate(const StageId Stage, const uint32 Detail, const uint32 Progress = 0, const uint32 Target = 0)
	{
		FCoopHudPlate Result;
		Result.Stage = uint32(Stage);
		Result.Detail = Detail;
		Result.Progress = Progress;
		Result.Target = Target;
		return Result;
	}

	FString Title(const FCoopHudPlate& Plate)
	{
		return CoopHudText::MakePlate(Authored, FText::GetEmpty(), Plate).Title.ToString();
	}

	FString Description(const FCoopHudPlate& Plate)
	{
		const FText Patrols = INVTEXT("{Count} {Count}|plural(one=unit remains,other=units remain).");
		return CoopHudText::MakePlate(Authored, Patrols, Plate).Description.ToString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudWordingTest, "RTS.Coop.Berlin.Hud.WordingLikeSinglePlayer", CoopHudTextTests::Flags)

bool FCoopHudWordingTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTextTests;
	const auto Keep = Plate(StageId::KeepHQ, 0);
	TestEqual(TEXT("HQ title as authored"), Title(Keep), TEXT("Title"));
	TestEqual(TEXT("HQ rule as authored"), Description(Keep), TEXT("Rule."));
	TestEqual(TEXT("Before the patrols"), Description(Plate(StageId::StayUndetected, CoopDetail::PatrolsUnseen)), TEXT("Rule."));
	TestEqual(TEXT("One patrol unit"), Description(Plate(StageId::StayUndetected, CoopDetail::PatrolsRemain, 1)),
		TEXT("Rule.\n1 unit remains."));
	TestEqual(TEXT("Patrols dead"), Description(Plate(StageId::StayUndetected, CoopDetail::PatrolsGone)),
		TEXT("Rule.\nThe Soviet patrols are gone. Stay quiet."));
	const auto Runners = Plate(StageId::StopRunners, 0, 2);
	TestEqual(TEXT("Runner title"), Title(Runners), TEXT("Title"));
	TestEqual(TEXT("Runners"), Description(Runners), TEXT("Rule. Runners left: 2"));
	const auto Response = [](const uint32 Detail)
	{
		return Description(Plate(StageId::ResponseForce, Detail));
	};
	TestEqual(TEXT("Alarm before its film"), Response(CoopDetail::ResponseUnseen), TEXT("Rule."));
	TestTrue(TEXT("Response force"), Response(CoopDetail::ResponseComing).EndsWith(TEXT("by rail and by road, straight at your base.")));
	TestTrue(TEXT("Trains held back"), Response(CoopDetail::ResponseDelayed).EndsWith(TEXT("holds their trains back for now.")));
	const auto Yard = Plate(StageId::RailYard, 0, 1, 2);
	TestEqual(TEXT("Yard title"), Title(Yard), TEXT("Title"));
	TestTrue(TEXT("Yard"), Description(Yard).EndsWith(TEXT("before the alarm. Targets left: 1")));
	TestEqual(TEXT("Reichstag"), Title(Plate(StageId::RaidReichstag, 0, 1, 3)),
		TEXT("Shield buildings destroyed:  <Text_SubTitle>1/3</>"));
	TestEqual(TEXT("Forge"), Title(Plate(StageId::ForgeStation, 0, 0, 3)),
		TEXT("Station parts destroyed:  <Text_Accent>0/3</>"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudRelayWordingTest, "RTS.Coop.Berlin.Hud.RelayAndRailWording", CoopHudTextTests::Flags)

bool FCoopHudRelayWordingTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTextTests;
	constexpr uint32 Done = 12999;
	constexpr uint32 Total = 150000;
	const auto Relay = [](const uint32 Detail)
	{
		return Description(Plate(StageId::HoldRelay, Detail, Done, Total));
	};
	TestEqual(TEXT("Relay untouched"), Relay(CoopDetail::RelayWaiting), TEXT("Rule."));
	TestEqual(TEXT("Transfer"), Relay(CoopDetail::RelayRunning), TEXT("Pulling the survey data: 12 / 150 s"));
	TestEqual(TEXT("Contested"), Relay(CoopDetail::RelayContested), TEXT("Transfer paused: enemy infantry in the bunker."));
	TestEqual(TEXT("Empty"), Relay(CoopDetail::RelayEmpty), TEXT("Transfer paused: move infantry into the bunker."));
	constexpr uint32 Waves = 5;
	const auto Prep = Plate(StageId::Counterattack, 0, 0, Waves);
	const auto Second = Plate(StageId::Counterattack, 2, 1, Waves);
	const auto Rest = Plate(StageId::Counterattack, CoopDetail::RailSurvivors + 7, Waves - 1, Waves);
	TestEqual(TEXT("Preparing"), Title(Prep), TEXT("Brace for the rail assault"));
	TestEqual(TEXT("Waves"), Title(Second), TEXT("Hold out against the rail assault"));
	TestEqual(TEXT("Survivors"), Title(Rest), TEXT("Kill remaining Soviet forces <Text_SubTitle>7</>"));
	TestEqual(TEXT("First clock"), CoopHudText::MakeTimerLabel(Authored.Title, &Prep).ToString(), TEXT("Rail assault arrives in"));
	TestEqual(TEXT("Next clock"), CoopHudText::MakeTimerLabel(Authored.Title, &Second).ToString(), TEXT("Next train (3/5) in"));
	TestEqual(TEXT("Other clock"), CoopHudText::MakeTimerLabel(Authored.Title, nullptr).ToString(), TEXT("Title"));
	return true;
}

#endif
