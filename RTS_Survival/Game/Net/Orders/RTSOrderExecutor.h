#pragma once

#include "RTSOrderInbox.h"
#include "RTSOrderReservation.h"
#include "RTSOrderResolver.h"

class ICommands;
struct FQueueCommand;

/** @brief Resolve a whole request's grant first, then recheck each independent unit at dispatch. */
struct FRTSOrderExecutor
{
	UWorld& World;
	const FRTSOrderResolver& Resolver;
	const FRTSOrderIntent& Order;
	uint8 Owner;
	uint8 Viewer;
	FRTSPlayerCommand Command;
	int32 TrainingCount = INDEX_NONE;
	FRTSOrderReservation Reservation;
	// Told to the player when Build refuses; a turned down building site names itself.
	ERTSOrderReason Refusal = ERTSOrderReason::Unavailable;
	bool TrainingAccepted() const;

	/** @brief Keep the legacy executor unreachable from client packets until all ownership checks pass.
	 * @param World Authoritative match.
	 * @param Resolver Current connection inventory.
	 * @param Driver Admitted seat.
	 * @param Work Request and terminal receipt.
	 */
	static void Execute(UWorld& World, const FRTSOrderResolver& Resolver, uint8 Driver, FRTSOrderWork& Work);
	static bool ValidTarget(AActor& Source, AActor* Target, ERTSUnitOrderKind Kind, int32 Owner, int32 Viewer = INDEX_NONE);
	static bool TowAllowed(AActor& Source, AActor* Target, uint8 Subtype);
	static bool PackAllowed(AActor* Source);
	static bool RallyAllowed(AActor& Source, AActor* Target, uint8 Action, bool bExecuting);
	static bool StillAllowed(AActor* Source, const FQueueCommand& Entry);
	static void Stamp(AActor* Source, FQueueCommand& Entry);
	bool Build();
	bool PlanSquads();
	bool PlanMovement();
	bool BuildTrainer(AActor& Actor);
	/** @brief Snapshot the host catalogue so the purchase cannot inherit guest prices.
	 * @param Producer Validated trainer.
	 * @param Catalogue Active game state.
	 * @param Authority Shared authored options.
	 * @param Index Producer option ordinal.
	 * @param Existing Count before the queue callback.
	 * @param bLine True for autonomous per-piece construction.
	 * @return Whether all requirements and reservations succeeded.
	 */
	bool BuildPurchase(UTrainerComponent& Producer, const class ACPPGameState& Catalogue,
		const class ARTSSeatAuthority& Authority, int32 Index, int32 Existing, bool bLine);
	bool BuildAction(AActor* Actor);
	bool Research();
	bool Ability();
	bool Activate();
	bool PrepareResearch(AActor& Actor);
	/** @brief Check costs and card state before a replacement can clear the old queue.
	 * @param Unit Current owner actor.
	 * @param Interface Its command surface.
	 * @param Queue Current live queue.
	 * @return The existing gameplay denial or NoError.
	 */
	ECommandQueueError CheckAbility(AActor& Unit, ICommands& Interface, class UCommandData& Queue);
	ECommandQueueError Preflight(AActor* Actor);
	void Units(FRTSPlayerCommandResult& Result);
	void CancelPaidExpansion(FRTSPlayerCommandResult& Effect);
	void Run(FRTSOrderReceipt& Result);
};
