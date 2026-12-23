#include "CoopHudModel.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../../Missions/Host/CoopMissionHost.h"
#include "../../Players/Films/CoopFilmDirector.h"

namespace CoopHudTests
{
	using R = FCoopRow;
	using StageId = EBerlinStage;
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 Host = 1;
	constexpr uint8 Guest = 2;
	constexpr uint32 Second = 1000;
	constexpr uint32 Duration = 150 * Second;
	constexpr uint32 Half = Duration / 2;
	constexpr uint32 Waves = 5;
	constexpr uint32 Cleared = 2;

	R Stage(const StageId StageKey, const uint32 Progress = 0, const uint32 Target = 0)
	{
		const uint32 Id = uint32(StageKey);
		return R{ECoopRow::Stage, Id, {0, Id, uint32(ECoopStageState::Active), 1, Id, Id, Progress, Target}};
	}

	R Match(const ECoopResult Reason = ECoopResult::Running)
	{
		R Row;
		Row.Fields.SetNumZeroed(R::MatchSize);
		Row.Fields[R::HostHQ] = uint32(Reason == ECoopResult::HQDestroyed ? ECoopHome::Destroyed : ECoopHome::Mobile);
		Row.Fields[R::GuestHQ] = uint32(ECoopHome::Mobile);
		Row.Fields[R::Reason] = uint32(Reason);
		Row.Fields[R::Result] = Reason == ECoopResult::HQDestroyed ? 2u : uint32(Reason != ECoopResult::Running);
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudStagesTest, "RTS.Coop.Berlin.Hud.StagesHiddenAndFade", CoopHudTests::Flags)

bool FCoopHudStagesTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	FCoopMissionPicture Picture;
	FCoopHudModel Model;
	constexpr int32 BerlinStages = 16;
	for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
	{
		Picture.Persistent.Add(Stage(StageId(Id)));
	}
	Model.Apply(Picture);
	TestEqual(TEXT("All Berlin stages"), Model.Plates.Num(), BerlinStages);
	for (const auto& Row : Picture.Persistent)
	{
		const auto* Plate = Model.Plates.Find(Row.Key());
		TestTrue(TEXT("Mapped stage and order"), Plate && Plate->Stage == Row.Id && Plate->Order == Row.Id);
	}
	auto Objective = Stage(StageId::Arrival);
	Objective.Kind = ECoopRow::Objective;
	Objective.Fields[R::Parent] = uint32(StageId::Arrival);
	Picture.Persistent.Add(Objective);
	Model.Apply(Picture);
	TestEqual(TEXT("Objective and stage IDs do not collide"), Model.Plates.Num(), BerlinStages + 1);
	Picture.Persistent.Pop();
	auto& Hidden = Picture.Persistent[0];
	Hidden.Fields[R::Visible] = 0;
	auto& Done = Picture.Persistent.Last();
	Done.Fields[R::State] = uint32(ECoopStageState::Completed);
	Done.Fields[R::Visible] = 0;
	Model.Apply(Picture);
	TestFalse(TEXT("Hidden immediately"), Model.Plates.Contains(Hidden.Key()));
	const auto* Fade = Model.Plates.Find(Done.Key());
	TestTrue(TEXT("Completed fades"), Fade && Fade->FadeStart.IsSet());
	Picture.Stamp = FCoopHudModel::FadeMs;
	Model.Apply(Picture);
	TestFalse(TEXT("Freed at fade end"), Model.Plates.Contains(Done.Key()));
	FCoopHudModel Reconnected;
	Reconnected.Apply(Picture);
	TestFalse(TEXT("No replay of completion"), Reconnected.Plates.Contains(Done.Key()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudRailTest, "RTS.Coop.Berlin.Hud.Rail", CoopHudTests::Flags)

bool FCoopHudRailTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	FCoopMissionPicture Picture;
	auto Rail = Stage(StageId::Counterattack, Cleared, Waves);
	Rail.Fields[R::Description] = CoopDetail::RailSurvivors;
	auto Objective = Rail;
	Objective.Kind = ECoopRow::Objective;
	Picture.Persistent = {Match(), Rail, Objective};
	FCoopHudModel Model;
	Model.Apply(Picture);
	const auto* Progress = Model.Plates.Find(Rail.Key());
	TestTrue(TEXT("Cleared waves"), Progress && Progress->Progress == Cleared && Progress->Target == Waves);
	TestTrue(TEXT("Situation"), Progress && Progress->Detail == CoopDetail::RailSurvivors);
	const auto* Extra = Model.Plates.Find(Objective.Key());
	TestTrue(TEXT("Objective without situation"), Extra && not Extra->Detail);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudTimersTest, "RTS.Coop.Berlin.Hud.TimersPauseAndRelay", CoopHudTests::Flags)

bool FCoopHudTimersTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	FCoopMissionPicture Picture;
	const auto Relay = Stage(StageId::HoldRelay, 0, Duration);
	const uint32 Id = Relay.Id;
	Picture.Persistent.Add(Relay);
	auto& Clock = Picture.Persistent.Add_GetRef(R{ECoopRow::Timer, Id,
		{Id, 0, Duration, 0, CoopMissionWire::NormalRate, 0, Duration}});
	FCoopHudModel Model;
	Picture.Stamp = Half;
	Model.Apply(Picture);
	const auto* Progress = Model.Plates.Find(Relay.Key());
	TestTrue(TEXT("Progress inferred from timer"), Progress && Progress->Progress == Half);
	const auto Running = Model.Timers.FindRef(Id);
	TestEqual(TEXT("Countdown"), Running.Seconds, Half / Second);
	Model.Apply(Picture);
	TestTrue(TEXT("Same simulation stamp freezes clock"), Model.Timers.FindRef(Id) == Running);
	Clock.Fields[R::Held] = 1;
	Clock.Fields[R::Elapsed] = Half;
	Picture.Stamp += Second;
	Model.Apply(Picture);
	const auto Held = Model.Timers.FindRef(Id);
	TestTrue(TEXT("Contested relay held"), Held.bHeld && Held.Seconds == Running.Seconds);
	Clock.Fields = {Id, Picture.Stamp, Second, 0, CoopMissionWire::NormalRate, 0, Picture.Stamp + Second};
	Model.Apply(Picture);
	const auto* Finished = Model.Plates.Find(Relay.Key());
	TestTrue(TEXT("Finish delay preserves full transfer"), Finished && Finished->Progress == Duration);
	Picture.Persistent[0].Fields[R::Visible] = 0;
	Model.Apply(Picture);
	TestTrue(TEXT("Hidden timer removed"), Model.Timers.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudMediaTest, "RTS.Coop.Berlin.Hud.MarkersLoopsCuesReconnect", CoopHudTests::Flags)

bool FCoopHudMediaTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	FCoopMissionPicture Picture;
	const R Marker{ECoopRow::Marker, 1, {0, 1, 1, 0, 0, 0, 0, 0, 0, Second}};
	const R Loop{ECoopRow::Loop, 1, {1, 1, 1, 1, 0, Second}};
	Picture.Persistent = {Marker, Loop};
	Picture.Live.Add(R{ECoopRow::Cue, 1, Loop.Fields});
	FCoopHudModel Model;
	Model.Apply(Picture);
	TestTrue(TEXT("One live edge"), Model.TakeVoice(Picture.Stamp).IsSet());
	Model.Apply(Picture);
	TestTrue(TEXT("Repeated picture silent"), Model.Cues.IsEmpty() && Model.PendingVoices.IsEmpty());
	Picture.Live.Reset();
	FCoopHudModel Reconnected;
	Reconnected.Apply(Picture);
	TestTrue(TEXT("Return restores only persistent state"), Reconnected.Cues.IsEmpty() && Reconnected.PendingVoices.IsEmpty()
		&& Reconnected.Markers.Contains(Marker.Id) && Reconnected.Loops.Contains(Loop.Id));
	Picture.Persistent.Reset();
	Model.Apply(Picture);
	TestTrue(TEXT("Removed by absence"), Model.Markers.IsEmpty() && Model.Loops.IsEmpty());
	Picture.Persistent = {Marker, Loop};
	Picture.Stamp = Second;
	Reconnected.Apply(Picture);
	TestTrue(TEXT("Expired"), Reconnected.Markers.IsEmpty() && Reconnected.Loops.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudResultsTest, "RTS.Coop.Berlin.Hud.ResultOnce", CoopHudTests::Flags)

bool FCoopHudResultsTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	for (const auto Reason : {ECoopResult::Relay, ECoopResult::Rail, ECoopResult::HQDestroyed})
	{
		FCoopHudModel Model;
		FCoopMissionPicture Picture;
		Picture.Persistent.Add(R{ECoopRow::Marker, 1, {0, 1, 1, 0, 0, 0, 0, 0, 0, Second}});
		Picture.Persistent.Add(R{ECoopRow::Loop, 1, {1, 1, 1, 1, 0, Second}});
		Picture.Live.Add(R{ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}});
		Model.Apply(Picture);
		TestTrue(TEXT("Before debrief"), Model.Markers.Num() && Model.Loops.Num() && Model.PendingVoices.Num());
		Picture.Live.Add(R{ECoopRow::Cue, 2, {2, 1, 1, 1, 0, Second}});
		Picture.Persistent.Add(Match(Reason));
		Model.Apply(Picture);
		TestTrue(TEXT("First terminal sample"), Model.bShowResult && Model.Result == Reason);
		Model.Apply(Picture);
		TestFalse(TEXT("No second debrief"), Model.bShowResult);
		TestTrue(TEXT("No media under debrief"), Model.Markers.IsEmpty() && Model.Loops.IsEmpty()
			&& Model.Cues.IsEmpty() && Model.PendingVoices.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudFilmTest, "RTS.Coop.Berlin.Hud.FilmVoiceQueue", CoopHudTests::Flags)

bool FCoopHudFilmTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	for (const uint32 Skip : {0u, Half})
	{
		FCoopMissionPicture Picture;
		const auto Phase = Skip ? ECoopFilmPhase::Ending : ECoopFilmPhase::Playing;
		Picture.Persistent.Add(R{ECoopRow::Film, 1,
			{1, uint32(Phase), 0, 0, 0, 0, Duration, Skip, 0, 0, 0, 0, 0}});
		Picture.Live.Add(R{ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}});
		Picture.Live.Add(R{ECoopRow::Cue, 2, {1, 2, 1, 1, 0, Second}});
		FCoopHudModel Model;
		Model.Apply(Picture);
		Model.Apply(Picture);
		TestFalse(TEXT("Silent during film"), Model.TakeVoice(Picture.Stamp).IsSet());
		Picture.Stamp = Skip ? Skip : Duration;
		Model.Apply(Picture);
		const auto First = Model.TakeVoice(Picture.Stamp);
		TestTrue(TEXT("First line keeps its duration"), First.IsSet() && First->Id == 1
			&& First->Fields[R::Expires] == Picture.Stamp + Second);
		Model.Apply(Picture);
		const auto Next = Model.TakeVoice(Picture.Stamp);
		TestTrue(TEXT("Second line follows"), Next.IsSet() && Next->Id == 2);
		TestFalse(TEXT("No replay"), Model.TakeVoice(Picture.Stamp).IsSet());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudLiveTest, "RTS.Coop.Berlin.Hud.FilmLiveWindow", CoopHudTests::Flags)

