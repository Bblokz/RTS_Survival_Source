#include "RTSStartSmoke.h"
#include "RTSLiveFixture.h"
#include "RTSWalletProbe.h"
#include "../../Orders/RTSOrderSession.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "../../Orders/RTSOrderExecutor.h"
#include "Misc/CoreDelegates.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "AIController.h"
#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "EngineUtils.h"
#include "GameFramework/SpectatorPawn.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSubsystem.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchGameMode.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace RTSStartCases
{
	constexpr uint32 Probe = 0x53314D33;
	constexpr int64 Interval = RTSStart::Second / 10;
	constexpr int64 GuestHold = 12 * RTSStart::Second;
	constexpr int64 HostHold = 5 * RTSStart::Second;
	constexpr int64 DefaultHold = 0;

	int32 Generation(const URadixitePoolCrystalsComponent& Pool)
	{
		int32 Value = Pool.GetSlotCount();
		for (int32 Index = 0; Index < Pool.GetSlotCount(); ++Index)
		{
			Value += Pool.GetRegrowthCount(Index);
		}
		return Value;
	}
}

void FRTSStartSmoke::Install(UWorld& World, const bool bHost)
{
#if RTS_WITH_MAP_TESTS
	using namespace RTSStartCases;
	if (not FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), M_Run))
	{
		return;
	}
	M_World = &World;
	bM_Host = bHost;
	FParse::Value(FCommandLine::Get(), TEXT("M3Case="), M_Case);
	if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive")) && not FParse::Param(FCommandLine::Get(), TEXT("CoopStandaloneDrive")))
	{
		Live = MakeShared<FRTSLiveFixture>();
		Live->Scenario = M_Case;
	}
	if (M_Case == TEXT("OwnerWire"))
	{
		Wallet = MakeShared<FRTSWalletProbe>();
	}
	M_Hold = M_Case == TEXT("Start") && not bHost ? GuestHold : DefaultHold;
	if (M_Case == TEXT("StartHost") && bHost)
	{
		M_Hold = HostHold;
	}
	if (M_Case.StartsWith(TEXT("StartBad")))
	{
		M_Fault = M_Case.RightChop(8);
	}
	const TWeakObjectPtr<UWorld> WeakWorld(&World);
	M_Spawn = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([WeakWorld](AActor* Actor)
	{
		if (auto* const Context = FRTSMatchStart::Find(WeakWorld.Get()))
		{
			Context->Smoke.Spawned(Actor);
		}
	}));
	M_Begin = World.OnWorldPreBeginPlay.AddLambda([WeakWorld]()
	{
		if (auto* const Context = FRTSMatchStart::Find(WeakWorld.Get()))
		{
			auto& Smoke = Context->Smoke;
			Smoke.Row(TEXT("BeginPlay"), TEXT("1"), LexToString(++Smoke.M_Begins));
		}
	});
	M_Timer = World.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([WeakWorld]()
	{
		if (auto* const Context = FRTSMatchStart::Find(WeakWorld.Get()))
		{
			++Context->Smoke.M_Fires;
		}
	}));
#endif
}

void FRTSStartSmoke::Stop()
{
	if (M_SyncLoad.IsValid())
	{
		FCoreDelegates::OnSyncLoadPackage.Remove(M_SyncLoad);
		M_SyncLoad.Reset();
	}
	UWorld* const World = M_World.Get();
	if (not World)
	{
		return;
	}
	World->RemoveOnActorSpawnedHandler(M_Spawn);
	World->OnWorldPreBeginPlay.Remove(M_Begin);
	World->GetTimerManager().ClearTimer(M_Timer);
	M_World.Reset();
}

void FRTSStartSmoke::Row(const TCHAR* Check, const FString& Expected, const FString& Observed, const FString& Extra)
{
	if (M_Run.IsEmpty())
	{
		return;
	}
	const auto* const Context = FRTSMatchStart::Find(M_World.Get());
	const int64 Stamp = Context ? Context->HostTime() : -1;
	const uint32 Tick = Context ? Context->SimulationTick() : 0;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE M3 run=%s case=%s side=%s round=1 generation=1 tick=%u ")
		TEXT("host_ms=%.3f sequence=%d check=%s expected=%s observed=%s %s"), *M_Run, *M_Case,
		bM_Host ? TEXT("host") : TEXT("client"), Tick, double(Stamp) / 1000, ++M_Sequence, Check, *Expected, *Observed, *Extra);
}

