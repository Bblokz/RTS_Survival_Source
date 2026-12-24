// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Resources/HarvesterPosition/HarvestLocation.h"
#include "RTS_Survival/Resources/ResourceStorageOwner/ResourceStorageOwner.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "ResourceComponent.generated.h"


class UHarvester;
class UNavigationSystemV1;
class ANavigationData;
enum class ERTSResourceType : uint8;

/**
 * Field amount bonus: radixite x3, then small crystals keep 70% (round up). Metal stays x2.
 * Applied once by ACPPResourceMaster::BeginPlay after the Blueprint's own
 * BeginPlay (some, like Resource_MetalTower, set the amount from a data table there), so every map Blueprint gets it
 * without data edits. Amounts set from code after BeginPlay (air-dropped deposits, dumped harvester cargo) stay exact.
 */
namespace ResourceFieldAmount
{
	constexpr int32 RadixiteMultiplier = 3;
	constexpr int32 MetalMultiplier = 2;
}

UENUM(BlueprintType)
enum class EGatherType : uint8
{
	Gather_None,
	Gaher_Instant,
	Gather_Harvest
};

/** Broadcast whenever the amount left changes from code (harvest, field bonus, exact amount). */
DECLARE_MULTICAST_DELEGATE(FOnResourceAmountChanged);

