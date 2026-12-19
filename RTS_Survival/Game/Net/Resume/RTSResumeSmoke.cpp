#include "RTSResumeSmoke.h"
#include "../Smoke/RTSNetSmokeSubsystem.h"
#include "../Smoke/RTSNetSmokeLogCounter.h"

#if RTS_WITH_MAP_TESTS
#include "RTSResumeSession.h"
#include "../Start/RTSMatchStart.h"
#include "../Players/RTSOwnerSession.h"
#include "../Orders/RTSOrderSession.h"
#include "../State/RTSNetStateChannel.h"
#include "../Lobby/RTSLobbyService.h"
#include "RTSReturnLobby.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "../../Players/RTSPlayerStatesSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"

namespace RTSResumeSmoke
{
	constexpr int64 DropInterval = 30;
	constexpr int64 SamplePeriod = RTSStart::Second / 10;
	constexpr int32 HoldSamples = 200;
	constexpr int32 EndSamples = 100;
	constexpr int64 Micros = 1000;

	static FString JobTimers(UWorld& World)
	{
		auto* const Context = FRTSMatchStart::Find(&World);
		FRTSOwnerView View;
		if (not Context || not View.Capture(*Context))
		{
			return {};
		}
		TArray<FOwnerKey> Keys;
		View.Frame.Values.GetKeys(Keys);
		Keys.Sort();
		FRTSStartWire Timers;
		for (const auto& Key : Keys)
		{
			const auto* const Value = View.Frame.Values.Find(Key);
			if (Value && Value->Timer.Duration)
			{
				RTSOwnerWire::WriteChange(Timers, Key, Value);
			}
		}
		return Timers.Data.IsEmpty() ? FString() : Timers.Digest();
	}

	static FString Snapshot(UWorld& World, const FString& Timers, const uint32 Tick)
	{
		TArray<FString> Facts;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->IsA<APawn>() || It->FindComponentByClass<UProjectileMovementComponent>())
			{
				Facts.Add(It->GetPathName() + It->GetActorTransform().ToString() + It->GetVelocity().ToString());
			}
		}
		Facts.Sort();
		FRTSStartWire Body;
		Body.PutText(Timers);
		Body.Put(Tick);
		Body.Put(uint64(World.GetTimeSeconds() * Micros), 8);
		for (const FString& Fact : Facts)
		{
			Body.PutText(Fact);
		}
		return Body.Digest();
	}
}

void FRTSResumeSmoke::SaveCounters(const URTSNetSmokeSubsystem& RunWorld)
{
	M_Previous.Passed = RunWorld.M_PassedChecks;
	M_Previous.Failed = RunWorld.M_FailedChecks;
	M_Previous.Vacuous = RunWorld.M_VacuousChecks;
	M_Previous.Names = RunWorld.M_VacuousCheckNames;
	M_Previous.Digests = RunWorld.M_DigestCount;
	M_Previous.Shots = RunWorld.M_Shots;
	M_Previous.MaxAI = RunWorld.M_MaxAIControllers;
	M_Previous.MaxControlled = RunWorld.M_MaxUnitsWithController;
	if (RunWorld.M_LogCounter)
	{
		TArray<TPair<FName, FRTSNetSmokeCategoryCounts>> Categories;
		int32 Errors = 0, Warnings = 0, Ensures = 0;
		RunWorld.M_LogCounter->GetCounts(Categories, Errors, Warnings, Ensures);
		M_Previous.Errors += Errors;
		M_Previous.Warnings += Warnings;
		M_Previous.Ensures += Ensures;
	}
}

void FRTSResumeSmoke::RestoreCounters(URTSNetSmokeSubsystem& RunWorld) const
{
	RunWorld.M_PassedChecks += M_Previous.Passed;
	RunWorld.M_FailedChecks += M_Previous.Failed;
	RunWorld.M_VacuousChecks += M_Previous.Vacuous;
	RunWorld.M_VacuousCheckNames = M_Previous.Names;
	RunWorld.M_DigestCount += M_Previous.Digests;
	RunWorld.M_Shots += M_Previous.Shots;
	RunWorld.M_MaxAIControllers = FMath::Max(M_Previous.MaxAI, RunWorld.M_MaxAIControllers);
	RunWorld.M_MaxUnitsWithController = FMath::Max(M_Previous.MaxControlled, RunWorld.M_MaxUnitsWithController);
}

void FRTSResumeSmoke::AddPreviousLogs(int32& Errors, int32& Warnings, int32& Ensures) const
{
	Errors += M_Previous.Errors;
	Warnings += M_Previous.Warnings;
	Ensures += M_Previous.Ensures;
}

