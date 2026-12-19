#include "RTSResumeSession.h"
#include "../Start/RTSMatchStart.h"
#include "../State/RTSNetStateChannel.h"
#include "../../Players/RTSPlayerStatesSubsystem.h"
#include "Engine/World.h"

bool FRTSResumeSession::Receive(FRTSMatchStart& Start, const ERTSControl Kind, FRTSStartWire& Body,
	const bool bReliable)
{
	const int64 Now = RTSStart::Now();
	#if RTS_WITH_MAP_TESTS
	if (Kind == RTSResumeWire::PlannedDrop && not Start.bHost && Smoke && bReliable)
	{
		const uint8 Notice = uint8(Body.Read(1));
		if (Body.Complete() && Notice == (bReturning ? 2 : 1))
		{
			Smoke->ExpectedUntil = Now + FRTSReturnLife::Timeout;
		}
		return true;
	}
#endif
	if (Kind == RTSResumeWire::Life)
	{
		if (not bReliable && (Start.bReleased || bReturning))
		{
			const bool bFirst = not Host.Life.Received;
			if (Host.Life.Receive(Body, Now) && bFirst && bReturning)
			{
				Host.Life.Progress = Now;
			}
		}
		return true;
	}
	if (Kind == RTSResumeWire::Rights)
	{
		if (bReliable && not Start.bHost && bAwaitingRights && Body.Read(1) == FRTSMatchSlots::Guest
			&& Body.Number() == Host.Grant.Revision + 1 && Body.Number() == Host.Fence.Cut.Tick && Body.Complete())
		{
			++Host.Grant.Revision;
			bAwaitingRights = false;
			Seat->Rotate();
			Seat->Save();
			Providers->Rebind(Host.Grant);
			Providers->FenceOrders(false);
		}
		else if (bAwaitingRights)
		{
			Failure = TEXT("Rights");
		}
		return true;
	}
	if (not bReturning)
	{
		return Blocked() || (Start.bHost && Start.bReleased && Kind == ERTSControl::Present);
	}
	if (not bReliable)
	{
		if (Start.bHost && Kind == ERTSControl::Present)
		{
			Proposal(Start, Kind, Body, Now);
			return true;
		}
		if (Kind == (Start.bHost ? ERTSControl::Probe : ERTSControl::Echo))
		{
			Start.Sample(Kind, Body, Now);
		}
		return true;
	}
	if (not Handle(Start, Kind, Body, Now))
	{
		Failure = TEXT("ResumeEnvelope");
	}
	return true;
}

bool FRTSResumeSession::ReadPause(FRTSMatchStart& Start, FRTSStartWire& Body)
{
	const uint32 Round = Body.Number();
	FRTSFrozenCut Cut;
	Cut.Read(Body);
	const uint32 Remaining = Body.Number();
	const auto Phase = ERTSReturnPhase(Body.Read(1));
	const uint32 Revision = Body.Number();
	const uint8 Epoch = uint8(Body.Read(1));
	constexpr int64 Micros = 1000;
	if (not Body.Complete() || Round != Host.Round || not Epoch || not Revision || not Remaining
		|| Remaining * Micros > Host.Window || Phase != ERTSReturnPhase::Loading || bPausedReport)
	{
		return false;
	}
	Expected.Round = Round;
	Expected.Id = Host.Generation;
	Expected.Epoch = Host.Epoch = Epoch;
	Start.M_Local.Epoch = Epoch;
	Expected.Cut = Host.Fence.Cut = Cut;
	Host.Deadline = RTSStart::Now() + Remaining * Micros;
	Host.Grant.Revision = Revision;
	StreamState.Stamp = double(Cut.Movement) / Micros;
	bPausedReport = true;
	return true;
}

bool FRTSResumeSession::Handle(FRTSMatchStart& Start, const ERTSControl Kind, FRTSStartWire& Body, const int64 Now)
{
	using namespace RTSResumeWire;
	if (Kind == RTSResumeWire::Pause && not Start.bHost)
	{
		return ReadPause(Start, Body);
	}
	if (Kind == ERTSControl::SlotsApplied && Start.bHost && not bSlots)
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(Start.World.Get());
		bSlots = Slots && Body.Text().Equals(Slots->Digest(), ESearchCase::CaseSensitive)
			&& Body.Read(1) == FRTSMatchSlots::Guest && Body.Complete();
		return bSlots;
	}
	if (Kind == Inventory && Start.bHost && bSlots && not bInventory && Start.Channel.Get())
	{
		FRTSReadyReport Guest;
		if (not Body.ReadReport(Guest) || FRTSStartFailure::Compare(Start.M_Local, Guest).Failed()
			|| not Host.Loaded(Now))
		{
			return false;
		}
		bInventory = true;
		Host.Life.Progress = Now;
		Start.Channel.Get()->InitializeStream();
		return true;
	}
	if (not bInventory)
	{
		return not Start.bHost && (Kind == ERTSControl::Prepare || Kind == ERTSControl::ManifestPart
			|| Kind == ERTSControl::SlotTable) && Start.Control(Kind, Body, Now);
	}
	if (Kind == ERTSControl::Ready)
	{
		return Ready(Start, Body, Now);
	}
	if (Kind == ERTSControl::Arm || Kind == ERTSControl::Armed || Kind == ERTSControl::Seen
		|| Kind == ERTSControl::Commit || Kind == ERTSControl::Confirm || Kind == ERTSControl::Present)
	{
		return Proposal(Start, Kind, Body, Now);
	}
	if (Start.bHost)
	{
		const bool bAccepted = Writer.Receive(Kind, Body);
#if RTS_WITH_MAP_TESTS
		if (bAccepted && Smoke && Kind == Replace && Smoke->Case == TEXT("ResumeRepair"))
		{
			Smoke->Replaced(ERTSSnapshotSection(Writer.Section));
		}
#endif
		return bAccepted;
	}
	if (Kind == Begin)
	{
		return Reader.Begin(Body, Expected, Now);
	}
	return Kind == Part ? Reader.Part(Body, Now) : Kind == End && Reader.End(Body);
}

