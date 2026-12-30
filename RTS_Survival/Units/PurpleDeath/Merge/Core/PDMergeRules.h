#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "UObject/ObjectKey.h"

namespace PDMerge::Core
{
	/** @brief An immutable consent list reduced only by consumption, loss or cancellation. */
	struct FLease
	{
		FObjectKey Source;
		uint64 Serial = 0;
		uint8 Owner = 0;
		TArray<FObjectKey> Members;
	};

	enum class EContact : uint8
	{
		Waiting, Feeding, Due, CancelSource
	};

	/** @brief Single host ledger. Only the game-thread adapter invokes external callbacks. */
	class FIntake
	{
	public:
		int32 Room(const FPDMergeSettings& Settings) const;
		int32 ReservedPoints(const FPDMergeSettings& Settings) const;
		FObjectKey FrontMember(FObjectKey Source, uint64 Serial) const;
		bool HasLease(FObjectKey Source, uint64 Serial) const;
		bool CanReserve(FObjectKey Source, const FPDMergeSettings& Settings) const;
		bool Reserve(FLease Lease, const FPDMergeSettings& Settings);
		bool Release(FObjectKey Source, uint64 Serial);
		bool DropMember(FObjectKey Source, uint64 Serial, FObjectKey Member);
		bool Stop();
		TArray<FLease> CopyLeases() const;
		bool HasIntake() const;
		FObjectKey FrontSource() const { return M_Leases.IsEmpty() ? FObjectKey{} : M_Leases[0].Source; }
		double SettleStartSeconds() const { return M_SettleStart; }
		FObjectKey InReachMember() const;
		bool Hit(FObjectKey Member, double Now, const FPDMergeSettings& Settings);
		EContact Contact(FObjectKey Member, bool bInReach, bool bStill, bool bOnGrowth,
			double Now, const FPDMergeSettings& Settings);
		bool Commit(FObjectKey Source, uint64 Serial, FObjectKey Member, bool bPreflight,
			double Now, const FPDMergeSettings& Settings);
		FPDMergeSnapshot Read(double Now, const FPDMergeSettings& Settings) const;

		/**
		 * @brief Copies the phase of a matching live lease using the contact clock already recorded by the host.
		 * @param Source Identity of the source pack.
		 * @param Serial Current command execution serial.
		 * @param SourceOwner Current owner of the source.
		 * @param HostOwner Current owner of the host.
		 * @param Settings Settings for the active host pair.
		 * @param OutSnapshot Receives the lease fields or an empty snapshot.
		 * @return Whether the requested lease matches the execution and both owners.
		 */
		bool ReadSource(FObjectKey Source, uint64 Serial, uint8 SourceOwner, uint8 HostOwner,
			const FPDMergeSettings& Settings, FPDMergeSourceSnapshot& OutSnapshot) const;
		EPDMergeResult CanSpend(double Now, const FPDMergeSettings& Settings) const;
		bool TrySpend(FPDGiftCast& Cast, double Now, const FPDMergeSettings& Settings);
		bool EndCast(uint32 Serial);

	private:
		void ResetContact();
		void ResetFront();
		float Ripe(double Now, const FPDMergeSettings& Settings) const;

		TArray<FLease> M_Leases;
		FObjectKey M_ContactMember;
		FPDMergeSnapshot M_State;
		uint32 M_CastSerial = 0;
		float M_RipeAtPayment = 0.f;
		double M_LastPayment = 0.0;
		double M_SettleStart = -1.0;
		double M_FirstHit = -1.0;
		double M_QuietUntil = 0.0;
		double M_LastContact = -1.0;
	};

	/** @brief Integer-millisecond representation on the game clock. */
	double GameSeconds(double Seconds);
	EPDMergeResult GiftAvailability(const FPDMergeSnapshot& State, double Now, const FPDMergeSettings& Settings);
	int32 BodiesFor(int32 Points, int32 Weight);
	bool IsSettled(const FVector& HostVelocity, const FVector& MemberVelocity, float SpeedLimit);
	bool IsEligibleHealth(float Current, float Maximum, float MinimumFraction);
	bool IsCurrentOwner(uint8 ReservedOwner, uint8 SourceOwner, uint8 HostOwner);

	/** @brief Clears a link when its current actor bindings are unavailable, preserving the permitted pack total. */
	void FilterGuestSource(FPDMergeSourceSnapshot& Snapshot, bool bHostPermitted, bool bMemberPermitted);
}

