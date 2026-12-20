#if WITH_DEV_AUTOMATION_TESTS

#include "RTSResumeSession.h"
#include "RTSResumeStream.h"
#include "RTSReturnLobby.h"
#include "../../Coop/Contracts/CoopEnemyBridge.h"
#include "../../Coop/Contracts/CoopMatchContext.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "RTSResumeBindings.h"
#include "../Orders/RTSOrderSession.h"
#include "../Players/RTSOwnerSession.h"
#include "UObject/Package.h"
#include "../Start/RTSMatchStart.h"
#include "../Vision/RTSVisionBindings.h"
#include "Misc/AutomationTest.h"

namespace RTSResumeTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FRTSSnapshotWriter Fixture()
	{
		FRTSSnapshotWriter Writer;
		auto& Manifest = Writer.Manifest;
		Manifest.Id = 2;
		Manifest.Round = 3;
		Manifest.Epoch = 2;
		Manifest.Cut.Tick = 99;
		Manifest.Cut.Movement = 0xfffffff0;
		Manifest.Cut.Simulation = 12345678901ULL;
		Manifest.Cut.LastRequest = 11;
		Manifest.Setup = FRTSStartWire::Hash({'s', 'e', 't', 'u', 'p'});
		Writer.Add(ERTSSnapshotSection::Identity, 1, 1, {'a', 'b', 'c'});
		Writer.Add(ERTSSnapshotSection::Private, RTSResumeRows::Mission, 0, FRTSResumeMission().WorldRecord());
		Writer.Seal();
		return Writer;
	}

	/** @brief Supply an independently observable replica for a transfer with a deliberately broken first apply. */
	struct FReplica final : IRTSReplicaSection
	{
		bool bDamage = true;
		int32 Replacements = 0;
		TMap<uint64, TArray<uint8>> Applied;

		bool Start(ERTSSnapshotSection, const bool bReplace) override
		{
			Applied.Reset();
			Replacements += int32(bReplace);
			return true;
		}

		bool Apply(const FRTSResumeRow& Row) override
		{
			auto& Value = Applied.Add(Row.Key, Row.Data);
			if (bDamage)
			{
				Value[0] ^= 1;
				bDamage = false;
			}
			return true;
		}

		ERTSApplyResult Resolve() override
		{
			return ERTSApplyResult::Applied;
		}

		bool Observe(uint8, const uint64 Key, TArray<uint8>& Data) const override
		{
			Data = Applied.FindRef(Key);
			return not Data.IsEmpty();
		}
	};

	static bool SendToReader(FRTSSnapshotReader& Reader, const FRTSSnapshotManifest& Expected,
		const ERTSControl Kind, FRTSStartWire Body)
	{
		using namespace RTSResumeWire;
		if (Kind == Begin)
		{
			return Reader.Begin(Body, Expected, 0);
		}
		return Kind == Part ? Reader.Part(Body, 0) : Kind == End && Reader.End(Body);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeDeadline, "RTS.Net.Resume.Deadline", RTSResumeTests::Flags)

