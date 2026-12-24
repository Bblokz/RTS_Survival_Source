// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HarvesterScavengeComponent.generated.h"

class AAIController;
class AScavengeableObject;
class ATankMaster;
struct FAIRequestID;
struct FPathFollowingResult;

UENUM()
enum class EHarvesterScavengeState : uint8
{
	None,
	MoveToObject,
	Scavenging
};

/**
 * @brief Lets a harvester strip scavengeable objects (wrecks, crates) with its saw once the Harvester Scavenging
 * technology is researched (UTE_HarvesterScavenging puts Scavenge on the command card).
 * The Scavenging Speed and Scavenging Reward technologies also create this component, so their multipliers are kept
 * whichever technology is applied first; without Harvester Scavenging the component does nothing.
 * The object's timer decides when scavenging ends and pays out; the saw animation is cosmetic.
 * @note Objects that consume their scavengers (AScavengeableObject::bConsumeSquadWhenFinished, such as buried
 * vehicles) need infantry and are refused.
 */
UCLASS(ClassGroup = (Custom))
class UHarvesterScavengeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHarvesterScavengeComponent();

	/** @return The tank's component, created when missing; null when the tank has no UHarvester. */
	static UHarvesterScavengeComponent* FindOrCreate(ATankMaster* Tank);

	/** Puts Scavenge on the owner's command card; safe to call more than once. */
	void EnableScavenging();
	bool GetIsScavengingEnabled() const { return bM_IsScavengingEnabled; }

	/** @return True when scavenging is enabled and a harvester may strip this object now. */
	bool GetCanScavengeObject(const AScavengeableObject* ScavengeObject) const;

	/** Stacks by multiplying; the object's scavenge time is divided by the result. */
	void ApplyScavengeSpeedMultiplier(const float SpeedMultiplier);
	/** Stacks by multiplying; the object's rewards are multiplied by the result. */
	void ApplyScavengeRewardMultiplier(const float RewardMultiplier);
	float GetScavengeRewardMultiplier() const { return M_ScavengeRewardMultiplier; }
	float GetScavengeSpeedMultiplier() const { return M_ScavengeSpeedMultiplier; }

	/**
	 * @brief Drives to the object and starts scavenging it; ends the owner's IdScavenge command when that fails.
	 * @param ScavengeObject Object to strip.
	 * @pre The owner prepared its movement for a harvester order (ATankMaster::ExecuteScavengeObject).
	 */
	void ExecuteScavengeCommand(AScavengeableObject* ScavengeObject);

	/** Stops driving or sawing and leaves a half-scavenged object available to others. */
	void TerminateScavengeCommand();

	/** Called by the object when its timer runs out; ends the owner's command. */
	void OnScavengingComplete();

	/** Called by the object when it is destroyed while this harvester scavenges it; ends the owner's command. */
	void OnScavengeObjectLost();

	EHarvesterScavengeState GetScavengeState() const { return M_ScavengeState; }
	/** @brief Client: lets the harvester saw or stop as the host's does. The host turns the vehicle itself. */
	void NetCopy_ShowSaw(bool bSaws);
	AScavengeableObject* GetTargetScavengeObject() const { return M_TargetScavengeObject.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	EHarvesterScavengeState M_ScavengeState = EHarvesterScavengeState::None;

	bool bM_IsScavengingEnabled = false;

	float M_ScavengeSpeedMultiplier = 1.f;

	float M_ScavengeRewardMultiplier = 1.f;

	TWeakObjectPtr<AScavengeableObject> M_TargetScavengeObject;

	// Moves issued for the current order; a move that ends just out of reach is followed by one closer approach.
	int32 M_ApproachAttempts = 0;

	// Replays the saw montage while the object's timer runs (the montage itself plays once).
	FTimerHandle M_SawLoopTimer;

	bool bM_HasBoundOwnerDeath = false;

	void BindOwnerDeath();
	void OnOwnerDies();

	AAIController* GetOwnerAIController() const;

	void MoveToObject(AScavengeableObject& ScavengeObject);
	void OnMoveToObjectFinished(FAIRequestID RequestID, const FPathFollowingResult& Result);
	void StopMoveToObject() const;

	/** @return Distance from the harvester to the object's footprint edge, in cm (0 when inside it). */
	float GetDistanceToObjectEdge(const AScavengeableObject& ScavengeObject) const;
	float GetObjectFootprintRadius(const AScavengeableObject& ScavengeObject) const;
	float GetHarvesterFootprintRadius() const;

	void StartScavenging(AScavengeableObject& ScavengeObject);

	void StartSaw(const AScavengeableObject& ScavengeObject);
	void PlaySawAnimation() const;
	void StopSaw();
	void StartSawLoop();
	void SetOwnerKeepsMontagesTicking(const bool bKeepTicking) const;
	float GetSawLoopSeconds() const;

	void ResetScavengeState();

	/** Ends the owner's IdScavenge command; the command layer then calls TerminateScavengeCommand. */
	void FinishScavengeCommand();
};
