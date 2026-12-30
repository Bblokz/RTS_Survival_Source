#pragma once

#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "UObject/ObjectKey.h"

namespace PDMerge::Net
{
	inline constexpr int32 OfferHeaderBytes = 6;
	inline constexpr int32 MemberBytes = 5;
	inline constexpr int32 MaxOfferBytes = OfferHeaderBytes + MemberBytes * FRTSNetSquadSlotId::MaxSlots;
	inline constexpr int32 HostBytes = 74;
	inline constexpr int32 SpringBytes = 20;
	inline constexpr int32 ClearBytes = 13;
	inline constexpr int32 PaidClearBytes = ClearBytes + 4 + 2 * (8 + 3 * 4);
	inline constexpr int32 SourceBytes = 59;
	inline constexpr int32 RipeUnitsPerPoint = 1000;

	struct FActorGate
	{
		FRTSOrderAddress Current;
		uint8 Owner = 0;
		bool bControlled = false;
		bool bVisible = false;
		bool bLive = false;
	};

	// A single channel roster. Zero slot generation means unbound, absent or hidden.
	struct FRosterGate
	{
		uint32 SquadId = 0;
		uint32 ConnectionGeneration = 0;
		uint32 Generation = 0;
		uint32 LastResetGeneration = 0;
		uint32 OriginalMask = 0;
		uint32 GenerationBySlot[FRTSNetSquadSlotId::MaxSlots] = {};
	};

	bool WriteOffer(const FRTSPDMergeOrderOffer& Offer, TArray<uint8>& OutBytes);
	bool ReadOffer(const TArray<uint8>& Bytes, FRTSPDMergeOrderOffer& OutOffer);
	bool ValidateIntent(const FRTSOrderIntent& Intent);
	/** @brief Keep the original consent order while intersecting it with the authority's currently eligible offer.
	 * @param Original Upper bound from the issuing viewer.
	 * @param Eligible Currently eligible members and authority ceiling for the same roster.
	 * @return Empty if no original member remains, otherwise an offer bounded by both ceilings.
	 */
	FRTSPDMergeOrderOffer RestrictOffer(const FRTSPDMergeOrderOffer& Original, const FRTSPDMergeOrderOffer& Eligible);

	/**
	 * @brief Gate original consent at admission and queue front.
	 * @param Intent The decoded one-source intent.
	 * @param Source Current command-owner identity and viewer permissions.
	 * @param Target Current host identity and viewer permissions for a Merge order.
	 * @param Roster Current authority roster of the source as known to that viewer.
	 * @return None only when identity, permissions and the original offer match.
	 */
	ERTSOrderReason CheckAdmission(const FRTSOrderIntent& Intent, const FActorGate& Source,
	                              const FActorGate& Target, const FRosterGate& Roster);

	struct FStateHeader
	{
		uint32 Epoch = 0;
		uint32 Revision = 0;
		uint32 StampMs = 0;
	};

	struct FHostState
	{
		FStateHeader Header;
		uint8 Pick = 0;
		int32 Paid = 0;
		uint32 RipeMilliPoints = 0;
		bool bTrialSpent = false;
		bool bPermanentHost = false;
		uint32 ReadyMs = 0;
		uint32 FeedStartMs = 0;
		uint32 FeedDueMs = 0;
		EPDGiftShape Shape = EPDGiftShape::None;
		uint32 CastSerial = 0;
		uint32 CastStartMs = 0;
		uint32 CastEndMs = 0;
		FVector Origin = FVector::ZeroVector;
		FVector Aim = FVector::ZeroVector;
		uint32 ConnectionGeneration = 0;
		uint8 Reserved = 0;
		bool bRoom = false;
		uint32 SpringSerial = 0;
		uint32 SpringMs = 0;
		FVector SpringPoint = FVector::ZeroVector;
	};

	struct FSourceState
	{
		FStateHeader Header;
		uint32 ConnectionGeneration = 0;
		uint8 ClosedMembers = 0;
		EPDMergePhase Phase = EPDMergePhase::None;
		uint32 PhaseStartMs = 0;
		uint32 PhaseDueMs = 0;
		FRTSNetAddress Host;
		uint32 HostEpoch = 0;
		FRTSNetSquadSlotId FeedingMember;
		uint32 MemberGeneration = 0;
		uint32 EligibilitySquadId = 0;
		uint32 EligibilityFence = 0;
		uint32 EligibleMask = 0;
	};