bool FRTSResumeSmoke::SkipTick(UWorld* World, double& Origin)
{
	const auto* const Start = FRTSMatchStart::Find(World);
	if (Start && Start->Resume && Start->Smoke.Live)
	{
		if (Start->bReleased)
		{
			Origin = Start->Origin;
		}
		return Start->Resume->Blocked();
	}
	if (not Start || not Start->Resume || not Start->Resume->Smoke)
	{
		const auto* const Lobby = World ? URTSLobbyService::Active(World) : nullptr;
		return Lobby && Lobby->Return && Lobby->Return->Smoke && Lobby->Return->bRetrying;
	}
	if (Start->bReleased)
	{
		Origin = Start->Origin;
	}
	return Start->Resume->Blocked() || Start->Resume->Host.Phase == ERTSReturnPhase::Delegated;
}

bool FRTSResumeSmoke::Expected(UWorld* World, const ENetworkFailure::Type Type, const FString& Reason)
{
	const auto* const Lobby = URTSLobbyService::Active(World);
	auto* const Drive = Lobby && Lobby->Return ? Lobby->Return->Smoke.Get() : nullptr;
	if (not Drive || Drive->bHost)
	{
		return false;
	}
	const bool bRetry = Type == ENetworkFailure::FailureReceived && Lobby->Return->bRetrying
		&& (Reason == TEXT("Reservation") || Reason == TEXT("MatchRunning"));
	const bool bDrop = RTSStart::Now() < Drive->ExpectedUntil
		&& ((Type == ENetworkFailure::ConnectionLost && Reason == TEXT("Your connection to the host has been lost."))
			|| (Type == ENetworkFailure::FailureReceived && Reason == TEXT("Host closed the connection.")));
	if (not bRetry && not bDrop)
	{
		return false;
	}
	if (bDrop)
	{
		Drive->ExpectedUntil = 0;
	}
	const FString Kind = bRetry ? Reason : (Type == ENetworkFailure::ConnectionLost ? TEXT("Lost") : TEXT("Closed"));
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE RETURN_CALLBACK run=%s case=%s kind=%s"),
		*Drive->Run, *Drive->Case, *Kind);
	return true;
}

uint8 FRTSResumeSmoke::Notice(const FRTSMatchStart& Start, const FRTSResumeSession& Session, const UWorld& World)
{
	if (not bHost || not Start.bReleased || not Start.Link.Get())
	{
		return 0;
	}
	constexpr int64 LeadSeconds = 1;
	const int32 Count = Case == TEXT("ResumeRepeat") ? 3 : 1;
	if (not bAnnounced && not bDropped && Incident < Count
		&& World.GetTimeSeconds() >= RTSResumeSmoke::DropInterval * (Incident + 1) - LeadSeconds)
	{
		bAnnounced = true;
		return 1;
	}
	if (Case == TEXT("ResumeRetry") && not bDuring && not SnapshotDropAt && Session.Writer.bStarted)
	{
		SnapshotDropAt = RTSStart::Now() + LeadSeconds * RTSStart::Second;
		return 2;
	}
	return 0;
}

bool FRTSResumeSmoke::Install(const bool bAuthority)
{
	bHost = bAuthority;
	SampleFixture = [](UWorld& World, FRTSResumeSmoke& Drive)
	{
		Drive.ObserveFixture(World);
	};
	SampleLive = [](UWorld& World, FRTSResumeSmoke& Drive)
	{
		return Drive.ObserveCompletions(World);
	};
	return FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run)
		&& FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Case) && Case.StartsWith(TEXT("Resume"))
		&& not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive"));
}

void FRTSResumeSmoke::Row(const FString& Check, const FString& Expected, const FString& Observed,
	const FString& Extra)
{
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE M3 run=%s case=%s side=%s round=%u generation=%u tick=%u ")
		TEXT("host_ms=%lld sequence=%d incident=%d check=Resume%s expected=%s observed=%s %s"),
		*Run, *Case, bHost ? TEXT("host") : TEXT("client"), Round, Generation, Tick,
		RTSStart::Now() / RTSResumeSmoke::Micros, ++Sequence, Incident, *Check, *Expected, *Observed, *Extra);
}

