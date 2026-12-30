#pragma once

#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

class ARTSNetStateChannel;
class FRTSMatchSlots;
struct FRTSOrderExecutor;
struct FRTSOrderResolver;
struct FRTSResumeSession;

/** @brief Current authority for a retained order, independent of the original request's receipt. */
struct FPDMergeOrderDriver
{
	uint8 Seat = 0;
	uint32 Connection = 0;
};

/** @brief The admitted actor incarnations and issuing seat, retained only by this offer and its live execution. */
struct FPDMergeOrderGrant
{
	TWeakObjectPtr<ASquadController> Source;
	TWeakObjectPtr<AActor> Host;
	uint8 Owner = 0;
	uint8 Driver = 0;
	uint32 Connection = 0;
	uint32 Request = 0;
	FRTSOrderAddress SourceAddress{};
	FRTSOrderAddress HostAddress{};
	FGuid ReturnReservation;

	bool Allows(const ASquadController& CurrentSource, const AActor& CurrentHost) const;
	bool CanSeeMember(const ASquadUnit& Member, uint8 CurrentDriver) const;
	FPDMergeOrderDriver AcceptedDriver(const ASquadController& CurrentSource, const AActor& CurrentHost) const;
	bool CanPublishGuestProof(FPDMergeOrderDriver CurrentDriver) const;
	bool IsAuthenticatedGuest() const;
	/** @brief Keep the admitting seat and actor incarnations valid through normal roster revisions.
	 * @param Slots Current authenticated seat table.
	 * @param Resolver Current authority bindings for those actors.
	 * @param CurrentConnection Live match generation.
	 * @return Whether this guest still holds the admitted authority.
	 */
	bool AllowsCurrentGuest(FRTSMatchSlots& Slots, const FRTSOrderResolver& Resolver, uint32 CurrentConnection) const;

	/** @brief Pick the driver of an already accepted offer after the native return or takeover barrier.
	 * @param Slots Current authenticated seat table.
	 * @param Resolver Current authority bindings, rebuilt after return.
	 * @param CurrentConnection Live match generation.
	 * @param Resume Host's return state for this match.
	 * @param bHasGuestEndpoint Whether the current match has its guest channel and link.
	 * @return The authorized seat and generation, or an empty result.
	 */
	FPDMergeOrderDriver AcceptedDriver(FRTSMatchSlots& Slots, const FRTSOrderResolver& Resolver,
		uint32 CurrentConnection, const FRTSResumeSession* Resume, bool bHasGuestEndpoint) const;

private:
	bool MatchesActors(const ASquadController& CurrentSource, const AActor& CurrentHost) const;
};

namespace PDMergeOrders
{
	inline bool IsWireOrder(const ERTSUnitOrderKind Kind)
	{
		return Kind == ERTSUnitOrderKind::PDMerge || Kind == ERTSUnitOrderKind::PDGift;
	}

	bool HasOrderControl(const FRTSMatchSlots* Slots, uint8 Driver, int32 Owner);
	bool BuildWireIntent(FRTSOrderResolver& Resolver, ARTSNetStateChannel* Stream,
		const FRTSPlayerCommand& Input, FRTSOrderIntent& OutOrder);
	bool BuildResolvedOrder(FRTSOrderExecutor& Executor);
	/** @brief Stamp a resolved offer using the authenticated inbox before the executor runs it.
	 * @param Executor Admitted order with its resolved offer.
	 * @param Connection Live match generation.
	 * @param Request ID of the work item in the guest inbox.
	 * @param Resume Host's return state, if this match has a reserved seat.
	 * @return Whether the local grant was stamped.
	 */
	bool BindGuestMergeRequest(FRTSOrderExecutor& Executor, uint32 Connection, uint32 Request,
		const FRTSResumeSession* Resume = nullptr);
	/** @brief Retain the immutable grant for the exact consented body after live permission checks.
	 * @param Offer Accepted offer for the active queue entry.
	 * @param State Current authoritative contact snapshot.
	 * @param Host Host of the current debit.
	 * @param ExecutionSerial Serial of the active Merge command.
	 * @return Guest grant on matching contact, otherwise empty.
	 */
	TSharedPtr<const FPDMergeOrderGrant> GuestGrantForPayment(const FPDMergeOffer& Offer,
		const FPDMergeSourceSnapshot& State, const AActor& Host, uint64 ExecutionSerial);
	void CopyResolvedPayload(const FRTSPlayerCommand& Command, FRTSPlayerCommand& OutSingle);
}
