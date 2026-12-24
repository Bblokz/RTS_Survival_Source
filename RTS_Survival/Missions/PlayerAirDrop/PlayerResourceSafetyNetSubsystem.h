// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlayerResourceSafetyNetTypes.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "PlayerResourceSafetyNetSubsystem.generated.h"

class AParachutedResourcePayload;
class ASupplyCratePickup;
class UMissionBase;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnResourceSafetyNetDropSent, const FVector& /*DropCentre*/);

/** @brief Keep a seat's waiting period and outstanding pickups independent of its ally. */
USTRUCT()
struct FPlayerResourceSafetyNetSeat
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TWeakObjectPtr<AParachutedResourcePayload>> FallingCrates;

	UPROPERTY()
	TArray<TWeakObjectPtr<ASupplyCratePickup>> LandedCrates;

	int32 DropCount = 0;
	float LastDropWorldSeconds = -1.f;
	// World time the current shortfall began; negative while the player can afford everything.
	float ShortfallStartWorldSeconds = -1.f;

	/**
	 * @brief A temporary shortage must not trigger assistance.
	 * @param bIsShort Whether this seat lacks any required resource.
	 * @param Now World time in seconds.
	 * @param Duration Required uninterrupted shortage in seconds.
	 * @return True once this seat has waited long enough.
	 */
	bool HasSustainedShortfall(bool bIsShort, float Now, float Duration);
	bool CanDrop(float Now, const FPlayerResourceSafetyNetSettings& Settings) const;
};

/**
 * @brief Runs a mission's resource safety net (UMissionBase::StartPlayerResourceSafetyNet): from the moment the player
 * HQ stands, it compares the player's radixite and metal with the highest price of the required purchases not owned
 * yet and parachutes ASupplyCratePickup crates next to the HQ when the player stays short. Any player unit collects a
 * crate by touching it. Ends when every purchase is owned, the starting mission ends, or StopSafetyNet is called.
 */
UCLASS()
class UPlayerResourceSafetyNetSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UPlayerResourceSafetyNetSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * @brief Starts (or restarts) watching with these settings.
	 * @param Settings What must be bought and how crates are dropped.
	 * @param StartedBy The mission it belongs to; the net ends when that mission is gone.
	 */
	void StartSafetyNet(const FPlayerResourceSafetyNetSettings& Settings, UMissionBase* StartedBy);

	void StopSafetyNet();

	bool GetIsStartedBy(const UMissionBase* Mission) const { return bM_IsWatching && M_StartedBy.Get() == Mission; }

	// Broadcast with the centre of each drop (the mission pings it on the minimap).
	FOnResourceSafetyNetDropSent OnDropSent;

	UFUNCTION(BlueprintPure, Category = "Mission|Resource Safety Net",
		meta = (WorldContext = "WorldContextObject"))
	static UPlayerResourceSafetyNetSubsystem* GetPlayerResourceSafetyNetSubsystem(const UObject* WorldContextObject)
	{
		return Get(WorldContextObject);
	}

	UFUNCTION(BlueprintPure, Category = "Mission|Resource Safety Net")
	bool GetIsWatching() const { return bM_IsWatching; }

	UFUNCTION(BlueprintPure, Category = "Mission|Resource Safety Net")
	int32 GetDropCount() const { return M_Host.DropCount + M_Guest.DropCount; }

	UFUNCTION(BlueprintPure, Category = "Mission|Resource Safety Net")
	FVector GetLastDropLocation() const { return M_LastDropLocation; }

	/** @return Crates still falling or lying uncollected. */
	UFUNCTION(BlueprintPure, Category = "Mission|Resource Safety Net")
	int32 GetOutstandingCrateCount() const;

	/** @return What the player needs now: the highest price per resource of the purchases not owned yet. */
	UFUNCTION(BlueprintCallable, Category = "Mission|Resource Safety Net")
	TMap<ERTSResourceType, int32> GetRequiredResources() const;

protected:
	virtual void Deinitialize() override;

private:
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
	friend class FRTSEconomySafetyNetTest;
#endif
	UPROPERTY(Transient)
	FPlayerResourceSafetyNetSettings M_Settings;

	UPROPERTY()
	TWeakObjectPtr<UMissionBase> M_StartedBy;

	// Falling and landing looks taken from the supply drop ability; the kind and contents are set per drop.
	UPROPERTY()
	FResourceDropSettings M_DropSettings;

	UPROPERTY()
	FPlayerResourceSafetyNetSeat M_Host;

	UPROPERTY()
	FPlayerResourceSafetyNetSeat M_Guest;

	FTimerHandle M_CheckTimer;
	bool bM_IsWatching = false;
	FPlayerResourceSafetyNetSeat& SeatFor(uint8 Player);
	bool CheckPlayerResources(uint8 Player);
	static int32 CountCrates(const FPlayerResourceSafetyNetSeat& Seat);
	TMap<ERTSResourceType, int32> RequiredForPlayer(uint8 Player) const;
	FVector M_LastDropLocation = FVector::ZeroVector;

	// Reported once per start: a purchase without a valid cost leaves nothing to size crates with.
	bool bM_ReportedMissingCosts = false;

	void CheckResources();
	bool GetShouldStop() const;
	bool GetHasUnownedPurchase(uint8 Player) const;
	bool GetIsPlayerHQStanding(uint8 Player) const;
	bool GetIsPurchaseOwned(uint8 Player, const FPlayerResourceSafetyNetPurchase& Purchase) const;
	/**
	 * @brief A purchase by the ally must not end this seat's assistance.
	 * @param Player Seat whose roster matters.
	 * @param Unit Required training option.
	 * @return True when this seat already owns the requested subtype.
	 */
	bool GetIsUnitOwned(uint8 Player, const FTrainingOption& Unit) const;
	/**
	 * @brief Use the same faction prices and expansion discounts as actual training.
	 * @param Player Economic owner.
	 * @param Purchase Unit or expansion still needed.
	 * @return Resource costs, empty if the price is unavailable.
	 */
	TMap<ERTSResourceType, int32> GetPurchaseCost(uint8 Player, const FPlayerResourceSafetyNetPurchase& Purchase) const;
	/**
	 * @brief Size assistance independently for each economy.
	 * @param Player Economic owner.
	 * @param Required What the player needs now.
	 * @return Per resource how much the player lacks; empty when the player can afford everything.
	 */
	TMap<ERTSResourceType, int32> GetShortfall(uint8 Player, const TMap<ERTSResourceType, int32>& Required) const;
	bool CacheDropSettings();
	/**
	 * @brief Size assistance independently for each economy.
	 * @param Player Economic owner.
	 * @param Required What the player needs now.
	 * @return One crate's contents: the top-up to Required plus ExtraFraction, split over CratesPerDrop.
	 */
	TMap<ERTSResourceType, int32> BuildCrateContents(uint8 Player, const TMap<ERTSResourceType, int32>& Required) const;
	/**
	 * @brief Keep the drop anchored to the wallet that needs assistance.
	 * @param Player Economic owner.
	 * @param Required Highest outstanding prices for this seat.
	 */
	void SendDrop(uint8 Player, const TMap<ERTSResourceType, int32>& Required);
	bool SpawnFallingCrate(uint8 Player, UWorld& World, const FVector& GroundLocation);
	void OnCrateLanded(AParachutedResourcePayload* Payload, AActor* SpawnedResource, uint8 Player);
	float GetWorldSeconds() const;
};