void FRTSResumeSmoke::ObserveCut(const FRTSMatchStart& Start, const FRTSResumeSession& Session)
{
	const auto* const Stream = Start.Channel.Get();
	if (not Stream)
	{
		return;
	}
	const auto& Squads = Stream->GetHostSquads().GetStats();
	const int32 Vehicles = Stream->GetHostUnits().GetStats().NumPawns;
	if (Case == TEXT("ResumeScale"))
	{
		Row(TEXT("Soldiers"), TEXT("300"), LexToString(Squads.NumSoldiers));
		Row(TEXT("Vehicles"), TEXT("60"), LexToString(Vehicles));
		return;
	}
	Row(TEXT("Squads"), TEXT("2"), LexToString(Squads.NumSquadsNamed));
	Row(TEXT("Vehicles"), TEXT("2"), LexToString(Vehicles));
	int32 Shots = 0;
	for (const auto& Pair : Session.StreamState.Flights)
	{
		const auto* const Shell = Pair.Value.Shell.Get();
		Shots += int32(Shell && not Shell->IsHidden());
	}
	Row(TEXT("Flights"), TEXT("1"), LexToString(Shots));
}

void FRTSResumeSmoke::ObserveRelease(const FRTSMatchStart& Start)
{
	auto* const World = Start.World.Get();
	if (not World || not Start.Owner)
	{
		return;
	}
	int32 Links = 0, Views = 0;
	for (TActorIterator<ARTSMatchLink> It(World); It; ++It)
	{
		++Links;
	}
	for (TActorIterator<ARTSNetStateChannel> It(World); It; ++It)
	{
		++Views;
	}
	Row(TEXT("Links"), TEXT("1"), LexToString(Links));
	Row(TEXT("Views"), TEXT("1"), LexToString(Views));
	Row(TEXT("AudioPools"), TEXT("1"), LexToString(Start.Owner->Local.PoolRequests));
	if (bHost)
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
		const bool bResidual = not Slots || Slots->Controls(FRTSMatchSlots::Host, FRTSMatchSlots::Guest);
		Row(TEXT("Residual"), TEXT("0"), LexToString(int32(bResidual)));
	}
}

void FRTSResumeSmoke::Begin(FRTSMatchStart& Start, FRTSResumeSession& Session, UWorld& World)
{
	++Incident;
	bDropped = bExpectedDisconnect = true;
	bWindow = bDuring = false;
	Release = CutAt = Samples = 0;
	Tick = Start.SimulationTick();
	Session.StreamState.Mission.Schema = 1;
	Session.StreamState.Mission.Revision = Incident;
	Session.StreamState.Mission.Payload = {uint8(Incident)};
	ObserveCut(Start, Session);
	if (not Timers)
	{
		Timers = RTSResumeSmoke::JobTimers;
	}
	if (not Accepted && Start.Orders)
	{
		const TWeakPtr<FRTSOrderSession> Orders = Start.Orders;
		const uint32 Revision = Start.Orders->Revision;
		Accepted = [Orders, Revision](UWorld&)
		{
			const auto Current = Orders.Pin();
			return Current ? int32(Current->Revision - Revision) : INDEX_NONE;
		};
	}
	if (SampleFixture)
	{
		SampleFixture(World, *this);
	}
	Session.Lost(Start, Session.Host.Generation);
	InitialDeadline = Session.Host.Deadline;
	CutAt = InitialDeadline - Session.Host.Window;
}

bool FRTSResumeSmoke::Hold(const int64 Now) const
{
	if (not bHost || bWindow)
	{
		return false;
	}
	return Case == TEXT("ResumeTimeout") || Case == TEXT("ResumeEnd")
		|| Now - CutAt < RTSResumeSmoke::HoldSamples * RTSResumeSmoke::SamplePeriod;
}

void FRTSResumeSmoke::Sample(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	using namespace RTSResumeSmoke;
	const int32 Limit = Case == TEXT("ResumeEnd") ? EndSamples : HoldSamples;
	if (Samples >= Limit || Now < CutAt + Samples * SamplePeriod || not Timers || not Accepted)
	{
		return;
	}
	const FString Remaining = Timers(World);
	if (Remaining.IsEmpty())
	{
		return;
	}
	Tick = Start.SimulationTick();
	const FString Current = Snapshot(World, Remaining, Tick);
	if (not Samples)
	{
		Frozen = Current;
	}
	Row(TEXT("Frozen"), Frozen, Current, FString::Printf(TEXT("commands=%d timers=%s sim_ms=%lld"),
		Accepted(World), *Remaining, int64(World.GetTimeSeconds() * Micros)));
	++Samples;
}