bool FCoopHudLiveTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	constexpr uint32 Window = Duration / 2;
	FCoopMissionPicture Picture;
	Picture.Persistent.Add(R{ECoopRow::Film, 1,
		{1, uint32(ECoopFilmPhase::Playing), 0, 0, 0, 0, Duration, 0, 0, 0, 0, Window, Duration}});
	Picture.Live.Add(R{ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}});
	FCoopHudModel Model;
	Model.Apply(Picture);
	TestTrue(TEXT("HUD away before the window"), Model.bFilmActive);
	Picture.Stamp = Window;
	Model.Apply(Picture);
	TestFalse(TEXT("HUD back in the window"), Model.bFilmActive);
	TestFalse(TEXT("Mission lines wait for the film's own line"), Model.TakeVoice(Picture.Stamp).IsSet());
	Picture.Stamp = Duration;
	Model.Apply(Picture);
	TestTrue(TEXT("Mission line follows"), Model.TakeVoice(Picture.Stamp).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopHudRunnerTest, "RTS.Coop.Berlin.Hud.UnaddressedRunner", CoopHudTests::Flags)

bool FCoopHudRunnerTest::RunTest(const FString& Parameters)
{
	using namespace CoopHudTests;
	FBerlinRules Rules;
	Rules.Waves = 1;
	Rules.Factories = 1;
	Rules.RailGap = Second;
	Rules.Prep = Second;
	FCoopMissionHost Mission;
	FBerlinMissionFrame Frame;
	Frame.Generation = 1;
	if (not Mission.Start(Frame.Generation, Rules))
	{
		return false;
	}
	FCoopMissionReader Reader;
	const uint64 Key = Stage(StageId::StopRunners).Key();
	constexpr uint32 LastPoll = 2;
	for (uint32 Poll = 0; Poll <= LastPoll; ++Poll)
	{
		Frame.Tick = Poll;
		Frame.Now = Poll * Second;
		Frame.FleeingCount = uint32(Poll == 0);
		TArray<FBerlinEffect> Effects;
		CoopMissionWire::FParts Parts;
		if (not Mission.Step(Frame, Effects, Parts))
		{
			AddError(TEXT("Runner step rejected"));
			return false;
		}
		for (const auto& Part : Parts)
		{
			TestTrue(TEXT("Runner journal accepted"), Reader.Receive(Part) < ECoopRead::NeedFull);
		}
		const auto* Plate = Reader.Rows().Find(Key);
		TestTrue(TEXT("Visibility follows count"), Plate && Plate->Fields[R::Visible] == Frame.FleeingCount
			&& Plate->Fields[R::Progress] == Frame.FleeingCount);
		const auto Live = Reader.TakeLive(Frame.Now);
		const int32 Stopped = Live.FilterByPredicate([](const R& Cue)
		{
			return Cue.Fields[R::Asset] == uint32(EBerlinCue::Stopped);
		}).Num();
		TestEqual(TEXT("Stopped only on falling edge"), Stopped, int32(Poll == 1));
	}
	return true;
}

#endif
