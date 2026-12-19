#pragma once

#include "RTSControlGrant.h"
#include "RTSFreezeGuard.h"

enum class ERTSReturnPhase : uint8
{
	Running, Freezing, Waiting, Authenticating, Loading, Applying, Barrier, Committed, Delegated
};

struct FRTSReturnRetry
{
	int64 Next = 0;
	int64 Delay = RTSStart::Second;

	void Failed(const int64 Now)
	{
		constexpr int64 MaxDelay = 8 * RTSStart::Second;
		Next = Now + Delay;
		Delay = FMath::Min(MaxDelay, Delay * 2);
	}

	bool Due(const int64 Now)
	{
		if (not Next || Now < Next)
		{
			return false;
		}
		Next = 0;
		return true;
	}
};

/** @brief Both peers require advancing echoes so a one-way partition is detected on both sides. */
struct FRTSReturnLife
{
	static constexpr int64 Timeout = 5 * RTSStart::Second;
	uint32 Sent = 0, Received = 0, Echoed = 0;
	int64 LastSent = 0, Progress = 0;

	bool Due(const int64 Now, FRTSStartWire& Body)
	{
		if (Now - LastSent < RTSStart::Second / 2)
		{
			return false;
		}
		LastSent = Now;
		Body.Put(++Sent);
		Body.Put(Received);
		return true;
	}

	bool Receive(FRTSStartWire& Body, const int64 Now)
	{
		const uint32 Counter = Body.Number();
		const uint32 Echo = Body.Number();
		if (not Body.Complete() || Counter <= Received || Echo > Sent || Echo < Echoed)
		{
			return false;
		}
		Received = Counter;
		if (Echo > Echoed)
		{
			Echoed = Echo;
			Progress = Now;
		}
		return true;
	}

	bool Lost(const int64 Now) const
	{
		return Now - Progress >= Timeout;
	}
};

/** @brief Host serializes End Wait, expiry and acknowledged release on the game thread. Times are real microseconds. */
struct FRTSReconnectCoordinator
{
	static constexpr int64 Window = 180 * RTSStart::Second;
	ERTSReturnPhase Phase = ERTSReturnPhase::Running;
	FRTSFreezeGuard Fence;
	FRTSControlGrant Grant;
	FRTSReturnLife Life;
	uint32 Generation = 1, Round = 1;
	uint8 Epoch = 1;
	int64 Deadline = 0, ReleaseAt = 0, AttemptDeadline = 0;
	bool bLostAfterCommit = false;

	bool Playing() const;
	bool CanEnd() const;
	bool Loss(uint32 SourceGeneration, int64 Now);
	bool Open(int64 Now);
	bool Boundary(const FRTSFrozenCut& Cut);
	bool Challenge(int64 Now);
	bool Admit(int64 Now);
	bool Loaded(int64 Now);
	bool Applied(int64 Now);
	bool Acknowledged(int64 Now, int64 Instant);
	bool Decide(FRTSSeatBinding& Seat, int64 Now, bool bEnd);
	void PauseState(FRTSStartWire& Body, int64 Now) const;
	void Rights(FRTSStartWire& Body, bool bHost) const;
	void ResetLife(int64 Now);
	void AbortAttempt();
};
