#pragma once

#include "../../Players/RTSMatchSlots.h"

/** @brief S4 partitions by the authoritative asset owner before submitting each independent purchase. */
struct FRTSControlGrant
{
	uint32 Revision = 1;
	uint8 Focus = FRTSMatchSlots::Host;
	bool bDelegated = false;
	// The humans fight each other: when the guest is gone, its army stays its own.
	bool bRivals = false;

	bool Change(FRTSSeatBinding& Seat, const bool bTakeover)
	{
		if (bTakeover && Seat.State != ERTSSeatState::Delegated && not Seat.Delegate())
		{
			return false;
		}
		if (not bTakeover && not Seat.Activate())
		{
			return false;
		}
		bDelegated = bTakeover;
		Focus = FRTSMatchSlots::Host;
		++Revision;
		return true;
	}

	bool Controls(const uint8 Driver, const uint8 Owner) const
	{
		if (bDelegated && bRivals && Owner == FRTSMatchSlots::Guest)
		{
			return false;
		}
		return Owner == FRTSMatchSlots::Host ? Driver == FRTSMatchSlots::Host :
			Owner == FRTSMatchSlots::Guest && Driver == (bDelegated ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest);
	}

	bool SetFocus(const uint8 Owner)
	{
		if (not Controls(FRTSMatchSlots::Host, Owner))
		{
			return false;
		}
		Focus = Owner;
		return true;
	}

	/** @brief Reject an invalid selection before any wallet changes.
	 * @param Driver Authenticated seat.
	 * @param Selection Stable S4 handles.
	 * @param Resolve Host lookup returning zero on stale handles.
	 * @param Submit Revalidates each partition at execution.
	 * @return False for any unauthorized or unresolved asset.
	 */
	template<typename THandle, typename TResolve, typename TSubmit>
	bool Partition(const uint8 Driver, const TArray<THandle>& Selection, TResolve Resolve, TSubmit Submit) const
	{
		TArray<THandle> Host, Guest;
		for (const THandle& Handle : Selection)
		{
			const int32 Owner = Resolve(Handle);
			if (Owner < FRTSMatchSlots::Host || Owner > FRTSMatchSlots::Guest || not Controls(Driver, uint8(Owner)))
			{
				return false;
			}
			(Owner == FRTSMatchSlots::Host ? Host : Guest).AddUnique(Handle);
		}
		if (not Host.IsEmpty())
		{
			Submit(FRTSMatchSlots::Host, Host);
		}
		if (not Guest.IsEmpty())
		{
			Submit(FRTSMatchSlots::Guest, Guest);
		}
		return not Selection.IsEmpty();
	}
};
