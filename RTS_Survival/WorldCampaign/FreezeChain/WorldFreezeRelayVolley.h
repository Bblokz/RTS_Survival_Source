// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WorldFreezeRelayVolley.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UStaticMeshComponent;
class UWorldFreezeChainSettings;

/**
 * @brief One frost shell of a relay on its way: waiting for its launch, in flight, or landed.
 */
USTRUCT()
struct FWorldFreezeRelayShot
{
	GENERATED_BODY()

	FVector MuzzleLocation = FVector::ZeroVector;

	FVector ImpactLocation = FVector::ZeroVector;

	float SecondsUntilLaunch = 0.f;

	float FlightSeconds = 0.f;

	bool bHasLaunched = false;

	bool bHasLanded = false;

	// Only one shell of a volley is heard, or seven relays would be seven bangs.
	bool bPlaysSound = false;

	// The shell mesh; flies in world space.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Carrier = nullptr;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> Trail = nullptr;
};

/**
 * @brief Shows the Cold Mortar relays firing on the campaign map: UWorldFreezeChainManager spawns one and queues a
 * shot per relay. Visual only: no rule reads it and nothing of it is saved.
 * An actor of its own because the relay actors are replaced on every redraw of the chain.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API AWorldFreezeRelayVolley : public AActor
{
	GENERATED_BODY()

public:
	AWorldFreezeRelayVolley();

	virtual void Tick(float DeltaSeconds) override;

	/**
	 * @brief Queues one frost shell.
	 * @param MuzzleLocation Where the shell leaves the barrel.
	 * @param ImpactLocation Where it lands, on the map.
	 * @param DelaySeconds Wait before the launch, so a chain of relays fires one after the other.
	 * @param bPlaysSound Whether this shell is heard.
	 */
	void QueueShot(const FVector& MuzzleLocation, const FVector& ImpactLocation, float DelaySeconds, bool bPlaysSound);

	int32 GetShotsUnderWay() const { return M_Shots.Num(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateShot(FWorldFreezeRelayShot& Shot, float DeltaSeconds, const UWorldFreezeChainSettings& Settings);
	void LaunchShot(FWorldFreezeRelayShot& Shot, const UWorldFreezeChainSettings& Settings);
	void LaunchShot_SpawnTrail(FWorldFreezeRelayShot& Shot, const UWorldFreezeChainSettings& Settings) const;
	void LandShot(FWorldFreezeRelayShot& Shot, const UWorldFreezeChainSettings& Settings) const;
	void RemoveShotVisuals(FWorldFreezeRelayShot& Shot) const;
	void SpawnEffect(UNiagaraSystem* Effect, const FVector& Location, const FRotator& Rotation, float Scale) const;

	UPROPERTY()
	TArray<FWorldFreezeRelayShot> M_Shots;
};