bool FRTSResumeSession::Ready(FRTSMatchStart& Start, FRTSStartWire& Body, const int64 Now)
{
	const auto& Manifest = Start.bHost ? Writer.Manifest : Reader.Manifest;
	if (bRemoteReady || not (Start.bHost ? Writer.bComplete : Reader.bComplete)
		|| Body.Number() != Manifest.Id || Body.Number() != Manifest.Cut.Tick || Body.Number() != Manifest.Epoch
		|| not Body.Text().Equals(Manifest.Encode().Digest(), ESearchCase::CaseSensitive))
	{
		return false;
	}
	FRTSReadyReport Peer;
	if (not Body.ReadReport(Peer) || FRTSStartFailure::Compare(Start.M_Local, Peer).Failed())
	{
		return false;
	}
	Start.M_Remote = Peer;
	bRemoteReady = true;
	return true;
}

void FRTSResumeSession::Report(FRTSMatchStart& Start, const int64 Now)
{
	const auto& Manifest = Start.bHost ? Writer.Manifest : Reader.Manifest;
	auto& Barrier = Start.Barrier;
	if (not bLocalReady)
	{
		if (not Start.bHost && not Start.M_Clock.Settle(Now, Start.M_Local))
		{
			return;
		}
		auto ReportBody = Manifest.Proof();
		ReportBody.WriteReport(Start.M_Local);
		Start.Send(ERTSControl::Ready, ReportBody);
		bLocalReady = true;
	}
	if (not bRemoteReady)
	{
		return;
	}
	if (Barrier.Phase == ERTSStartPhase::Loading)
	{
		Barrier.Report(Start.bHost);
		Barrier.Proposal.BaseTick = Manifest.Cut.Tick;
		Barrier.Proposal.Epoch = Manifest.Epoch;
		Barrier.Proposal.Digest = Manifest.Encode().Digest();
		if (Start.bHost && not Host.Applied(Now))
		{
			Failure = TEXT("Deadline");
			return;
		}
	}
	const bool bRetry = Barrier.Phase == ERTSStartPhase::Armed && Now > Barrier.Proposal.Instant - RTSStart::Second;
	if (Start.bHost && (Barrier.Phase == ERTSStartPhase::Comparing || bRetry))
	{
		if (not Barrier.Arm(Now, Start.M_Remote.Rtt) || Barrier.Proposal.Instant + RTSStart::Fresh > Host.Deadline)
		{
			Failure = TEXT("ArmDeadline");
			return;
		}
		Start.Proposal(ERTSControl::Arm);
	}
	if (Start.bHost && Barrier.Phase == ERTSStartPhase::Committed && not Barrier.bSeen
		&& Now > Barrier.Proposal.Instant - RTSStart::Second / 2)
	{
		Failure = TEXT("SeenDeadline");
	}
}

bool FRTSResumeSession::Proposal(FRTSMatchStart& Start, const ERTSControl Kind, FRTSStartWire& Body, const int64 Now)
{
	auto& Barrier = Start.Barrier;
	FRTSStartProposal Offer;
	if (not bLocalReady || not bRemoteReady || not Body.ReadProposal(Offer))
	{
		return false;
	}
	if (Barrier.Phase == ERTSStartPhase::Loading)
	{
		Report(Start, Now);
	}
	if (Start.bHost && Kind == ERTSControl::Present)
	{
		return Barrier.bPresented ? Offer == Barrier.Proposal : Barrier.AcceptPresentation(Offer, Now);
	}
	if (not Start.bHost && Kind == ERTSControl::Arm && Start.M_Clock.Settle(Now, Start.M_Local)
		&& Barrier.AcceptArm(Offer, Now + Start.M_Clock.Offset))
	{
		Start.M_Offset = Start.M_Clock.Offset;
		Start.Proposal(ERTSControl::Armed);
		return true;
	}
	if (Start.bHost && Kind == ERTSControl::Armed && Barrier.Commit(Offer, Now, true))
	{
		Start.Proposal(ERTSControl::Commit);
		return true;
	}
	if (not Start.bHost && Kind == ERTSControl::Commit && Barrier.Commit(Offer, Now + Start.M_Offset, false))
	{
		Start.Proposal(ERTSControl::Seen);
		return true;
	}
	if (Start.bHost && not bEnd && Kind == ERTSControl::Seen && Barrier.Seen(Offer, Now)
		&& Host.Acknowledged(Now, Offer.Instant))
	{
		Start.Proposal(ERTSControl::Confirm);
		return true;
	}
	if (not Start.bHost && Kind == ERTSControl::Confirm && Barrier.Phase == ERTSStartPhase::Committed
		&& not Barrier.bSeen && Offer == Barrier.Proposal)
	{
		Barrier.bSeen = true;
		return true;
	}
	return false;
}
