#include "RTSMatchStart.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTS_Survival/Player/CPPController.h"
#include "../Orders/RTSOrderSession.h"
#include "../Players/RTSOwnerSession.h"
#include "../Players/RTSSeatAuthority.h"
#include "../Vision/RTSVisionStage.h"
#include "../Resume/RTSResumeBindings.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSMatchStatTables.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTSMatchGameMode.h"
#include "RTSStartGate.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

FRTSMatchStart* FRTSMatchStart::Find(const UWorld* InWorld)
{
	auto* const Game = InWorld && FRTSStartGate::Matches ? InWorld->GetGameInstance() : nullptr;
	auto* const Boot = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	return Boot && Boot->Start && Boot->Start->World.Get() == InWorld ? Boot->Start.Get() : nullptr;
}

bool FRTSStartGate::Held(const UWorld* World)
{
	const auto* const Context = FRTSMatchStart::Find(World);
	return Context && not Context->bReleased && not (Context->Resume && Context->Resume->bReplica);
}

bool FRTSStartGate::Marked(const UWorld* World)
{
	return FRTSMatchStart::Find(World) != nullptr;
}

bool FRTSStartGate::Queue(UWorld* World, TFunction<void()> Work)
{
	auto* const Context = FRTSMatchStart::Find(World);
	if (not Context || Context->bReleased || (Context->Resume && Context->Resume->bReplica))
	{
		return false;
	}
	Context->Deferred.Add(MoveTemp(Work));
	return true;
}

bool FRTSStartGate::Defer(UWorldSubsystem& Subsystem)
{
	const TWeakObjectPtr<UWorldSubsystem> Weak(&Subsystem);
	return Queue(Subsystem.GetWorld(), [Weak]()
	{
		if (auto* const Live = Weak.Get())
		{
			Live->OnWorldBeginPlay(*Live->GetWorld());
		}
	});
}

void FRTSMatchStart::Install(UWorld& InWorld)
{
	World = &InWorld;
	++FRTSStartGate::Matches;
	bHost = InWorld.GetNetMode() != NM_Client;
	M_Started = RTSStart::Now();
	M_Local.Events = FRTSNetHostEvents::Requested(&InWorld);
	if (bHost)
	{
		const auto* const Frozen = URTSLobbyService::Frozen(&InWorld);
		M_Header.Nonce = Frozen ? Frozen->MatchNonce : FGuid::NewGuid();
		for (TActorIterator<APawn> It(&InWorld); It; ++It)
		{
			HoldPawn(*It);
		}
	}
	M_PreSpawn = InWorld.AddOnActorPreSpawnInitialization(
		FOnActorSpawned::FDelegate::CreateSP(AsShared(), &FRTSMatchStart::HoldPawn));
	// A local sentinel exists even before the guest owns a player state. Never advance game time to drive login.
	InWorld.GetWorldSettings()->SetPauserPlayerState(GetMutableDefault<APlayerState>());
	M_Cleanup = FWorldDelegates::OnWorldCleanup.AddSP(AsShared(), &FRTSMatchStart::Cleanup);
	M_TickStart = FWorldDelegates::OnWorldTickStart.AddSP(AsShared(), &FRTSMatchStart::BeforeTick);
	M_PostTick = FWorldDelegates::OnWorldPostActorTick.AddSP(AsShared(), &FRTSMatchStart::AfterTick);
	M_Pump = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(AsShared(), &FRTSMatchStart::Pump));
	Barrier.Phase = ERTSStartPhase::Loading;
	Smoke.Install(InWorld, bHost);
#if RTS_WITH_MAP_TESTS
	if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeCoopLoad")))
	{
		FrameTrace = MakeShared<FRTSFrameTrace>();
		FrameTrace->Install(InWorld);
	}
	bLegacyFight = not InWorld.URL.HasOption(TEXT("RTSCoop")) && not URTSLobbyService::Active(&InWorld)
		&& FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveFight"))
		&& FParse::Param(FCommandLine::Get(), bHost ? TEXT("NetSmokeHost") : TEXT("NetSmokeClient"));
