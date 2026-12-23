// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "BehRadixFuelInjection.generated.h"

class ATankMaster;
class UNiagaraComponent;
class UNiagaraSystem;
class UTrackPathFollowingComponent;

UENUM()
enum class ERadixFuelInjectionPhase : uint8
{
	Inactive,
	// Radixite is fed into the engine: higher top speed, green exhaust.
	Burst,
	// The engine runs hot: slower and with less pull, dark exhaust.
	Overheat
};

/** The exhaust looks one source exhaust system swaps to; a vehicle whose exhaust is not listed keeps its own look. */
USTRUCT(BlueprintType)
struct FRadixFuelExhaustLooks
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> BurstSystem = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> OverheatSystem = nullptr;
};

/** Runtime handles of the vehicle this behaviour drives, cached once in OnAdded. */
USTRUCT()
struct FRadixFuelInjectionTargets
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> Tank;

	UPROPERTY()
	TWeakObjectPtr<UTrackPathFollowingComponent> PathFollowing;

	UPROPERTY()
	TWeakObjectPtr<UNiagaraComponent> Exhaust;

	// The exhaust's own system, put back when the behaviour ends.
	UPROPERTY()
	TWeakObjectPtr<UNiagaraSystem> OriginalExhaustSystem;
};

/**
 * @brief Command-card behaviour of the Radix Fuel Injection field kit: a timed burst of top speed with a green radixite
 * exhaust, then a short overheat that slows the vehicle with a dark exhaust. One behaviour runs both phases, so its
 * removal (expiry, death, EndPlay) always restores speed, mobility restriction and exhaust from whichever phase it is in.
 * @note Applied through UTechBehaviourAbilityComponent (EBehaviourAbilityType::EngineOverclocking); configure the
 * Blueprint child BP_Beh_RadixFuelInjection (durations, multipliers, ExhaustLooksBySource).
 */
UCLASS(Blueprintable)
class UBehRadixFuelInjection : public UBehaviour
{
	GENERATED_BODY()

public:
	UBehRadixFuelInjection();

	ERadixFuelInjectionPhase GetPhase() const { return M_Phase; }
	float GetBurstSeconds() const { return BurstSeconds; }
	float GetOverheatSeconds() const { return OverheatSeconds; }
	float GetBurstSpeedMultiplier() const { return BurstSpeedMultiplier; }
	float GetOverheatSpeedMultiplier() const { return OverheatSpeedMultiplier; }
	const TMap<TObjectPtr<UNiagaraSystem>, FRadixFuelExhaustLooks>& GetExhaustLooksBySource() const
	{
		return ExhaustLooksBySource;
	}

	virtual void NetCopy_Shown(AActor& Unit) override;
	virtual void NetCopy_Hidden() override;

protected:
	virtual void PostInitProperties() override;
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;
	virtual void OnTick(const float DeltaTime) override;

	// How long the radixite burst lasts; the behaviour's lifetime is this plus OverheatSeconds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radix Fuel Injection", meta = (ClampMin = "0.1"))
	float BurstSeconds = 15.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radix Fuel Injection", meta = (ClampMin = "0.1"))
	float OverheatSeconds = 3.f;

	// Multiplies the vehicle's desired forward speed during the burst (the throttle controller then pulls harder too).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radix Fuel Injection", meta = (ClampMin = "1.0"))
	float BurstSpeedMultiplier = 1.4f;

	// Travel-speed limit during the overheat, through ATankMaster::SetMobilityRestriction.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radix Fuel Injection",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OverheatSpeedMultiplier = 0.5f;

	// Drive-acceleration limit during the overheat.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radix Fuel Injection",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OverheatAccelerationMultiplier = 0.5f;

	// Keyed by the vehicle's normal exhaust system (NS_ExhaustTank, NS_ExhaustTank_Single).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radix Fuel Injection|VFX")
	TMap<TObjectPtr<UNiagaraSystem>, FRadixFuelExhaustLooks> ExhaustLooksBySource;

private:
	ERadixFuelInjectionPhase M_Phase = ERadixFuelInjectionPhase::Inactive;

	float M_ElapsedSeconds = 0.f;
	FTimerHandle M_NetOverheatTimer;

	// The factor this behaviour multiplied into the desired speed; divided out again when the burst ends.
	float M_AppliedSpeedMultiplier = 1.f;

	UPROPERTY()
	FRadixFuelInjectionTargets M_Targets;

	void CacheTargets(AActor* BehaviourOwner);
	UNiagaraComponent* FindExhaustComponent(const ATankMaster& Tank) const;
	bool GetIsValidTank() const;

	void EnterBurst();
	void EnterOverheat();
	void ApplyBurstSpeed();
	void RemoveBurstSpeed();
	void ApplyOverheatRestriction();
	void RemoveOverheatRestriction() const;

	/** @return The look for the vehicle's own exhaust system; null when that system has no radixite look. */
	const FRadixFuelExhaustLooks* GetExhaustLooks() const;
	void SwapExhaustSystem(UNiagaraSystem* NewSystem) const;
	void RestoreExhaustSystem() const;
};