	// Bind the snapshot's weak handles for this viewer before calling ProjectSource.
	struct FSourceView
	{
		FStateHeader Header;
		uint32 ConnectionGeneration = 0;
		FRTSNetAddress Host;
		uint32 HostEpoch = 0;
		FRTSNetSquadSlotId Member;
		bool bSourceVisible = false;
		bool bCanControlSource = false;
		bool bHostVisible = false;
		bool bMemberVisible = false;
	};

	struct FClearState
	{
		uint32 ConnectionGeneration = 0;
		uint32 Epoch = 0;
		uint32 Revision = 0;
	};

	struct FPaidRetirement
	{
		uint32 Request = 0;
		FRTSOrderAddress Source;
		FRTSOrderAddress Host;
	};

	bool WritePaidClear(const FClearState& State, const FPaidRetirement& Proof, TArray<uint8>& OutBytes);
	bool ReadPaidClear(const TArray<uint8>& Bytes, FClearState& OutState, FPaidRetirement& OutProof);
	struct FPaidSourceBinding
	{
		FRTSOrderAddress Address;
		FObjectKey Identity;
		int32 Owner = INDEX_NONE;
	};

	/** @brief Match the original request's source identity for retirement only. Both revision fields can advance. */
	bool SameRetirementSource(const FRTSOrderAddress& First, const FRTSOrderAddress& Second);
	bool SourceNotReplaced(const FPaidSourceBinding& Known, const FPaidSourceBinding* Current);
	bool CanKeepRetirementEntitlement(bool bControlled, bool bSourceLive, bool bSourceVisible);
	bool CanNotifyPaidRetirement(const FClearState& State, const FPaidRetirement& Proof, uint32 CurrentConnection,
	                            const FPaidSourceBinding& KnownSource, const FPaidSourceBinding* CurrentSource,
	                            const FRTSOrderAddress& CurrentHost, uint32 PreviousRevision, bool bEntitled, bool bBaseline);
	bool ReadProjectionFence(const TArray<uint8>& Bytes, bool bHost, FClearState& OutState);
	bool WriteClear(const FClearState& State, TArray<uint8>& OutBytes);
	bool ReadClear(const TArray<uint8>& Bytes, FClearState& OutState);
	bool AcceptProjection(uint32 Connection, uint32 Epoch, uint32 Revision,
	                      uint32 CurrentConnection, uint32 BoundEpoch, uint32 PreviousRevision);
	bool CanPlayTransient(bool bContinuouslyVisible, bool bBaseline, uint32 EventMs, uint32 NowMs);
	double ProjectSeconds(uint32 TimeMs, uint32 HostNowMs, double LocalNow);

	bool WriteHost(const FHostState& State, const FPDMergeSettings& Settings, TArray<uint8>& OutBytes);
	bool ReadHost(const TArray<uint8>& Bytes, const FPDMergeSettings& Settings, FHostState& OutState);
	FHostState HostForViewer(const FHostState& State, bool bCanSeeIntake);

	/**
	 * @brief Build the only source copy safe to pass to the wire writer for this viewer.
	 * @param Snapshot Core's authoritative source snapshot.
	 * @param View Viewer permissions and identities resolved from that snapshot.
	 * @param Roster This channel's roster, with originals marked by the authority.
	 * @param OutState The redacted replacement. Unchanged when the source is hidden or the projection is malformed.
	 * @return Whether a visible source record can be emitted.
	 */
	bool ProjectSource(const FPDMergeSourceSnapshot& Snapshot, const FSourceView& View,
	                   const FRosterGate& Roster, FSourceState& OutState);
	bool WriteSource(const FSourceState& State, TArray<uint8>& OutBytes);
	bool ReadSource(const TArray<uint8>& Bytes, FSourceState& OutState);
	bool ReplaceSource(const FSourceState& State, uint32 ExpectedEpoch, uint32 ConnectionGeneration,
	                   TOptional<FSourceState>& InOutCurrent);
	bool CanResolveMember(const FSourceState& State, const FRTSNetAddress& Host, uint32 HostEpoch,
	                      uint32 BoundSourceEpoch, const FRosterGate& Roster);

	/** @return The currently bound original slots, or unset if authority or the reliable roster fence is missing. */
	TOptional<uint32> ResolveOriginals(const FSourceState& State, uint32 BoundSourceEpoch,
	                                  const FRosterGate& Roster, bool bCanControlSource);

	/** @brief Stages the newest replacement until a puppet for this incarnation is bound. */
	class FHostReplacement
	{
	public:
		bool Stage(const FHostState& State, const FPDMergeSettings& Settings, uint32 ExpectedEpoch);
		bool Consume(uint32 BoundEpoch, FHostState& OutState);
		void Tombstone();

	private:
		TOptional<FHostState> M_Latest;
		bool bM_Pending = false;
		bool bM_Removed = false;
	};
}