void FRTSStartSmoke::Spawned(AActor* Actor)
{
	if (not M_Release && Actor && (Actor->IsA<AAIController>() || Actor->IsA<ASquadController>()
		|| Actor->IsA<AHPActorObjectsMaster>() || (Actor->IsA<APawn>() && not Actor->IsA<ASpectatorPawn>())))
	{
		++M_Spawns;
		Row(TEXT("EarlySpawn"), TEXT("none"), Actor->GetClass()->GetName());
	}
}

void FRTSStartSmoke::Sample(UWorld& World, const int64 Now)
{
	if (M_Run.IsEmpty() || Now - M_Last < RTSStartCases::Interval)
	{
		return;
	}
	if (not M_Last)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			Observe(**It);
		}
	}
	// Preserve the 100 ms cadence without fabricating samples during a long loading frame.
	M_Last = M_Last ? Now - (Now - M_Last) % RTSStartCases::Interval : Now;
	int32 Changed = 0;
	for (const auto& Pair : M_Physics)
	{
		const auto* const Body = Pair.Key.Get();
		Changed += not Body || not Body->GetComponentTransform().Equals(Pair.Value);
	}
	int32 Growth = 0;
	for (const auto& Weak : M_Pools)
	{
		const auto* const Pool = Weak.Get();
		Growth += Pool ? RTSStartCases::Generation(*Pool) : 1;
	}
	int32 Missions = 0;
	for (TActorIterator<AMissionManager> It(&World); It; ++It)
	{
		Missions += int32(It->GetIsGameDifficultyInitialized());
	}
	int32 Decisions = 0;
	for (TActorIterator<AAIController> It(&World); It; ++It)
	{
		Decisions += It->GetPawn() != nullptr;
	}
	const auto* const Context = FRTSMatchStart::Find(&World);
	const auto* const Stream = Context ? Context->Channel.Get() : nullptr;
	const int32 Events = Stream ? Stream->FightWaiting() : 0;
	const int32 Begun = M_Begins + int32(World.HasBegunPlay());
	const int32 Changes = Missions + Changed + Growth + Decisions + M_Fires + M_Spawns + Events + Begun
		+ int32(World.GetTimeSeconds() != 0 || not World.IsPaused());
	Row(TEXT("Frozen"), TEXT("0"), LexToString(Changes), FString::Printf(
		TEXT("local_us=%lld world=%.9f physics=%d timers=%d spawns=%d ai=%d pool=%d events=%d begun=%d missions=%d"),
		Now, World.GetTimeSeconds(), Changed, M_Fires, M_Spawns, Decisions, Growth, Events, Begun, Missions));
}

void FRTSStartSmoke::StepSlots(UWorld& World)
{
	CheckOrderGuard(World);
#if RTS_WITH_MAP_TESTS
	if (Live)
	{
		Live->Step(World);
	}
	if (Wallet)
	{
		Wallet->Step(World, *this);
	}
#endif
	if (M_Run.IsEmpty() || not M_Case.StartsWith(TEXT("Slots")))
	{
		return;
	}
	M_SlotSmoke.Step(World, [this](const FString& Check, const FString& Expected, const FString& Observed)
	{
		Row(*Check, Expected, Observed);
	});
}

void FRTSStartSmoke::Observe(AActor& Actor)
{
	if (M_Case.StartsWith(TEXT("Slots")))
	{
		M_SlotSmoke.Observe(Actor);
	}
	if (auto* const Pool = Actor.FindComponentByClass<URadixitePoolCrystalsComponent>())
	{
		M_Pools.Add(Pool);
	}
	TInlineComponentArray<UPrimitiveComponent*> Components(&Actor);
	for (UPrimitiveComponent* const Body : Components)
	{
		if (Body->IsSimulatingPhysics())
		{
			M_Physics.Add(Body, Body->GetComponentTransform());
		}
	}
}

