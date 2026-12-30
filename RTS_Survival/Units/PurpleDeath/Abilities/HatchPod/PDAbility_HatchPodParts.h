// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "PDAbility_HatchPodParts.generated.h"

class ASquadController;
class UStaticMeshComponent;

/**
 * @brief The hatch pod in flight. It is its own actor, so it still lands and hatches when the Bloom that threw it dies.
 * It cannot be shot down. On landing it spawns the two Crawlers for the player it was thrown for.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class RTS_SURVIVAL_API APDHatchPod : public AActor
{
	GENERATED_BODY()

public:
	APDHatchPod();

	/**
	 * @brief Starts the flight and lays the landing mark.
	 * @param Landing Walkable ground, see UPDAbility_HatchPod::ChooseLanding.
	 * @param Player Owner of the Crawlers.
	 * @param PackClass The Crawler squad Blueprint.
	 */
	void Launch(const FVector& Landing, uint8 Player, UClass* PackClass);

	virtual void Tick(float DeltaSeconds) override;

	static float GetFlightSeconds(float DistanceCm);
	static float GetApexCm(float DistanceCm);
	/** @return The place on the arc; Alpha 0 is the muzzle, 1 the ground. */
	static FVector GetArcPlace(const FVector& From, const FVector& To, float ApexCm, float Alpha);

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Mesh;

	UPROPERTY()
	TObjectPtr<UClass> M_PackClass;

	FVector M_From = FVector::ZeroVector;
	FVector M_Landing = FVector::ZeroVector;
	float M_ApexCm = 0.f;
	float M_FlightSeconds = 1.f;
	float M_SecondsFlown = 0.f;
	uint8 M_Player = 0;

	void Hatch();
	void PlayHatchEffects() const;
	void SpawnPack();
};

/**
 * @brief Added to a hatched pack: makes the two Crawlers weak and lets them wither after a while. The clock lives on
 * the pack, so nothing that happens to the Bloom can leave it behind.
 */
UCLASS()
class RTS_SURVIVAL_API UPDHatchedPackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Starts the clock; call once, right after the pack was spawned. */
	void Start();

	static float GetLifeSeconds();
	/** @return What is left of a health or damage value of a normal Crawler. */
	static float GetWeakHealth(float NormalHealth);
	static float GetWeakStingDamage(float NormalDamage);

private:
	FTimerHandle M_LifeTimer;
	FTimerHandle M_StingTimer;

	ASquadController* GetPack() const;
	void OnPackLoaded(ASquadController* Pack);
	void WeakenStings();
	void Wither();
};
