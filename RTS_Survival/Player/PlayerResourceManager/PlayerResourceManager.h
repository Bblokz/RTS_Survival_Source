// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GetTargetResourceThread/FGetAsyncResource.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/UnitData/UnitCost.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "PlayerResourceManager.generated.h"

struct FTrainingOption;
class ANomadicVehicle;
class UResourceDropOff;
class ACPPController;
enum class EBuildingExpansionType : uint8;
class UEnergyComp;
enum class ERTSResourceType : uint8;
class URTSGameSettingsHandler;

USTRUCT()
struct FRTSResourceStorage
{
	GENERATED_BODY()

	int32 Amount = 0;
	int32 Storage = 0;
};

USTRUCT()
struct FEnergyStateChangeTracker
{
	GENERATED_BODY()

	bool bIsBaseLowEnergy = false;
	bool bHasPendingEnergyState = false;
	bool bPendingLowEnergyState = false;
	float M_LastEnergyStateChangeSeconds = 0.0f;

	UPROPERTY()
	FTimerHandle EnergyStateChangeTimer;
};


/**
 * This class is responsible for storing and updating the player resources.
 * The MainGameUI uses this to fill out the resource display.
 * @note -------------------------
 * @note On DropOffs:
 * @note This component has an array of the DropOffs registered for the player, just like the GameResourceManager,
 * @note Unlike the GameResourceManager this list is not used for harvester logic but instead to propagate resource
 * changes outside of the harvester system. When we scavenge resources from the map they need to be added to the DropOffs, 
 * that is when we use that list. Also when resources are spent they are removed from the DropOffs
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPlayerResourceManager : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UPlayerResourceManager();
	friend struct FRTSOwnerView;
	friend struct FRTSOwnerLoadout;
	friend struct FRTSOwnerSmoke;
	FORCEINLINE int32 EconomicOwner() const
	{
		return FRTSPlayers::HasMatchRoles() ? MatchEconomicOwner() : RTSPlayers::HumanPlayer;
	}
	int32 MatchEconomicOwner() const;
	FORCEINLINE bool IsPassive() const
	{
		return FRTSPlayers::HasMatchRoles() && IsPassiveInMatch();
	}
	bool IsPassiveInMatch() const;

	/** Returns the list of registered energy components */
	const TArray<TObjectPtr<UEnergyComp>>& GetEnergyComponents() const { return M_EnergyComponents; }


	void CheatAddStorage(ERTSResourceType Resource, int32 Amount);


	/**
	 * @brief Used in missions to add fake cards as bonuses for the player.
	 * @param CustomResourceCardBonuses Resource bonuses to add.
	 */
	void AddCustomResourceBonuses(const TArray<TPair<ERTSResourceType, int32>>& CustomResourceCardBonuses);

	bool GetHasEnoughOfResource(ERTSResourceType Resource, int32 Amount) const;
	bool GetHasEnoughEnergy(int32 Amount) const;
	TMap<ERTSResourceType, int32> GetResourceCostsOfTrainingOption(const FTrainingOption& TrainingOption,
	                                                               bool& bIsValidCosts) const;


	void SetupPlayerHQDropOffReference(const ANomadicVehicle* PlayerHQ);
	// Applies the HQ bonuses waiting for the HQ (profile resource cards, mission bonuses) once, then forgets them.
	void OnPlayerProfileLoaded_SetupHQResourceBonuses();

	/** @return Whether the HQ drop-off is known and already has storage slots, so HQ bonuses can be applied now. */
	bool GetIsHQDropOffReadyForResources() const;

	// Mission start (FMissionStartingResources::bM_FillHQStorage): every HQ storage slot is filled to its capacity.
	void FillHQDropOffToCapacity();

	/**
	 * @return Whether we can pay for this training option.
	 * @note Handles resource insufficient errors with player controller
	 */
	bool GetCanPayForTrainingOption(const FTrainingOption& TrainingOption);

	/** @return Whether the player can pay for the cost, if error_none then the player can pay and otherwise the
	 * resource that is missing has its error is returned. */
	EPlayerError GetCanPayForCost(const TMap<ERTSResourceType, int32>& Cost) const;

	/**
	 * @brief Finds the first resource of the cost the player cannot pay, for messages that say how much more is needed.
	 * @param Cost The full cost to check.
	 * @param OutMissingAmount How much more of the returned resource the player needs; 0 when the cost can be paid.
	 * @return The first resource that is short; Resource_None when the player can pay.
	 */
	ERTSResourceType GetShortfallForCost(const TMap<ERTSResourceType, int32>& Cost, int32& OutMissingAmount) const;

	/**
	 * @return How much of the resource was missing when GetCanPayForCost last failed on it, in this frame only (the
	 * error message right after a failed payment); 0 when it did not fail on that resource this frame.
	 */
	int32 GetMissingAmountOfFailedPayment(const ERTSResourceType ResourceType) const;

	/** @brief Tells the player these resources belong to why they cannot pay; also when that player sits elsewhere. */
	void ShowPaymentError(const EPlayerError Error);
	/** @brief Client: a payment failed on the host; kept for the amount in the message shown right after this. */
	void NetCopy_NoteFailedPayment(const EPlayerError Error, const int32 MissingAmount);

	/** @return The "not enough" error of a short resource; Error_None for Resource_None. */
	static EPlayerError GetPlayerErrorForShortResource(const ERTSResourceType ResourceType);

	/** @return The resource a "not enough" error is about; Resource_None for other errors. */
	static ERTSResourceType GetShortResourceOfPlayerError(const EPlayerError PlayerError);


	/** @return Whether we can pay for the bxp.
	 * @note Handles resource insufficient errors with player controller*/
	bool GetCanPayForBxp(const EBuildingExpansionType BxpType);

	void RefundBxp(const EBuildingExpansionType BxpType);

	/** @return Whether the bxp is payed for.*/
	bool PayForBxp(const EBuildingExpansionType BxpType);

	/**
	 * @brief Checks the resources in storage and adjusts the amount of resources owned by the player.
	 * @param Costs The map cost of the technology or unit.
	 * @return Whether the player successfully paid for the costs.
	 */
	bool PayForCosts(const TMap<ERTSResourceType, int32>& Costs);

	/**
	 * @param Costs The map cost of the technology or unit.
	 * @return Whether all cost resources could be added back to the player's supply.
	 */
	bool RefundCosts(const TMap<ERTSResourceType, int32>& Costs);
	bool RefundCosts(const FUnitCost& UnitCost);

	/**
	 * @brief no resource checking -> instant reduce of resources. 
	 * @param Costs The map cost of the technology or unit.
	 */
	void PayForCostsNoCheck(
		const TMap<ERTSResourceType, int32>& Costs);

	/**
	 * Adds teh amount of provided resources for the player.
	 * @param Resource The resource type to add.
	 * @param Amount The amount to add.
	 * @return Whether the resource could be fully added.
	 * @post The Resource drop offs are updated with the amount that was added.
	 */
	bool AddResource(ERTSResourceType Resource, int32 Amount);

	/** @brief Adds the resource but without updating the DropOff.
	 * @pre Expects the DropOff to have updated its own visuals*/
	void DropOffNoVisualUpdate_AddResource(const ERTSResourceType Resource, const int32 Amount);

	void SubtractResource(ERTSResourceType Resource, int32 Amount);
	void ApplyResourceCards(const TArray<FUnitCost>& ResourceCards);

	/** @return The amount of resources the player owns. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Resources")
	int32 GetResourceAmount(ERTSResourceType Resource) const;

	/** @return The amount of storage capacity the player has for this resource type. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Resources")
	int32 GetResourceStorage(ERTSResourceType Resource) const;

	void InitializeResourcesSettings(URTSGameSettingsHandler* GameUpdate);

	void RegisterEnergyComponent(UEnergyComp* EnergyComponent);
	void DeregisterEnergyComponent(UEnergyComp* EnergyComponent);
	void RegisterDropOff(TWeakObjectPtr<UResourceDropOff> DropOff, const bool bRegister);

	/**
	 * @brief Keeps the player's storage totals equal to the sum of the registered drop offs when one's capacity
	 * changes at runtime (an expansion that adds storage); unregistered drop offs are not counted, so are ignored.
	 * @param DropOff The drop off whose capacity changed.
	 * @param Resource The resource whose capacity changed.
	 * @param StorageDelta Capacity added (positive) or removed (negative).
	 * @param ResourcesLost Stored resources that no longer fit and were taken out of the drop off.
	 */
	void OnDropOffStorageChanged(const TWeakObjectPtr<UResourceDropOff> DropOff, const ERTSResourceType Resource,
	                             const int32 StorageDelta, const int32 ResourcesLost);
	void UpdateEnergySupplyForUpgradedComponent(UEnergyComp* EnergyCompUpgraded, const int32 OldEnergyAmount);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Resources")
	int32 GetPlayerEnergySupply() const { return M_EnergySupply; }

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Resources")
	int32 GetPlayerEnergyDemand() const { return M_EnergyDemand; }

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

