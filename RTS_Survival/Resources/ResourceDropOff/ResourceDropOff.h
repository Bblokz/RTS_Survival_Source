// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Resources/HarvesterCargoSlot/HarvesterCargoSlot.h"

#include "ResourceDropOff.generated.h"


class UPlayerResourceManager;
class UGameResourceManager;
class IResourceStorageOwner;
class UMeshComponent;
class UHealthComponent;
class AResourceUnloadStation;


/**
 * @brief Attach to resource-storage actors so harvesters can find safe delivery locations and deposit cargo.
 * Owned by player 1 it holds the human's resources (credited to the player resource manager); owned by any other
 * player its cargo slots are that player's own stockpile and the human is never credited or debited.
 * @note InitResourceDropOff: call in Blueprint to configure the supported resources, building mesh, and drop-off socket.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UResourceDropOff : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UResourceDropOff();

	/**
	 * Attempts to drop off as much of the provided amount of the provided resource type as possible.
	 * @param ResourceType What resource is being dropped off
	 * @param Amount The amount to maximally drop off.
	 * @return The amount left in the harvester after dropping off as much as possible.
	 */
	UFUNCTION(BlueprintCallable, Category = "Resources")
	int32 DropOffResources(ERTSResourceType ResourceType, int32 Amount);

	/**
	 * @brief Credits one crane load the moment it lands in a bin; the pop-up shows over that bin.
	 * @param ResourceType What resource landed.
	 * @param Amount The load's amount.
	 * @param TextLocation Where the "+ amount" pop-up appears (above the bin).
	 * @return The amount that did not fit (stays on the harvester).
	 */
	int32 DropOffResourcesFromCrane(ERTSResourceType ResourceType, int32 Amount, const FVector& TextLocation);

	/** @brief The crane that unloads harvesters here; harvesters without a free bay wait in its queue. */
	void SetUnloadStation(AResourceUnloadStation* Station);
	AResourceUnloadStation* GetUnloadStation() const;

	/**
	 * @brief Whether harvesters may bring this cargo here. A crane drop-off refuses cargo its crane has no bin for
	 * (the refinery takes only radixite, the metal depot only metal); player storage is not affected.
	 */
	bool GetAcceptsHarvesterCargo(ERTSResourceType Resource) const;

	/**
	 * @return The drop-off capacity without the resources harvesters may not bring here (GetAcceptsHarvesterCargo), for
	 * the harvesters' closest drop-off search: a refusing drop-off never takes one of its few result slots.
	 */
	TMap<ERTSResourceType, FHarvesterCargoSlot> GetHarvesterCargoCapacity() const;

	/**
	 * @brief Sets how fast this building's unload station runs (Fast Unload field kit); kept here, not on the station,
	 * because the station is spawned only once the truck deploys and again after every redeploy.
	 * @param NewMultiplier 1 = normal; a set value, so applying the kit twice does not stack.
	 */
	void SetUnloadSpeedMultiplier(float NewMultiplier);
	float GetUnloadSpeedMultiplier() const { return M_UnloadSpeedMultiplier; }

	/** @brief Provide the type and amount of the resource to add, this will add the amount to the
	 * currently stored resources.
	 * @post Updates visual of resources stored.
	 * @note Note Not used for harvesting but from resources added from elsewhere.
	 */
	void AddResourcesNotHarvested(ERTSResourceType ResourceType, int32 Amount);

	/**
	 * @brief Adds the capacity for the provided resource type and optionally also adds the amount.
	 * @param ResourceType The type of resource to add capacity for.
	 * @param Amount The amount of extra capacity / resource amount stored.
	 * @param bAlsoAddAmount if true add the capacity and the amount. if false only upgrade the capacity.
	 * @note bAlsoAddAmount is set to true for the card system; as cards provide both resources to start with as well as
	 * their capacity.
	 * @post The visuals of the resources stored are updated.
	 */
	void UpgradeDropOffCapacity(const ERTSResourceType ResourceType, const int32 Amount,
	                            const bool bAlsoAddAmount = false);

	/**
	 * @brief A built expansion adds storage to its building; the player's storage total follows the drop off.
	 * @param ResourceType The resource whose capacity grows.
	 * @param ExtraCapacity How much capacity the expansion adds.
	 */
	void AddExpansionStorage(const ERTSResourceType ResourceType, const int32 ExtraCapacity);

	/**
	 * @brief Takes an expansion's storage away again when it packs up or dies; what no longer fits is lost.
	 * @param ResourceType The resource whose capacity shrinks.
	 * @param ExtraCapacity The capacity the expansion added before.
	 */
	void RemoveExpansionStorage(const ERTSResourceType ResourceType, const int32 ExtraCapacity);

	/**
	 * @brief Remove the provided amount of the provided resource type from the drop off.
	 * @post Updates visuals of resources stored.
	 * @param ResourceType The type of resource to remove.
	 * @param Amount How much to remove.
	 */
	void RemoveResources(ERTSResourceType ResourceType, int32 Amount);

	/** @return The drop off location. NOT THREAD SAFE! */
	virtual FVector GetDropOffLocationNotThreadSafe() const;

	/** @return The socket on the owner's building mesh that harvesters unload at (without an unload crane). */
	FName GetDropOffSocketName() const { return M_DropOffSocketName; }

	/**
	 * @brief Provides a navmesh location outside the building when its normal drop-off point cannot be reached.
	 * @param HarvesterLocation The location used to choose the building side facing the requesting harvester.
	 * @param OutBackupLocation Receives the projected backup location when one can be found.
	 * @return Whether a backup location was successfully projected to the navmesh.
	 */
	bool GetProjectedBackupDropOffLocation(
		const FVector& HarvesterLocation,
		FVector& OutBackupLocation) const;

	/** @return Whether the drop off has capcity left for the specified amount. */
	bool GetHasCapacityForDropOff(ERTSResourceType ResourceType, int32 Amount) const;

	/** @return Get the amount of capacity that is left for the provided resource.
	 * @param ResourceType The type of resource to get the capacity for.*/
	int32 GetDropOffCapacity(ERTSResourceType ResourceType) const;

	/** Missing and zero-sized slots do not support this resource, even when remaining capacity is zero. */
	bool GetIsStorageFullForResource(const ERTSResourceType ResourceType) const
	{
		const FHarvesterCargoSlot* Storage = M_ResourceDropOffCapacity.Find(ResourceType);
		return Storage != nullptr && Storage->MaxCapacity > 0 && Storage->IsFull();
	}

	/** @return Get the amount of resource that is stored in the drop off. */
	int32 GetDropOffAmountStored(ERTSResourceType ResourceType) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Resources")
	TMap<ERTSResourceType, FHarvesterCargoSlot> GetResourceDropOffCapacity() const;

	/** @return The array of resources types that are in the capacity of this drop off.
	 * @note does NOT check if the capacity is full or not. 
	 */
	TArray<ERTSResourceType> GetResourcesSupported() const;
	bool KeepsOrderedDeliveryDestination() const { return not UsesEconomyStorage(); }
	inline bool GetIsDropOffActive() const { return bIsDropOffActive; }

	/**
	 * @return Whether what lies here is the player's to spend. False for a store that harvesters deliver to but that still
	 * has to reach the base; its amounts then stay out of the player's totals.
	 */
	virtual bool GetHoldsPlayerResources() const { return true; }

	/** @brief Client: shows the piles again, as the building's meshes are only there once it has opened. */
	void NetCopy_RefreshPiles();

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetIsDropOffActive(const bool IsActive);

	/** @return The owning player of the owner's RTS component (1 = the human, assumed when there is none). */
	int8 GetOwningPlayer() const;

	/** @return Whether deliveries here count for the human player (owner 1). */
	bool GetIsOwnedByHumanPlayer() const;

	/**
	 * @brief The owner is sold: takes this drop-off's capacity and what it holds out of the player's storage now,
	 * while the owner still reports its player (the BeginDestroy deregistration runs too late to do that).
	 */
	void DeregisterForOwnerSale();

	/** @brief Test hook: InitResourceDropOff for a drop-off added to an actor at runtime. */
	void MapTest_InitResourceDropOff(
		const TMap<ERTSResourceType, int32>& MaxDropOffPerResource,
		UMeshComponent* OwnerMeshComponent,
		FName DropOffSocketName);

