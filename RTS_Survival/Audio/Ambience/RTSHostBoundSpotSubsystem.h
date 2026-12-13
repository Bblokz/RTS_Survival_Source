// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSHostBoundSpotSubsystem.generated.h"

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
 * later. Tags, not actor labels: labels do not exist in a packaged game. Game worlds only; bound at world begin play.
 */
UCLASS()
class RTS_SURVIVAL_API URTSHostBoundSpotSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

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

	void EndSpot(int32 SpotIndex);

	// One entry per key that has a host and at least one spot actor.
	UPROPERTY()
	TArray<FRTSHostBoundSpot> M_Spots;
};
