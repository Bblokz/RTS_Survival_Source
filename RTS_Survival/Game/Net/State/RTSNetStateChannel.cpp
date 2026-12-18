// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetStateChannel.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/ActorChannel.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetRosterResync.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace RTSNetStateChannelPrivate
{
	// What the engine's rate cap of the connection is set to: far above the channel's budget, so that the budget
	// is the limit that counts.
	constexpr int32 EngineRateCapBytesPerSecond = 1000000;
	// Bytes the engine adds around the payload of one RPC (bunch and packet headers); an estimate, counted
	// against the budget with every batch.
	constexpr int32 AssumedRpcOverheadBytes = 16;
	// The channel's only replicated properties are sent once with the actor; after that the engine only has to
	// keep it open.
	constexpr float ChannelNetUpdateFrequency = 1.f;
	// Command line: the host's whole send budget to one client in bytes per second, and the share of it that
	// movement may use.
	const TCHAR* const BudgetOption = TEXT("RTSNetMoveBudget=");
	const TCHAR* const MovementBudgetOption = TEXT("RTSNetMovementBudget=");
	// Command line of the host: the clients' views are taken and held but not given to the optimizer, so units
	// only a client looks at stay throttled. For the test that proves what the view report does.
	const TCHAR* const NoClientViewSwitch = TEXT("RTSNetNoClientView");
	// Roster messages sent in one frame at most; a join owes one per about 80 squads.
	constexpr int32 MaxRosterMessagesPerFrame = 2;
	// Of those, how many go out before the frame's movement.
	constexpr int32 RosterMessagesBeforeMovement = 1;
	// No roster message is sent while this many reliable bunches of the channel wait for their acknowledgement:
	// the engine closes a connection whose channel holds RELIABLE_BUFFER (512) of them.
	constexpr int32 MaxReliableBunchesUnderWay = 64;
}

ARTSNetStateChannel::ARTSNetStateChannel()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// The stamps are wall time: the heartbeat also runs while the game is paused.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	// After the units moved, so a batch carries the state of this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = true;
	bOnlyRelevantToOwner = true;
	SetNetUpdateFrequency(RTSNetStateChannelPrivate::ChannelNetUpdateFrequency);
	const FRTSNetWireSetup DefaultSetup;
	M_WireBoxMin = DefaultSetup.BoxMin;
	M_WireBoxMax = DefaultSetup.BoxMax;
	M_WireStepXYCm = DefaultSetup.StepXYCm;
	M_WireStepZCm = DefaultSetup.StepZCm;
	M_WireProtocolVersion = DefaultSetup.ProtocolVersion;
}

void ARTSNetStateChannel::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Set before the actor is first sent and never changed after: they arrive with the actor, before any batch.
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireBoxMin, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireBoxMax, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireStepXYCm, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireStepZCm, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireProtocolVersion, COND_InitialOnly);
}

FRTSNetWireSetup ARTSNetStateChannel::GetWireSetup() const
{
	FRTSNetWireSetup Setup;
	Setup.BoxMin = M_WireBoxMin;
	Setup.BoxMax = M_WireBoxMax;
	Setup.StepXYCm = M_WireStepXYCm;
	Setup.StepZCm = M_WireStepZCm;
	Setup.ProtocolVersion = M_WireProtocolVersion;
	return Setup;
}

void ARTSNetStateChannel::BeginPlay()
{
	Super::BeginPlay();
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
	BeginPlay_InitSendBudget();
	BeginPlay_SetUpUnitPawns();
	BeginPlay_InitClientView();
}

void ARTSNetStateChannel::BeginPlay_InitClientView()
{
	bM_AppliesClientView = not FParse::Param(FCommandLine::Get(), RTSNetStateChannelPrivate::NoClientViewSwitch);
}

