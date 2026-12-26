#include "../Host/CoopMissionManager.h"
#include "../Host/CoopMissionFacts.h"
#include "../Host/CoopMissionSession.h"
#include "RTS_Survival/Game/Net/Smoke/Coop/P1/CoopMissionDrive.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CoopMissionTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint64 Generation = 17;
	constexpr uint32 Second = 1000;
	constexpr uint32 RelayDuration = 150 * Second;
	constexpr uint32 FinishDelay = 4 * Second;
	constexpr uint32 EndAt = 157 * Second;


	FBerlinRules Rules()
	{
		FBerlinRules Result;
		Result.Waves = 1;
		Result.RailGap = Second;
		Result.Prep = Second;
		Result.Factories = 1;
		return Result;
	}

	bool Run(const ECoopMissionCase Scenario, const ECoopResult Expected, const uint32 Grants)
	{
		FCoopMissionDrive Drive;
		FCoopMissionReader Reader;
		if (not Drive.Begin(Scenario, Generation))
		{
			return false;
		}
		for (uint32 Now = 0; Now <= EndAt && Drive.Host().Result() == ECoopResult::Running; Now += Second)
		{
			FCoopDriveActions Actions;
			CoopMissionWire::FParts Parts;
			if (not Drive.Step(Now, Now, Actions, Parts))
			{
				return false;
			}
			for (const TArray<uint8>& Part : Parts)
			{
				if (Reader.Receive(Part) >= ECoopRead::NeedFull)
				{
					return false;
				}
			}
			Reader.TakeLive(Now);
			if (Reader.Fenced() || not Reader.Rows().OrderIndependentCompareEqual(Drive.Host().Journal().Rows()))
			{
				return false;
			}
		}
		if (Scenario == ECoopMissionCase::Stages)
		{
			for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
			{
				const bool bFailed = Id == uint32(EBerlinStage::StayUndetected) || Id == uint32(EBerlinStage::StopRunners);
				const auto State = bFailed ? ECoopStageState::Failed : ECoopStageState::Completed;
				if (Drive.Host().State(EBerlinStage(Id)) != State)
				{
					return false;
				}
			}
		}
		return Drive.Host().Result() == Expected && Drive.Grants() == Grants;
	}

	void Film(FBerlinMissionFrame& Frame, const uint32 Key)
	{
		Frame.FilmChanged = FCoopRow{ECoopRow::Film, Key, {Key, 2, 0, 0, 0, 0, Frame.Now, 0, 0, 1, 0, 0, 0}};
		Frame.Finished = Key;
	}

	bool Fill(FCoopMissionJournal& Journal)
	{
		if (not Journal.Put({ECoopRow::Match, 1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}}))
		{
			return false;
		}
		for (uint32 Id = 1; Id <= CoopBerlin::MaxRunners; ++Id)
		{
			Journal.Put({ECoopRow::Marker, Id, {0, 1, 1, 1, 1, 0, 0, 0, 0, 0}});
			Journal.Put({ECoopRow::Timer, Id, {0, 0, Second, 0, Second, 0, Second}});
			Journal.Put({ECoopRow::Stage, Id, {0, Id, 1, 0, 1, 1, 0, 0}});
			Journal.Put({ECoopRow::Objective, Id, {1, Id, 1, 0, 1, 1, 0, 0}});
		}
		constexpr int32 Expected = 1 + 16 + 64 + 32 + 128;
		return Journal.Rows().Num() == Expected;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionCatalogueTest, "RTS.Coop.Mission.Catalogue", CoopMissionTests::Flags)

bool FCoopMissionCatalogueTest::RunTest(const FString& Parameters)
{
	TArray<FString> Sources;
	TArray<FString> Copies;
	for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
	{
		Sources.Add(TEXT("Mission_Berlin_") + ACoopMissionManager::Suffix(Id));
		Copies.Add(TEXT("Mission_CoopBerlin_") + ACoopMissionManager::Suffix(Id));
	}
	Sources.Add(TEXT("Mission_Berlin_SupplyPoint"));
	TestTrue(TEXT("17 to 16"), ACoopMissionManager::ValidInventory(Sources, Copies, {}));
	TestFalse(TEXT("legacy link"), ACoopMissionManager::ValidInventory(Sources, Copies, {Sources[0]}));
	Copies.Last() = Copies[0];
	TestFalse(TEXT("duplicate"), ACoopMissionManager::ValidInventory(Sources, Copies, {}));
	UCoopKeepHQ* Passive = NewObject<UCoopKeepHQ>();
	TestNull(TEXT("no manager or timer world"), Passive->GetWorld());
	Passive->ConditionalBeginDestroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionStoryTest, "RTS.Coop.Mission.Story", CoopMissionTests::Flags)