bool FRTSStartSmoke::HoldComplete(const int64 Now, const int64 Loaded)
{
	if (Now - Loaded < M_Hold)
	{
		return false;
	}
	if (not bM_Held)
	{
		bM_Held = true;
		Row(TEXT("Hold"), LexToString(M_Hold), LexToString(Now - Loaded));
	}
	return true;
}

void FRTSStartSmoke::Inject(FRTSReadyReport& Report) const
{
	if (bM_Host)
	{
		return;
	}
	if (M_Fault == TEXT("Protocol"))
	{
		--Report.Protocol;
	}
	if (M_Fault == TEXT("Format"))
	{
		--Report.Format;
	}
	if (M_Fault == TEXT("MapCount"))
	{
		++Report.MapCount;
	}
	if (M_Fault == TEXT("Checksum"))
	{
		Report.Checksum ^= 1;
	}
	if (M_Fault == TEXT("MissingClass"))
	{
		Report.FailedKey = TEXT("/Game/Fixture/Missing.Missing_C");
		Report.Loaded = 0;
	}
	if (M_Fault == TEXT("Clock"))
	{
		Report.Samples = 0;
	}
	if (M_Fault == TEXT("EventMode"))
	{
		Report.Events ^= 1;
	}
}

void FRTSStartSmoke::Report(const FRTSReadyReport& Report)
{
	if (M_Run.IsEmpty())
	{
		return;
	}
	const auto* const Table = URTSPlayerStatesSubsystem::Match(M_World.Get());
	const FString Digest = Table && Table->Agreed() ? Table->Digest() : TEXT("none");
	Row(TEXT("Ready"), TEXT("1"), TEXT("1"), FString::Printf(
		TEXT("protocol=%u format=%u count=%u checksum=%u classes=%u loaded=%u mode=%u samples=%u rtt=%u error=%u ")
		TEXT("mask=%u epoch=%u package=%s setup=%s manifest=%s seats=%s viewer=%d"), Report.Protocol, Report.Format, Report.MapCount,
		Report.Checksum, Report.Classes, Report.Loaded, Report.Events, Report.Samples, Report.Rtt, Report.Uncertainty,
		Report.Mask, Report.Epoch, *Report.PackageHash, *Report.SetupHash, *Report.ManifestHash,
		*Digest, FRTSPlayerStates::GetLocalPlayer(M_World.Get())));
}

void FRTSStartSmoke::Ping()
{
	if (not bM_Ping)
	{
		bM_Ping = true;
		Row(TEXT("Ping"), TEXT("0"), LexToString(M_Begins));
	}
}

void FRTSStartSmoke::Prepared(const uint32 Seed)
{
	Row(TEXT("Seed"), LexToString(Seed), LexToString(Seed));
}

void FRTSStartSmoke::Commit(const int64 Instant)
{
	Row(TEXT("Commit"), LexToString(Instant), LexToString(Instant));
}

void FRTSStartSmoke::Release(const int64 Now, const int64 Instant)
{
	M_Release = Now;
	Row(TEXT("Release"), LexToString(Instant), LexToString(Now));
	if (not M_Run.IsEmpty())
	{
		const int64 Start = RTSStart::Now();
		M_SyncLoad = FCoreDelegates::OnSyncLoadPackage.AddLambda([Start](const FString& Package)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_START_LOAD elapsed_us=%lld package=%s"), RTSStart::Now() - Start, *Package);
		});
	}
}

void FRTSStartSmoke::StartupPhase(const TCHAR* Name) const
{
	if (M_Run.IsEmpty())
	{
		return;
	}
	const auto* const Context = FRTSMatchStart::Find(M_World.Get());
	if (Context)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_START_PHASE phase=%s elapsed_us=%lld"), Name, Context->HostTime() - M_Release);
	}
}