protected:
    // Command-only delivery sites remain outside the economy's automatic search and storage totals.
    virtual bool UsesEconomyStorage() const { return true; }
	virtual void BeginPlay() override;

	virtual void BeginDestroy() override;

public:
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void InitResourceDropOff(
		TMap<ERTSResourceType, int32> MaxDropOffPerResource,
		UMeshComponent* OwnerMeshComponent,
		FName DropOffSocketName, const float DropOffTextZOffset = 100);

protected:

private:
	friend struct FRTSOwnerView;
	friend struct FRTSNetStock;
	bool bIsDropOffActive;
	TMap<ERTSResourceType, FHarvesterCargoSlot> M_ResourceDropOffCapacity;

	void RegisterWithGameResourceManager();
	void DeRegisterFromGameResourceManager();
	void DebugDroppingOff(const ERTSResourceType ResourceType, const int32 Amount);

	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> M_OwnerMeshComponent;

	FName M_DropOffSocketName;

	TWeakInterfacePtr<IResourceStorageOwner> M_ResourceStorageOwner;

	// The human's resource manager; only used while this drop-off is owned by player 1.
	UPROPERTY()
	TObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;

	/**
	 * @return The human's resource manager when this drop-off is owned by player 1 (repairing the reference once),
	 * null without an error for any other owner.
	 */
	UPlayerResourceManager* GetHumanPlayerResourceManager();

	// Set at init when the owner does not implement IResourceStorageOwner on purpose (an AI building such as the Soviet
	// refinery, or a component named ResourceDropOff); storage visuals are then skipped without an error.
	bool bM_HasNoStorageVisualsOwner = false;

	/** @brief Moves the registration in the game resource manager along when the owner's RTS component changes player. */
	void OnOwnerOwningPlayerChanged(uint8 OldOwningPlayer, uint8 NewOwningPlayer);
	void BindToOwnerOwningPlayerChanges();
	UGameResourceManager* GetGameResourceManager() const;

	float M_DropOffTextZOffset = 100;

	/**
	 * @brief Provide the resource type for which the DropOff needs to update its visuals.
	 * @param ResourceTypeChanged The type of resource for which the capacity or amount or both was changed
	 */
	void UpdateDropOffVisuals(const ERTSResourceType ResourceTypeChanged);

	/**
	 * @brief Keeps "Drop-Off Capacity Full!" under the owner's health bar in step with the storage. Call it after
	 * anything that changes the stored amounts, what harvesters may bring, whether deliveries are open, or the owner.
	 */
	void RefreshDropOffFullText();
	void ApplyDropOffFullText(UHealthComponent& OwnerHealthComponent) const;
	/** @return Whether an open drop-off has no room left for a resource harvesters bring here, on a storage the player sees. */
	bool GetShouldShowDropOffFullText() const;
	bool GetIsFullForHarvestedResource() const;
	/** @return True for the local player's drop-offs and those of allied human players; never for enemies or AI. */
	bool GetIsStorageShownToLocalPlayer() const;

	// Last state handed to the health bar, so the shared forced-visible flag is only written when it changes.
	bool bM_IsDropOffFullTextShown = false;

	void CreateTextOfDropOff(const ERTSResourceType ResourceType, const int32 Amount) const;
	void CreateTextOfDropOffAt(const ERTSResourceType ResourceType, const int32 Amount, const FVector& Location) const;

	/** @return The amount left after adding to the capacity and the player's totals; updates the stored visuals. */
	virtual int32 AddDroppedOffResources(ERTSResourceType ResourceType, int32 Amount);

	UPROPERTY()
	TWeakObjectPtr<AResourceUnloadStation> M_UnloadStation;

	// Scales the unload station's clock; the station reads it every tick.
	float M_UnloadSpeedMultiplier = 1.f;

	bool GetIsValidPlayerResourceManager() const;
	bool GetIsValidOwnerMeshComponent() const;

	/**
	 * @brief Uses current mesh bounds and the approached building side so runtime mesh changes remain respected.
	 * @param Owner The actor whose local X/Y axes define the building's front, back, left, and right sides.
	 * @param DirectionToHarvester Normalized horizontal world direction from the owner to the harvester.
	 * @return World distance along DirectionToHarvester required to pass the selected X or Y mesh face.
	 */
	float GetOwnerMeshDistanceTowardsHarvester(
		const AActor& Owner,
		const FVector& DirectionToHarvester) const;
};
