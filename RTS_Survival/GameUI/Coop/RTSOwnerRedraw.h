#pragma once

#include "Containers/Deque.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerWire.h"

/** @brief Keep the order of the first invalidation while newer revisions supersede pending display values. */
struct FRTSOwnerRedraw
{
	static constexpr int32 RowsPerFrame = 8;
	static constexpr double SliceSeconds = 0.00012;
	double Spent = 0.;

	void ClearPending()
	{
		M_Queue.Reset();
		M_Keys.Reset();
	}

	bool IsEmpty() const
	{
		return M_Queue.IsEmpty();
	}

	void Enqueue(const FOwnerKey& Key)
	{
		bool bPresent = false;
		M_Keys.Add(Key, &bPresent);
		if (not bPresent)
		{
			M_Queue.PushLast(Key);
		}
	}

	/** @brief Share one display allowance across packet delivery and ticking.
	 * @param Frame Engine frame number.
	 * @param Elapsed Seconds spent in this drain.
	 * @param bImmediate Initial install or synchronous snapshot proof.
	 * @param OutKey Next row to refresh from the installed mirror.
	 * @return False when empty or out of work budget.
	 */
	bool Take(const uint64 Frame, const double Elapsed, const bool bImmediate, FOwnerKey& OutKey)
	{
		if (M_Frame != Frame)
		{
			M_Frame = Frame;
			M_Remaining = RowsPerFrame;
			Spent = 0.;
		}
		if (IsEmpty() || (not bImmediate && (M_Remaining <= 0 || Spent + Elapsed >= SliceSeconds)))
		{
			return false;
		}
		--M_Remaining;
		OutKey = M_Queue.First();
		M_Queue.PopFirst();
		M_Keys.Remove(OutKey);
		return true;
	}

private:
	TDeque<FOwnerKey> M_Queue;
	TSet<FOwnerKey> M_Keys;
	uint64 M_Frame = MAX_uint64;
	int32 M_Remaining = 0;
};