namespace RTSStartCases
{
	bool LobbyApplied(UWorld& World)
	{
		const auto* const Frozen = URTSLobbyService::Frozen(&World);
		const auto* const State = World.GetGameState<ACPPGameState>();
		if (not Frozen || not State || Frozen->Balance != ERTSVehicleBalance::Arcade
			|| State->GetVehicleBalance() != Frozen->Balance)
		{
			return false;
		}
		const bool bHost = World.GetNetMode() != NM_Client;
		bool bFound = false;
		for (TActorIterator<AMissionManager> It(&World); It; ++It)
		{
			bFound = true;
			if (It->GetIsGameDifficultyInitialized() != bHost || (not bHost && It->IsActorTickEnabled()))
			{
				return false;
			}
			if (bHost && (It->GetCurrentGameDifficulty().DifficultyLevel != Frozen->Shared.Difficulty
				|| It->GetPlayerFaction() != Frozen->Host.Choices.Faction
				|| It->GetPlayerCommander() != Frozen->Host.Choices.Commander
				|| uint32(It->GetGenerationSeed()) != Frozen->Seed))
			{
				return false;
			}
		}
		return bFound;
	}
}

void FRTSStartSmoke::Begun(UWorld& World)
{
	if (M_Run.IsEmpty())
	{
		return;
	}
	Row(TEXT("Simulation"), TEXT("1"), LexToString(int32(World.HasBegunPlay())));
	FCoreDelegates::OnSyncLoadPackage.Remove(M_SyncLoad);
	M_SyncLoad.Reset();
	if (M_Case == TEXT("Lobby"))
	{
		Row(TEXT("LobbyApplied"), TEXT("1"), LexToString(int32(RTSStartCases::LobbyApplied(World))));
	}
	if (auto* const Mode = World.GetAuthGameMode<ARTSMatchGameMode>())
	{
		FString Error;
		Mode->PreLogin(TEXT("?RTSProtocol=") + LexToString(FRTSNetWireSetup::CurrentProtocolVersion) + TEXT("?RTSRun=") + M_Run, FString(), FUniqueNetIdRepl(), Error);
		Row(TEXT("SecondAdmission"), TEXT("MatchRunning"), Error);
	}
}

void FRTSStartSmoke::TickZero(ARTSNetStateChannel& Stream, const bool bEvents)
{
	if (not bM_Host || not bEvents || M_Run.IsEmpty() || M_Case == TEXT("Standard"))
	{
		return;
	}
	const auto* const Table = FRTSNetMapIds::Get(Stream.GetWorld());
	auto* const Host = FRTSNetHostEvents::Find(Stream.GetWorld());
	if (not Table || not Host)
	{
		return;
	}
	for (int32 Index = 0; Index < Table->Actors.Num(); ++Index)
	{
		if (not Table->Actors[Index].Get())
		{
			continue;
		}
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::ProbeA;
		Event.Address.Kind = ERTSNetAddressKind::Map;
		Event.Address.Id = Index + 1;
		FRTSNetEventBytes Writer(Event);
		Writer.Put(RTSStartCases::Probe, 4);
		Host->Collect(Event);
		Row(TEXT("TickZero"), TEXT("1"), TEXT("1"));
		return;
	}
}

bool FRTSStartSmoke::Play(const ARTSNetStateChannel& Stream, const FRTSNetEvent& Event)
{
	if (Event.Type != ERTSNetEventType::ProbeA || Event.Size != sizeof(uint32)
		|| FMemory::Memcmp(Event.Body, &RTSStartCases::Probe, sizeof(uint32)))
	{
		return false;
	}
	if (auto* const Start = FRTSMatchStart::Find(Stream.GetWorld()))
	{
		Start->Smoke.Row(TEXT("Applied"), TEXT("1"), TEXT("1"));
	}
	return true;
}

void FRTSStartSmoke::Refuse(UWorld& World, const FRTSStartFailure& Reason)
{
	Row(TEXT("Refusal"), M_Fault.IsEmpty() ? TEXT("none") : M_Fault, Reason.Field,
		FString::Printf(TEXT("begun=%d fires=%d world=%.9f"), M_Begins, M_Fires, World.GetTimeSeconds()));
	if (auto* const Harness = World.GetSubsystem<URTSNetSmokeSubsystem>())
	{
		Harness->Finish(Reason.Field == M_Fault ? FString() : Reason.Field);
	}
}

