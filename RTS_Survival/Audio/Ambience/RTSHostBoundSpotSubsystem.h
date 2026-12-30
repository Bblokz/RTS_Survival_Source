// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSHostBoundSpotSubsystem.generated.h"

struct FRuinSectionEvent;

/** The actors of one host-bound spot: the host whose death ends the spot, and the actors that make up the spot. */
USTRUCT()
struct FRTSHostBoundSpot
{
	GENERATED_BODY()

	// The key shared by the host tag and the spot tags (text after the tag prefix).
	FName M_Key = NAME_None;

	TWeakObjectPtr<AActor> M_Host;

	// Sound and effect actors of the spot, removed when the host dies.
	TArray<TWeakObjectPtr<AActor>> M_SpotActors;

	bool bM_HasEnded = false;

	// Only for a host that falls in sections: the section each entry of M_SpotActors burns on. Empty for any other host.
	TArray<int32> M_ActorSections;
};

/**
 * @brief Removes small ambient spots (a looping AmbientSound, a NiagaraActor) when the map object they sit on dies.
 * The spot actors are not attached to their host, so without this they keep playing where the host stood.
 * Link them with actor tags on the map:
 * - the host gets  "SpotHost_<Key>",
 * - every actor of the spot gets "SpotOf_<Key>".
 * The host dies when it is an ADestructableEnvActor that dies (health, crush, scavenged), when a health owner with a
 * native death event (buildings, units) fires it, or when it is destroyed.
 * The spot then fades its audio out, deactivates its effects (live particles finish) and is destroyed a few seconds
 * later. A house fire of Paris (key PARATMO_...) on a ruin that falls in sections also ends in parts: a flame goes out with
 * its own section, the whole fire with the section under the actor that has its light and sound.
 * Tags, not actor labels: labels do not exist in a packaged game. Game worlds only; bound at world begin play.
 */
UCLASS()
class URTSHostBoundSpotSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** @brief Removes this host's spots at once, without fading: for a guest who is told of an old death. */
	void EndSpotsOf(const AActor& Host);

	/** Number of spots bound to a host at begin play (tests). */
	int32 GetNumBoundSpots() const { return M_Spots.Num(); }

	/** Whether the spot with this key has ended (tests). False for an unknown key. */
	bool GetHasSpotEnded(FName Key) const;

private:
	void BindSpotsInWorld(UWorld& InWorld);
	void BindHostDeath(int32 SpotIndex);
	void BindHostDeath_UnitDies(AActor* Host, int32 SpotIndex);

	UFUNCTION()
	void OnHostDestroyed(AActor* DestroyedActor);

	/** @brief Finds the section under each actor of a house fire; does nothing for a host without sections. */
	void BindSpotToSections(int32 SpotIndex);
	void OnRuinSectionLoosened(const FRuinSectionEvent& Event);

	/**
	 * @brief Ends what burns on one section.
	 * @param SpotIndex The spot.
	 * @param Section The section that no longer stands.
	 * @param bIsSilentCopy Old fall on a guest who joined again: the actors go at once, nothing fades.
	 */
	void EndSpotOnSection(int32 SpotIndex, int32 Section, bool bIsSilentCopy);

	void EndSpot(int32 SpotIndex, bool bIsSilentCopy = false);
	static void EndSpotActor(AActor& SpotActor, bool bIsSilentCopy);

	// One entry per key that has a host and at least one spot actor.
	UPROPERTY()
	TArray<FRTSHostBoundSpot> M_Spots;
};