bool ARTSNetStateChannel::FindGroundUnderClientView(const FRTSNetViewReport& Report, double& OutGroundZ)
{
	const UWorld* const World = GetWorld();
	const FRTSNetWireSetup WireSetup = GetWireSetup();
	FHitResult GroundHit;
	// From the camera down: what it hangs above, a roof as well as the land.
	const bool bHasGround = IsValid(World) && World->LineTraceSingleByChannel(
		GroundHit, Report.Location, FVector(Report.Location.X, Report.Location.Y, WireSetup.BoxMin.Z), ECC_Visibility);
	if (bHasGround)
	{
		M_ClientViewGroundZ = GroundHit.Location.Z;
		bM_HasClientViewGround = true;
	}
	if (not bHasGround && not bM_HasClientViewGround && IsValid(World))
	{
		// No ground under the camera and none known from before: it is under the land or beside the map. The
		// land nearest to it, found from the top of the map down.
		const double NearestX = FMath::Clamp(Report.Location.X, WireSetup.BoxMin.X, WireSetup.BoxMax.X);
		const double NearestY = FMath::Clamp(Report.Location.Y, WireSetup.BoxMin.Y, WireSetup.BoxMax.Y);
		bM_HasClientViewGround = World->LineTraceSingleByChannel(
			GroundHit, FVector(NearestX, NearestY, WireSetup.BoxMax.Z), FVector(NearestX, NearestY, WireSetup.BoxMin.Z),
			ECC_Visibility);
		M_ClientViewGroundZ = bM_HasClientViewGround ? GroundHit.Location.Z : M_ClientViewGroundZ;
	}
	// Without any known ground the report is refused: a height limit measured from the bottom of the map's box
	// would put the view far under the land, where it sees nothing of what the client looks at.
	OutGroundZ = M_ClientViewGroundZ;
	return bM_HasClientViewGround;
}

void ARTSNetStateChannel::DropClientView()
{
	if (not bM_HasClientView)
	{
		return;
	}
	bM_HasClientView = false;
	const UWorld* const World = GetWorld();
	URTSPlayerViewsSubsystem* const PlayerViews = IsValid(World) ? World->GetSubsystem<URTSPlayerViewsSubsystem>() : nullptr;
	if (PlayerViews != nullptr && M_ClientViewPlayer != RTSPlayers::NeutralOwner)
	{
		PlayerViews->ClearRemotePlayerView(M_ClientViewPlayer);
	}
	// The place is free for another client; this one takes a free place again with its next report.
	M_ClientViewPlayer = RTSPlayers::NeutralOwner;
}

void ARTSNetStateChannel::SendViewIfDue(const double LocalNowSeconds)
{
	const UWorld* const World = GetWorld();
	const APlayerController* const Controller = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager) || GetNetConnection() == nullptr)
	{
		return;
	}
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	FRTSNetViewReport Report;
	Report.Location = ViewLocation;
	Report.YawDegrees = static_cast<float>(ViewRotation.Yaw);
	Report.PitchDegrees = static_cast<float>(ViewRotation.Pitch);
	Report.FovDegrees = Controller->PlayerCameraManager->GetFOVAngle();
	if (not FRTSNetViewRule::GetIsSendDue(Report, M_ClientViewReport, bM_HasClientView,
	                                      LocalNowSeconds - M_ClientViewSeconds))
	{
		return;
	}
	M_ClientViewReport = Report;
	M_ClientViewSeconds = LocalNowSeconds;
	bM_HasClientView = true;
	++M_Stats.ViewReportsSent;
	ServerReportView(Report.Location, FRTSNetViewRule::PackAngle(Report.YawDegrees),
	                 FRTSNetViewRule::PackAngle(Report.PitchDegrees), FRTSNetViewRule::PackFov(Report.FovDegrees));
}

