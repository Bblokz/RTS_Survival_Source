#pragma once

#include "RTSOrderCodec.h"

class ARTSNetStateChannel;
class UTrainerComponent;
class UWeaponState;

/** @brief Bind host identities to the current connection without trusting any client supplied owner. */
struct FRTSOrderResolver
{
	struct FBinding
	{
		FRTSOrderAddress Key;
		TWeakObjectPtr<AActor> Actor;
		int32 Owner = INDEX_NONE;
		uint32 Features = 0;
		// Owner ammo indices must follow this exact capability generation.
		TArray<TWeakObjectPtr<UWeaponState>> Mounts;
		void WriteLayout(FRTSStartWire& Wire) const;
	};
	TMap<uint64, FBinding> Bindings;
	TMap<TWeakObjectPtr<AActor>, uint64> Reverse;
	TArray<TWeakObjectPtr<AActor>> Candidates;
	// New units whose owner the guest cannot know yet. They go ahead of the rotating scan over every map object.
	TArray<TWeakObjectPtr<AActor>> NewOwned;
	// Startup IDs remain usable when the event stream is off. The high bit separates additional placed interactables.
	TMap<TWeakObjectPtr<AActor>, uint32> MapIds;
	TMap<uint32, TWeakObjectPtr<AActor>> MapActors;
	void IndexMap(UWorld& World);
	AActor* ClientActor(ARTSNetStateChannel& Stream, const FRTSNetAddress& Address) const;
	uint32 Serial = 0;
	uint32 GuestChanges = 0;
	TSet<uint64> DirtyGuest;
	void DirtyOwner(const uint64 Address)
	{
		DirtyGuest.Add(Address);
		++GuestChanges;
	}
	int32 Next = 0;

	// Reliable bindings and the engine's pawn channel can arrive in either order.
	TSet<uint64> PendingPawnOwners;
	void ApplyPawnOwners(ARTSNetStateChannel& Stream);
	void Track(AActor* Actor);
	bool Poll(ARTSNetStateChannel& Stream, FRTSStartWire& Wire, bool& bRemove);
	/** @brief A unit looks like its class default owner on the guest until its binding arrives.
	 * @param Stream Current connection's address table.
	 * @param Wire Receives the first binding that is ready to send.
	 * @return False when no new unit can be announced now.
	 */
	bool PollNewOwned(ARTSNetStateChannel& Stream, FRTSStartWire& Wire);
	/** @brief Invalidate stale ownership and roster keys before subsequent dispatch.
	 * @param Actor Observed live actor.
	 * @param Address Current connection identity.
	 * @param Wire Receives the changed binding.
	 * @return False when no binding needs transmission.
	 */
	bool Publish(AActor* Actor, FRTSNetAddress Address, FRTSStartWire& Wire);
	bool Apply(FRTSStartWire Wire, bool bRemove);
	AActor* Resolve(const FRTSOrderAddress& Key) const;
	bool Lookup(ARTSNetStateChannel& Stream, AActor* Actor, FRTSOrderAddress& Key);
	static int32 Owner(const AActor& Actor);
	static uint32 Features(AActor& Actor);
	static uint32 FeaturesWithMounts(AActor& Actor, const TArray<UWeaponState*>& Mounts);
	static TArray<UTrainerComponent*> Trainers(AActor& Actor);
	static TArray<UWeaponState*> Weapons(AActor& Actor);
	/** @brief Strip prices and preview pointers while the input references are still valid.
	 * @param Stream The exact connection's address table.
	 * @param Command Local input only.
	 * @param Order Output for canonical encoding.
	 * @return False when any reference or catalogue entry is unavailable.
	 */
	bool Build(ARTSNetStateChannel* Stream, const FRTSPlayerCommand& Command, FRTSOrderIntent& Order);
};
