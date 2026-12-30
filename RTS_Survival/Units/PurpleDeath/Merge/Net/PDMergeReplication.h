#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

class AActor;
class UWorld;
class ARTSNetStateChannel;
class FRTSNetClientSquads;
struct FRTSNetSquadSlotId;
struct FRTSNetAddress;
struct FRTSNetRosterSquadState;
struct FRTSNetWorldRecord;
class FRTSNetHostWorldRecords;

namespace PDMerge::Net
{
	struct FHostState;
	struct FSourceState;
	struct FClearState;

	bool IsMergeFacet(uint8 Facet);
	bool ValidMergeFacet(const FRTSNetWorldRecord& Record);
	bool NewerMergeFacet(const FRTSNetWorldRecord& Incoming, const FRTSNetWorldRecord& Pending);
	bool PrepareReplicationCut(ARTSNetStateChannel& Channel, uint64 SimulationMs);
	void FeedReplication(const ARTSNetStateChannel& Channel, FRTSNetHostWorldRecords& Records, bool bBaseline);
	/** @brief Keep the latest projection queued until its dependencies bind, including on paused return.
	 * @param Channel Receiving channel.
	 * @param Record Current candidate for the address and facet.
	 * @param Actor Actor resolved by the world stream.
	 * @param bGone The world stream knows the actor has departed.
	 * @param bBaseline True while reconstructing a return snapshot.
	 * @return True when the record has been handled or retired.
	 */
	bool InstallReplication(const ARTSNetStateChannel& Channel, const FRTSNetWorldRecord& Record, AActor* Actor,
	                        bool bGone, bool bBaseline);

	/** @brief Validate source ownership without granting control on a guest.
	 * @param Channel Receiving channel whose map lookup and roster must agree.
	 * @param Address Current order address.
	 * @param Source Expected live source actor.
	 * @param BindingOwner Owner carried by the current order binding, if present.
	 * @param SquadId Reliable roster id, or zero to look up this exact actor if required.
	 * @return The verified owner, or INDEX_NONE on missing or conflicting evidence.
	 */
	int32 GuestSourceOwner(const ARTSNetStateChannel& Channel, const FRTSNetAddress& Address, const AActor* Source,
	                       int32 BindingOwner, uint32 SquadId);
	void ReconcileReplication(const ARTSNetStateChannel& Channel, bool bBaseline);
	bool ReadInstalledMergeFacet(const ARTSNetStateChannel& Channel, FRTSNetWorldRecord& Record);

	/** @brief Records an authority wire strike before the cast is cleared. Never used for a guest effect. */
	void NoteSpring(AActor& Host, const FVector& Point, uint32 Serial);
}

namespace PDMerge::Net::Private
{
	int32 VerifiedSourceOwner(bool bMap, bool bExactMapping, int32 ActorOwner, int32 BindingOwner,
	                         const FRTSNetRosterSquadState* Row);
	struct FMergeWait
	{
		uint64 LastFrame = MAX_uint64;
		double Elapsed = 0.;
		bool Sleeping() const { return Elapsed >= 5.; }
		// True exactly once, when an unresolved row first goes quiet.
		bool Miss(bool bPlaying, uint64 Frame, double Delta);
		bool Retry(bool bBaseline, bool bChanged) const { return bBaseline || bChanged || not Sleeping(); }
	};
	bool MatchesCanonicalFence(const FClearState& Expected, uint32 Connection, uint32 Epoch, uint32 Revision);
	// The world stream may sample the expiry frame before the field timer clears the cast.
	bool NeedsExpirySample(uint32 Sample, uint32 End, uint32 Now);
	bool HasPresentedHost(bool bShown, uint32 AppliedRevision, uint32 Revision);
	bool CanPresentFacet(bool bWithdrawn, bool bBound, bool bVisible, bool bOccluded, bool bVerifiedReveal);
#if WITH_DEV_AUTOMATION_TESTS
	void SeedReplicationForTest(const ARTSNetStateChannel& Channel);
	FIntVector CountReplicationForTest(const UWorld& World);
#endif
	uint32 LiveSlotGeneration(const FRTSNetClientSquads& Squads, FRTSNetSquadSlotId Slot);
	bool TryAdvanceHost(const FHostState& State, uint32 Now, bool bHasDonor, uint32& Applied);

	struct FGuestCardState
	{
		bool Update(FObjectKey Card, TOptional<uint32> Originals, uint32 Fence, bool bRoom);

	private:
		FObjectKey M_Card;
		TOptional<uint32> M_Originals;
		uint32 M_Fence = 0;
		bool bM_Room = false;
	};

	struct FGuestFeedKey
	{
		uint64 Source = 0;
		uint32 Epoch = 0;
		uint32 Slot = 0;
		uint32 Generation = 0;
		bool operator==(const FGuestFeedKey& Other) const
		{
			return Source == Other.Source && Epoch == Other.Epoch && Slot == Other.Slot && Generation == Other.Generation;
		}
	};

	struct FGuestWindow
	{
		uint32 StartMs = 0;
		uint32 DueMs = 0;
		double Start = 0.0;
		double Due = 0.0;

		void Bind(uint32 WireStart, uint32 WireDue, uint32 Now, double Local, bool bRebase);
	};

	struct FGuestCues
	{
		bool bAnimate = false;
		bool bSpring = false;
	};

	struct FGuestCueHistory
	{
		FGuestCues Observe(const FHostState& State, uint32 Now, bool bContinuous, bool bSilent, bool bHasFeed);

	private:
		uint32 M_FeedStart = 0;
		uint32 M_FeedDue = 0;
		uint32 M_Cast = 0;
		uint32 M_LastCast = 0;
		uint32 M_Spring = 0;
		uint32 M_FanDue = 0;
	};

	void FilterGiftForViewer(FHostState& State, bool bSharedSide, bool bGroundVisible);
	bool MatchesFeedWindow(const FSourceState& Source, const FHostState& Host);
	uint32 PresentationRevision(uint32 WireRevision, uint32 Previous, bool bNewWire);
}