void ARTSNetStateChannel::ServerReportView_Implementation(const FVector_NetQuantize& Location, const int16 PackedYaw,
                                                          const int16 PackedPitch, const uint8 FovDegrees)
{
	if (not bM_IsHostSide)
	{
		return;
	}
	const double NowSeconds = FPlatformTime::Seconds();
	// Asked before anything is read: a client that floods reports costs one comparison each.
	if (not FRTSNetViewRule::GetIsAcceptDue(bM_HasReadClientView, NowSeconds - M_ClientViewReadSeconds))
	{
		++M_Stats.ViewReportsDropped;
		return;
	}
	// Also for a report that is refused below: reading one costs a trace.
	bM_HasReadClientView = true;
	M_ClientViewReadSeconds = NowSeconds;
	FRTSNetViewReport Report;
	Report.Location = Location;
	Report.YawDegrees = FRTSNetViewRule::UnpackAngle(PackedYaw);
	Report.PitchDegrees = FRTSNetViewRule::UnpackAngle(PackedPitch);
	Report.FovDegrees = static_cast<float>(FovDegrees);
	const FRTSNetWireSetup WireSetup = GetWireSetup();
	FRTSPlayerView View;
	FRTSNetViewReport UsedReport;
	double GroundZ = 0.0;
	const bool bIsTaken = FRTSNetViewRule::GetIsReportUsable(Report, WireSetup.BoxMin, WireSetup.BoxMax)
		&& FindGroundUnderClientView(Report, GroundZ)
		&& FRTSNetViewRule::TryMakeView(Report, WireSetup.BoxMin, WireSetup.BoxMax, GroundZ, UsedReport, View);
	if (not bIsTaken)
	{
		++M_Stats.ViewReportsRefused;
		return;
	}
	const bool bWasClamped = UsedReport.Location.Z != Report.Location.Z || UsedReport.PitchDegrees != Report.PitchDegrees
		|| UsedReport.FovDegrees != Report.FovDegrees;
	M_Stats.ViewReportsClamped += bWasClamped ? 1 : 0;
	M_ClientViewReport = UsedReport;
	M_ClientView = View;
	M_ClientViewSeconds = NowSeconds;
	bM_HasClientView = true;
	++M_Stats.ViewReportsAccepted;
	const UWorld* const World = GetWorld();
	URTSPlayerViewsSubsystem* const PlayerViews = IsValid(World) ? World->GetSubsystem<URTSPlayerViewsSubsystem>() : nullptr;
	if (PlayerViews == nullptr || not bM_AppliesClientView)
	{
		return;
	}
	// From here on the movement of a unit this camera sees is not throttled (URTSOptimizer), and a soldier it
	// sees takes no unseen shortcut (ASquadUnit). What the host shows and plays follows the host's camera only.
	if (M_ClientViewPlayer == RTSPlayers::NeutralOwner)
	{
		// The first free place; none is free when more clients report than the game has players.
		M_ClientViewPlayer = PlayerViews->AddRemotePlayerView(View);
		return;
	}
	PlayerViews->SetRemotePlayerView(M_ClientViewPlayer, View);
}

void ARTSNetStateChannel::BeginPlay_InitClientSide()
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Neither host nor client of a networked match: nothing to do, ever.
		SetActorTickEnabled(false);
		return;
	}
	bM_IsClientSide = true;
	// The wire values came with the actor, so they are here before the first batch.
	M_ClientUnits.SetWireSetup(GetWireSetup());
	M_ClientUnits.SetTickOwner(this);
	M_ClientSquads.SetWireSetup(GetWireSetup());
	// Batches are read when the frame starts; the puppets are moved before physics, animation and the camera
	// of the frame look at them.
	SetTickGroup(TG_PrePhysics);
}

void ARTSNetStateChannel::BeginPlay_InitSendBudget()
{
	int32 BudgetBytesPerSecond = 0;
	int32 MovementBytesPerSecond = 0;
	FParse::Value(FCommandLine::Get(), RTSNetStateChannelPrivate::BudgetOption, BudgetBytesPerSecond);
	FParse::Value(FCommandLine::Get(), RTSNetStateChannelPrivate::MovementBudgetOption, MovementBytesPerSecond);
	// Zero, the value without the option, gives the default rates.
	M_SendBudget.SetRate(static_cast<double>(BudgetBytesPerSecond), static_cast<double>(MovementBytesPerSecond),
	                     FRTSNetMoveBatch::MaxBatchBytes + RTSNetStateChannelPrivate::AssumedRpcOverheadBytes);
}