bool FCoopMissionStoryTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	using Case = ECoopMissionCase;
	using Result = ECoopResult;
	TestTrue(TEXT("all exits and replicas"), Run(Case::Stages, Result::Relay, 6));
	TestTrue(TEXT("host HQ alone"), Run(Case::HostLost, Result::HQDestroyed, 0));
	TestTrue(TEXT("guest HQ alone"), Run(Case::GuestLost, Result::HQDestroyed, 0));
	TestTrue(TEXT("relay"), Run(Case::Relay, Result::Relay, 0));
	TestTrue(TEXT("tie"), Run(Case::Tie, Result::HQDestroyed, 0));
	TestTrue(TEXT("pending reward once"), Run(Case::Restore, Result::Relay, 1));
	TestTrue(TEXT("optional only"), Run(Case::Optional, Result::Running, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionRelayTest, "RTS.Coop.Mission.Relay", CoopMissionTests::Flags)

bool FCoopMissionRelayTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	FCoopMissionHost Host;
	FBerlinRules Setup = Rules();
	Setup.PatrolDelay = 0;
	TestTrue(TEXT("valid setup"), Host.Start(Generation, Setup));
	FBerlinMissionFrame Frame;
	TArray<FBerlinEffect> Effects;
	CoopMissionWire::FParts Parts;
	const auto Step = [&](const uint32 Stamp)
	{
		Frame.Now = Stamp;
		++Frame.Tick;
		return Host.Step(Frame, Effects, Parts);
	};
	TestFalse(TEXT("old generation"), Step(0));
	Frame.Generation = Generation;
	Frame.HostHQ = ECoopHome::Mobile;
	TestTrue(TEXT("one mobile and one pending"), Step(0));
	Frame.GuestHQ = ECoopHome::Mobile;
	Frame.FilmChanged = FCoopRow{ECoopRow::Film, 1, {1, 2, 0, 0, 0, 0, Second, 0, 0, 1, 0, 0, 0}};
	Frame.Finished = 1;
	Frame.bOpeningReady = true;
	Frame.Near[uint32(EBerlinStage::ReachLeitturm)] = 2;
	Frame.Infantry = 2;
	Frame.bEnemyInfantry = true;
	TestTrue(TEXT("contested"), Step(Second));
	TestTrue(TEXT("flag lowered"), Effects.ContainsByPredicate([](const FBerlinEffect& Effect)
	{
		return Effect.Action == EBerlinAction::NeutralFlag;
	}));
	Frame.bEnemyInfantry = false;
	TestTrue(TEXT("transfer begins"), Step(Second * 2));
	const uint32 Raised = Second * 2 + RelayDuration;
	TestTrue(TEXT("one ms early"), Step(Raised - 1) && Effects.IsEmpty() && Parts.IsEmpty());
	TestTrue(TEXT("exact raise"), Step(Raised) && Effects.Num() == 1 && Effects[0].Action == EBerlinAction::RaiseFlag);
	TestTrue(TEXT("authored hold"), Step(Raised + FinishDelay - 1) && Host.Result() == ECoopResult::Running);
	TestTrue(TEXT("won"), Step(Raised + FinishDelay) && Host.Result() == ECoopResult::Relay);
	TestFalse(TEXT("latched"), Step(Raised + FinishDelay + 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionDetailTest, "RTS.Coop.Mission.Detail", CoopMissionTests::Flags)

bool FCoopMissionDetailTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	FCoopMissionHost Host;
	TestTrue(TEXT("valid setup"), Host.Start(Generation, Rules()));
	FBerlinMissionFrame Frame;
	Frame.Generation = Generation;
	Frame.HostHQ = Frame.GuestHQ = ECoopHome::Deployed;
	const auto Expect = [&](const TCHAR* What, const EBerlinStage Id, const uint32 Detail, const uint32 Wait = Second)
	{
		TArray<FBerlinEffect> Effects;
		CoopMissionWire::FParts Parts;
		Frame.Now += Wait;
		++Frame.Tick;
		TestTrue(What, Host.Step(Frame, Effects, Parts));
		const FCoopRow* Row = Host.Journal().Rows().Find(FCoopRow{ECoopRow::Stage, uint32(Id), {}}.Key());
		TestTrue(What, Row && Row->Fields[FCoopRow::State] == uint32(ECoopStageState::Active)
			&& Row->Fields[FCoopRow::Description] == Detail);
	};
	using Stage = EBerlinStage;
	Film(Frame, CoopBerlin::Opening);
	Frame.bOpeningReady = true;
	Expect(TEXT("patrols unseen"), Stage::StayUndetected, CoopDetail::PatrolsUnseen);
	Frame.PatrolsAlive = 4;
	Expect(TEXT("patrols remain"), Stage::StayUndetected, CoopDetail::PatrolsRemain);
	Frame.PatrolsAlive = 0;
	Frame.SourcesEnded = 7;
	Expect(TEXT("patrols gone"), Stage::StayUndetected, CoopDetail::PatrolsGone);
	Frame.Near[uint32(Stage::ReachLeitturm)] = 1;
	Expect(TEXT("relay waits"), Stage::HoldRelay, CoopDetail::RelayWaiting);
	Frame.Infantry = 1;
	Frame.bEnemyInfantry = true;
	Expect(TEXT("relay contested"), Stage::HoldRelay, CoopDetail::RelayContested);
	Frame.bEnemyInfantry = false;
	Expect(TEXT("relay runs"), Stage::HoldRelay, CoopDetail::RelayRunning);
	Frame.Infantry = 0;
	Expect(TEXT("relay empty"), Stage::HoldRelay, CoopDetail::RelayEmpty);
	Frame.Alarm = 1;
	Frame.Phase = 1;
	Expect(TEXT("alarm"), Stage::ResponseForce, CoopDetail::ResponseUnseen);
	Film(Frame, CoopBerlin::Reichstag);
	Frame.Phase = 2;
	Expect(TEXT("alarm film"), Stage::ResponseForce, CoopDetail::ResponseComing);
	Expect(TEXT("rail prepares"), Stage::Counterattack, 0, Rules().BaseHold);
	Expect(TEXT("first train"), Stage::Counterattack, 1);
	constexpr uint32 Alive = 2;
	Frame.RailProgress.Add(FBerlinRailProgress{1, 0, 0, Alive, Alive, 0, true, true, true});
	Expect(TEXT("survivors"), Stage::Counterattack, CoopDetail::RailSurvivors + Alive);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionWireTest, "RTS.Coop.Mission.Wire", CoopMissionTests::Flags)

bool FCoopMissionWireTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	FCoopMissionJournal Journal;
	CoopMissionWire::FParts Parts;
	if (not TestTrue(TEXT("maximum"), Fill(Journal) && Journal.Flush(0, Parts) && Parts.Num() > 2))
	{
		return false;
	}
	FCoopMissionReader Reader;
	TestTrue(TEXT("incomplete"), Reader.Receive(Parts[0]) == ECoopRead::Waiting && Reader.Rows().IsEmpty());
	TestTrue(TEXT("duplicate"), Reader.Receive(Parts[0]) == ECoopRead::Waiting);
	TestTrue(TEXT("missing"), Reader.Receive(Parts[2]) == ECoopRead::NeedFull && Reader.Fenced());
	for (const TArray<uint8>& Part : Parts)
	{
		TestTrue(TEXT("bounded"), Part.Num() <= CoopMissionWire::MaxPayload + 8);
		TestTrue(TEXT("repair"), Reader.Receive(Part) < ECoopRead::NeedFull);
	}
	TestTrue(TEXT("equal"), Reader.Rows().OrderIndependentCompareEqual(Journal.Rows()));
	const uint32 Digest = FCoopMissionCodec::Digest(Reader.Rows());
	UCoopMissionView* View = NewObject<UCoopMissionView>();
	View->Bind(Generation);
	TestTrue(TEXT("cut"), View->Restore(Generation, Parts, Digest));
	TestFalse(TEXT("bad cut"), View->Restore(Generation, Parts, Digest + 1));
	TestTrue(TEXT("stale"), View->Receive(Generation - 1, Parts[0]) == ECoopRead::Invalid);
	TArray<uint8> Invalid = Parts[0];
	Invalid.Add(0);
	TestTrue(TEXT("trailing"), Reader.Receive(Invalid) == ECoopRead::NeedFull);
	TestTrue(TEXT("second failure"), Reader.Receive(Invalid) == ECoopRead::Invalid);
	TestEqual(TEXT("atomic"), FCoopMissionCodec::Digest(Reader.Rows()), Digest);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionCueTest, "RTS.Coop.Mission.Cues", CoopMissionTests::Flags)