#endif
	if (not bLegacyFight && not Slots.Install(InWorld, M_Header.Generation))
	{
		Fail({TEXT("Slots"), TEXT("one_valid_match"), TEXT("configuration")});
		return;
	}
	if (not bLegacyFight)
	{
		Vision = MakeUnique<FRTSVisionBindings>();
		Vision->Install(InWorld, bHost);
	}
	if (UsesOwnerSession())
	{
		FRTSResumeBindings::Install(*this);
		Coop = FCoopMatchContext::Install(*this, InWorld);
		CustomCoop.Reset();
		if (FRTSMapInventory::GetUsesCustomCoop(InWorld))
		{
			CustomCoop = MakeShared<FRTSCustomCoopMatch>();
		}
	}
}

void FRTSMatchStart::Cleanup(UWorld* InWorld, bool, bool)
{
	if (World.Get() == InWorld)
	{
		Shutdown();
	}
}

void FRTSMatchStart::Shutdown()
{
	if (not M_Cleanup.IsValid())
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	if (FrameTrace)
	{
		FrameTrace->Stop();
		FrameTrace.Reset();
	}
#endif
	FWorldDelegates::OnWorldCleanup.Remove(M_Cleanup);
	M_Cleanup.Reset();
	FWorldDelegates::OnWorldTickStart.Remove(M_TickStart);
	FWorldDelegates::OnWorldPostActorTick.Remove(M_PostTick);
	FTSTicker::GetCoreTicker().RemoveTicker(M_Pump);
	if (auto* const Live = World.Get(); Live && M_PreSpawn.IsValid())
	{
		Live->RemoveOnActorPreSpawnInitialization(M_PreSpawn);
	}
	if (Coop)
	{
		Coop->Shutdown();
		Coop.Reset();
	}
	if (auto* const Live = World.Get(); Live && Live->GetGameInstance())
	{
		if (auto* const Boot = Live->GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>())
		{
			Boot->StopMatchTracking(*Live);
		}
	}
	Smoke.Stop();
	PlayerPause.Close();
	ShutdownSessions();
	Slots.Shutdown(World.Get());
	World.Reset();
	--FRTSStartGate::Matches;
	M_Inventory.Reset();
	Deferred.Reset();
}

void FRTSMatchStart::HoldPawn(AActor* Actor)
{
	// Controllers normally run Blueprint Tick before BeginPlay even in a paused world.
	if (Actor && Actor->IsA<APlayerController>())
	{
		Actor->bAllowTickBeforeBeginPlay = false;
	}
	auto* const Pawn = bHost ? Cast<APawn>(Actor) : nullptr;
	if (not Pawn || bReleased || Pawn->AutoPossessPlayer != EAutoReceiveInput::Disabled
		|| Pawn->AutoPossessAI == EAutoPossessAI::Disabled)
	{
		return;
	}
	M_Pawns.Add(Pawn, FDeferredPossession{Pawn->AutoPossessAI, bool(Pawn->GetWorld()->bStartup)});
	Pawn->AutoPossessAI = EAutoPossessAI::Disabled;
}

void ARTSNetStateChannel::PrepareControl()
{
	BeginPlay_InitSendBudget();
	bM_ControlReady = true;
	bM_HostEvents = uint8(FRTSNetHostEvents::Requested(GetWorld()));
}

void FRTSMatchStart::Login(APlayerController& Guest, ARTSNetStateChannel& Stream)
{
	Channel = &Stream;
	Stream.PrepareControl();
	FActorSpawnParameters Params;
	Params.Owner = &Guest;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Link = Guest.GetWorld()->SpawnActor<ARTSMatchLink>(Params);
	if (not Link.Get())
	{
		Fail({TEXT("Link"), TEXT("created"), TEXT("missing")});
	}
}

bool FRTSMatchStart::CheckPrerequisites() const
{
	const auto* const Live = World.Get();
	const auto* const Endpoint = Link.Get();
	const auto* const Driver = Live ? Live->GetNetDriver() : nullptr;
	const auto* const State = Live ? Live->GetGameState<ACPPGameState>() : nullptr;
	if (not Live || not Driver || not Endpoint || not Channel.Get() || not IsValid(State)
		|| uint8(State->GetVehicleBalance()) != M_Balance
		|| not Live->IsPaused() || Live->HasBegunPlay() || Live->GetTimeSeconds() != 0 || not M_Inventory.bComplete)
	{
		return false;
	}
	const UNetConnection* const Connection = bHost ? Endpoint->GetNetConnection() : Driver->ServerConnection.Get();
	const auto* const Table = FRTSNetMapIds::Get(Live);
	return Connection && Connection->GetConnectionState() == USOCK_Open && Table && not Table->bRejected
		&& Table->Count == int32(M_Local.MapCount) && Table->Checksum == M_Local.Checksum;
}

