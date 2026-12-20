#pragma once

#include "RTSOrderCodec.h"

class ARTSAsyncSpawner;
class ARTSFieldTrench;

namespace RTSOrderSockets
{
	/**
	 * @brief The host decides which attachment point a guest meant; the guest's own copy of the building is rounded.
	 * @param Points Attachment points on the host's building; unusable ones lie far away.
	 * @param Wanted Point in the guest's order.
	 * @return Index of the closest point within reach, or INDEX_NONE.
	 */
	int32 Nearest(const TArray<FVector>& Points, const FVector& Wanted);
}

/** @brief Rebuild placement and payment inputs exclusively from the live host world. */
struct FRTSPlacementValidator
{
	static bool ValidCost(const TMap<ERTSResourceType, int32>& Costs, int32 Pieces);
	static bool Ground(UWorld& World, FVector& Location);
	static bool Static(UWorld& World, FRTSPlayerCommand& Command);
	static bool TrenchPlan(ARTSFieldTrench& Trench, const TArray<FVector2D>& Path, FRTSPlayerCommand& Command, float MaxSlope);
	static bool Line(UWorld& World, const FRTSOrderIntent& Order, FRTSPlayerCommand& Command);
	/** @brief Keep the owner's live slot and spawned building in the same transaction.
	 * @param Actor Authorized parent or cancellation target.
	 * @param Order Validated option and pose.
	 * @param Command Populated host command.
	 * @param Reservation Releases the actor and slot if dispatch fails.
	 * @return True when the legacy executor can run.
	 */
	static bool Expansion(AActor& Actor, const FRTSOrderIntent& Order, FRTSPlayerCommand& Command,
		class FRTSOrderReservation& Reservation);
	static bool Committed(const FRTSPlayerCommand& Command);
	static void Finish(const FRTSPlayerCommand& Command, FRTSOrderReceipt& Result);
	static ARTSAsyncSpawner* Spawner(UWorld& World);
	/** @brief Reject occupied or unsupported footprints before allocating the gameplay preview.
	 * @param World Match authority.
	 * @param Command Validated pose and paying owner.
	 * @param Mesh Host preview asset.
	 * @param bNeedsRadius Whether an enabled owner build circle is required.
	 * @return True only if the site is available now.
	 */
	static bool Site(UWorld& World, const FRTSPlayerCommand& Command, UStaticMesh& Mesh, bool bNeedsRadius);
};
