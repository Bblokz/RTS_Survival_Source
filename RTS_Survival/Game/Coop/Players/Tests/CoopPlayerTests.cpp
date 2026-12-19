#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../CoopPlayers.h"
#include "../Films/CoopFilmCatalogue.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerlinArrivalTest, "RTS.Coop.Players.Arrivals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBerlinArrivalTest::RunTest(const FString& Parameters)
{
	using EUnit = EBerlinArrivalUnit;
	const ERTSFaction Choices[] =
	{
		ERTSFaction::GerStrikeDivision, ERTSFaction::GerBreakthroughDoctrine, ERTSFaction::GerItalianFaction
	};
	const auto* Data = GetDefault<UCoopBerlinArrival>();
	const auto Verify = [this, Data](const ERTSFaction Faction)
	{
		const bool bStrike = Faction == ERTSFaction::GerStrikeDivision;
		const auto& Picks = Data->PicksFor(Faction);
		const int32 Original = bStrike ? 13 : 11;
		TestEqual(TEXT("whole force rounding"), Picks.Num(), (Original * 60 + 50) / 100);
		TestFalse(TEXT("HQ separate"), Picks.Contains(EUnit::HQ));
		TestEqual(TEXT("siege"), Picks.Contains(EUnit::Siege), not bStrike);
		TestEqual(TEXT("mortar"), Picks.Contains(EUnit::Mortar), bStrike);
		TestEqual(TEXT("commander"), Picks.Contains(bStrike ? EUnit::IIICommander : EUnit::IVCommander), true);
		TestTrue(TEXT("PaK"), Picks.Contains(EUnit::PaK38));
		TestTrue(TEXT("salvage"), Picks.Contains(EUnit::Scavengers));
		return Picks.FilterByPredicate([](const EUnit Unit)
		{
			return Unit == EUnit::Harvester;
		}).Num();
	};
	for (int32 Pair = 0; Pair < 9; ++Pair)
	{
		for (int32 Difficulty = 0; Difficulty < 5; ++Difficulty)
		{
			const int32 First = Verify(Choices[Pair / 3]);
			const int32 Second = Verify(Choices[Pair % 3]);
			TestEqual(TEXT("both fields"), First + Second, 4);
			FCoopOpening Jobs[2];
			int32 Grants = 0;
			for (auto& Opening : Jobs)
			{
				Opening.Phase = ECoopHQPhase::Deploying;
				Grants += Opening.ClaimGrant();
				TestFalse(TEXT("duplicate completion"), Opening.ClaimGrant());
				Opening.Phase = ECoopHQPhase::Mobile;
				TestFalse(TEXT("redeploy"), Opening.ClaimGrant());
			}
			TestEqual(TEXT("both bases granted"), Grants, 2);
			TestEqual(TEXT("radixite"), FCoopOpening::Radixite * Grants, 1200);
			TestEqual(TEXT("metal"), FCoopOpening::Metal * Grants, 400);
			TestEqual(TEXT("parts"), FCoopOpening::Parts * Grants, 200);
		}
	}
	TestTrue(TEXT("exact class"), Data->SiegePath().EndsWith(TEXT("Ger_Vehicle_JagdPanzerIV70_Siege_C")));
	FCoopOpening Job;
	TestFalse(TEXT("pending"), Job.Settled());
	Job.Phase = ECoopHQPhase::Destroyed;
	TestFalse(TEXT("death before grant"), Job.ClaimGrant());
	TestTrue(TEXT("death settles"), Job.Settled());
	Job.Slots.AddDefaulted();
	TestFalse(TEXT("still waiting on column"), Job.Settled());
	Job.Slots[0].bOrdered = true;
	Job.Phase = ECoopHQPhase::Mobile;
	Job.bGranted = true;
	TestTrue(TEXT("mobile stays settled"), Job.Settled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerlinSupplyTest, "RTS.Coop.Players.Supply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBerlinSupplyTest::RunTest(const FString& Parameters)
{
	using FQueue = FCoopSupplyQueue;
	TestEqual(TEXT("tie"), int32(FQueue::Representative(3, 0)), 1);
	TestEqual(TEXT("replace"), int32(FQueue::Representative(1, 2)), 2);
	FQueue Queue;
	Queue.Capture(2, true);
	for (const int32 Expected : {2, 1, 2, 1})
	{
		TestEqual(TEXT("lease"), int32(Queue.Select(3, 0)), Expected);
		Queue.Lease = uint8(Expected);
		Queue.bCommitted = false;
		TestFalse(TEXT("single lease"), bool(Queue.Select(3, 0)));
		TestTrue(TEXT("load"), Queue.Commit(Queue.Generation, Queue.Lease));
		Queue.Lease = 0;
		TestFalse(TEXT("wait for returning owner"), bool(Queue.Select(3, Queue.Next)));
	}
	Queue.Capture(2, false);
	const uint32 First = Queue.Generation;
	Queue.Lease = Queue.Select(1, 0);
	TestEqual(TEXT("unavailable"), int32(Queue.Lease), 1);
	TestTrue(TEXT("load first"), Queue.Commit(First, 1));
	TestFalse(TEXT("duplicate load"), Queue.Commit(First, 1));
	Queue.Lease = 0;
	TestEqual(TEXT("redeploy"), int32(Queue.Select(3, 1)), 2);
	Queue.Lease = 2;
	Queue.bCommitted = false;
	TestTrue(TEXT("load other"), Queue.Commit(First, 2));
	Queue.Lease = 0;
	TestFalse(TEXT("one shot ends"), bool(Queue.Select(3, 0)));
	Queue.Capture(3, true);
	TestFalse(TEXT("Soviet"), bool(Queue.Select(3, 0)));
	Queue.Capture(1, true);
	Queue.Lease = 1;
	TestFalse(TEXT("old callback"), Queue.Commit(First, 1));
	Queue.Lease = 0;
	TestEqual(TEXT("preload death retries"), int32(Queue.Select(3, 0)), 1);
	FCoopTruckRun Run;
	Run.Trip = 7;
	TestFalse(TEXT("empty"), Run.Credit(7));
	Run.bLoaded = true;
	TestFalse(TEXT("other truck"), Run.Credit(8));
	TestTrue(TEXT("original owner"), Run.Credit(7));
	TestFalse(TEXT("duplicate credit"), Run.Credit(7));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerlinFilmTest, "RTS.Coop.Players.VotesAndResume",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBerlinFilmTest::RunTest(const FString& Parameters)
{
	FCoopFilmDirector Director;
	int32 Ends = 0;
	Director.Duration = [](uint8)
	{
		return int64(9000);
	};
	Director.Finished = [&Ends](uint32, ECoopFilmEnd)
	{
		++Ends;
	};
	FCoopFilmClock Clock;
	Clock.Generation = Clock.Round = 1;
	Clock.bGuestConnected = true;
	FCoopFilmRequest Opening;
	Opening.Cue = 1;
	Opening.Cause = 1;
	TestTrue(TEXT("accepted"), Director.RequestFilm(Opening));
	TestTrue(TEXT("repeat"), Director.RequestFilm(Opening));
	Director.Step(Clock);
	TestEqual(TEXT("lead"), Director.State().Start, int64(500));
	Clock.Now = 1490;
	Director.Step(Clock);
	FCoopFilmVote Host = {1, 1, 1, true};
	TestFalse(TEXT("short"), Director.Vote(1, Host));
	Clock.Now = 1500;
	Director.Step(Clock);
	TestFalse(TEXT("spoof"), Director.Vote(3, Host));
	TestTrue(TEXT("full second"), Director.Vote(1, Host));
	TestFalse(TEXT("repeat"), Director.Vote(1, Host));
	Clock.bFrozen = true;
	Director.Step(Clock);
	TestFalse(TEXT("frozen"), Director.Vote(2, Host));
	TestEqual(TEXT("retained"), int32(Director.State().Votes), 1);
	Clock.Generation = Clock.Round = 2;
	Clock.bFrozen = false;
	Clock.bGuestConnected = false;
	Director.Step(Clock);
	TestFalse(TEXT("old generation"), Director.Vote(2, Host));
	Host.Generation = Host.Round = 2;
	TestFalse(TEXT("delegated"), Director.Vote(2, Host));
	Clock.bGuestConnected = true;
	Director.Step(Clock);
	TestTrue(TEXT("return vote"), Director.Vote(2, Host));
	TestEqual(TEXT("commit"), Director.State().Until(), int64(2000));
	FCoopPlayers Reader;
	auto* Data = NewObject<UCoopFilmCatalogue>();
	Data->Opening.Shots.AddDefaulted_GetRef().DurationMs = 9000;
	Reader.Catalogue = Data;
	auto Fields = Reader.FilmFields(Director.State(), Clock.Now);
	TestTrue(TEXT("restore"), Reader.ReadFilmFields(Fields));
	TestEqual(TEXT("mask"), int32(Reader.Applied.Votes), 3);
	Fields.Pop();
	TestFalse(TEXT("truncated"), Reader.ReadFilmFields(Fields));
	Clock.Now = 1999;
	Director.Step(Clock);
	TestTrue(TEXT("still fenced"), Director.BlocksOrders());
	Clock.Now = 2000;
	Director.Step(Clock);
	Director.Step(Clock);
	TestFalse(TEXT("cleared"), Director.BlocksOrders());
	TestEqual(TEXT("one end"), Ends, 1);
	TestEqual(TEXT("clear votes"), int32(Director.State().Votes), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerlinFilmBoundaryTest, "RTS.Coop.Players.FilmBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBerlinFilmBoundaryTest::RunTest(const FString& Parameters)
{
	FCoopFilmDirector Director;
	Director.Duration = [](uint8)
	{
		return int64(3000);
	};
	FCoopFilmClock Clock = {0, 2.0, 1, 1, false, true};
	Director.RequestFilm({2, 1, 0, 0});
	Director.Step(Clock);
	TestEqual(TEXT("rate"), Director.State().Start, int64(1000));
	TestFalse(TEXT("no overlapping runway"), Director.RequestFilm({3, 2, 2500, 8}));
	TestTrue(TEXT("clear runway"), Director.RequestFilm({3, 2, 5000, 8}));
	Clock.Now = 3000;
	Director.Step(Clock);
	FRTSControlHeader Header;
	TestTrue(TEXT("R guest"), CoopPlayerWire::Receive(Director, Header, CoopPlayerWire::Vote(1)));
	auto Bad = CoopPlayerWire::Vote(1);
	Bad.Put(2, 1);
	TestFalse(TEXT("claimed seat"), CoopPlayerWire::Receive(Director, Header, Bad));
	Clock.Now = 4000;
	Director.Step(Clock);
	TestTrue(TEXT("natural"), Director.State().Reason == ECoopFilmEnd::Natural);
	Director.Step(Clock);
	TestFalse(TEXT("old instance"), Director.Vote(1, {1, 1, 1, true}));
	Clock.Now = 5000;
	Director.Step(Clock);
	Director.SubjectLost(9);
	TestEqual(TEXT("other aircraft"), Director.State().Skip, int64(0));
	Director.SubjectLost(8);
	TestEqual(TEXT("host loss"), Director.State().Skip, int64(6000));
	Director.Cancel();
	TestTrue(TEXT("debrief"), Director.State().Reason == ECoopFilmEnd::Result);
	FCoopFilmCut Cut;
	Cut.Shots.AddDefaulted(2);
	Cut.Shots[0].DurationMs = 7000;
	Cut.Shots[1].DurationMs = 11000;
	int64 Local = 0;
	TestEqual(TEXT("seek next"), Cut.Segment(7000, Local), 1);
	TestEqual(TEXT("line offset"), Local, int64(0));
	TestEqual(TEXT("exclusive end"), Cut.Segment(18000, Local), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerlinBayWireTest, "RTS.Coop.Players.BayRestore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBerlinBayWireTest::RunTest(const FString& Parameters)
{
	FCoopBayLook Source;
	Source.Generation = 1;
	Source.Phase = ESupplyPointState::LoadingTruck;
	Source.Deadline = 2345;
	Source.Holder = 2;
	Source.Lease = 1;
	Source.Trucks[0] = {1, 8, ESupplyTruckState::BeingLoaded, false};
	Source.Trucks[1] = {2, 12, ESupplyTruckState::DrivingToBase, true};
	FCoopBayLook Copy;
	auto Bytes = CoopPlayerWire::Bay(Source);
	TestTrue(TEXT("restore"), CoopPlayerWire::ReadBay(Bytes, Copy));
	TestTrue(TEXT("return cargo"), Copy.Trucks[1].bLoaded);
	TestEqual(TEXT("timer"), Copy.Deadline, Source.Deadline);
	Bytes.Data.Pop();
	TestFalse(TEXT("truncated"), CoopPlayerWire::ReadBay(Bytes, Copy));
	Source.Lease = 2;
	TestFalse(TEXT("invalid occupant"), CoopPlayerWire::ReadBay(CoopPlayerWire::Bay(Source), Copy));
	Source.Lease = 3;
	TestFalse(TEXT("invalid seat"), CoopPlayerWire::ReadBay(CoopPlayerWire::Bay(Source), Copy));
	return true;
}
#endif