void FRTSMatchStart::BeforeTick(UWorld* InWorld, ELevelTick, float)
{
	if (InWorld != World.Get())
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	if (FrameTrace)
	{
		FrameTrace->TickStart = FPlatformTime::Seconds();
	}
#endif
	if (not bReleased || (Resume && Resume->Blocked()))
	{
		PlayerPause.OnHeld(*this, *InWorld);
	}
	if (Resume && Resume->BeforeTick(*this, *InWorld))
	{
		return;
	}
	auto* const Settings = InWorld->GetWorldSettings();
	if (bReleased)
	{
		if (Settings->GetPauserPlayerState() == GetDefault<APlayerState>())
		{
			Settings->SetPauserPlayerState(nullptr);
		}
		BeginPlayerPause(*InWorld);
		if (bHost && Coop && not InWorld->IsPaused())
		{
			Coop->Begin();
		}
		if (bHost && Orders && not HeldByPause())
		{
			const auto Current = Orders;
			Current->Boundary(*this);
		}
#if RTS_WITH_MAP_TESTS
		if (FrameTrace)
		{
			FrameTrace->BoundaryEnd = FPlatformTime::Seconds();
		}
#endif
		return;
	}
	Settings->SetPauserPlayerState(GetMutableDefault<APlayerState>());
	if (auto* const Controller = InWorld->GetFirstPlayerController())
	{
		Controller->DisableInput(Controller);
	}
	if (Failed())
	{
		return;
	}
	const int64 Now = RTSStart::Now();
	Smoke.Sample(*InWorld, Now);
	if (Barrier.Phase != ERTSStartPhase::Committed)
	{
		return;
	}
	if (not bHost && Now + M_Offset >= Barrier.Proposal.Instant
		&& not Barrier.GuestCanPresent(Now + M_Offset, M_LastEcho + M_Offset))
	{
		Fail({TEXT("Progress"), TEXT("confirmed"), TEXT("absent")});
		return;
	}
	if (Barrier.Release(Now + M_Offset, bHost))
	{
		Release(*InWorld);
	}
	else if (Barrier.Phase == ERTSStartPhase::Failed)
	{
		Fail({Barrier.bSeen ? TEXT("GuestProgress") : TEXT("Seen"), TEXT("before_deadline"), TEXT("timeout")});
	}
}

void FRTSMatchStart::BeginPlayerPause(UWorld& InWorld)
{
	if (Coop && InWorld.IsPaused() && FRTSPlayerPause::Pauser(InWorld))
	{
		// A return into a pause of the host: the freeze set this clock, and only an unpaused step clears it.
		// Without this the match counts as blocked, takes no input and nobody can end the pause.
		Coop->Players.Clock.bFrozen = false;
	}
	PlayerPause.Follow(*this, InWorld);
}

void FRTSMatchStart::StepPlayerPause(UWorld& InWorld)
{
	if (HeldByPause())
	{
		return;
	}
	uint64 DrawMs = 0;
	// A site placed during the pause has to appear for both players.
	if (Vision && not FRTSVisionStage::Step(*this, InWorld, DrawMs))
	{
		Fail({TEXT("Vision"), TEXT("live"), TEXT("binding_or_limit")}, false);
		return;
	}
	if (auto* const Viewer = Cast<ACPPController>(InWorld.GetFirstPlayerController()); IsValid(Viewer) && Vision)
	{
		Viewer->RefreshVisibleSelection();
	}
	// Carries the queue, the wallet and the revision the guest's accepted order waits for.
	if (Owner && (not Resume || Resume->Host.Phase != ERTSReturnPhase::Delegated) && not Owner->Tick(*this))
	{
		Fail({TEXT("Owner"), TEXT("captured"), TEXT("invalid")});
	}
}