bool FCoopMissionCueTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	FCoopMissionJournal Journal;
	CoopMissionWire::FParts Parts;
	Fill(Journal);
	Journal.Flush(0, Parts);
	FCoopMissionReader Reader;
	for (const TArray<uint8>& Part : Parts)
	{
		Reader.Receive(Part);
	}
	Parts.Reset();
	Journal.Remove(ECoopRow::Marker, 1);
	Journal.Cue({ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}});
	if (not TestTrue(TEXT("delta and cue"), Journal.Flush(1, Parts) && Parts.Num() == 2))
	{
		return false;
	}
	Reader.Receive(Parts[1]);
	TestTrue(TEXT("wait revision"), Reader.TakeLive(1).IsEmpty());
	Reader.Receive(Parts[0]);
	TestEqual(TEXT("play"), Reader.TakeLive(1).Num(), 1);
	Reader.Receive(Parts[1]);
	TestTrue(TEXT("once"), Reader.TakeLive(1).IsEmpty());
	TestTrue(TEXT("tombstone"), Reader.Rows().OrderIndependentCompareEqual(Journal.Rows()));
	CoopMissionWire::FParts Snapshot;
	UCoopMissionView* View = NewObject<UCoopMissionView>();
	View->Bind(Generation);
	TestTrue(TEXT("seek"), Journal.Full(Snapshot) && View->Restore(Generation, Snapshot, FCoopMissionCodec::Digest(Journal.Rows())));
	View->Receive(Generation, Parts[1]);
	FCoopMissionPicture Picture;
	TestTrue(TEXT("no replay"), View->Sample(1, [](uint64, uint32, uint32)
	{
		return false;
	}, Picture) && Picture.Live.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionFactsTest, "RTS.Coop.Mission.Facts", CoopMissionTests::Flags)