bool FRTSResumeDeadline::RunTest(const FString&)
{
	FRTSReconnectCoordinator Host;
	FRTSSeatBinding Guest;
	Guest.State = ERTSSeatState::Active;
	Guest.Generation = 1;
	TestFalse(TEXT("running return"), Host.Challenge(0));
	TestTrue(TEXT("drop"), Host.Loss(1, 100));
	TestFalse(TEXT("duplicate"), Host.Loss(1, 101));
	const int64 Deadline = 100 + Host.Window;
	TestTrue(TEXT("cut"), Host.Boundary({}));
	TestTrue(TEXT("retry"), Host.Challenge(102) && Host.Admit(103 + 6 * RTSStart::Second) && Host.Loaded(104 + 6 * RTSStart::Second));
	TestFalse(TEXT("stale logout"), Host.Loss(1, 105 + 6 * RTSStart::Second));
	TestTrue(TEXT("apply drop"), Host.Loss(2, 106 + 6 * RTSStart::Second));
	TestEqual(TEXT("deadline retained"), Host.Deadline, Deadline);
	TestFalse(TEXT("never early"), Host.Decide(Guest, Deadline - 1, false));
	TestTrue(TEXT("expiry"), Host.Decide(Guest, Deadline, false));
	TestTrue(TEXT("host focus"), Host.Grant.SetFocus(2));
	TestFalse(TEXT("guest denied"), Host.Grant.Controls(2, 2));
	TestFalse(TEXT("grant once"), Host.Decide(Guest, Deadline, true));
	TestTrue(TEXT("open"), Host.Open(Deadline) && Host.Boundary({}));
	TestTrue(TEXT("bind"), Host.Challenge(Deadline) && Host.Admit(Deadline) && Guest.Bind(Host.Generation));
	TestTrue(TEXT("ready"), Host.Loaded(Deadline) && Host.Applied(Deadline));
	TestFalse(TEXT("reserve release"), Host.Acknowledged(Deadline, Host.Deadline));
	const int64 Instant = Deadline + 2 * RTSStart::Second;
	TestTrue(TEXT("commit"), Host.Acknowledged(Deadline, Instant));
	TestFalse(TEXT("same frame end loses"), Host.Decide(Guest, Deadline, true));
	TestTrue(TEXT("release"), Host.Decide(Guest, Instant, true));
	TestFalse(TEXT("handback"), Host.Grant.Controls(1, 2));
	TestEqual(TEXT("reset focus"), int32(Host.Grant.Focus), 1);
	TestTrue(TEXT("second incident"), Host.Loss(Host.Generation, Instant) && Host.Boundary({}));
	TestTrue(TEXT("end first"), Host.Decide(Guest, Instant, true));
	TestFalse(TEXT("late ack"), Host.Acknowledged(Instant, Instant + RTSStart::Second));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeLiveness, "RTS.Net.Resume.Life", RTSResumeTests::Flags)

bool FRTSResumeLiveness::RunTest(const FString&)
{
	FRTSReturnLife Life;
	FRTSStartWire Beat;
	TestTrue(TEXT("send"), Life.Due(RTSStart::Second, Beat));
	for (int32 Size = 0; Size <= 9; ++Size)
	{
		FRTSStartWire Invalid;
		Invalid.Data.Init(255, Size);
		TestFalse(TEXT("malformed or future echo"), Life.Receive(Invalid, 1));
	}
	FRTSStartWire Reply;
	Reply.Put(1);
	Reply.Put(1);
	TestTrue(TEXT("fresh echo"), Life.Receive(Reply, 11));
	Reply.Cursor = 0;
	TestFalse(TEXT("old echo"), Life.Receive(Reply, 12));
	TestTrue(TEXT("five seconds"), Life.Lost(11 + Life.Timeout));
	TestFalse(TEXT("before five seconds"), Life.Lost(10 + Life.Timeout));
	FRTSReturnRetry Retry;
	for (const int64 Seconds : {1, 2, 4, 8, 8})
	{
		Retry.Failed(0);
		TestTrue(TEXT("retry"), Retry.Due(Seconds * RTSStart::Second));
		TestFalse(TEXT("consume once"), Retry.Due(Seconds * RTSStart::Second));
	}
	FRTSFrozenCut Cut;
	Cut.Movement = MAX_uint32;
	constexpr int64 Release = 5000000000000LL;
	const double Origin = Cut.Origin(Release);
	TestEqual(TEXT("wrap"), uint32(FMath::RoundToInt64((double(Release) / RTSStart::Second - Origin) * 1000.) + 1), 0u);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeIdentity, "RTS.Net.Resume.Identity", RTSResumeTests::Flags)