void FRTSMatchStart::AfterTick(UWorld* InWorld, ELevelTick, float)
{
	if (World.Get() == InWorld && bReleased && InWorld->IsPaused())
	{
		StepPlayerPause(*InWorld);
		return;
	}
	if (World.Get() == InWorld && bReleased && not InWorld->IsPaused())
	{
		++M_Tick;
#if RTS_WITH_MAP_TESTS
		if (FrameTrace)
		{
			FrameTrace->ActorEnd = FPlatformTime::Seconds();
		}
#endif
		if (Coop && not Coop->Step())
		{
			Fail({TEXT("Coop"), TEXT("valid_step"), Coop->Error});
			return;
		}
#if RTS_WITH_MAP_TESTS
		if (FrameTrace)
		{
			FrameTrace->CoopEnd = FPlatformTime::Seconds();
		}
		if (Resume && Resume->Smoke)
		{
			Resume->Smoke->ObserveJobs(*this);
		}
#endif
		if (M_Tick == 1)
		{
			Smoke.Begun(*InWorld);
		}
		uint64 DrawMs = 0;
#if RTS_WITH_MAP_TESTS
		const uint64 VisionCycles = FrameTrace ? FRTSFrameTrace::ThreadCycles() : 0;
		const double VisionStart = FPlatformTime::Seconds();
#endif
		if (Vision && not FRTSVisionStage::Step(*this, *InWorld, DrawMs))
		{
			Fail({TEXT("Vision"), TEXT("live"), TEXT("binding_or_limit")}, false);
			return;
		}
#if RTS_WITH_MAP_TESTS
		const double VisionFinish = FPlatformTime::Seconds();
		const double VisionSeconds = VisionFinish - VisionStart;
		if (FrameTrace)
		{
			FrameTrace->VisionEnd = VisionFinish;
			FrameTrace->VisionCycles = FRTSFrameTrace::ThreadCycles() - VisionCycles;
		}
#endif
		if (Vision)
		{
			Smoke.StepVision(*InWorld, DrawMs);
			if (auto* Viewer = Cast<ACPPController>(InWorld->GetFirstPlayerController()))
			{
				Viewer->RefreshVisibleSelection();
			}
		}
		Smoke.StepSlots(*InWorld);
#if RTS_WITH_MAP_TESTS
		const double OwnerStart = FPlatformTime::Seconds();
		if (FrameTrace)
		{
			FrameTrace->OwnerStart = OwnerStart;
		}
#endif
		if (Owner && (not Resume || Resume->Host.Phase != ERTSReturnPhase::Delegated) && not Owner->Tick(*this))
		{
			Fail({TEXT("Owner"), TEXT("captured"), TEXT("invalid")});
		}
#if RTS_WITH_MAP_TESTS
		if (Smoke.Measuring())
		{
			RecordCosts(FPlatformTime::Seconds() - OwnerStart + OwnerApplySeconds, VisionSeconds);
			OwnerApplySeconds = 0;
		}
#endif
	}
}

bool FRTSMatchStart::Pump(float)
{
	UWorld* const Live = World.Get();
	if (not Live || Live->bIsTearingDown)
	{
		return false;
	}
	Flush();
	if (Failed())
	{
		return true;
	}
	const int64 Now = RTSStart::Now();
	if (Coop && Resume && Resume->Blocked())
	{
		Coop->Freeze();
	}
	if (Resume && Resume->Pump(*this, *Live, Now))
	{
		return true;
	}
	if (bReleased)
	{
		if (bHost)
		{
			Anchor(*Live, Now);
		}
		if (bHost && Resume && Live->IsPaused() && not HeldByPause())
		{
			// The net driver schedules by world time, so changes made by orders would wait for the end of the pause.
			Resume->Host.Fence.ReplicatePaused(*Live, Resume->ReplicationCursor);
		}
		PumpOrders();
		return true;
	}
	const bool bLoaded = M_Inventory.bComplete && Link.Get() && Channel.Get();
	const FString Deadline = FRTSStartBarrier::Deadline(Now - M_Started, bLoaded, bHost && not bM_GuestReady,
		M_GuestLoaded ? Now - M_GuestLoaded : -1);
	if (not Deadline.IsEmpty())
	{
		Fail({Deadline, TEXT("ready"), TEXT("timeout")});
		return true;
	}
	if (bHost && Link.Get())
	{
		// NetDriver normally schedules these by paused world time.
		Link.Get()->ForceNetUpdate();
		if (auto* const LinkOwner = Link.Get()->GetOwner())
		{
			LinkOwner->ForceNetUpdate();
		}
		if (auto* const Stream = Channel.Get())
		{
			Stream->ForceNetUpdate();
		}
		if (auto* const State = Live->GetGameState())
		{
			State->ForceNetUpdate();
		}
	}
	Advance(*Live, Now);
	return true;
}

