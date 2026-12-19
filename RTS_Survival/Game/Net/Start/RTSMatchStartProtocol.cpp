#include "RTSMatchStart.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "GameFramework/WorldSettings.h"
#include "Engine/World.h"

void FRTSMatchStart::Prepare()
{
	if (not bM_Prepared)
	{
		if ((not Resume || not Resume->bReturning) && not InstallBalance())
		{
			Fail({TEXT("Balance"), TEXT("host"), TEXT("invalid")});
			return;
		}
		FRTSStartWire Body;
		Body.Put(M_Balance, 1);
		Body.PutText(M_Local.Map);
		Body.PutText(M_Local.SetupHash);
		Body.Put(M_Inventory.Seed);
		Body.PutText(M_Local.PackageHash);
		Body.Put(M_Local.Events);
		Body.Put(M_Local.Classes);
		Body.PutText(M_Local.ManifestHash);
		Send(ERTSControl::Prepare, Body);
		if (not bLegacyFight)
		{
			FRTSStartWire Table;
			if (not World.Get() || not Slots.Prepare(*World.Get(), Table))
			{
				Fail({TEXT("Slots"), TEXT("table"), TEXT("missing")});
				return;
			}
			Send(ERTSControl::SlotTable, Table);
		}
		bM_Prepared = true;
	}
	constexpr int32 Window = 8;
	while (M_Queue.Num() < Window && M_Inventory.Classes.IsValidIndex(M_NextClass) && not Failed())
	{
		FRTSStartWire Part;
		Part.Put(M_NextClass);
		Part.Put(M_Local.Classes);
		Part.PutText(M_Inventory.Classes[M_NextClass++]);
		Send(ERTSControl::ManifestPart, Part);
	}
}

bool FRTSMatchStart::ReceiveManifest(const ERTSControl Kind, FRTSStartWire& Body)
{
	if (bHost || Barrier.Phase != ERTSStartPhase::Loading)
	{
		return false;
	}
	if (Kind == ERTSControl::Prepare)
	{
		if (bM_Prepared)
		{
			return false;
		}
		M_Balance = uint8(Body.Read(1));
		M_Remote.Map = Body.Text();
		M_Remote.SetupHash = Body.Text();
		M_PreparedSeed = Body.Number();
		M_Remote.PackageHash = Body.Text();
		M_Remote.Events = Body.Number();
		M_Remote.Classes = Body.Number();
		M_Remote.ManifestHash = Body.Text();
		bM_Prepared = true;
		M_PartCount = int32(M_Remote.Classes);
		M_ManifestHash = M_Remote.ManifestHash;
		return Body.Complete() && M_Remote.Classes <= RTSStart::MaxClasses;
	}
	const uint32 Index = Body.Number();
	const uint32 Count = Body.Number();
	const FString Path = Body.Text();
	if (not bM_Prepared || not Body.Complete() || Index != uint32(M_NextClass) || Count != M_Remote.Classes
		|| Index >= Count || Path.IsEmpty() || Path.Len() > FRTSNetWorldRecordWire::MaxClassPathBytes)
	{
		return false;
	}
	M_Manifest.PutText(Path);
	++M_NextClass;
	return M_Manifest.Data.Num() <= RTSStart::MaxManifest
		&& (M_NextClass != M_PartCount || M_Manifest.Digest() == M_ManifestHash);
}

void FRTSMatchStart::Probe(const int64 Now)
{
	if (Now - M_LastProbe < RTSStart::Second / 10)
	{
		return;
	}
	M_LastProbe = Now;
	FRTSStartWire Body;
	++M_ProbeId;
	M_Probes.Remove(M_ProbeId - RTSStart::Samples);
	M_Probes.Add(M_ProbeId, Now);
	Body.Put(M_ProbeId);
	Body.Put(Now, 8);
	Send(ERTSControl::Probe, Body, false);
}

void FRTSMatchStart::Anchor(UWorld& InWorld, const int64 Now)
{
	const float Rate = bReleased && not InWorld.IsPaused() ? InWorld.GetWorldSettings()->GetEffectiveTimeDilation() : 0.f;
	if (M_LastRate == Rate && Now - M_LastAnchor < RTSStart::Second / 2)
	{
		return;
	}
	M_LastAnchor = Now;
	M_LastRate = Rate;
	FRTSStartWire Body;
	Body.Put(M_Local.Epoch);
	Body.Put(bReleased ? uint32(uint64((double(Now) / RTSStart::Second - Origin) * 1000.)) : 0);
	Body.Put(uint64(InWorld.GetTimeSeconds() * 1000), 8);
	Body.Put(FMath::RoundToInt(Rate * 1000));
	Body.Put(M_Tick);
	Send(ERTSControl::Anchor, Body, false);
}