private:
	bool bM_CoopStartGranted = false;
	TMap<ERTSResourceType, FRTSResourceStorage> M_PlayerResources;

	// The last failed GetCanPayForCost; the controller's "Not Enough" message reads it in the same frame.
	mutable ERTSResourceType M_LastFailedPaymentResource = ERTSResourceType::Resource_None;
	mutable int32 M_LastFailedPaymentMissingAmount = 0;
	mutable uint64 M_LastFailedPaymentFrame = 0;

	void UpdateEnergySupplyWithComponent(UEnergyComp* EnergyComponent, const bool bRegister);
	void HandleEnergySupplyChanged();
	void QueueBaseEnergyStateChange(const bool bIsLowPower);
	void ProcessPendingBaseEnergyStateChange();
	void ApplyBaseEnergyStateChange(const bool bIsLowPower);
	void NotifyEnergyComponentsBaseEnergyChange(const bool bIsLowPower);
	void PlayBaseEnergyAnnouncerVoiceLine(const bool bIsLowPower);


	UPROPERTY()
	int32 M_EnergySupply;

	UPROPERTY()
	int32 M_EnergyDemand;

	UPROPERTY()
	TArray<TObjectPtr<UEnergyComp>> M_EnergyComponents;


	UPROPERTY()
	FEnergyStateChangeTracker M_EnergyStateChangeTracker;

	UPROPERTY()
	TArray<TWeakObjectPtr<UResourceDropOff>> M_DropOffs;

	// Reference to the drop off component on the player HQ, this is used to store the extra resources gained
	// from player cards.
	UPROPERTY()
	TWeakObjectPtr<UResourceDropOff> M_HQDropOff;

	bool GetIsValidPlayerController();
	bool GetIsValidHQDropOff() const;

	/** @brief  Adds the max capacity of each harvester slot for each resource type that is supported on the DropOff to the
	 * PlayerResources storage. */
	void AddDropOffToPlayerResources(const TWeakObjectPtr<UResourceDropOff> DropOff);

	/**
	 * @brief Removes the max capacity of each harvester slot for each resource type that is supported on the DropOff from the
	 * player resources storage, also removes the resources that were stored in that drop off. 
	 * @param DropOff The drop off to remove.
	 */
	void RemoveDropOffFromPlayerResources(const TWeakObjectPtr<UResourceDropOff> DropOff);

	/** @brief Updates the registered drop offs to take in the amount of added resources.*/
	void UpdateDropOffsWithAddedResource(const ERTSResourceType Resource, const int32 Amount);

	void UpdateDropOffsWithSubtractedResource(const ERTSResourceType Resource, const int32 Amount);
	void NotifyEnergyComponentOfCurrentBaseEnergyState(UEnergyComp* EnergyComponent) const;

	

	UPROPERTY()
	ACPPController* M_PlayerController;


	/** @brief Determine if we can apply the resources instantly as the player profile is already loaded or if we need
	 * to wait for the profile to be fully loaded first.
	 * @post If the Profile was not fully loaded then the bonuses are stored in M_HqResourceBonusesAwaitingHqSpawn
	 * and added after the PlayerController calls OnPlayerProfileLoadComplete.
	 */
	void DetermineHowToApplyHQResourceCards(const TArray<TPair<ERTSResourceType, int32>> HqResourceBonuses);

	// Filled with bonuses from Resource Cards from the player profile and mission bonuses while the HQ is not there yet;
	// emptied once applied so a later profile-load completion cannot apply them twice.
	TArray<TPair<ERTSResourceType, int32>> M_HqResourceBonusesAwaitingHqSpawn;

	/**
	 * @brief Adds resources to HQ DropOff.
	 * @pre Assumes the HQ DropOff is valid.
	 * @post the HQ visuals are changed based on the percentages that are stored.
	 * @post The Player resources are updated with the values added to the HQ DropOff.
	 */
	void AddResourceCardsToHQ(const TArray<TPair<ERTSResourceType, int32>>& ResourceCardBonuses);

	/** @return Whether the resource types stored for the HQ DropOff in the GameState supports the resource type. */
	bool IsResourceTypeToBeStoredInHQ(const ERTSResourceType ResourceType) const;
	/**
	 * @brief Provide a pair of resource type with amount to add to the player resources.
	 * @post the Storage and CurrentAmount in PlayerResources are updated.
	 * @note Does not update any DropOff visuals.
	 * @param ResourceBonusPair The resource type and amount to add.
	 */
	void ApplyCardResourcesInstantly(const TPair<ERTSResourceType, int32>& ResourceBonusPair);

	void ReportInvalidDataError(const FTrainingOption& TrainingOption) const;


	void BeginPlay_InitResourceFullCheckTimerManager();
	FTimerHandle M_ResourceFullCheckTimerManager;
	void OnResourceFullCheck();
	void ResourceFullAnnounce(const ERTSResourceType ResourceType);
	ERTSResourceType M_ResourceFullCheck_ToCheckResource = ERTSResourceType::Resource_Radixite;
};