bool FRTSResumeIdentity::RunTest(const FString&)
{
	FRTSLobbyView View;
	View.Lobby = FGuid::NewGuid();
	View.Occupy(1, TEXT("Host"));
	View.Occupy(2, TEXT("Guest"));
	View.Ready = 3;
	View.Apply(1, View.Request(1, ERTSLobbyAction::Start));
	FRTSLobbyLock Lock;
	Lock.Freeze(View);
	FRTSReturnSeat Seat;
	Seat.Setup = View.Setup;
	if (not TestTrue(TEXT("issue"), Seat.Issue()))
	{
		return false;
	}
	const FGuid Attempt = FGuid::NewGuid();
	const FString Challenge = TEXT("challenge");
	const auto Message = Seat.Hello(Challenge, Attempt, Seat.Secret);
	for (int32 Index = 0; Index < Message.Num(); ++Index)
	{
		auto Modified = Message;
		Modified[Index] ^= 1;
		auto Copy = Seat;
		TestFalse(TEXT("altered field"), Copy.Verify(Challenge, Modified, 0));
	}
	auto Extended = Message;
	Extended.Add(0);
	TestFalse(TEXT("trailing"), Seat.Verify(Challenge, Extended, 0));
	TestFalse(TEXT("short"), Seat.Verify(Challenge, {}, 0));
	TestFalse(TEXT("wrong challenge"), Seat.Verify(TEXT("other"), Message, 0));
	TestFalse(TEXT("rate limit"), Seat.Verify(Challenge, Message, 1));
	constexpr int64 Fresh = 10 * RTSStart::Second;
	TestTrue(TEXT("proof"), Seat.Verify(Challenge, Message, Fresh));
	TestFalse(TEXT("pending replay"), Seat.Verify(Challenge, Message, Fresh));
	Seat.Rotate();
	TestFalse(TEXT("rotation"), Seat.Verify(Challenge, Message, Fresh));
	TestFalse(TEXT("used attempt"), Seat.Verify(Challenge, Seat.Hello(Challenge, Attempt, Seat.Secret), Fresh));
	const auto Next = Seat.Hello(Challenge, FGuid::NewGuid(), Seat.Secret);
	TestTrue(TEXT("next"), Seat.Verify(Challenge, Next, Fresh));
	Seat.Abandon();
	TestFalse(TEXT("abandoned replay"), Seat.Verify(Challenge, Next, Fresh));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeSnapshot, "RTS.Net.Resume.Snapshot", RTSResumeTests::Flags)