bool FRTSMatchStart::Sample(const ERTSControl Kind, FRTSStartWire& Body, const int64 Now)
{
	if (not bHost && Kind == ERTSControl::Anchor)
	{
		const uint32 Epoch = Body.Number();
		const uint32 Movement = Body.Number();
		const uint64 Simulation = Body.Read(8);
		const uint32 Rate = Body.Number();
		const uint32 Tick = Body.Number();
		if (not Body.Complete() || Epoch != M_Local.Epoch)
		{
			return false;
		}
		MovementMs = Movement;
		SimulationMs = Simulation;
		RateMilli = Rate;
		HostTick = Tick;
		return true;
	}
	const uint32 Id = Body.Number();
	const int64 Sent = int64(Body.Read(8));
	if (bHost && Kind == ERTSControl::Probe && Body.Complete())
	{
		FRTSStartWire Reply;
		Reply.Put(Id);
		Reply.Put(Sent, 8);
		Reply.Put(Now, 8);
		Reply.Put(RTSStart::Now(), 8);
		Send(ERTSControl::Echo, Reply, false);
		Smoke.Ping();
		return true;
	}
	if (bHost || Kind != ERTSControl::Echo)
	{
		return false;
	}
	const int64 Arrival = int64(Body.Read(8));
	const int64 Departure = int64(Body.Read(8));
	if (not Body.Complete() || Id > M_ProbeId)
	{
		return false;
	}
	int64 Outstanding = 0;
	if (not M_Probes.RemoveAndCopyValue(Id, Outstanding) || Sent != Outstanding)
	{
		return true;
	}
	M_Clock.Add(Id, Sent, Arrival, Departure, Now);
	if (M_Clock.LastId == Id)
	{
		M_LastEcho = Now;
		Smoke.Ping();
	}
	return true;
}

bool FRTSMatchStart::InstallBalance()
{
	auto* const Live = World.Get();
	auto* const State = Live ? Live->GetGameState<ACPPGameState>() : nullptr;
	const auto* const Frozen = URTSLobbyService::Frozen(Live);
	const auto* const Instance = Live ? Cast<URTSGameInstance>(Live->GetGameInstance()) : nullptr;
	if (not State || not Instance)
	{
		return false;
	}
	if (bHost)
	{
		M_Balance = uint8(Frozen ? Frozen->Balance : Instance->GetVehicleBalance());
	}
	if (M_Balance > uint8(ERTSVehicleBalance::Arcade) || (Frozen && uint8(Frozen->Balance) != M_Balance))
	{
		return false;
	}
	State->SetVehicleBalance(ERTSVehicleBalance(M_Balance));
	FRTSStartWire Setup;
	Setup.PutText(M_Local.SetupHash);
	Setup.Put(uint8(State->GetVehicleBalance()), 1);
	M_Local.SetupHash = Setup.Digest();
	return uint8(State->GetVehicleBalance()) == M_Balance;
}

void FRTSMatchStart::Ready(const int64 Now)
{
	if (bM_LocalReady || not bM_Prepared || (not bHost && M_NextClass != M_PartCount)
		|| (not bLegacyFight && not Slots.Ready(World.Get())))
	{
		return;
	}
	if (bHost && not bM_GuestReady && Smoke.HoldAfterGuest())
	{
		return;
	}
	if (not M_Loaded)
	{
		if (not bHost && not InstallBalance())
		{
			Fail({TEXT("Balance"), TEXT("frozen"), TEXT("invalid")});
			return;
		}
		M_Loaded = Now;
		if (not bHost)
		{
			Send(ERTSControl::Loaded, FRTSStartWire());
		}
		Smoke.Prepared(uint32(M_Inventory.Seed));
		if (not bHost && uint32(M_Inventory.Seed) != M_PreparedSeed)
		{
			Fail({TEXT("Seed"), LexToString(M_PreparedSeed), LexToString(uint32(M_Inventory.Seed))});
			return;
		}
	}
	if (not Smoke.HoldComplete(Now, M_Loaded))
	{
		return;
	}
	if (not bHost && not M_Clock.Settle(Now, M_Local))
	{
		if (Now - M_Loaded > 15 * RTSStart::Second)
		{
			Fail({TEXT("Clock"), TEXT("settled"), TEXT("timeout")});
		}
		return;
	}
	M_Local.Samples = RTSStart::Samples;
	if (not CheckPrerequisites())
	{
		Fail({TEXT("Prerequisites"), TEXT("ready"), TEXT("world_changed")});
		return;
	}
	M_Local.Mask = RTSStart::Prerequisites;
	Smoke.Inject(M_Local);
	FRTSStartWire Body;
	Body.WriteReport(M_Local);
	Smoke.Report(M_Local);
	bM_LocalReady = true;
	if (bHost)
	{
		const auto Failure = FRTSStartFailure::Check(M_Local);
		if (Failure.Failed())
		{
			Fail(Failure);
		}
		return;
	}
	Barrier.Report(false);
	Barrier.Proposal.Digest = Body.Digest();
	Send(ERTSControl::Ready, Body);
}