void FRTSMatchStart::Advance(UWorld& InWorld, const int64 Now)
{
	if (not bHost && bM_Prepared)
	{
		Probe(Now);
	}
	auto* const Boot = InWorld.GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>();
	M_Inventory.Poll(InWorld, Boot->MapIds, M_Local);
	if (M_Inventory.Failure.Failed() && Link.Get() && (bHost || bM_Prepared))
	{
		Fail(M_Inventory.Failure);
		return;
	}
	if (not Link.Get() || not M_Inventory.bComplete)
	{
		return;
	}
	if (bHost)
	{
		Prepare();
		Anchor(InWorld, Now);
	}
	else if (not Channel.Get())
	{
		for (TActorIterator<ARTSNetStateChannel> It(&InWorld); It; ++It)
		{
			Channel = *It;
			break;
		}
		return;
	}
	Ready(Now);
	if (bHost)
	{
		Compare(Now);
		if (Barrier.Phase == ERTSStartPhase::Armed && Now > Barrier.Proposal.Instant - RTSStart::Second)
		{
			Offer(Now);
		}
	}
	if (Now - M_Started > 315 * RTSStart::Second && Barrier.Phase != ERTSStartPhase::Committed)
	{
		Fail({TEXT("Ready"), TEXT("both"), TEXT("timeout")});
	}
}

bool FRTSMatchStart::ActivateSeats(UWorld& InWorld) const
{
	if (bLegacyFight)
	{
		return true;
	}
	auto* const State = InWorld.GetGameState<ACPPGameState>();
	return IsValid(State) && FRTSMatchStatTables::Install(*State) && Slots.Activate(InWorld);
}

void FRTSMatchStart::SendGuestPresentation()
{
	if (not bHost)
	{
		// Prove the guest crossed T with Confirm and a fresh Echo before costly BeginPlay.
		// Separate datagrams cover a lost reliable packet without waiting for retransmission.
		FRTSStartWire Proof;
		Proof.WriteProposal(Barrier.Proposal);
		constexpr int32 Copies = 3;
		for (int32 Index = 0; Index < Copies; ++Index)
		{
			Send(ERTSControl::Present, Proof, Index == 0);
		}
	}
}

void FRTSMatchStart::Release(UWorld& InWorld)
{
	auto* const Stream = Channel.Get();
	auto* const Endpoint = Link.Get();
	auto* const Mode = InWorld.GetAuthGameMode<ARTSMatchGameMode>();
	if (not Stream || not Endpoint || (bHost && not Mode) || not CheckPrerequisites()
		|| not ActivateSeats(InWorld))
	{
		Fail({TEXT("Release"), TEXT("intact"), TEXT("world_changed")});
		return;
	}
	Origin = double(Barrier.Proposal.Instant - M_Offset) / RTSStart::Second;
	Smoke.Release(RTSStart::Now() + M_Offset, Barrier.Proposal.Instant);
	bReleased = true;
	SendGuestPresentation();
	if (not InstallSessions(InWorld))
	{
		Fail({TEXT("MatchSessions"), TEXT("bound"), TEXT("seat_or_loadout")});
		return;
	}
	InWorld.GetWorldSettings()->SetPauserPlayerState(nullptr);
	if (bHost)
	{
		auto* const Boot = InWorld.GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>();
		Boot->WatchMapSquadsOf(InWorld);
		Boot->M_HostClockWorld = &InWorld;
		Boot->M_HostClockStartSeconds = Origin;
		Stream->InitHostClock(Origin, uint8(M_Local.Epoch));
	}
	InWorld.RemoveOnActorPreSpawnInitialization(M_PreSpawn);
	M_PreSpawn.Reset();
	Stream->InitializeStream();
	Smoke.TickZero(*Stream, M_Local.Events != 0);
	Smoke.StartupPhase(TEXT("stream"));
	RestoreStartup();
	Smoke.StartupPhase(TEXT("deferred"));
	if (bHost)
	{
		Mode->Release();
	}
	else
	{
		InWorld.GetGameState()->HandleBeginPlay();
	}
	Smoke.StartupPhase(TEXT("actors"));
	const auto* const Table = FRTSNetMapIds::Get(&InWorld);
	if (not Table || not Table->BindingsComplete())
	{
		Fail({TEXT("MapBinding"), TEXT("complete"), TEXT("missing_or_extra")});
		return;
	}
	if (Orders)
	{
		Orders->Resolver.IndexMap(InWorld);
	}
	if (not ReleaseCoop())
	{
		Fail({TEXT("Coop"), TEXT("bound"), Coop ? Coop->Error : TEXT("missing")});
		return;
	}
	if (auto* const Controller = InWorld.GetFirstPlayerController(); Controller && not Owner && not Failed())
	{
		Controller->EnableInput(Controller);
	}
	if (auto* const Lobby = URTSLobbyService::Active(&InWorld))
	{
		Lobby->Released();
	}
	Smoke.StartupPhase(TEXT("bindings"));
}

