#include "CoopBerlinEffects.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../Hud/CoopBerlinHud.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicTypes.h"
#include "../../Missions/Host/CoopMissionHost.h"
#include "../../Missions/Host/CoopMissionFacts.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"

namespace CoopBerlinEffectTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 Host = 1;
	constexpr uint8 Guest = 2;
	constexpr uint8 Soviet = 3;

	struct FScenario
	{
		FCoopMissionHost Mission;
		FBerlinMissionFrame Frame;
		TArray<FBerlinEffect> Effects;

		bool Start()
		{
			FBerlinRules Rules;
			Rules.Waves = 1;
			Rules.Prep = 1;
			Rules.RailGap = 1;
			Rules.Factories = 1;
			Frame.Generation = 1;
			return Mission.Start(Frame.Generation, Rules);
		}

		bool Step()
		{
			++Frame.Tick;
			FCoopEffectState::PrepareForge(Frame, Mission.State(EBerlinStage::ForgeStation));
			CoopMissionWire::FParts Parts;
			return Mission.Step(Frame, Effects, Parts);
		}

		bool Raised() const
		{
			return Effects.ContainsByPredicate([](const FBerlinEffect& Effect)
			{
				return Effect.Action == EBerlinAction::RaiseFlag && Effect.Owner == Guest;
			});
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinGrantOnce, "RTS.Coop.Berlin.Effects.GrantOnce",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinGrantOnce::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	FCoopEffectState Match;
	constexpr uint32 First = uint32(EBerlinGrant::Cellar);
	constexpr uint32 Last = uint32(EBerlinGrant::Train);
	TestFalse(TEXT("No grant zero"), Match.Queue(0, Guest));
	TestFalse(TEXT("No truncated grant"), Match.Queue(MAX_uint32, Guest));
	TestFalse(TEXT("No neutral grant"), Match.Queue(First, 0));
	TestFalse(TEXT("No enemy grant"), Match.Queue(First, Soviet));
	TestFalse(TEXT("No truncated owner"), Match.Queue(First, MAX_uint32));
	for (uint32 Grant = First; Grant <= Last; ++Grant)
	{
		TestTrue(TEXT("Independent grant"), Match.Queue(Grant, Guest));
		TestFalse(TEXT("Repeat"), Match.Queue(Grant, Guest));
		TestFalse(TEXT("Changing seats cannot replay"), Match.Queue(Grant, Host));
	}
	FCoopEffectState NextMatch;
	TestTrue(TEXT("New match"), NextMatch.Queue(First, Host));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinRewardCounts, "RTS.Coop.Berlin.Effects.OwnerAndCounts",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinRewardCounts::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	using Difficulty = ERTSGameDifficulty;
	const auto Strike = CoopBerlinRewards::Train(true, Guest);
	const auto Other = CoopBerlinRewards::Train(false, Host);
	TestEqual(TEXT("Strike recipient"), Strike.OwningPlayer, int32(Guest));
	TestEqual(TEXT("Other recipient"), Other.OwningPlayer, int32(Host));
	TestEqual(TEXT("AA"), Strike.Vehicles.Num(), 2);
	TestEqual(TEXT("AA overrides"), Strike.VehicleClassOverrides.Num(), 2);
	TestEqual(TEXT("Luchs"), Other.Vehicles.Num(), 3);
	TestEqual(TEXT("Flak overrides"), Other.VehicleClassOverrides.Num(), 3);
	const auto Easy = CoopBerlinRewards::Forge(Difficulty::NewToRTS, Host);
	const auto Normal = CoopBerlinRewards::Forge(Difficulty::Normal, Guest);
	const auto Hard = CoopBerlinRewards::Forge(Difficulty::Hard, Guest);
	const auto Brutal = CoopBerlinRewards::Forge(Difficulty::Brutal, Guest);
	const auto Ironman = CoopBerlinRewards::Forge(Difficulty::Ironman, Guest);
	TestEqual(TEXT("Forge recipient"), Normal.OwningPlayer, int32(Guest));
	TestEqual(TEXT("Easy cargo"), Easy.Vehicles.Num(), 2);
	TestEqual(TEXT("Normal cargo"), Normal.Vehicles.Num(), 1);
	TestEqual(TEXT("Normal squads"), Normal.Squads.Num(), 2);
	TestEqual(TEXT("Hard squads"), Hard.Squads.Num(), 1);
	TestTrue(TEXT("Hard tank"), Hard.Vehicles.Contains(ETankSubtype::Tank_PzIII_J));
	TestTrue(TEXT("Brutal infantry only"), Brutal.Vehicles.IsEmpty() && Brutal.Squads.Num() == 2);
	TestTrue(TEXT("Ironman fallback"), Ironman.Squads == Brutal.Squads && Ironman.Vehicles == Brutal.Vehicles);
	TestEqual(TEXT("Keep none"), FCoopEffectState::RemovedGuns(3, 0), 3);
	TestEqual(TEXT("Keep two"), FCoopEffectState::RemovedGuns(3, 2), 1);
	TestEqual(TEXT("Missing roofs"), FCoopEffectState::RemovedGuns(1, MAX_uint32), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinGeometry, "RTS.Coop.Berlin.Effects.Forecourt",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinGeometry::RunTest(const FString&)
{
	FCoopForecourt Area;
	const FVector Centre(2600, -15994, 0);
	Area.Transform = FTransform(FRotator(0, 90, 0), Centre, FVector(2, 1, 1));
	TestTrue(TEXT("Radius includes rim across terrain"), Area.Contains(Centre + FVector(2000, 0, 50)));
	TestFalse(TEXT("Beyond radius"), Area.Contains(Centre + FVector(2001, 0, 0)));
	Area.Extent = FVector(100, 30, 20);
	TestTrue(TEXT("Scaled long axis"), Area.Contains(Centre + FVector(0, 190, 0)));
	TestFalse(TEXT("Rotated short axis"), Area.Contains(Centre + FVector(31, 0, 0)));
	TestFalse(TEXT("Above box"), Area.Contains(Centre + FVector(0, 0, 21)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinCadence, "RTS.Coop.Berlin.Effects.Sampling",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinCadence::RunTest(const FString&)
{
	FCoopEffectState State;
	constexpr uint32 Period = 250;
	TestTrue(TEXT("Release"), State.Due(0));
	TestFalse(TEXT("Pause"), State.Due(0));
	TestFalse(TEXT("Too early"), State.Due(Period - 1));
	TestTrue(TEXT("Boundary"), State.Due(Period));
	TestTrue(TEXT("Hitch"), State.Due(Period * 5));
	TestFalse(TEXT("No catch-up burst"), State.Due(Period * 5 + 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinRelayCapture, "RTS.Coop.Berlin.Effects.RelayCapture",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinRelayCapture::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	const TArray<FName> RelayTags = {FName(TEXT("BP_Berlin_RelayFlag"))};
	TestTrue(TEXT("No radius search"), ASupplyPoint::UsesMissionCapture(true, RelayTags));
	TestFalse(TEXT("Solo unchanged"), ASupplyPoint::UsesMissionCapture(false, RelayTags));
	TestFalse(TEXT("Crane retains radius"), ASupplyPoint::UsesMissionCapture(true, {FName(TEXT("SupplyPoint_Crane"))}));

	FScenario Scenario;
	TestTrue(TEXT("Start"), Scenario.Start());
	auto& Frame = Scenario.Frame;
	Frame.bOpeningReady = true;
	Frame.FilmChanged = FCoopRow{ECoopRow::Film, CoopBerlin::Opening, {CoopBerlin::Opening, 2, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}};
	Frame.Finished = CoopBerlin::Opening;
	Frame.Near[uint32(EBerlinStage::ReachLeitturm)] = Guest;
	Frame.Near[uint32(EBerlinStage::HoldRelay)] = Guest;
	TestTrue(TEXT("Tank reaches bunker"), Scenario.Step());
	Frame.FilmChanged.Reset();
	Frame.Finished = 0;
	constexpr uint32 HoldMs = 150000;
	Frame.Now = HoldMs;
	TestTrue(TEXT("Tank alone"), Scenario.Step());
	TestFalse(TEXT("No tank capture"), Scenario.Raised());
	Frame.Infantry = Guest;
	TestTrue(TEXT("Start infantry hold"), Scenario.Step());
	Frame.Now += HoldMs - 1;
	TestTrue(TEXT("Before deadline"), Scenario.Step());
	TestFalse(TEXT("Still neutral"), Scenario.Raised());
	++Frame.Now;
	TestTrue(TEXT("Deadline"), Scenario.Step());
	TestTrue(TEXT("Guest raises flag"), Scenario.Raised());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinRetry, "RTS.Coop.Berlin.Effects.Retry",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinRetry::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	FCoopEffectState State;
	State.Queue(uint32(EBerlinGrant::Cellar), Guest);
	State.Queue(uint32(EBerlinGrant::Train), Guest);
	State.Queue(uint32(EBerlinGrant::Forge), Guest);
	int32 Squad = 0;
	int32 Glider = 0;
	int32 Cargo = 0;
	int32 Parachutes = 0;
	int32 Vehicles = 0;
	const auto Submit = [&](const EBerlinGrant Grant, const uint8 Owner, const bool bCargo)
	{
		TestEqual(TEXT("Original seat"), Owner, Guest);
		if (Grant == EBerlinGrant::Train)
		{
			return bCargo ? ++Cargo > 1 : ++Glider > 0;
		}
		if (Grant == EBerlinGrant::Forge)
		{
			return bCargo ? ++Vehicles > 0 : ++Parachutes > 1;
		}
		return ++Squad > 1;
	};
	TestTrue(TEXT("First failures"), State.SubmitPending(Submit) != 0);
	TestFalse(TEXT("Cannot redirect a retry"), State.Queue(uint32(EBerlinGrant::Train), Host));
	State.SubmitPending(Submit);
	State.SubmitPending(Submit);
	TestEqual(TEXT("Squad retried once"), Squad, 2);
	TestEqual(TEXT("Glider launched once"), Glider, 1);
	TestEqual(TEXT("Cargo retried once"), Cargo, 2);
	TestEqual(TEXT("Parachutes retried once"), Parachutes, 2);
	TestEqual(TEXT("Forge vehicles launched once"), Vehicles, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinForgeDiscovery, "RTS.Coop.Berlin.Effects.ForgeDiscovery",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinForgeDiscovery::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	FScenario Scenario;
	TestTrue(TEXT("Start"), Scenario.Start());
	constexpr auto Forge = EBerlinStage::ForgeStation;
	Scenario.Frame.bEngaged = true;
	TestTrue(TEXT("Unseen"), Scenario.Step());
	TestFalse(TEXT("No early contact"), Scenario.Frame.bEngaged);
	FCoopMissionFacts Facts;
	constexpr uint64 Drill = 42;
	Facts.Bind(Drill, EBerlinTarget::Drill);
	Facts.Destroyed(Drill);
	Facts.Capture(Scenario.Frame);
	TestTrue(TEXT("Blind destruction"), Scenario.Step());
	TestTrue(TEXT("Discovered"), Scenario.Mission.State(Forge) == ECoopStageState::Active);
	Scenario.Frame.Near[uint32(Forge)] = Guest;
	Scenario.Frame.bEngaged = true;
	FCoopEffectState::PrepareForge(Scenario.Frame, ECoopStageState::Active);
	TestEqual(TEXT("Preserve real spotter"), Scenario.Frame.Near[uint32(Forge)], Guest);
	TestTrue(TEXT("Active contact"), Scenario.Frame.bEngaged);
	FCoopEffectState::PrepareForge(Scenario.Frame, ECoopStageState::Completed);
	TestFalse(TEXT("No late contact"), Scenario.Frame.bEngaged);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinCellarMarkers, "RTS.Coop.Berlin.Effects.CellarMarkers",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinCellarMarkers::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	FScenario Scenario;
	TestTrue(TEXT("Start"), Scenario.Start());
	constexpr uint8 AllPatrols = 7;
	Scenario.Frame.SourcesEnded = AllPatrols;
	TestTrue(TEXT("Patrols finish"), Scenario.Step());
	TestTrue(TEXT("Finished"), Scenario.Mission.State(EBerlinStage::Patrols) == ECoopStageState::Completed);
	const FVector Centre(8100, -15500, 0);
	auto& Markers = Scenario.Frame.Presentation;
	FCoopEffectState::AppendMarkers({Centre}, EBerlinCue::Flee, Markers);
	FCoopEffectState::AppendMarkers({FVector::ZeroVector}, EBerlinCue::Cellar, Markers);
	if (not TestEqual(TEXT("Two public points"), Markers.Num(), 2))
	{
		return false;
	}
	const auto Zone = Markers[0];
	const auto Route = Markers[1];
	TestTrue(TEXT("Independent marker IDs"), Zone.Id != Route.Id);
	TestTrue(TEXT("Cellar reveal"), Scenario.Step());
	const auto& Rows = Scenario.Mission.Journal().Rows();
	TestTrue(TEXT("Route retained"), Rows.Contains(Route.Key()));
	TestTrue(TEXT("Zone retained"), Rows.Contains(Zone.Key()));
	TestEqual(TEXT("Warning"), Zone.Fields[FCoopRow::Icon], uint32(EBerlinCue::Flee));
	TestEqual(TEXT("Signed location"), int32(Zone.Fields[FCoopRow::Y]), int32(Centre.Y));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinRailTargets, "RTS.Coop.Berlin.Effects.RailTargets",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinRailTargets::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	FScenario Scenario;
	TestTrue(TEXT("Start"), Scenario.Start());
	FCoopMissionFacts Facts;
	constexpr uint64 Ramp = 21;
	constexpr uint64 Tower = 22;
	Facts.Bind(Ramp, EBerlinTarget::Ramp);
	Facts.Bind(Tower, EBerlinTarget::SwitchTower);
	TestTrue(TEXT("Destroyed without scavenger"), Facts.Salvaged(Ramp, FCoopEffectState::RailOwner(INDEX_NONE)));
	TestFalse(TEXT("No duplicate"), Facts.Salvaged(Ramp, Guest));
	TestTrue(TEXT("Guest salvage"), Facts.Salvaged(Tower, FCoopEffectState::RailOwner(Guest)));
	Facts.Capture(Scenario.Frame);
	Scenario.Frame.Near[uint32(EBerlinStage::RailYard)] = Guest;
	TestTrue(TEXT("Discover yard"), Scenario.Step());
	TestTrue(TEXT("Both count"), Scenario.Mission.State(EBerlinStage::RailYard) == ECoopStageState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinBattleProfile, "RTS.Coop.Berlin.Effects.BattleProfile",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinBattleProfile::RunTest(const FString&)
{
	const auto Profile = CoopBerlinAudio::BattleProfile();
	TestTrue(TEXT("Calm is silent"), Profile.NoCombatMusicTypes.IsEmpty());
	TestTrue(TEXT("Long calm is silent"), Profile.LongNoCombatMusicTypes.IsEmpty());
	TestTrue(TEXT("Combat plays tension"), Profile.CombatMusicTypes.Num() == 1
		&& Profile.CombatMusicTypes.Contains(ERTSMusicType::TensionOrchestra));
	TestTrue(TEXT("Intense combat plays orchestra"), Profile.IntenseCombatMusicTypes.Num() == 1
		&& Profile.IntenseCombatMusicTypes.Contains(ERTSMusicType::CombatOrchestra));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinAudioJournal, "RTS.Coop.Berlin.Effects.AudioJournal",
	CoopBerlinEffectTests::Flags)

bool FCoopBerlinAudioJournal::RunTest(const FString&)
{
	using namespace CoopBerlinEffectTests;
	FScenario Scenario;
	TestTrue(TEXT("Start"), Scenario.Start());
	constexpr uint32 Channel = 1;
	constexpr uint32 TestAsset = 1;
	const FCoopRow Loop
	{
		ECoopRow::Loop, Channel, {Channel, TestAsset, 0, 0, Scenario.Frame.Now, CoopMissionWire::MaxTime}
	};
	const auto Key = Loop.Key();
	Scenario.Frame.Presentation.Add(Loop);
	TestTrue(TEXT("Publish"), Scenario.Step());
	Scenario.Frame.Presentation.Reset();
	constexpr uint32 SampleMs = 250;
	Scenario.Frame.Now = SampleMs;
	TestTrue(TEXT("Next sample"), Scenario.Step());
	TestTrue(TEXT("Persistent loop"), Scenario.Mission.Journal().Rows().Contains(Key));
	Scenario.Frame.HostHQ = ECoopHome::Destroyed;
	Scenario.Frame.GuestHQ = ECoopHome::Destroyed;
	TestTrue(TEXT("Defeat"), Scenario.Step());
	TestFalse(TEXT("Stop on end"), Scenario.Mission.Journal().Rows().Contains(Key));
	return true;
}

#endif