void FRTSMatchStart::Compare(const int64 Now)
{
	if (not bM_GuestReady || not bM_LocalReady || not Barrier.Report(true))
	{
		return;
	}
	const auto Failure = FRTSStartFailure::Compare(M_Local, M_Remote);
	if (Failure.Failed())
	{
		Fail(Failure);
		return;
	}
	FRTSStartWire Body;
	Body.WriteReport(M_Remote);
	Barrier.Proposal.Digest = Body.Digest();
	Offer(Now);
}

void FRTSMatchStart::Offer(const int64 Now)
{
	if (not Barrier.Arm(Now, M_Remote.Rtt))
	{
		Fail({TEXT("Armed"), TEXT("before_deadline"), TEXT("timeout")});
		return;
	}
	Proposal(ERTSControl::Arm);
}

void FRTSMatchStart::Proposal(const ERTSControl Kind)
{
	FRTSStartWire Body;
	Body.WriteProposal(Barrier.Proposal);
	Send(Kind, Body);
}

bool FRTSMatchStart::Control(const ERTSControl Kind, FRTSStartWire& Body, const int64 Now)
{
	if (Kind == ERTSControl::Abort)
	{
		const uint32 Attempt = Body.Number();
		const FRTSStartFailure Failure{Body.Text(), Body.Text(), Body.Text()};
		if (not Body.Complete() || not Failure.Failed() || Attempt < Barrier.Proposal.Attempt)
		{
			return false;
		}
		Fail(Failure, false);
		return true;
	}
	if (Kind == ERTSControl::Prepare || Kind == ERTSControl::ManifestPart)
	{
		return ReceiveManifest(Kind, Body);
	}
	if (Kind == ERTSControl::SlotTable || Kind == ERTSControl::SlotsApplied)
	{
		FRTSStartWire Reply;
		const bool bTable = Kind == ERTSControl::SlotTable;
		if (not bM_Prepared || bTable == bHost || Barrier.Phase != ERTSStartPhase::Loading
			|| not World.Get() || not Link.Get()
			|| not Slots.Receive(*World.Get(), Body, bTable ? &Reply : nullptr, Link.Get()->GetOwner()))
		{
			Fail({TEXT("Slots"), TEXT("matching_table_and_seat"), TEXT("mismatch")});
			return true;
		}
		if (bTable)
		{
			Send(ERTSControl::SlotsApplied, Reply);
		}
		return true;
	}
	if (Kind == ERTSControl::Loaded && bHost && bM_Prepared && not M_GuestLoaded && Body.Complete()
		&& (bLegacyFight || Slots.Ready(World.Get())) && Barrier.Phase == ERTSStartPhase::Loading)
	{
		M_GuestLoaded = Now;
		return true;
	}
	if (Kind == ERTSControl::Ready && bHost && M_GuestLoaded && (bLegacyFight || Slots.Ready(World.Get()))
		&& not bM_GuestReady && Barrier.Phase == ERTSStartPhase::Loading)
	{
		bM_GuestReady = Body.ReadReport(M_Remote);
		return bM_GuestReady;
	}
	return ReceiveProposal(Kind, Body, Now);
}

bool FRTSMatchStart::ReceiveProposal(const ERTSControl Kind, FRTSStartWire& Body, const int64 Now)
{
	FRTSStartProposal OfferData;
	if (not Body.ReadProposal(OfferData))
	{
		return false;
	}
	if (Kind == ERTSControl::Arm && not bHost)
	{
		if (CheckPrerequisites() && M_Clock.Settle(Now, M_Local) && Barrier.AcceptArm(OfferData, Now + M_Clock.Offset))
		{
			M_Offset = M_Clock.Offset;
			Proposal(ERTSControl::Armed);
		}
		return true;
	}
	if (Kind == ERTSControl::Armed && bHost)
	{
		if (Barrier.Commit(OfferData, Now, true))
		{
			Smoke.Commit(OfferData.Instant);
			Proposal(ERTSControl::Commit);
		}
		return true;
	}
	if (Kind == ERTSControl::Commit && not bHost && Barrier.Commit(OfferData, Now + M_Offset, false))
	{
		Smoke.Commit(OfferData.Instant);
		Proposal(ERTSControl::Seen);
		return true;
	}
	if (Kind == ERTSControl::Seen && bHost)
	{
		if (not Barrier.Seen(OfferData, Now))
		{
			Fail({TEXT("Seen"), TEXT("before_deadline"), TEXT("late_or_wrong_attempt")});
			return true;
		}
		Proposal(ERTSControl::Confirm);
		return true;
	}
	if (Kind == ERTSControl::Confirm && not bHost && Barrier.Phase == ERTSStartPhase::Committed
		&& OfferData == Barrier.Proposal)
	{
		Barrier.bSeen = true;
		return true;
	}
	return false;
}