void ARTSNetStateChannel::BeginPlay_SetUpUnitPawns()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	M_PawnRegistry.RegisterAllOf(*World);
	M_HostUnits.AddAllOf(*World);
	// Before this client's first replication: no soldier that lives now is ever sent to it as an actor.
	M_HostSquads.AddAllOf(*World);
	M_ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &ARTSNetStateChannel::OnWorldActorSpawned));
}

void ARTSNetStateChannel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const UWorld* const World = GetWorld();
	if (M_ActorSpawnedHandle.IsValid() && IsValid(World))
	{
		World->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
	}
	M_ActorSpawnedHandle.Reset();
	if (bM_IsHostSide)
	{
		DropClientView();
	}
	Super::EndPlay(EndPlayReason);
}

void ARTSNetStateChannel::OnWorldActorSpawned(AActor* SpawnedActor)
{
	M_PawnRegistry.TryRegister(SpawnedActor);
	// Whether or not this channel was the one to set the pawn up: every client has its own list.
	M_HostUnits.AddPawn(SpawnedActor);
	M_HostSquads.AddActor(SpawnedActor);
}

void ARTSNetStateChannel::InitHostClock(const double HostClockStartSeconds, const uint8 ClockEpoch)
{
	M_HostClockStartSeconds = HostClockStartSeconds;
	M_ClockEpoch = ClockEpoch;
	bM_HasHostClock = true;
	M_Stats.HostClockStartSeconds = HostClockStartSeconds;
}

void ARTSNetStateChannel::RaiseEngineRateCap(UNetConnection& Connection) const
{
	using namespace RTSNetStateChannelPrivate;
	// The driver's caps for every client are left alone. They only clamp a net speed a client sends later; the
	// tick sees the lower value in the next frame and lifts it again.
	Connection.CurrentNetSpeed = FMath::Max(Connection.CurrentNetSpeed, EngineRateCapBytesPerSecond);
}

void ARTSNetStateChannel::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsClientSide)
	{
		if (UWorld* const World = GetWorld())
		{
			// One local time for both: the clock's answer for it is the frame's render time.
			const double LocalNowSeconds = FPlatformTime::Seconds();
			M_ClientUnits.Tick(*World, M_HostClock, LocalNowSeconds);
			M_ClientSquads.Tick(*World, M_HostClock, LocalNowSeconds);
			SendViewIfDue(LocalNowSeconds);
			if (M_ClientSquads.TryTakeRosterRequest(LocalNowSeconds))
			{
				ServerRequestRoster();
			}
		}
		return;
	}
	if (not bM_IsHostSide)
	{
		return;
	}
	UNetConnection* const Connection = GetNetConnection();
	if (not IsValid(GetOwner()) || Connection == nullptr)
	{
		// The client left: nobody is there to send to.
		Destroy();
		return;
	}
	// Also before the client answered: a soldier that was spawned unfinished must stop replicating in the
	// frame it is finished.
	M_HostSquads.SetUpPendingActors();
	// A client that stopped telling where it looks is not served a view any more.
	if (bM_HasClientView && FPlatformTime::Seconds() - M_ClientViewSeconds > FRTSNetViewRule::StaleSeconds)
	{
		DropClientView();
	}
	if (not bM_HasHostClock)
	{
		return;
	}
	// Wall time, not the frame's delta: the budget and the stamps must not pause or scale with the game.
	const double NowSeconds = FPlatformTime::Seconds();
	// Not before the client has answered: until then it may not be reading, and what the engine sends for the
	// join must stay under the engine's own cap or it overruns the client's socket buffer.
	if (bM_HasClientAnswered && Connection->CurrentNetSpeed < RTSNetStateChannelPrivate::EngineRateCapBytesPerSecond)
	{
		RaiseEngineRateCap(*Connection);
	}
	M_Stats.SaturatedFrames += Connection->IsNetReady(false) != 0 ? 0 : 1;
	M_SendBudget.Refill(NowSeconds);
	if (bM_HasClientAnswered)
	{
		RunMovePass(*Connection, NowSeconds);
	}
	// Every movement batch carried a stamp: a heartbeat is only owed when none went out.
	SendHeartbeatIfDue(*Connection, NowSeconds);
}