// A wrapper for the amount to harvest on a resource and why type of resource it is.
// Expects the owner of this component to implement the IResourceStorageOwner Interface.
/** @brief Attach to a harvestable field to track the supply shared by its harvesters. */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UResourceComponent : public UActorComponent
{
	GENERATED_BODY()
	friend class RTS_SURVIVAL_API ACPPResourceMaster;

public:
	// Sets default values for this component's properties
	UResourceComponent();

	/**
	 * @brief Sets the provided location as occupied by a harvester if bIsOccupied is true, this means that
	 * when the harvester will look for a valid harvesting location this location will block new harvester as it is in use.
	 *
	 * @brief When bIsOccupied is false the location is freed up for other harvesters to use.
	 * @param HarvestingPosition The location the harvester is planning to harvest from.
	 * @param bIsOccupied Whether the harvester is still using the location.
	 * @param RequestingHarvester The harvester reserving or releasing the location.
	 */
	void RegisterOccupiedLocation(
		const FHarvestLocation& HarvestingPosition,
		const bool bIsOccupied,
		UHarvester* RequestingHarvester);

	UFUNCTION(BlueprintCallable, notblueprintable)
	inline bool StillContainsResources() const { return TotalAmount > 0; }

	int32 GetTotalAmount() const { return TotalAmount; }

	/** @return The amount at full, after the field bonus; 100% for the depletion visuals. */
	int32 GetOriginalTotalAmount() const { return M_OriginalTotalAmount; }

	/** @return Share of the full amount still in the resource, 0..1 (1 when the full amount is unknown). */
	float GetFractionLeft() const;

	// Fires after every change of the amount made by code; the depletion visuals follow it.
	FOnResourceAmountChanged OnAmountChanged;

	/**
	 * @brief Gives a resource spawned from code (a harvester's dumped cargo) exactly this amount, which counts as full.
	 * Call after the owner's BeginPlay, which applies the field bonus (ResourceFieldAmount) to the Blueprint's amount.
	 * @param NewAmount The amount the resource holds now.
	 */
	void SetExactAmount(const int32 NewAmount);

	/**
	 * @brief Multiplies the amount by the field bonus of its type (ResourceFieldAmount); only the first call counts.
	 * The owner calls it at the end of its BeginPlay, once the Blueprint set its final amount.
	 */
	void ApplyFieldAmountBonus();

#if RTS_WITH_MAP_TESTS
	int32 GetAmountBeforeFieldBonus() const { return M_AmountBeforeFieldBonus; }
#endif

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	inline ERTSResourceType GetResourceType() const { return ResourceType; }

	/**
	 * @brief One harvest operation (one saw cut): takes AmountPerHarvest x YieldMultiplier, capped by what is left
	 * in the resource and by the harvester's free cargo space.
	 * @param MaxAmountHarvesterCapacity The harvester's free cargo space for this resource.
	 * @param YieldMultiplier Harvester bonus on top of AmountPerHarvest (UHarvester passes HarvesterYield values).
	 * @return The amount of resources harvested.
	 */
	int32 HarvestResource(const int32 MaxAmountHarvesterCapacity, const int32 YieldMultiplier = 1);

	/**
	 * @brief Gets all currently vacant harvest directions and computes harvest locations for them based on
	 * resource postion + radius * direction where radius + ResourceInnerRadius + HarvesterRadius.
	 * @param HarvesterLocation The location of the harvester.
	 * @param RequestingHarvester The harvester requesting a location, so its own reservation can be reused.
	 * @param HarvesterRadius The radius of the harvester.
	 * @param OutHarvestLocation The location to harvest from.
	 *
	 * @return True if a vacant position was found that could be Projected to the navmesh. False otherwise.
	 */
	bool GetHarvestLocationClosestTo(const FVector& HarvesterLocation,
	                                 UHarvester* RequestingHarvester,
	                                 const float HarvesterRadius,
	                                 FHarvestLocation&
	                                 OutHarvestLocation);


	/** @return If any harvester sockets are available; return the first one's location.
	 * Otherwise project the resource location to the navmesh and return the projected vector.
	 */
	FVector GetResourceLocationNotThreadSafe();

	bool IsResourceFullyOccupiedByHarvesters() const;

	inline int32 GetMaxHarvesters() const { return M_MaxHarvesters; }
	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	int32 GetCurrentHarvesters() const;

protected:
	/**
	 * @brief Setup the mesh and sockets used for harvesters to navigate to.
	 * @param MaxHarvesters The maximum amount of harvesters allowed on this resource.
	 * @param ResourceInnerRadius The inner radius of the resource, used to generate harvest locations. 
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Constructor")
	void InitResourceComponent(
		const int32 MaxHarvesters, const float ResourceInnerRadius = 200);

	// The type of resource this object represents, needs to be set before begin play
	// so the registration with the gamestate can be done correctly.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	ERTSResourceType ResourceType;

	// Called when the game starts
	virtual void BeginPlay() override;

	// How much one harvesting operation can maximally yield from this resource.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	int32 AmountPerHarvest;

	// How many resources there are left.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	int32 TotalAmount;

	// Defines how the resource is havested.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	EGatherType GatherType;

private:
	FTimerHandle M_NetAmountTimer;
	double M_NetNextAmount = 0;
	void NetNoteAmount();

public:
	/** @brief Client: the amount left, as shown when the mouse is on the resource. */
	void NetCopy_SetFractionLeft(float Fraction);
	void NetCopy_SetAmount(const int32 Amount) { TotalAmount = Amount; }

private:

	// Saves this resource in UGameResourceManager.
	void RegisterWithGameResourceManager();
	void RegisterWithMapObjectFilters();



	UPROPERTY()
	TScriptInterface<IResourceStorageOwner> M_ResourceOwner = nullptr;

	/**
	 * @param ONLY CALL AT BEGINPLAY
	 * @param FallBackLocation The location to use if the owner is not valid.  
	 * @return The location of the owner projected to the navigation mesh.
	 */
	FVector GetOwnerLocation(const FVector& FallBackLocation) const;

	// How much of the resource was originally stored.
	int32 M_OriginalTotalAmount;

#if RTS_WITH_MAP_TESTS
	// Construction rolls a different capacity for each field, so tests need the actual roll.
	int32 M_AmountBeforeFieldBonus = 0;
#endif

	// The field bonus was applied, or an exact amount was set from code: the amount is final.
	bool bM_HasFieldAmountBonus = false;

	/**
	 * @brief Determines the closest socket and its location and returns the array of sockets
	 * ordered from closest to furthest from the provided harvester location.
	 * @param OutHarvesterPosition A TMap of socket name -> projected location.
	 * @return The array of sockets sorted by distance to the harvester position.
	 */
	bool GetHarvesterPositionProjected(
		FHarvestLocation& OutHarvesterPosition, const ANavigationData* HarvesterNavData = nullptr) const;

	/** @return The navmesh of the harvester's nav agent; null (default navmesh) without a harvester pawn. */
	const ANavigationData* GetHarvesterNavData(const UHarvester* RequestingHarvester) const;


	void DebugPercentage(const int32 PercentageLeft);

	// Maximum of harvester allowed on the resource.
	int32 M_MaxHarvesters;

	float M_ResourceInnerRadius = 200.f;

	UPROPERTY()
	FVector M_CachedOwnerLocation;

	UPROPERTY()
	UNavigationSystemV1* M_NavigationSystem = nullptr;

	// Keeps track of which directions are occupied by harvesters.
	TMap<EHarvestLocationDirection, bool> M_IsHarvestLocationDirectionTaken;

	// Tracks the harvester that reserved each direction so stale or mismatched releases cannot block resources.
	UPROPERTY()
	TMap<EHarvestLocationDirection, TWeakObjectPtr<UHarvester>> M_HarvestLocationOccupants;
	// Keeps track of the direction vectors for each direction that is allowed on this resource for
	// generating harvesting positions.
	TMap<EHarvestLocationDirection, FVector> M_DirectionVectors;
	void InitializeHarvesterPositionsAsVacant(const int32 MaxHarvesters);
	void InitializeDirectionVectors();

	/** @return All the directions possible on this resource that are marked as vacant. */
	TArray<EHarvestLocationDirection> GetVacantDirections(const UHarvester* RequestingHarvester) const;

	TArray<FHarvestLocation> GenerateHarvestLocations(const float HarvesterRadius,
	                                                  const TArray<EHarvestLocationDirection>& PositionDirections,
	                                                  const FVector& HarvesterLocation);

	void DebugGeneratedLocations(const TArray<FHarvestLocation>& GeneratedLocations);
};
