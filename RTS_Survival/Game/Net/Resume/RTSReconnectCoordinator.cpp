#include "RTSReconnectCoordinator.h"

bool FRTSReconnectCoordinator::Playing() const
{
	return Phase == ERTSReturnPhase::Running || Phase == ERTSReturnPhase::Delegated;
}

bool FRTSReconnectCoordinator::CanEnd() const
{
	return Phase >= ERTSReturnPhase::Waiting && Phase <= ERTSReturnPhase::Barrier;
}

void FRTSReconnectCoordinator::ResetLife(const int64 Now)
{
	Life = FRTSReturnLife();
	Life.Progress = Now;
}

bool FRTSReconnectCoordinator::Loss(const uint32 SourceGeneration, const int64 Now)
{
	if (SourceGeneration != Generation)
	{
		return false;
	}
	if (Phase == ERTSReturnPhase::Committed)
	{
		bLostAfterCommit = true;
		return false;
	}
	if (Phase >= ERTSReturnPhase::Authenticating && CanEnd())
	{
		AbortAttempt();
		return true;
	}
	if (Phase != ERTSReturnPhase::Running)
	{
		return false;
	}
	Deadline = Now + Window;
	Phase = ERTSReturnPhase::Freezing;
	++Round;
	return true;
}

bool FRTSReconnectCoordinator::Open(const int64 Now)
{
	if (Phase != ERTSReturnPhase::Delegated || Grant.bRivals)
	{
		return false;
	}
	Deadline = Now + Window;
	Phase = ERTSReturnPhase::Freezing;
	++Round;
	return true;
}

bool FRTSReconnectCoordinator::Boundary(const FRTSFrozenCut& Cut)
{
	if (Phase != ERTSReturnPhase::Freezing)
	{
		return false;
	}
	Fence.Cut = Cut;
	Fence.bHeld = true;
	Phase = ERTSReturnPhase::Waiting;
	return true;
}

bool FRTSReconnectCoordinator::Challenge(const int64 Now)
{
	if (Phase != ERTSReturnPhase::Waiting || Now >= Deadline || Generation == MAX_uint32)
	{
		return false;
	}
	++Generation;
	Epoch = Epoch == MAX_uint8 ? 1 : Epoch + 1;
	Phase = ERTSReturnPhase::Authenticating;
	// UE loads the map between authenticated PreLogin and Login. No gameplay heartbeat exists yet.
	constexpr int64 MapLoadAllowance = 30 * RTSStart::Second;
	AttemptDeadline = FMath::Min(Deadline, Now + MapLoadAllowance);
	return true;
}

bool FRTSReconnectCoordinator::Admit(const int64 Now)
{
	if (Phase != ERTSReturnPhase::Authenticating || Now >= AttemptDeadline)
	{
		return false;
	}
	Phase = ERTSReturnPhase::Loading;
	AttemptDeadline = Deadline;
	ResetLife(Now);
	return true;
}

bool FRTSReconnectCoordinator::Loaded(const int64 Now)
{
	if (Phase != ERTSReturnPhase::Loading || Now >= Deadline)
	{
		return false;
	}
	Phase = ERTSReturnPhase::Applying;
	return true;
}

bool FRTSReconnectCoordinator::Applied(const int64 Now)
{
	if (Phase != ERTSReturnPhase::Applying || Now >= Deadline)
	{
		return false;
	}
	Phase = ERTSReturnPhase::Barrier;
	return true;
}

bool FRTSReconnectCoordinator::Acknowledged(const int64 Now, const int64 Instant)
{
	if (Phase != ERTSReturnPhase::Barrier || Instant <= Now || Instant + RTSStart::Fresh > Deadline)
	{
		return false;
	}
	Phase = ERTSReturnPhase::Committed;
	ReleaseAt = Instant;
	return true;
}

void FRTSReconnectCoordinator::AbortAttempt()
{
	if (Phase < ERTSReturnPhase::Authenticating || not CanEnd())
	{
		return;
	}
	++Round;
	Phase = ERTSReturnPhase::Waiting;
}

bool FRTSReconnectCoordinator::Decide(FRTSSeatBinding& Seat, const int64 Now, const bool bEnd)
{
	if (Phase == ERTSReturnPhase::Committed)
	{
		if (Now < ReleaseAt)
		{
			return false;
		}
		if (not bLostAfterCommit && Seat.Generation == Generation && Grant.Change(Seat, false))
		{
			Phase = ERTSReturnPhase::Running;
			Life.Progress = Now;
			return true;
		}
		bLostAfterCommit = false;
		Phase = ERTSReturnPhase::Waiting;
		++Round;
	}
	if (not CanEnd() || (not bEnd && Now < Deadline))
	{
		return false;
	}
	Seat.Suspend(Seat.Generation);
	if (not Grant.Change(Seat, true))
	{
		return false;
	}
	++Round;
	Phase = ERTSReturnPhase::Delegated;
	return true;
}

void FRTSReconnectCoordinator::PauseState(FRTSStartWire& Body, const int64 Now) const
{
	constexpr int64 MicrosPerMs = 1000;
	Body.Put(Round);
	Fence.Cut.Write(Body);
	Body.Put(FMath::Max<int64>(0, Deadline - Now) / MicrosPerMs);
	Body.Put(uint8(Phase), 1);
	Body.Put(Grant.Revision);
}

void FRTSReconnectCoordinator::Rights(FRTSStartWire& Body, const bool bHost) const
{
	constexpr uint8 Both = FRTSMatchSlots::Host | FRTSMatchSlots::Guest;
	const uint8 Mask = bHost ? (Grant.bDelegated && not Grant.bRivals ? Both : FRTSMatchSlots::Host)
		: (Grant.bDelegated ? 0 : FRTSMatchSlots::Guest);
	Body.Put(Mask, 1);
	Body.Put(Grant.Revision);
	Body.Put(Fence.Cut.Tick);
}