void ARTSNetStateChannel::RunMovePass(UNetConnection& Connection, const double NowSeconds)
{
	using namespace RTSNetStateChannelPrivate;
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// One time for the whole frame, in the whole milliseconds a stamp has: every keyframe of this pass starts
	// at the stamp of its batch, so an entry does not carry that time again.
	const uint32 FrameStampMs = FRTSNetMoveBatch::MakeHostStampMs(NowSeconds - M_HostClockStartSeconds);
	M_FrameHostSeconds = FRTSNetMoveBatch::GetHostSeconds(FrameStampMs);
	const AWorldSettings* const WorldSettings = World->GetWorldSettings();
	const double TimeDilation = WorldSettings != nullptr ? WorldSettings->GetEffectiveTimeDilation() : 1.0;
	const bool bIsPaused = World->IsPaused();
	// The stamps are wall time, so the speeds a prediction is made from must be too.
	const double WallSpeedScale = FRTSNetWallTimeRule::GetWallSpeedScale(bIsPaused, TimeDilation);
	M_Stats.PausedFrames += bIsPaused ? 1 : 0;
	M_Stats.DilatedFrames += not bIsPaused && not FMath::IsNearlyEqual(TimeDilation, 1.0) ? 1 : 0;
	M_HostUnits.ReadInto(Connection, M_MoveSender, M_FrameHostSeconds, WallSpeedScale,
	                     M_SentBatches.GetMeanRoundTripSeconds());
	FeedRemovedMapSquads(*World);
	M_HostSquads.Update(Connection, M_SoldierSender, M_FrameHostSeconds, WallSpeedScale,
	                    M_SentBatches.GetMeanRoundTripSeconds());
	// A waiting roster message goes first: movement may use the whole budget frame after frame, and soldiers
	// whose slot was never sent have no movement to send at all. A soldier's movement still starts in the frame
	// after its slot went out: the squads were read above.
	const bool bRosterWaits = M_HostSquads.GetRoster().GetHasUnsent();
	const int32 NumRosterSentFirst = bRosterWaits ? SendRosterIfDue(Connection, RosterMessagesBeforeMovement) : 0;
	const double RosterSendBytes = static_cast<double>(FRTSNetRosterWire::MaxMessageBytes + AssumedRpcOverheadBytes);
	// The budget does not hold one roster message yet: movement leaves it alone for this frame so that it does.
	const bool bMovementWaitsForRoster = bRosterWaits && NumRosterSentFirst == 0
		&& M_SendBudget.GetAvailableBytes() < RosterSendBytes;
	M_Stats.MovePassesHeldForRoster += bMovementWaitsForRoster ? 1 : 0;
	if (not bMovementWaitsForRoster)
	{
		RunSenderPasses(Connection, NowSeconds);
	}
	SendRosterIfDue(Connection, MaxRosterMessagesPerFrame - NumRosterSentFirst);
}

void ARTSNetStateChannel::RunSenderPasses(UNetConnection& Connection, const double NowSeconds)
{
	M_MovePassConnection = &Connection;
	M_MovePassNowSeconds = NowSeconds;
	bM_SoldiersPassFirst = not bM_SoldiersPassFirst;
	RunSenderPass(bM_SoldiersPassFirst);
	RunSenderPass(not bM_SoldiersPassFirst);
	M_MovePassConnection.Reset();
}

void ARTSNetStateChannel::FeedRemovedMapSquads(const UWorld& World)
{
	const UGameInstance* const GameInstance = World.GetGameInstance();
	const URTSNetMatchBootstrap* const Bootstrap =
		GameInstance != nullptr ? GameInstance->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (Bootstrap == nullptr)
	{
		return;
	}
	const TArray<FString>& Names = Bootstrap->GetRemovedMapSquadNames(&World);
	// The list only grows; a new world starts a new channel.
	for (; M_NumRemovedMapSquadsFed < Names.Num(); ++M_NumRemovedMapSquadsFed)
	{
		M_HostSquads.GetRoster().AddRemovedMapSquad(Names[M_NumRemovedMapSquadsFed]);
	}
}

