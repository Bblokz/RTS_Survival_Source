// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "ShieldRailConstructionComponent.generated.h"

class ABuildingExpansion;
class AShieldRailBase;
struct FShieldRailBuildingPlan;

/** @brief A building of the player that is going up. */
USTRUCT()
struct FShieldRailPlayerSite
{
	GENERATED_BODY()

	TWeakObjectPtr<ABuildingExpansion> Building;
	float BuildSeconds = 0.f;
	float Progress = 0.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnShieldRailBuildingFinished, ABuildingExpansion& /*Building*/);

/**
 * @brief Raises the buildings a player bought for a Shield rail base, any number at a time. A crane car at a site makes it go
 * faster. Added to the base with the player's first purchase; the AI has its own builder.
 */
UCLASS()
class UShieldRailConstructionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailConstructionComponent();

	static UShieldRailConstructionComponent* FindOrAdd(AShieldRailBase& Base);

	/**
	 * @brief Spawns the building of a plan, puts its plate and track in place and starts to build. Pay for it first.
	 * @return Null when the plan is no longer good; then nothing was placed and the caller gives the money back.
	 */
	ABuildingExpansion* StartBuilding(const FShieldRailBuildingPlan& Plan);

	/**
	 * @brief Starts to build what was spawned at its place already.
	 * @param Building Prepared for a construction of its own.
	 * @param BuildSeconds Without a crane at the site.
	 */
	void AddSite(ABuildingExpansion& Building, float BuildSeconds);

	/** @return From 0 to 1; unset for a building that is not going up here. */
	TOptional<float> GetProgress(const AActor& Building) const;

	FOnShieldRailBuildingFinished OnBuildingFinished;

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(Transient)
	TArray<FShieldRailPlayerSite> M_Sites;

	AShieldRailBase* GetBase() const;
	/** @return Whether the site is done, or its building is gone. */
	bool AdvanceSite(FShieldRailPlayerSite& InOutSite, float DeltaTime) const;
};
