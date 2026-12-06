// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"

#include "HarvesterScavengeTestSubsystem.generated.h"

class ACPPController;
class AScavengeableObject;
class ATankMaster;

enum class EHarvesterScavengeTestPhase : uint8
{
	Inactive,
	WaitingForGameStart,
	WaitingForUnits,
	WaitingForTech,
	Scavenging,
	Done
};

enum class EHarvesterScavengeTestUnit : uint8
{
	// Pz IV that drives to a Pz 38(t) wreck and finishes it.
	Scavenging,
	// Pz I that is killed while it saws.
	Doomed,
	// Pz IV spawned after the techs are researched, as campaign harvesters are.
	Late
};

/**
 * @brief Validates the campaign tech Harvester Scavenging in a game run (-HarvesterScavengeValidate). Spawns
 * harvesters and scavengeable objects, researches Scavenging Speed before and Scavenging Reward after the tech, and
 * checks: the order is refused without the tech; with it a harvester drives to a wreck, saws for base time / speed,
 * pays reward x multiplier and ends the command; a harvester killed mid-saw leaves the object scavengeable; buried
 * sites are refused; a harvester spawned after research gets the tech and both bonuses.
 * Tools/TechSetup/HarvesterScavenging/run_harvester_scavenge_test.sh is the runner. Not created in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UHarvesterScavengeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	EHarvesterScavengeTestPhase M_Phase = EHarvesterScavengeTestPhase::Inactive;
	double M_PhaseStartRealSeconds = 0.0;
	float M_PhaseStartGameSeconds = 0.f;
	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	bool bM_IsSuppressingErrorDialogs = false;
	FVector M_TestOrigin = FVector::ZeroVector;

	// Bonuses the Scavenging Speed and Scavenging Reward effect classes give; read from their class defaults.
	float M_ExpectedSpeedMultiplier = 1.f;
	float M_ExpectedRewardMultiplier = 1.f;

	// Reward resource before the Pz IV starts scavenging, and the room left in its storage then.
	int32 M_RewardBefore = 0;
	int32 M_RewardRoomBefore = 0;
	ERTSResourceType M_RewardResource = ERTSResourceType::Resource_Metal;
	bool bM_ScavengeDurationChecked = false;
	bool bM_FinishedObjectChecked = false;
	// Game seconds into Scavenging at which the Pz I was first seen sawing / was killed; -1 until then.
	float M_DoomedSawingSinceSeconds = -1.f;
	float M_DoomedKilledAtSeconds = -1.f;
	// Game seconds into Scavenging at which the late harvester was first seen; -1 until then.
	float M_LateHarvesterSeenAtSeconds = -1.f;
	bool bM_LateHarvesterChecked = false;

	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<ATankMaster> M_ScavengingHarvester;
	TWeakObjectPtr<ATankMaster> M_DoomedHarvester;
	TWeakObjectPtr<ATankMaster> M_LateHarvester;
	TWeakObjectPtr<AScavengeableObject> M_FinishedObject;
	TWeakObjectPtr<AScavengeableObject> M_AbandonedObject;
	TWeakObjectPtr<AScavengeableObject> M_BuriedObject;

	void TickWaitingForGameStart();
	void TickWaitingForUnits();
	void TickWaitingForTech();
	void TickScavenging();
	void TickScavenging_ScavengingHarvester();
	void TickScavenging_DoomedHarvester(float SecondsInPhase);
	void TickScavenging_LateHarvester(float SecondsInPhase);
	void TickScavenging_Timeout();

	void EnterPhase(EHarvesterScavengeTestPhase NewPhase);
	double GetRealSecondsInPhase() const;
	float GetGameSecondsInPhase() const;
	bool TryStartGame();
	void KeepGameRunning() const;

	void RequestHarvester(EHarvesterScavengeTestUnit Unit, const FVector& Offset);
	FVector GetGroundLocation(const FVector& Offset) const;
	/**
	 * @brief Spawns a test object with a fixed reward, so the payout is predictable.
	 * @param Offset From the test origin.
	 * @param bAsWreck Spawn the Pz 38(t) wreck instead of the radixite tank crate.
	 * @param MetalReward Base metal reward.
	 * @param ScavengeSeconds Base scavenge time.
	 * @return The object, or null when no class loaded.
	 */
	AScavengeableObject* SpawnScavengeObject(const FVector& Offset, bool bAsWreck, int32 MetalReward,
	                                         float ScavengeSeconds);
	float GetEffectFloat(ETechnology Technology, const FName PropertyName);
	bool ResearchTechnology(ETechnology Technology);
	void ResearchTechsAroundOrderRefusal();
	void CheckOrderRefusedWithoutTech();
	void CheckTechApplied(ATankMaster* Harvester, const FString& Label);
	void CheckBuriedSiteRefused();
	void StartScavengeOrders();
	void PrepareRewardStorage();
	void CheckScavengeDurationUsesSpeed();
	void CheckFinishedObject();
	void CheckAbandonedObject();

	void Check(bool bCondition, const FString& Name, const FString& Detail);
	void Finish();
};