void ARTSNetStateChannel::ServerRequestRoster_Implementation()
{
	if (not bM_IsHostSide)
	{
		return;
	}
	const double NowSeconds = FPlatformTime::Seconds();
	// Whatever a client sends, the whole roster goes out to it at most this often.
	if (not FRTSNetRosterResyncRule::GetIsAnswerDue(bM_HasAnsweredRosterRequest, NowSeconds - M_RosterRequestAnsweredSeconds))
	{
		++M_Stats.RosterRequestsDropped;
		return;
	}
	bM_HasAnsweredRosterRequest = true;
	M_RosterRequestAnsweredSeconds = NowSeconds;
	++M_Stats.RosterRequestsAnswered;
	M_HostSquads.ResendEverything(M_SoldierSender);
}

void ARTSNetStateChannel::RunSenderPass(const bool bIsSoldierPass)
{
	M_MovePassEntryKind = bIsSoldierPass
		                      ? ERTSNetBatchEntryKind::SquadSlotPrediction
		                      : ERTSNetBatchEntryKind::MovePrediction;
	FRTSNetMoveSender& Sender = bIsSoldierPass ? M_SoldierSender : M_MoveSender;
	Sender.RunPass(M_FrameHostSeconds, *this);
}

int32 ARTSNetStateChannel::SendRosterIfDue(UNetConnection& Connection, const int32 MaxMessages)
{
	using namespace RTSNetStateChannelPrivate;
	FRTSNetHostRoster& Roster = M_HostSquads.GetRoster();
	const int32 LargestSendBytes = FRTSNetRosterWire::MaxMessageBytes + AssumedRpcOverheadBytes;
	int32 NumSent = 0;
	for (int32 MessageIndex = 0; MessageIndex < MaxMessages && Roster.GetHasUnsent(); ++MessageIndex)
	{
		const UActorChannel* const ActorChannel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(this));
		const bool bHasRoom = ActorChannel != nullptr && ActorChannel->NumOutRec < MaxReliableBunchesUnderWay
			&& Connection.IsNetReady(false) != 0
			&& M_SendBudget.GetAvailableBytes() >= static_cast<double>(LargestSendBytes);
		// Asked before the message is built: the roster counts what it builds as sent.
		if (not bHasRoom || not Roster.BuildMessage(M_RosterPayload, M_FrameHostSeconds))
		{
			++M_Stats.RosterSendsHeld;
			return NumSent;
		}
		M_SendBudget.TryTake(ERTSNetSendClass::Events, M_RosterPayload.Num() + AssumedRpcOverheadBytes, true);
		++M_Stats.RosterMessagesSent;
		M_Stats.RosterBytesSent += M_RosterPayload.Num();
		ClientReceiveRoster(M_RosterPayload);
		++NumSent;
	}
	return NumSent;
}

void ARTSNetStateChannel::ClientReceiveRoster_Implementation(const TArray<uint8>& Payload)
{
	// The host never takes its own messages, whatever the engine makes of a channel without a connection.
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	++M_Stats.RosterMessagesReceived;
	// A message that cannot be read is counted by the reader; the slots it named never get a puppet.
	M_ClientSquads.ReadRosterMessage(Payload.GetData(), Payload.Num());
}

void ARTSNetStateChannel::BeginMoveBatch(const uint32 HostStampMs)
{
	// The stamp the pass made its keyframes at, which is this frame's own: see RunMovePass.
	M_BatchWriter.Begin(M_ClockEpoch, HostStampMs, M_SentBatches.GetNextBatchNumber(), M_MovePassEntryKind);
	if (M_MovePassEntryKind == ERTSNetBatchEntryKind::SquadSlotPrediction)
	{
		// Every roster message built so far: the client takes the batch once it has received as many.
		M_BatchWriter.TryAppendRosterGeneration(
			FRTSNetRosterGeneration::ToWire(M_HostSquads.GetRoster().GetGeneration()));
	}
}