void FRTSStartSmoke::StepVision(UWorld& World, const uint64 SimulationMs)
{
	if (M_Run.IsEmpty() || M_Case != TEXT("Vision"))
	{
		return;
	}
	M_VisionSmoke.Step(World, SimulationMs, [this](const FString& Check, const FString& Expected, const FString& Observed)
	{
		Row(*Check, Expected, Observed);
	}, [](AActor& Source, AActor* Target, int32 Owner)
	{
		return FRTSOrderExecutor::ValidTarget(Source, Target, ERTSUnitOrderKind::AttackActor, Owner);
	});
}

void FRTSStartSmoke::CheckOrderGuard(UWorld& World)
{
#if RTS_WITH_MAP_TESTS
	constexpr float SettleSeconds = 6.f;
	if (M_Case != TEXT("OrderGuard") || bM_Host || M_Run.IsEmpty() || World.GetTimeSeconds() < SettleSeconds)
	{
		return;
	}
	auto* const Start = FRTSMatchStart::Find(&World);
	if (not Start || not Start->Orders || not Start->Channel.Get() || Start->Orders->NextId != 1)
	{
		return;
	}
	auto& Resolver = Start->Orders->Resolver;
	FRTSOrderIntent Intent;
	for (const auto& Pair : Resolver.Bindings)
	{
		const auto& Key = Pair.Value.Key;
		auto* const Actor = Resolver.ClientActor(*Start->Channel.Get(), Key.Address);
		if (Key.Address.Kind != ERTSNetAddressKind::Soldier && IsValid(Actor)
			&& Actor->FindComponentByClass<URTSComponent>() && Resolver.Owner(*Actor) == FRTSMatchSlots::Host)
		{
			Intent.Sources.Add(Key);
			break;
		}
	}
	if (not Intent.Sources.IsEmpty())
	{
		// Exercise the real receiver and receipt queue without disconnecting the live link.
		FRTSOrderSession Flood;
		TArray<uint8> Bytes;
		bool bValid = FRTSOrderCodec::Encode(Intent, Bytes);
		constexpr uint32 Attempts = 1024;
		const double Now = FPlatformTime::Seconds();
		for (uint32 Request = 1; bValid && Request <= Attempts; ++Request)
		{
			auto Parts = FRTSOrderCodec::Parts(Request, Bytes);
			FRTSOrderReceipt Denied;
			bValid = Parts.Num() == 1 && Flood.Remote.Receive(MoveTemp(Parts[0]), Now, Denied, true)
				&& Denied.Id == Request && Denied.Accepted == 0;
			Flood.Respond(Denied, true);
		}
		Row(TEXT("GuardFlood"), TEXT("bounded"), bValid && Flood.bOpen && Flood.Outgoing.Num() <= RTSOrders::MaxPending
			&& Flood.Remote.Processed() == Attempts ? TEXT("bounded") : TEXT("failed"));
		const uint32 Id = Start->Orders->Enqueue(*Start, Intent, nullptr);
		Row(TEXT("GuardRequest"), TEXT("1"), LexToString(Id));
	}
#endif
}

void FRTSStartSmoke::GuardReceipt(const FRTSOrderReceipt& Result)
{
	if (M_Case == TEXT("OrderGuard") && not M_Run.IsEmpty())
	{
		const bool bDenied = Result.Status() == ERTSOrderStatus::Rejected && Result.Reason == ERTSOrderReason::Foreign
			&& Result.Accepted == 0 && Result.Revision == 0;
		Row(TEXT("GuardDenial"), TEXT("Foreign"), bDenied ? TEXT("Foreign") : TEXT("unexpected"),
			FString::Printf(TEXT("request=%u effect_tick=%u accepted=%u reason=%u"),
				Result.Id, Result.Tick, Result.Accepted, uint32(Result.Reason)));
	}
}