bool FCoopMissionFactsTest::RunTest(const FString& Parameters)
{
	FCoopMissionFacts Facts;
	TestFalse(TEXT("unregistered death"), Facts.HQChanged(1, 1, ECoopHome::Destroyed));
	TestTrue(TEXT("deployed"), Facts.HQChanged(1, 1, ECoopHome::Deployed));
	TestTrue(TEXT("packing"), Facts.HQChanged(1, 2, ECoopHome::Mobile));
	TestFalse(TEXT("old body"), Facts.HQChanged(1, 1, ECoopHome::Destroyed));
	TestTrue(TEXT("current body"), Facts.HQChanged(1, 2, ECoopHome::Destroyed));
	TestFalse(TEXT("duplicate"), Facts.HQChanged(1, 2, ECoopHome::Destroyed));
	TestFalse(TEXT("wrong owner"), Facts.HQChanged(3, 1, ECoopHome::Deployed));
	for (uint32 Index = 0; Index <= uint32(EBerlinTarget::Factory); ++Index)
	{
		TestTrue(TEXT("binding"), Facts.Bind(Index + 1, EBerlinTarget(Index)));
	}
	TestTrue(TEXT("ready"), Facts.Ready());
	TestFalse(TEXT("AI salvage"), Facts.Salvaged(1, 3));
	TestTrue(TEXT("guest salvage"), Facts.Salvaged(1, 2));
	TestFalse(TEXT("shared salvage"), Facts.Salvaged(1, 1));
	TestTrue(TEXT("factory"), Facts.Destroyed(6));
	TestFalse(TEXT("factory duplicate"), Facts.Destroyed(6));
	TestFalse(TEXT("HQ excluded"), Facts.Destroyed(7));
	FBerlinMissionFrame Frame;
	Facts.Capture(Frame);
	TestEqual(TEXT("one lost"), Frame.FactoriesLost, 1u);
	TestTrue(TEXT("pending guest"), Frame.GuestHQ == ECoopHome::Pending);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionRailTest, "RTS.Coop.Mission.Rail", CoopMissionTests::Flags)