bool ARTSNetStateChannel::TryAppendMoveEntry(const uint8* EntryBytes, const int32 NumEntryBytes)
{
	return M_BatchWriter.TryAppendEntry(EntryBytes, NumEntryBytes);
}

bool ARTSNetStateChannel::TrySendMoveBatch(uint16& OutBatchNumber)
{
	UNetConnection* const Connection = M_MovePassConnection.Get();
	if (Connection == nullptr)
	{
		return false;
	}
	// The number BeginMoveBatch wrote into the header: nothing was sent since.
	OutBatchNumber = M_SentBatches.GetNextBatchNumber();
	const int32 NumPayloadBytes = M_BatchWriter.GetPayload().Num();
	if (not TrySendBatch(*Connection, ERTSNetSendClass::Movement, M_MovePassNowSeconds))
	{
		return false;
	}
	// Each sender's bytes apart: what a moving vehicle costs is judged without the soldiers' batches.
	const bool bIsSoldierBatch = M_MovePassEntryKind == ERTSNetBatchEntryKind::SquadSlotPrediction;
	M_Stats.MoveBytesSent += bIsSoldierBatch ? 0 : NumPayloadBytes;
	M_Stats.SoldierMoveBytesSent += bIsSoldierBatch ? NumPayloadBytes : 0;
	return true;
}

void ARTSNetStateChannel::BeginBatch(const ERTSNetBatchEntryKind EntryKind, const double NowSeconds)
{
	const uint32 HostStampMs = FRTSNetMoveBatch::MakeHostStampMs(NowSeconds - M_HostClockStartSeconds);
	M_BatchWriter.Begin(M_ClockEpoch, HostStampMs, M_SentBatches.GetNextBatchNumber(), EntryKind);
}

bool ARTSNetStateChannel::TrySendBatch(UNetConnection& Connection, const ERTSNetSendClass SendClass,
                                       const double NowSeconds)
{
	const TArray<uint8>& Payload = M_BatchWriter.GetPayload();
	if (Payload.Num() < FRTSNetMoveBatch::HeaderBytes)
	{
		return false;
	}
	// Asked for every batch: an earlier batch of this frame may have filled the connection, and the engine
	// drops an unreliable RPC on a full connection without a word.
	const bool bIsConnectionReady = Connection.IsNetReady(false) != 0;
	const int32 NumBudgetBytes = Payload.Num() + RTSNetStateChannelPrivate::AssumedRpcOverheadBytes;
	const ERTSNetSendBudgetResult BudgetResult = M_SendBudget.TryTake(SendClass, NumBudgetBytes, bIsConnectionReady);
	if (BudgetResult != ERTSNetSendBudgetResult::Taken)
	{
		M_Stats.SendsHeldConnectionNotReady += BudgetResult == ERTSNetSendBudgetResult::ConnectionNotReady ? 1 : 0;
		M_Stats.SendsHeldOverBudget += BudgetResult == ERTSNetSendBudgetResult::ConnectionNotReady ? 0 : 1;
		return false;
	}
	// Hands out the number BeginBatch wrote into the header.
	M_SentBatches.NoteSent(NowSeconds, Payload.Num());
	M_HeartbeatSchedule.NoteSent(NowSeconds);
	M_Stats.BytesSent += Payload.Num();
	ClientReceiveState(Payload);
	return true;
}

void ARTSNetStateChannel::SendHeartbeatIfDue(UNetConnection& Connection, const double NowSeconds)
{
	if (not M_HeartbeatSchedule.GetIsDue(NowSeconds))
	{
		return;
	}
	// A heartbeat that is refused stays due and is tried again next frame.
	BeginBatch(ERTSNetBatchEntryKind::MovePrediction, NowSeconds);
	TrySendBatch(Connection, ERTSNetSendClass::Heartbeat, NowSeconds);
}