void FRTSResumeSmoke::Pump(FRTSMatchStart& Start, FRTSResumeSession& Session, UWorld& World)
{
	using namespace RTSResumeSmoke;
	const int64 Now = RTSStart::Now();
	if (Release && (SampleLive ? SampleLive(World, *this) : Now - Release >= RTSStart::Second))
	{
		Release = 0;
		bDropped = bAnnounced = false;
		Accepted = nullptr;
	}
	if (not Start.bReleased || not bHost)
	{
		return;
	}
	const int32 Count = Case == TEXT("ResumeRepeat") ? 3 : 1;
	if (not bDropped && Incident < Count && World.GetTimeSeconds() >= DropInterval * (Incident + 1))
	{
		Begin(Start, Session, World);
		return;
	}
	if (not bDropped || Release)
	{
		return;
	}
	if (Session.Host.Phase == ERTSReturnPhase::Delegated)
	{
		if (Delegated && Delegated(World, *this))
		{
			bWindow = Session.Host.Open(Now);
			Session.Providers->FenceOrders(true);
			CutAt = Now;
		}
		return;
	}
	if (Session.Host.Fence.bHeld && not bWindow)
	{
		Sample(Start, World, Now);
		Session.bEnd |= Case == TEXT("ResumeEnd") && Now >= CutAt + EndSamples * SamplePeriod;
	}
	if (Case == TEXT("ResumeRetry") && not bDuring && SnapshotDropAt && Now >= SnapshotDropAt && Session.Writer.bStarted)
	{
		bDuring = bExpectedDisconnect = true;
		Session.Lost(Start, Session.Host.Generation);
		Row(TEXT("SnapshotDrop"), TEXT("1"), LexToString(int32(Session.Host.Phase == ERTSReturnPhase::Waiting)));
		Row(TEXT("DeadlineDelta"), TEXT("0"), LexToString(Session.Host.Deadline - InitialDeadline));
	}
}

bool FRTSResumeSmoke::Fault(FRTSStartWire& Body)
{
	if (Case != TEXT("ResumeRepair") || Body.Data.Num() <= RTSResumeWire::PartHeader)
	{
		return false;
	}
	constexpr int32 SectionOffset = sizeof(uint32);
	const uint8 Section = Body.Data[SectionOffset];
	if (not bMissing && Section == uint8(ERTSSnapshotSection::Identity))
	{
		bMissing = true;
		return true;
	}
	if (not bDigest && Section == uint8(ERTSSnapshotSection::World))
	{
		bDigest = true;
		Body.Data.Last() ^= 1;
	}
	return false;
}

void FRTSResumeSmoke::Replaced(const ERTSSnapshotSection Section)
{
	if (Section == ERTSSnapshotSection::Identity && bMissing)
	{
		Row(TEXT("MissingPart"), TEXT("1"), TEXT("1"));
	}
	else if (Section == ERTSSnapshotSection::World && bDigest)
	{
		Row(TEXT("BadDigest"), TEXT("1"), TEXT("1"));
	}
	else if (Section == ERTSSnapshotSection::Poses)
	{
		Row(TEXT("UnresolvedFault"), TEXT("1"), TEXT("1"));
	}
}

void FRTSResumeSmoke::Released(FRTSMatchStart& Start, FRTSResumeSession& Session, const int64 Now)
{
	using namespace RTSResumeSmoke;
	if (Session.Host.Phase == ERTSReturnPhase::Delegated)
	{
		const auto Elapsed = LexToString((Now - CutAt) / Micros);
		Row(TEXT("TakeoverMs"), Elapsed, Elapsed);
		return;
	}
	if (not bHost)
	{
		++Incident;
	}
	Release = Now;
	const auto& Manifest = bHost ? Session.Writer.Manifest : Session.Reader.Manifest;
	Generation = Session.Host.Generation;
	Round = Session.Host.Round;
	Tick = Start.SimulationTick();
	bExpectedDisconnect = false;
	ObserveRelease(Start);
	const auto& Mission = Session.StreamState.Mission;
	const bool bRestored = Mission.Schema == 1 && Mission.Revision == Incident
		&& Mission.Payload.Num() == 1 && Mission.Payload[0] == uint8(Incident);
	Row(TEXT("Mission"), TEXT("1"), LexToString(int32(bRestored)));
	for (int32 Index = 0; Index < RTSResumeWire::Sections; ++Index)
	{
		const auto& Section = Manifest.Sections[Index];
		Row(TEXT("Section") + LexToString(Index), Section.Digest, Section.Digest,
			FString::Printf(TEXT("rows=%u bytes=%u"), Section.Rows, Section.Bytes));
	}
	const auto Actual = LexToString(Start.HostTime());
	const int64 Elapsed = Session.Host.Window - (Session.Host.Deadline - Now);
	Row(TEXT("Release"), Actual, Actual, FString::Printf(TEXT("elapsed_ms=%lld target_us=%lld"),
		Elapsed / Micros, Start.Barrier.Proposal.Instant));
}
#endif