bool FCoopMissionRailTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	FBerlinRules Setup = Rules();
	Setup.bRailVictory = true;
	Setup.BaseHold = Second;
	Setup.Waves = 2;
	FCoopMissionHost Host;
	TestTrue(TEXT("armed"), Host.Start(Generation, Setup));
	FBerlinMissionFrame Frame;
	Frame.Generation = Generation;
	Frame.HostHQ = Frame.GuestHQ = ECoopHome::Deployed;
	Frame.bOpeningReady = true;
	TArray<FBerlinEffect> Effects;
	CoopMissionWire::FParts Parts;
	const auto Step = [&]()
	{
		Frame.Now += Second;
		++Frame.Tick;
		return Host.Step(Frame, Effects, Parts);
	};
	TestTrue(TEXT("opening"), Step());
	Frame.FilmChanged = FCoopRow{ECoopRow::Film, 1, {1, 2, 0, 0, 0, 0, Second, 0, 0, 1, 0, 0, 0}};
	Frame.Finished = 1;
	Frame.Alarm = 1;
	TestTrue(TEXT("alarm"), Step());
	Frame.FilmChanged = FCoopRow{ECoopRow::Film, 2, {2, 2, 0, 0, 0, 0, Second, 0, 0, 1, 0, 0, 0}};
	Frame.Finished = 2;
	TestTrue(TEXT("response"), Step());
	TestTrue(TEXT("prepare"), Step());
	TestTrue(TEXT("send first"), Step());
	Frame.RailProgress.Add(FBerlinRailProgress{1, 0, 0, 1, 1, 0, true, false, false});
	TestTrue(TEXT("first departed"), Step());
	TestTrue(TEXT("route blocked"), Step() && Effects.IsEmpty());
	Frame.RailProgress[0].bExited = true;
	TestTrue(TEXT("exit opens route"), Step());
	Frame.RailProgress.Add(FBerlinRailProgress{2, 0, 0, 1, 0, 1, true, true, true});
	TestTrue(TEXT("first still alive"), Step() && Host.Result() == ECoopResult::Running);
	Frame.RailProgress[0] = FBerlinRailProgress{1, 1, 0, 1, 0, 1, true, true, true};
	TestTrue(TEXT("pending"), Step() && Host.Result() == ECoopResult::Running);
	Frame.RailProgress[0] = FBerlinRailProgress{1, 0, 1, 1, 0, 1, true, true, true};
	TestTrue(TEXT("delivering"), Step() && Host.Result() == ECoopResult::Running);
	Frame.RailProgress[0] = FBerlinRailProgress{1, 0, 0, 2, 0, 2, true, true, true};
	TestTrue(TEXT("optional enabled edge"), Step() && Host.Result() == ECoopResult::Rail);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionRailRepeatTest, "RTS.Coop.Mission.RailRepeat", CoopMissionTests::Flags)

bool FCoopMissionRailRepeatTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	constexpr uint32 RepeatSteps = 5;
	constexpr uint32 MaxWait = 10;
	constexpr uint8 BothTargets = 3;
	FBerlinRules Setup = Rules();
	Setup.RailRepeat = RepeatSteps * Second;
	FCoopMissionHost Host;
	TestTrue(TEXT("armed"), Host.Start(Generation, Setup));
	FBerlinMissionFrame Frame;
	Frame.Generation = Generation;
	Frame.HostHQ = Frame.GuestHQ = ECoopHome::Deployed;
	Frame.bOpeningReady = true;
	TArray<uint32> Trains;
	const auto Step = [&](const uint32 Count)
	{
		bool bStepped = true;
		for (uint32 Index = 0; Index < Count; ++Index)
		{
			TArray<FBerlinEffect> Effects;
			CoopMissionWire::FParts Parts;
			Frame.Now += Second;
			++Frame.Tick;
			bStepped = Host.Step(Frame, Effects, Parts) && bStepped;
			for (const FBerlinEffect& Effect : Effects)
			{
				if (Effect.Action == EBerlinAction::StartRail)
				{
					Trains.Add(Effect.Occurrence);
				}
			}
		}
		return bStepped;
	};
	TestTrue(TEXT("opening"), Step(1));
	Film(Frame, 1);
	Frame.Alarm = 1;
	TestTrue(TEXT("alarm"), Step(1));
	Film(Frame, 2);
	for (uint32 Waited = 0; Waited < MaxWait && Trains.IsEmpty(); ++Waited)
	{
		TestTrue(TEXT("prepare"), Step(1));
	}
	TestTrue(TEXT("planned train"), Trains == TArray<uint32>{1});
	Frame.RailProgress.Add(FBerlinRailProgress{1, 0, 0, 1, 0, 1, true, true, true});
	TestTrue(TEXT("planned trains beaten"), Step(1)
		&& Host.State(EBerlinStage::Counterattack) == ECoopStageState::Completed);
	TestTrue(TEXT("trains go on"), Step(2 * RepeatSteps + 1) && Trains == TArray<uint32>{1, 2, 3});
	TestTrue(TEXT("stage stays closed"), Host.State(EBerlinStage::Counterattack) == ECoopStageState::Completed
		&& Host.Result() == ECoopResult::Running);
	Frame.Salvaged = BothTargets;
	TestTrue(TEXT("sabotage ends them"), Step(3 * RepeatSteps) && Trains.Num() == 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMissionCutTest, "RTS.Coop.Mission.Cut", CoopMissionTests::Flags)

bool FCoopMissionCutTest::RunTest(const FString& Parameters)
{
	using namespace CoopMissionTests;
	FCoopMissionSession Session;
	UCoopMissionView* View = NewObject<UCoopMissionView>();
	Session.Bind(*View, Generation);
	FCoopMissionJournal Journal;
	CoopMissionWire::FParts Parts;
	Fill(Journal);
	Journal.Flush(0, Parts);
	FCoopMissionCut Cut;
	TestTrue(TEXT("capture"), Cut.Capture(Journal));
	TestTrue(TEXT("restore"), Cut.Apply(*View, Generation));
	CoopMissionWire::FParts Observed;
	TestTrue(TEXT("applied full re-encodes"), View->Reader().Full(Observed) && Observed == Cut.Bodies);
	TestFalse(TEXT("old link"), Cut.Apply(*View, Generation - 1));
	Parts.Reset();
	TestTrue(TEXT("repair"), Session.Repair(Journal, 0, Parts));
	TestFalse(TEXT("repair once"), Session.Repair(Journal, 0, Parts));
	for (int32 Index = 0; Index < CoopMissionWire::MaxCues; ++Index)
	{
		TestTrue(TEXT("queue"), Journal.Cue({ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}}));
	}
	TestFalse(TEXT("bounded"), Journal.Cue({ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}}));
	Parts.Reset();
	Journal.Flush(1, Parts);
	for (const TArray<uint8>& Body : Parts)
	{
		TestTrue(TEXT("accepted"), Session.Apply(*View, Body) <= ECoopRead::Applied);
	}
	Parts.Reset();
	Journal.Cue({ECoopRow::Cue, 1, {1, 1, 1, 1, 0, Second}});
	if (not TestTrue(TEXT("extra"), Journal.Flush(2, Parts) && Parts.Num() == 2))
	{
		return false;
	}
	Session.Apply(*View, Parts[0]);
	TestTrue(TEXT("backpressure"), Session.Apply(*View, Parts[1]) == ECoopRead::Busy);
	FCoopMissionPicture Picture;
	const auto Hidden = [](uint64, uint32, uint32)
	{
		return false;
	};
	View->Sample(2, Hidden, Picture);
	TestEqual(TEXT("drain"), Picture.Live.Num(), CoopMissionWire::MaxCues);
	TestTrue(TEXT("retry"), Session.Retry(*View) == ECoopRead::Applied);
	View->Sample(2, Hidden, Picture);
	TestEqual(TEXT("tail"), Picture.Live.Num(), 1);
	return true;
}
#endif