bool FRTSResumeSnapshot::RunTest(const FString&)
{
	auto Writer = RTSResumeTests::Fixture();
	TestTrue(TEXT("sealed"), Writer.bSealed);
	TestEqual(TEXT("python manifest"), Writer.Manifest.Encode().Digest(),
		FString(TEXT("58BA911C5EABE9C74A4D15DBDD66600DF0D985EA5E41417FF302444FD6D3122A")));
	FRTSSnapshotReader Reader;
	RTSResumeTests::FReplica Replica;
	const auto Send = [&](const ERTSControl Kind, const FRTSStartWire& Body)
	{
		return RTSResumeTests::SendToReader(Reader, Writer.Manifest, Kind, Body);
	};
	const auto Reply = [&](const ERTSControl Kind, FRTSStartWire Body)
	{
		return Writer.Receive(Kind, Body);
	};
	constexpr int32 PumpLimit = 64;
	for (int32 Step = 0; Step < PumpLimit && not Writer.bComplete; ++Step)
	{
		Writer.Pump(Send);
		TestTrue(TEXT("reader pump"), Reader.Pump(Replica, Step, Reply));
	}
	TestTrue(TEXT("completed"), Writer.bComplete && Reader.bComplete);
	TestEqual(TEXT("wrong applied digest repaired"), Replica.Replacements, 1);
	auto Invalid = Writer.Manifest.Encode();
	Invalid.Data.Add(0);
	FRTSSnapshotManifest Manifest;
	TestFalse(TEXT("manifest trailing"), Manifest.Decode(Invalid));
	FRTSSnapshotWriter Limit;
	Limit.Bytes = RTSResumeWire::MaxBytes;
	TestFalse(TEXT("oversize"), Limit.Add(ERTSSnapshotSection::Identity, 1, 1, {1}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeHostile, "RTS.Net.Resume.Hostile", RTSResumeTests::Flags)

bool FRTSResumeHostile::RunTest(const FString&)
{
	using namespace RTSResumeWire;
	auto Writer = RTSResumeTests::Fixture();
	FRTSSnapshotReader Reader;
	auto Manifest = Writer.Manifest.Encode();
	TestTrue(TEXT("begin"), Reader.Begin(Manifest, Writer.Manifest, 0));
	Writer.bStarted = true;
	FRTSStartWire Saved;
	Writer.Pump([&Saved](ERTSControl, const FRTSStartWire& Body)
	{
		Saved = Body;
		return true;
	});
	TestTrue(TEXT("first"), Reader.Part(Saved, 0));
	Saved.Cursor = 0;
	TestFalse(TEXT("duplicate"), Reader.Part(Saved, 0));
	for (const auto Kind : {Receipt, Applied, Replace, Complete})
	{
		auto Expected = Writer.Prefix();
		if (Kind == Complete)
		{
			Expected = Writer.Manifest.Proof();
		}
		if (Kind == Applied || Kind == Receipt)
		{
			Expected.Put(1);
		}
		if (Kind == Applied)
		{
			Expected.PutText(Writer.Current().Digest);
		}
		for (int32 Index = 0; Index <= Expected.Data.Num(); ++Index)
		{
			auto Copy = Writer;
			Copy.bEnded = Kind == Complete;
			auto Body = Expected;
			if (Index == Body.Data.Num())
			{
				Body.Data.Add(0);
			}
			else
			{
				Body.Data[Index] ^= 1;
			}
			TestFalse(TEXT("tampered reply"), Copy.Receive(Kind, Body));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeReports, "RTS.Net.Resume.Reports", RTSResumeTests::Flags)

bool FRTSResumeReports::RunTest(const FString&)
{
	FRTSMatchStart Start;
	Start.bHost = true;
	const auto Fixture = RTSResumeTests::Fixture();
	FRTSReadyReport Guest;
	Guest.Samples = RTSStart::Samples;
	Guest.Mask = RTSStart::Prerequisites;
	Guest.Epoch = Fixture.Manifest.Epoch;
	FRTSStartWire Inventory;
	Inventory.WriteReport(Guest);
	auto Ready = Fixture.Manifest.Proof();
	Ready.WriteReport(Guest);
	for (const auto Kind : {RTSResumeWire::Inventory, ERTSControl::Ready})
	{
		const auto& Message = Kind == ERTSControl::Ready ? Ready : Inventory;
		for (int32 Length = 0; Length <= Message.Data.Num(); ++Length)
		{
			auto Damaged = Message;
			if (Length == Message.Data.Num())
			{
				Damaged.Data.Add(0);
			}
			else
			{
				Damaged.Data.SetNum(Length);
			}
			FRTSReadyReport Parsed;
			auto Report = Damaged;
			Report.Cursor = Kind == ERTSControl::Ready ? Fixture.Manifest.Proof().Data.Num() : 0;
			TestFalse(TEXT("report length"), Report.ReadReport(Parsed));
			FRTSResumeSession Session;
			Session.bReturning = Session.bSlots = true;
			Session.bInventory = Kind == ERTSControl::Ready;
			Session.Writer.Manifest = Fixture.Manifest;
			Session.Writer.bComplete = true;
			Session.Receive(Start, Kind, Damaged, true);
			TestFalse(TEXT("invalid report rejected"), Session.Failure.IsEmpty());
			TestFalse(TEXT("cannot arm"), Session.bRemoteReady);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeGrantPartition, "RTS.Net.Resume.Partition", RTSResumeTests::Flags)

bool FRTSResumeGrantPartition::RunTest(const FString&)
{
	FRTSControlGrant Grant;
	Grant.bDelegated = true;
	TArray<uint8> Owners;
	const auto Resolve = [](const int32 Id)
	{
		return Id;
	};
	const auto Submit = [&Owners](const uint8 Owner, const TArray<int32>&)
	{
		Owners.Add(Owner);
	};
	const TArray<int32> Mixed = {2, 1, 2};
	TestTrue(TEXT("split"), Grant.Partition(1, Mixed, Resolve, Submit));
	TestTrue(TEXT("one per owner"), Owners.Num() == 2 && Owners[0] == 1 && Owners[1] == 2);
	Owners.Reset();
	TestFalse(TEXT("guest cannot claim"), Grant.Partition(2, Mixed, Resolve, Submit));
	Grant.bDelegated = false;
	TestFalse(TEXT("handback"), Grant.Partition(1, Mixed, Resolve, Submit));
	TestTrue(TEXT("no partial debit"), Owners.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeFence, "RTS.Net.Resume.Fence", RTSResumeTests::Flags)

bool FRTSResumeFence::RunTest(const FString&)
{
	FRTSFreezeGuard Fence;
	Fence.Token = 1;
	Fence.bHeld = true;
	int32 Count = 0;
	const auto Work = [&Count](UObject&)
	{
		++Count;
	};
	const TWeakObjectPtr<UObject> Owner(GetTransientPackage());
	Fence.Complete({Owner, 1, Work});
	Fence.Complete({Owner, 2, Work});
	TestEqual(TEXT("held"), Count, 0);
	Fence.Drain();
	Fence.Drain();
	TestEqual(TEXT("exactly once"), Count, 1);
	FRTSResumeParents Parents;
	Parents.Parents.Add(1, 2);
	Parents.Parents.Add(2, 1);
	TArray<uint64> Order;
	TestFalse(TEXT("cycle"), Parents.Sort(Order));
	Parents.Parents.Add(2, 0);
	TestTrue(TEXT("parents first"), Parents.Sort(Order) && Order.Num() == 2 && Order[0] == 2);
	FRTSResumeMission Empty;
	FRTSStartWire Body;
	Body.Data = Empty.Encode();
	TestTrue(TEXT("absent mission"), Empty.Apply(Body) && Empty.Revision == 0 && Empty.Payload.IsEmpty());
	Body.Cursor = 0;
	Body.Data.Add(0);
	TestFalse(TEXT("trailing mission"), Empty.Apply(Body));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumePrivateBridge, "RTS.Net.Resume.OrderAndOwnerBridge", RTSResumeTests::Flags)

bool FRTSResumePrivateBridge::RunTest(const FString&)
{
	auto Context = MakeShared<FRTSMatchStart>();
	Context->Orders = MakeShared<FRTSOrderSession>();
	Context->Owner = MakeShared<FRTSOwnerSession>();
	FRTSResumeBindings Bridge(*Context);
	TestTrue(TEXT("start layout"), Bridge.Start(ERTSSnapshotSection::World, false));
	const FRTSOrderAddress Address{{1, ERTSNetAddressKind::Map}, 1, 2, 3};
	FRTSStartWire Layout;
	Address.Write(Layout);
	TestFalse(TEXT("wrong capability"), Bridge.Apply({RTSResumeRows::Layout, 2, Layout.Data}));
	TestTrue(TEXT("bind"), Bridge.Apply({RTSResumeRows::Layout, Address.Capability, Layout.Data}));
	TArray<uint8> Observed;
	TestTrue(TEXT("bound key"), Bridge.Observe(RTSResumeRows::Layout, Address.Capability, Observed)
		&& Observed == Layout.Data);
	TestTrue(TEXT("start owner"), Bridge.Start(ERTSSnapshotSection::Private, false));
	FOwnerFrame Frame;
	Frame.Stamp = 100;
	const uint64 Asset = Address.Address.Key();
	Frame.Values.Add({EOwnerField::Requirement, Asset, 17, 1}, FOwnerValue{2, 4, 6, 8, 10, 0x30001});
	Frame.Values.Add({EOwnerField::OrderPose, Asset, 8, 1}, FOwnerValue{-10, 20, -30, 40, 5, 0x12345678});
	FRTSOwnerPublisher Publisher;
	TestTrue(TEXT("freeze private frame"), Publisher.Publish(Frame, true));
	FOwnerPacket Packet;
	TArray<FRTSResumeRow> Pages;
	while (Publisher.Next(Packet))
	{
		auto& Row = Pages.AddDefaulted_GetRef();
		Row.Kind = RTSResumeRows::Owner;
		Row.Key = Pages.Num();
		Row.Data.Add(uint8(Packet.Kind));
		Row.Data.Append(Packet.Body.Data);
		TestTrue(TEXT("owner page"), Bridge.Apply(Row));
	}
	TestTrue(TEXT("mirror ready"), Context->Owner->Mirror.Ready());
	TestEqual(TEXT("same private digest"), Context->Owner->Mirror.Frame().Digest(), Publisher.Outgoing().Digest());
	for (const auto& Row : Pages)
	{
		TestFalse(TEXT("unbound mirror cannot prove applied state"), Bridge.Observe(Row.Kind, Row.Key, Observed));
	}
	TestTrue(TEXT("reset for replacement"), Bridge.Start(ERTSSnapshotSection::Private, true));
	TestFalse(TEXT("old view removed"), Context->Owner->Mirror.Ready());
	TestFalse(TEXT("old evidence removed"), Bridge.Observe(RTSResumeRows::Owner, 1, Observed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeDebriefTest, "RTS.Net.Resume.CoopDebrief", RTSResumeTests::Flags)

bool FRTSResumeDebriefTest::RunTest(const FString& Parameters)
{
	auto Start = MakeShared<FRTSMatchStart>();
	Start->Resume = MakeShared<FRTSResumeSession>();
	Start->Orders = MakeShared<FRTSOrderSession>();
	auto& Session = *Start->Resume;
	Session.Providers = MakeShared<FRTSResumeBindings>(*Start);
	Session.Seat = MakeShared<FRTSReturnSeat>();
	FWorldContext Travel;
	Travel.TravelURL = TEXT("?closed");
	TestFalse(TEXT("No co-op result"), FRTSReturnLobby::KeepDebrief(&Start.Get(), &Travel));
	Start->Coop = MakeShared<FCoopMatchContext>(*Start);
	TestFalse(TEXT("Active guest still retries"), FRTSReturnLobby::KeepDebrief(&Start.Get(), &Travel));
	TestEqual(TEXT("Active disconnect travel unchanged"), Travel.TravelURL, FString(TEXT("?closed")));

	Start->Coop->bFinished = true;
	Start->bHost = true;
	Session.Lost(*Start, Session.Host.Generation);
	TestFalse(TEXT("Host stays out of the wait"), Session.Blocked());
	TestEqual(TEXT("No reconnect deadline"), Session.Host.Deadline, int64(0));
	Start->bHost = false;
	Session.Lost(*Start, Session.Host.Generation);
	TestFalse(TEXT("Guest stays out of the wait"), Session.Blocked());
	TestTrue(TEXT("No loss fence"), Start->Orders->bOpen);
	TestTrue(TEXT("Guest consumes the failure"), FRTSReturnLobby::KeepDebrief(&Start.Get(), &Travel));
	TestTrue(TEXT("Automatic disconnect travel cancelled"), Travel.TravelURL.IsEmpty());
	const FString Menu = TEXT("Menu");
	Travel.TravelURL = Menu;
	TestTrue(TEXT("Repeated failure handled"), FRTSReturnLobby::KeepDebrief(&Start.Get(), &Travel));
	TestEqual(TEXT("Explicit menu travel preserved"), Travel.TravelURL, Menu);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeSubjectsTest, "RTS.Coop.Enemy.DelegatedSubjects", RTSResumeTests::Flags)

bool FRTSResumeSubjectsTest::RunTest(const FString& Parameters)
{
	FRTSMatchStart Start;
	Start.bHost = true;
	Start.Resume = MakeShared<FRTSResumeSession>();
	Start.Resume->Host.Phase = ERTSReturnPhase::Delegated;
	Start.Coop = MakeShared<FCoopMatchContext>(Start);
	auto& Context = *Start.Coop;
	auto* const Runner = GetMutableDefault<AActor>();
	auto* const Aircraft = GetMutableDefault<APawn>();
	Context.Runners.AddDefaulted();
	Context.RefreshSubjects();
	TestTrue(TEXT("No stale runners after revoke"), Context.Runners.IsEmpty());
	Context.Fleeing.Add(Runner);
	Context.Fleeing.Add(Runner);
	Context.FilmSubject = Aircraft;
	Context.Players.Films.Duration = [](uint8)
	{
		constexpr int64 DurationMs = 3000;
		return DurationMs;
	};
	Context.RefreshSubjects();
	if (not TestEqual(TEXT("One local marker per runner"), Context.Runners.Num(), 1))
	{
		return false;
	}
	const uint64 Marker = Context.Runners[0].Address;
	TestTrue(TEXT("Local runner resolves"), CoopBindings::ResolveSubject(&Start, Marker) == Runner);
	TestTrue(TEXT("Local plane resolves"), CoopBindings::ResolveSubject(&Start, Context.AircraftAddress) == Aircraft);
	Context.Players.Films.Step({0, 1.0, Start.Resume->Host.Generation, Start.Resume->Host.Round, false, false});
	const auto& Film = Context.Players.Films.State();
	TestEqual(TEXT("Sturmovik scheduled"), Film.Cue, FCoopFilmDirector::Sturmovik);
	TestEqual(TEXT("Film uses plane"), Film.Subject, Context.AircraftAddress);
	Context.RefreshSubjects();
	TestTrue(TEXT("Local address stable"), Context.Runners.Num() == 1 && Context.Runners[0].Address == Marker);
	Context.Fleeing.Reset();
	Context.FilmSubject.Reset();
	Context.RefreshSubjects();
	TestTrue(TEXT("Last runner removed"), Context.Runners.IsEmpty());
	TestEqual(TEXT("Aircraft loss handled"), Context.AircraftAddress, uint64(0));
	Start.bHost = false;
	TestNull(TEXT("Guests cannot use local keys"), CoopBindings::ResolveSubject(&Start, Marker));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSResumeRestoreOrderTest, "RTS.Net.Resume.LooksBeforeAims",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSResumeRestoreOrderTest::RunTest(const FString& Parameters)
{
	FRTSNetEvent Aim, Look, Later;
	Aim.Type = Later.Type = ERTSNetEventType::MountAim;
	Look.Type = ERTSNetEventType::Look;
	Aim.Address = Look.Address = {16, ERTSNetAddressKind::Pawn};
	Later.Address = {17, ERTSNetAddressKind::Pawn};
	TestTrue(TEXT("Mode first"), FRTSResumeStream::RestoresBefore(Look, Aim));
	TestFalse(TEXT("Aim waits"), FRTSResumeStream::RestoresBefore(Aim, Look));
	TestTrue(TEXT("Units stay together"), FRTSResumeStream::RestoresBefore(Aim, Later));
	TestFalse(TEXT("Strict order"), FRTSResumeStream::RestoresBefore(Aim, Aim));
	return true;
}
#endif
