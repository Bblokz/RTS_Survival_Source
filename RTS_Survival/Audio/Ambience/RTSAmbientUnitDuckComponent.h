// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "RTSAmbientUnitDuckComponent.generated.h"

class UAudioComponent;

/**
 * @brief Add to an ambient sound actor whose sound should sink while a unit stands next to it (the greenhouse chimney
 * moans until somebody comes close, then goes almost silent). Every audio component on the owner is ducked.
 * Checks tanks and infantry of every player a few times a second; no collision or overlap setup is needed.
 */
UCLASS(ClassGroup = (Audio), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URTSAmbientUnitDuckComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSAmbientUnitDuckComponent();

	/** Whether a unit is near and the sound is sunk (tests). */
	UFUNCTION(BlueprintPure, Category = "Ambient duck")
	bool GetIsDucked() const { return bM_IsDucked; }

	/** Runs one check now instead of waiting for the timer (tests). */
	UFUNCTION(BlueprintCallable, Category = "Ambient duck")
	void CheckNearbyUnitsNow();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// A tank or soldier within this distance (cm, measured flat, ignoring height) sinks the sound.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient duck", meta = (ClampMin = "100"))
	float DuckRadius = 900.f;

	// Volume multiplier while a unit is near: 0 = silent, 1 = no change.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient duck", meta = (ClampMin = "0", ClampMax = "1"))
	float DuckedVolume = 0.2f;

	// Seconds the sound takes to sink when a unit comes near.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient duck", meta = (ClampMin = "0"))
	float DuckFadeSeconds = 1.5f;

	// Seconds the sound takes to come back after the last unit left.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient duck", meta = (ClampMin = "0"))
	float RecoverFadeSeconds = 4.f;

	// Seconds between two checks for nearby units.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient duck", meta = (ClampMin = "0.1"))
	float CheckIntervalSeconds = 0.5f;

private:
	void BeginPlay_GatherAudioComponents();
	void BeginPlay_StartCheckTimer();

	bool GetIsAnyUnitNear() const;
	bool GetIsWithinDuckRadius(const AActor* Unit) const;
	void SetIsDucked(const bool bDucked);

	UPROPERTY()
	TArray<TWeakObjectPtr<UAudioComponent>> M_AudioComponents;

	FTimerHandle M_CheckTimerHandle;

	bool bM_IsDucked = false;
};