void ARTSNetStateChannel::ClientReceiveState_Implementation(const TArray<uint8>& Payload)
{
	// The host never takes its own batches, whatever the engine makes of a channel without a connection.
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	FRTSNetBatchHeader Header;
	const uint8* EntryBytes = nullptr;
	int32 NumEntryBytes = 0;
	if (not FRTSNetMoveBatchReader::TryRead(Payload.GetData(), Payload.Num(), Header, EntryBytes, NumEntryBytes))
	{
		++M_Stats.BatchesRefused;
		return;
	}
	++M_Stats.BatchesReceived;
	// A monotonic wall clock of this PC, as the host clock asks for.
	const double LocalNowSeconds = FPlatformTime::Seconds();
	// Only the sample: the clock is not asked for a time here. Its first answer fixes what it slews from, and
	// the first batches after a join arrive in one late burst, stalest first.
	M_HostClock.AddSample(Header.ClockEpoch, FRTSNetMoveBatch::GetHostSeconds(Header.HostStampMs), LocalNowSeconds);
	const bool bIsMoveBatch = Header.EntryCount > 0
		&& Header.EntryKind == static_cast<uint8>(ERTSNetBatchEntryKind::MovePrediction);
	if (bIsMoveBatch && not M_ClientUnits.ReadMoveBatch(EntryBytes, NumEntryBytes, Header.EntryCount,
	                                                    Header.HostStampMs, LocalNowSeconds))
	{
		// The host takes an acknowledged batch for delivered: one that could not be read is left unanswered, so
		// the host sends its units again.
		++M_Stats.MoveBatchesNotAcked;
		return;
	}
	const bool bIsSoldierBatch = Header.EntryCount > 0
		&& Header.EntryKind == static_cast<uint8>(ERTSNetBatchEntryKind::SquadSlotPrediction);
	if (bIsSoldierBatch && not M_ClientSquads.ReadMoveBatch(EntryBytes, NumEntryBytes, Header.EntryCount,
	                                                        Header.HostStampMs))
	{
		// Unreadable, or for a slot whose roster message is still under way: unanswered, the host sends the
		// soldiers of the batch again.
		++M_Stats.SoldierBatchesNotAcked;
		return;
	}
	// A batch of a kind this build does not know (ERTSNetBatchEntryKind::AircraftAttitude) is passed over.
	M_AckReceiver.NoteBatchReceived(Header.BatchNumber);
	SendAck();
}

void ARTSNetStateChannel::SendAck()
{
	// Without its owner the channel has no way to the host yet; the next acknowledgement repeats this one.
	if (GetNetConnection() == nullptr)
	{
		++M_Stats.AcksNotSent;
		return;
	}
	M_AckReceiver.MakeMessage().Write(M_AckPayload);
	++M_Stats.AcksSent;
	ServerAckState(M_AckPayload);
}

void ARTSNetStateChannel::ServerAckState_Implementation(const TArray<uint8>& Payload)
{
	if (not bM_IsHostSide)
	{
		return;
	}
	FRTSNetAckMessage Message;
	if (not FRTSNetAckMessage::TryRead(Payload.GetData(), Payload.Num(), Message))
	{
		++M_Stats.AcksRefused;
		return;
	}
	++M_Stats.AcksReceived;
	bM_HasClientAnswered = true;
	const double NowSeconds = FPlatformTime::Seconds();
	FRTSNetAckedBatches NewlyAcked;
	if (M_SentBatches.NoteAck(Message, NowSeconds, NewlyAcked) > 0)
	{
		OnBatchesAcked(NewlyAcked, NowSeconds);
	}
}

void ARTSNetStateChannel::OnBatchesAcked(const FRTSNetAckedBatches& NewlyAcked, const double NowSeconds)
{
	// The reports go to the units' send records, which count time on the clock of the keyframes.
	M_MoveSender.NoteBatchesAcked(NewlyAcked, NowSeconds - M_HostClockStartSeconds);
	// Each sender only finds the batches it sent itself under their numbers.
	M_SoldierSender.NoteBatchesAcked(NewlyAcked, NowSeconds - M_HostClockStartSeconds);
}

double ARTSNetStateChannel::PeekHostTime(const double LocalNowSeconds) const
{
	// Asked of a copy, so the clock itself stays as it is.
	FRTSHostClockEstimate ClockCopy = M_HostClock;
	return ClockCopy.GetHostTime(LocalNowSeconds);
}
