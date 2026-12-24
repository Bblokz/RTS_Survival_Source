// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "WeevilReleaseAimAbilityComponent.generated.h"

class ATankMaster;
class AWeevilCrawler;
class UStaticMeshComponent;

/** @brief Settings of the Weevils tank's crawler rack. */
USTRUCT(BlueprintType)
struct FWeevilReleaseSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSubclassOf<AWeevilCrawler> CrawlerClass;

	// Static mesh components that show the carried crawlers; their count is the number of charges.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FName> CarriedCrawlerComponents = {TEXT("WeevilLeft"), TEXT("WeevilRight")};

	// Radio range: the tank drives closer until the aimed spot is within this distance.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="100"))
	float ReleaseRange = 5000.f;

	// The crawler hunts the hostile vehicle or building nearest to the aimed spot within this radius.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0"))
	float AcquireRadius = 500.f;

	// Ground spot behind the tank, in its own space, where a crawler leaves the ramp (Y comes from its bay).
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float RollOffLocalX = -340.f;

	// Seconds to assemble a new crawler; one at a time.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1"))
	float RebuildSeconds = 45.f;

	// Cooldown between two releases while crawlers are left.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0"))
	int32 SecondsBetweenReleases = 3;
};

/**
 * @brief Aim ability that sends a carried crawler bomb (AWeevilCrawler) to the aimed vehicle, bunker or spot. The
 * rack holds one crawler per component in CarriedCrawlerComponents and refills over time. Weapons are not touched.
 * Set the base settings' AimAbilityType to WeevilRelease.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UWeevilReleaseAimAbilityComponent : public UAimAbilityComponent
{
	GENERATED_BODY()

public:
	UWeevilReleaseAimAbilityComponent();

	virtual float GetAimAbilityRadius() const override;
	int32 GetCarriedCrawlers() const;

protected:
	virtual void PostInitProperties() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual bool GetUsesWeaponBehaviour() const override;
	virtual bool GetAbilityMaxRange(float& OutMaxRange) const override;
	virtual void ExecuteAbilityInRange(const FVector& TargetLocation) override;
	virtual void OnAbilityInRangeFinished() override;
	virtual void RequestMoveToLocation(const FVector& MoveToLocation) override;
	virtual void StopMovementForAbility() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Weevils")
	FWeevilReleaseSettings M_ReleaseSettings;

private:
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_TankMaster;

	// One per charge; hidden while its crawler is away.
	UPROPERTY()
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_CarriedMeshes;

	FTimerHandle M_RebuildTimerHandle;

	void BeginPlay_CollectCarriedMeshes();
	UStaticMeshComponent* GetNextCarriedMesh() const;
	bool ReleaseCrawler(UStaticMeshComponent& Bay, const FVector& TargetLocation);
	AActor* FindHostileTargetNear(const FVector& Location, uint8 OwningPlayer) const;
	void StartRebuildIfNeeded();
	void OnCrawlerRebuilt();

	/** @brief Card cooldown after this release: short with crawlers left, else until the next one is ready. */
	void UpdateCardCooldown();

	bool GetIsValidTankMaster() const;
};
