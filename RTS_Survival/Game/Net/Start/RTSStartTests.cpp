#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "../Orders/RTSOrderSession.h"
#include "../Players/RTSOwnerWire.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "IpNetDriver.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTSMapInventory.h"
#include "RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"

namespace RTSStartTests
{
	FRTSReadyReport Valid()
	{
		FRTSReadyReport Report;
		Report.Map = TEXT("map");
		Report.PackageHash = TEXT("pkg");
		Report.SetupHash = TEXT("setup");
		Report.MapCount = 2;
		Report.Checksum = 3;
		Report.Classes = Report.Loaded = 1;
		FRTSStartWire Manifest;
		Manifest.PutText(TEXT("unit"));
		Report.ManifestHash = Manifest.Digest();
		Report.Events = 1;
		Report.Samples = RTSStart::Samples;
		Report.Rtt = 1000;
		Report.Uncertainty = 500;
		Report.Mask = RTSStart::Prerequisites;
		return Report;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStartReportsTest, "RTS.Net.Start.ReadyAndRefusals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStartReportsTest::RunTest(const FString&)
{
	auto Local = RTSStartTests::Valid();
	auto Remote = Local;
	using Failure = FRTSStartFailure;
	TestFalse(TEXT("equal"), Failure::Compare(Local, Remote).Failed());
	const auto Check = [&](const TCHAR* Name)
	{
		const auto Why = Failure::Compare(Local, Remote);
		TestEqual(Name, Why.Field, FString(Name));
		TestTrue(TEXT("named values"), not Why.Expected.IsEmpty()
			&& not Why.Expected.Equals(Why.Actual, ESearchCase::CaseSensitive));
		Remote = Local;
	};
	--Remote.Protocol;
	--Remote.Format;
	Check(TEXT("Protocol"));
	--Remote.Format;
	Check(TEXT("Format"));
	Remote.Map = TEXT("Map");
	Check(TEXT("Map"));
	Remote.PackageHash += TEXT("x");
	Check(TEXT("Package"));
	Remote.SetupHash += TEXT("x");
	Check(TEXT("Setup"));
	++Remote.MapCount;
	Check(TEXT("MapCount"));
	++Remote.Checksum;
	Check(TEXT("Checksum"));
	++Remote.Classes;
	Check(TEXT("ClassCount"));
	Remote.ManifestHash += TEXT("x");
	Check(TEXT("Manifest"));
	Remote.Loaded = 0;
	Check(TEXT("MissingClass"));
	Remote.FailedKey = TEXT("asset");
	Check(TEXT("MissingClass"));
	Remote.Events = 0;
	Check(TEXT("EventMode"));
	++Remote.Epoch;
	Check(TEXT("Epoch"));
	--Remote.Samples;
	Check(TEXT("Clock"));
	Remote.Uncertainty = 50001;
	Check(TEXT("Clock"));
	Remote.Mask = 0;
	Check(TEXT("Prerequisites"));
	Local.Events = Remote.Events = 0;
	TestFalse(TEXT("events off"), Failure::Compare(Local, Remote).Failed());
	++Remote.Checksum;
	Check(TEXT("Checksum"));
	Local.Loaded = 0;
	TestTrue(TEXT("host also checked"), Failure::Compare(Local, Remote).Failed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStartClockTest, "RTS.Net.Start.ProbesAndInstant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStartClockTest::RunTest(const FString&)
{
	FRTSMatchClock Clock;
	FRTSReadyReport Report;
	constexpr int64 Step = 100000;
	constexpr int64 Last = Step * RTSStart::Samples + 21000;
	for (uint32 Id = 1; Id <= RTSStart::Samples; ++Id)
	{
		const int64 Sent = Id * Step;
		const int64 Offset = 200000 + Id * 10;
		Clock.Add(Id, Sent, Sent + Offset + 12000, Sent + Offset + 13000, Sent + 21000);
	}
	Clock.Add(1, Last, Last, Last, Last);
	TestEqual(TEXT("stale ignored"), Clock.LastId, uint32(12));
	TestTrue(TEXT("small drift with asymmetric paths"), Clock.Settle(Last, Report));
	TestTrue(TEXT("asymmetry contributes half difference"), FMath::Abs(Clock.Offset - 202000) <= 120);
	TestFalse(TEXT("fresh boundary"), Clock.Settle(Last + RTSStart::Fresh, Report));
	for (int32 Index = 0; Index < Clock.Window.Num(); ++Index)
	{
		Clock.Window[Index].Offset = Index * 11000;
	}
	TestFalse(TEXT("unstable"), Clock.Settle(Last, Report));
	for (auto& Sample : Clock.Window)
	{
		Sample.Offset = 0;
		Sample.Rtt = 100001;
	}
	TestFalse(TEXT("uncertainty"), Clock.Settle(Last, Report));
	TestEqual(TEXT("minimum lead"), FRTSStartBarrier::ChooseInstant(Last, 1000), Last + 2000000);
	TestEqual(TEXT("eight trips"), FRTSStartBarrier::ChooseInstant(Last, 300000), Last + 2400000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStartupControlTest, "RTS.Net.Start.TerminalControlAndDeadlines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStartupControlTest::RunTest(const FString&)
{
	for (const bool bReliable : {false, true})
	{
		TestFalse(TEXT("guest abort after release"), FRTSMatchStart::AcceptLiveControl(ERTSControl::Abort, bReliable, true));
		TestFalse(TEXT("guest anchor after release"), FRTSMatchStart::AcceptLiveControl(ERTSControl::Anchor, bReliable, true));
		TestFalse(TEXT("host abort after release"), FRTSMatchStart::AcceptLiveControl(ERTSControl::Abort, bReliable, false));
	}
	TestTrue(TEXT("host movement anchor"), FRTSMatchStart::AcceptLiveControl(ERTSControl::Anchor, false, false));
	constexpr int64 Timeout = 315 * RTSStart::Second;
	TestEqual(TEXT("loading"), FRTSStartBarrier::Deadline(300 * RTSStart::Second, false, true, -1), FString(TEXT("Load")));
	TestEqual(TEXT("no remote load"), FRTSStartBarrier::Deadline(Timeout, true, true, -1), FString(TEXT("GuestLoad")));
	TestTrue(TEXT("clock grace"), FRTSStartBarrier::Deadline(Timeout - 1, true, true, 15 * RTSStart::Second - 1).IsEmpty());
	TestEqual(TEXT("slots applied but never ready"), FRTSStartBarrier::Deadline(Timeout, true, true, 15 * RTSStart::Second), FString(TEXT("GuestReady")));
	TestTrue(TEXT("guest ready"), FRTSStartBarrier::Deadline(Timeout, true, false, 15 * RTSStart::Second).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSSlowHostTest, "RTS.Net.Start.GuestWaitsForASlowHost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSSlowHostTest::RunTest(const FString&)
{
	// A host answers nobody while it loads the map. The connection of a guest must not give up before the start does.
	const UIpNetDriver* const Driver = GetDefault<UIpNetDriver>();
	const float Patience = FMath::Min(Driver->GetResolutionTimeoutValue(), Driver->InitialConnectTimeout);
	const int64 Waited = static_cast<int64>(Patience) * RTSStart::Second;
	TestFalse(TEXT("The start gives up first"), FRTSStartBarrier::Deadline(Waited, false, true, -1).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSBarrierTest, "RTS.Net.Start.StateMachine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSBarrierTest::RunTest(const FString&)
{
	FRTSStartBarrier Host, Guest;
	Host.Phase = Guest.Phase = ERTSStartPhase::Loading;
	TestTrue(TEXT("reports"), Host.Report(true) && Guest.Report(false));
	TestFalse(TEXT("duplicate"), Host.Report(true));
	TestTrue(TEXT("arm"), Host.Arm(0, 0));
	const auto Old = Host.Proposal;
	TestTrue(TEXT("guest arms"), Guest.AcceptArm(Old, 0));
	TestFalse(TEXT("late armed"), Host.Commit(Old, 1000001, true));
	TestTrue(TEXT("retry"), Host.Arm(1000001, 0));
	TestFalse(TEXT("old commit"), Host.Commit(Old, 1000001, true));
	const auto Current = Host.Proposal;
	TestTrue(TEXT("guest rearms"), Guest.AcceptArm(Current, 1000002));
	TestTrue(TEXT("commit"), Host.Commit(Current, 1100000, true) && Guest.Commit(Current, 1200000, false));
	TestFalse(TEXT("no postcommit retry"), Host.Arm(Current.Instant, 0));
	auto Lost = Host;
	TestFalse(TEXT("no seen"), Lost.Release(Current.Instant, true));
	TestTrue(TEXT("terminal"), Lost.Phase == ERTSStartPhase::Failed);
	TestFalse(TEXT("stale seen"), Host.Seen(Old, 1200000));
	TestTrue(TEXT("seen deadline inclusive"), Host.Seen(Current, Current.Instant - 500000));
	TestFalse(TEXT("no early start"), Host.Release(Current.Instant - 1, true));
	TestFalse(TEXT("stalled guest holds host at T"), Host.Release(Current.Instant, true));
	auto Stalled = Host;
	TestFalse(TEXT("stalled guest expires"), Stalled.Release(Current.Instant + RTSStart::Fresh, true));
	TestTrue(TEXT("stalled host stays frozen"), Stalled.Phase == ERTSStartPhase::Failed);
	TestFalse(TEXT("no early presentation"), Host.AcceptPresentation(Current, 1200000));
	TestFalse(TEXT("old guest progress"), Host.AcceptPresentation(Old, Current.Instant));
	TestTrue(TEXT("fresh presentation"), Host.AcceptPresentation(Current, Current.Instant));
	TestTrue(TEXT("host starts"), Host.Release(Current.Instant, true));
	TestFalse(TEXT("duplicate release"), Host.Release(Current.Instant, true));
	TestFalse(TEXT("no confirmation"), Guest.Release(Current.Instant, false));
	TestFalse(TEXT("lost confirm despite echoes"), Guest.GuestCanPresent(Current.Instant, Current.Instant));
	Guest.bSeen = true;
	TestFalse(TEXT("asymmetric Echo loss"), Guest.GuestCanPresent(Current.Instant, Current.Instant - RTSStart::Fresh));
	TestTrue(TEXT("confirmed and fresh"), Guest.GuestCanPresent(Current.Instant, Current.Instant - 1));
	TestTrue(TEXT("presentation"), Guest.Release(Current.Instant, false));
	FRTSStartBarrier Retries;
	Retries.Phase = ERTSStartPhase::Comparing;
	constexpr int32 Attempts = 15;
	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		TestTrue(TEXT("a guest that did not answer gets another offer"), Retries.Arm(Attempt * 2000000LL, 0));
	}
	TestFalse(TEXT("limit"), Retries.Arm(Attempts * 2000000LL, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStartWireTest, "RTS.Net.Start.KnownBytes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStartWireTest::RunTest(const FString&)
{
	TArray<FString> Vectors;
	const FString File = FPaths::ProjectDir() / TEXT("Source/Tools/Multiplayer/start_known_bytes.txt");
	if (not FFileHelper::LoadFileToStringArray(Vectors, *File) || Vectors.Num() != 19)
	{
		AddError(TEXT("Missing protocol 20 vectors"));
		return false;
	}
	FRTSStartWire Ready;
	Ready.WriteReport(RTSStartTests::Valid());
	FRTSControlHeader Header;
	Header.Kind = ERTSControl::Ready;
	Header.Nonce = FGuid(1, 2, 3, 4);
	Header.Sequence = 1;
	auto Packet = Ready.Pack(Header);
	TestEqual(TEXT("report"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[4]);
	FRTSStartWire Reader;
	FRTSReadyReport Parsed;
	TestTrue(TEXT("decode"), Reader.Open(Packet, Header) && Reader.ReadReport(Parsed));
	TestFalse(TEXT("report round trip"), FRTSStartFailure::Compare(RTSStartTests::Valid(), Parsed).Failed());
	Packet.Bytes.Add(0);
	TestFalse(TEXT("trailing"), Reader.Open(Packet, Header));
	while (Packet.Bytes.Num() > 1)
	{
		Packet.Bytes.Pop(EAllowShrinking::No);
		if (Packet.Bytes.Num() < Ready.Data.Num() + FRTSControlPacket::Header)
		{
			TestFalse(TEXT("truncated"), Reader.Open(Packet, Header));
		}
	}
	FRTSStartWire Proposal;
	Proposal.WriteProposal({1, 1, 0, 3000000, Ready.Digest()});
	Header.Kind = ERTSControl::Commit;
	Header.Nonce = FGuid(1, 2, 3, 4);
	Header.Round = Header.Generation = Header.Sequence = 1;
	Packet = Proposal.Pack(Header);
	TestEqual(TEXT("commit"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[7]);
	Header.Kind = ERTSControl::Present;
	Packet = Proposal.Pack(Header);
	TestEqual(TEXT("present"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[14]);
	Header.Kind = ERTSControl::Loaded;
	Packet = FRTSStartWire().Pack(Header);
	TestEqual(TEXT("loaded"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[15]);
	FRTSStartWire Repair;
	Repair.Put(7);
	Header.Kind = ERTSControl::NeedMissionFull;
	Packet = Repair.Pack(Header);
	TestEqual(TEXT("mission repair"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[16]);
	FRTSStartWire Vote;
	Vote.Put(2);
	Vote.Put(1, 1);
	Header.Kind = ERTSControl::CoopFilmVote;
	Packet = Vote.Pack(Header);
	TestEqual(TEXT("film vote"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[17]);
	Header.Kind = ERTSControl::PauseWish;
	Packet = FRTSPauseRules::Write(ERTSPauseWish::Resume).Pack(Header);
	TestEqual(TEXT("pause wish"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[18]);
	FRTSStartWire Prepare;
	Prepare.Put(0, 1);
	Prepare.PutText(Parsed.Map);
	Prepare.PutText(Parsed.SetupHash);
	Prepare.Put(7);
	Prepare.PutText(Parsed.PackageHash);
	Prepare.Put(Parsed.Events);
	Prepare.Put(Parsed.Classes);
	Prepare.PutText(Parsed.ManifestHash);
	Header.Kind = ERTSControl::Prepare;
	Packet = Prepare.Pack(Header);
	TestEqual(TEXT("prepare balance"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[0]);
	FRTSMatchSlots HostSlots;
	FRTSMatchSlots GuestSlots;
	FRTSStartWire Table;
	FRTSStartWire Applied;
	TestTrue(TEXT("host seats"), HostSlots.ConfigureSmoke(FRTSMatchSlots::Host, false));
	TestTrue(TEXT("guest seats"), GuestSlots.ConfigureSmoke(FRTSMatchSlots::Guest, false));
	HostSlots.WriteTable(Table);
	Header.Kind = ERTSControl::SlotTable;
	Packet = Table.Pack(Header);
	TestEqual(TEXT("slot table"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[12]);
	TestTrue(TEXT("table applied"), Reader.Open(Packet, Header) && GuestSlots.ApplyTable(Reader, Applied));
	Header.Kind = ERTSControl::SlotsApplied;
	Packet = Applied.Pack(Header);
	TestEqual(TEXT("slot receipt"), BytesToHex(Packet.Bytes.GetData(), Packet.Bytes.Num()), Vectors[13]);
	TestTrue(TEXT("receipt applied"), Reader.Open(Packet, Header) && HostSlots.AcceptApplied(Reader));
	Ready.Data.SetNumZeroed(FRTSControlPacket::MaxPayload + 1);
	TestTrue(TEXT("cap"), Ready.Pack(Header).Bytes.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStartInventoryTest, "RTS.Net.Start.Inventory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStartInventoryTest::RunTest(const FString&)
{
	FRTSNetMapIds Table;
	TMap<FString, AActor*> Slots;
	TestTrue(TEXT("empty proxy"), Table.ReserveChildren(Slots, TEXT("A:Proxy"), nullptr, 1));
	TestFalse(TEXT("duplicate"), Table.ReserveChildren(Slots, TEXT("A:Proxy"), nullptr, 1));
	TestTrue(TEXT("different instance"), Table.ReserveChildren(Slots, TEXT("B:Proxy"), nullptr, 1));
	TestTrue(TEXT("spline ordinals"), Table.ReserveChildren(Slots, TEXT("B:Line"), nullptr, 3));
	TArray<FString> Keys;
	Slots.GenerateKeyArray(Keys);
	TArray<FString> Reordered = {TEXT("B:Line#2"), TEXT("B:Line#0"), TEXT("B:Proxy#0"), TEXT("A:Proxy#0"), TEXT("B:Line#1")};
	TestEqual(TEXT("order independent"), Table.SortAndHash(Keys), Table.SortAndHash(Reordered));
	TestTrue(TEXT("same slots"), Keys == Reordered);
	FRTSMapInventory Pending;
	const FSoftObjectPath Path(AActor::StaticClass());
	const auto Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate(),
		FStreamableManager::DefaultAsyncLoadPriority, false, true);
	if (not Load || not Load->IsStalled())
	{
		AddError(TEXT("No stalled handle for teardown test"));
		return false;
	}
	Pending.M_Load = Load;
	const auto Startup = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate(),
		FStreamableManager::DefaultAsyncLoadPriority, false, true);
	if (not Startup || not Startup->IsStalled())
	{
		AddError(TEXT("No stalled handle for startup test"));
		return false;
	}
	Pending.M_StartupLoad = Startup;
	TestFalse(TEXT("class completion cannot bypass startup assets"), Pending.StartupAssetsReady());
	Pending.Reset();
	TestTrue(TEXT("cancel startup assets"), Startup->WasCanceled() && not Pending.M_StartupLoad);
	TestTrue(TEXT("cancel before completion"), Load->WasCanceled() && not Pending.M_Load && not Pending.bComplete);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLiveDirectionsTest, "RTS.Net.Start.LiveDirections",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLiveDirectionsTest::RunTest(const FString&)
{
	for (int32 Index = int32(ERTSControl::OrderBind); Index <= int32(ERTSControl::MineView); ++Index)
	{
		const auto Kind = ERTSControl(Index);
		const bool bFromGuest = Kind == ERTSControl::OrderPart || Kind == ERTSControl::ReceiptQuery
			|| Kind == ERTSControl::OwnerApplied || Kind == ERTSControl::NeedOwnerBaseline;
		for (const bool bReceiverHost : {false, true})
		{
			const int32 Routes = int32(FRTSOrderSession::Handles(Kind, bReceiverHost))
				+ int32(RTSOwnerWire::Handles(Kind, bReceiverHost))
				+ int32(FRTSMatchStart::AcceptLiveControl(Kind, true, bReceiverHost));
			TestEqual(TEXT("One receiver per reliable kind"), Routes, int32(bReceiverHost == bFromGuest));
			TestFalse(TEXT("Reject unreliable copy"), FRTSMatchStart::AcceptLiveControl(Kind, false, bReceiverHost));
		}
	}
	return true;
}

#endif