void FRTSMatchStart::RestoreStartup()
{
	for (const auto& Entry : M_Pawns)
	{
		auto* const Pawn = Entry.Key.Get();
		if (not Pawn)
		{
			continue;
		}
		const EAutoPossessAI Policy = Entry.Value.Policy;
		Pawn->AutoPossessAI = Policy;
		if (not Pawn->GetController() && (Policy == EAutoPossessAI::PlacedInWorldOrSpawned
			|| (Policy == EAutoPossessAI::PlacedInWorld) == Entry.Value.bPlaced))
		{
			Pawn->SpawnDefaultController();
		}
	}
	M_Pawns.Reset();
	TArray<TFunction<void()>> Work;
	Swap(Work, Deferred);
	for (auto& Callback : Work)
	{
		Callback();
	}
}

#include "RTSStartFailure.inl"

void ARTSNetStateChannel::InitializeStream()
{
	if (bM_IsHostSide || bM_IsClientSide)
	{
		return;
	}
	BeginPlay_InitEvents();
	const UWorld* const World = GetWorld();
	const bool bIsHostOfMatch = FRTSNetRole::GetIsNetworkedMatch(World) && not FRTSNetRole::GetIsConnectedClient(World);
	if (not bIsHostOfMatch)
	{
		BeginPlay_InitClientSide();
		return;
	}
	bM_IsHostSide = true;
	FRTSWirePositionGrid WireGrid;
	GetWireSetup().MakeGrid(WireGrid);
	M_MoveSender.SetWireGrid(WireGrid);
	M_SoldierSender.SetWireGrid(WireGrid);
	M_SoldierSender.SetSettings(FRTSNetHostSquadSetup::MakeSoldierSendSettings());
	if (not bM_ControlReady)
	{
		BeginPlay_InitSendBudget();
	}
	BeginPlay_SetUpUnitPawns();
	BeginPlay_InitClientView();
}

bool FRTSMatchStart::UsesOwnerSession() const
{
#if RTS_WITH_MAP_TESTS
	// Earlier smoke stages deliberately admit a spectator instead of an RTS controller.
	if (FParse::Param(FCommandLine::Get(), bHost ? TEXT("NetSmokeHost") : TEXT("NetSmokeClient")))
	{
		return not bLegacyFight && FParse::Param(FCommandLine::Get(), TEXT("NetSmokeJoinerGameController"));
	}
#endif
	return not bLegacyFight && World.Get() && World.Get()->URL.HasOption(TEXT("RTSCoop"));
}

bool FRTSMatchStart::InstallSessions(UWorld& InWorld)
{
	if (bLegacyFight)
	{
		return true;
	}
	bool bFixture = false;
#if RTS_WITH_MAP_TESTS
	FString Case;
	bFixture = not FParse::Param(FCommandLine::Get(), TEXT("CoopStandaloneDrive"))
		&& FParse::Param(FCommandLine::Get(), TEXT("NetSmokeHost"))
		&& FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Case)
		&& (Case == TEXT("Orders") || Case == TEXT("OwnerWire") || FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive")));
#endif
	if (bHost && not ARTSSeatAuthority::Install(InWorld, bFixture))
	{
		return false;
	}
	Orders = MakeShared<FRTSOrderSession>();
	Orders->Install(InWorld, bHost);
	if (not UsesOwnerSession())
	{
		return true;
	}
	Owner = MakeShared<FRTSOwnerSession>();
	return Owner->Attach(*this);
}

void FRTSMatchStart::ShutdownSessions()
{
	Resume.Reset();
	if (Owner)
	{
		Owner->Detach();
		Owner.Reset();
	}
	if (Orders && World.Get())
	{
		Orders->Clear(*World.Get());
	}
	Orders.Reset();
	if (Vision)
	{
		Vision->Shutdown();
		Vision.Reset();
	}
}
