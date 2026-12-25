// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "PlayerAirDropSubsystem.generated.h"

class ATankMaster;
class UGlobalAbility;
class UGlobalAbilitiesManager;

/** Units a mission flies in for the player, and the aircraft that bring them. */
USTRUCT(BlueprintType)
struct FPlayerAirDropPayload
{
	GENERATED_BODY()

	// Landed by the cargo plane ability.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop")
	TArray<ETankSubtype> Vehicles;

	// Optional, index-matched with Vehicles: vehicle i spawns exactly this class (a promised variant, e.g. the Flak
	// Luchs) instead of what its subtype maps to for the player. Missing or empty entries keep the subtype's class.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop")
	TArray<TSoftClassPtr<ATankMaster>> VehicleClassOverrides;

	// Parachuted by the paratrooper ability (or landed by the cargo plane when bParachuteSquads is off).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop")
	TArray<ESquadSubtype> Squads;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop")
	bool bParachuteSquads = true;

	// Any German aircraft drop ability; only its plane and drop behaviour are used, the payload is replaced.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop")
	EGlobalAbility CargoPlaneAbility = EGlobalAbility::GA_GerPzIIIFlak41Drop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop",
		meta = (EditCondition = "bParachuteSquads", EditConditionHides))
	EGlobalAbility ParachuteAbility = EGlobalAbility::GA_GerParatroopers;

	// Above 0 the cargo plane's vehicles and squads (all aircraft, the first one included) are set down at least this
	// far from any building (FBuildingFreeDropSpots), for drops into the player's base. Paratroopers are not moved.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop", meta = (ClampMin = "0.0"))
	float BuildingClearanceRadius = 0.f;

	// In co-op the mission selects the beneficiary independently of the landing point.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Air Drop")
	int32 OwningPlayer = 1;

	bool GetIsEmpty() const { return Vehicles.IsEmpty() && Squads.IsEmpty(); }
};

/**
 * @brief Missions call DeliverPlayerUnitsByAir to fly reinforcements in for the player with copies of the German
 * global drop abilities (no cost, no cooldown, not on the ability panel). Keeps the copies alive until they end.
 */
UCLASS()
class UPlayerAirDropSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Flies the payload in towards the landing point.
	 * @param LandingPoint Where the units land or the paratroopers come down.
	 * @param Payload The units and the abilities that bring them.
	 * @return False when nothing could be launched (empty payload, missing ability template or player manager).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission|Air Drop")
	bool DeliverPlayerUnitsByAir(const FVector& LandingPoint, const FPlayerAirDropPayload& Payload);

	/**
	 * @brief DeliverPlayerUnitsByAir for a mission step that waits on the drop (a field manual once the men are down).
	 * @param LandingPoint Where the units land or the paratroopers come down.
	 * @param Payload The units and the abilities that bring them.
	 * @param OnDelivered Runs once, after every aircraft of this drop has set its units down or ended (shot down
	 * included); not called when this returns false.
	 * @param OnUnitDown Optional; runs for each vehicle and squad that has come down, before OnDelivered.
	 * @return False when nothing could be launched (empty payload, missing ability template or player manager).
	 */
	bool DeliverPlayerUnitsByAirThen(const FVector& LandingPoint, const FPlayerAirDropPayload& Payload,
	                                 TFunction<void()> OnDelivered, TFunction<void(AActor*)> OnUnitDown = nullptr);

	/**
	 * @brief Lands one tank by towed glider with a copy of a glider tank drop ability (its tank class and glider
	 * are the template's), no cost or cooldown. The copy is kept alive here until the tank is out.
	 * @param StopLocation Where the glider's skid ends and the tank drives out.
	 * @param GliderAbility Any UGA_GliderTankDrop ability (GA_GerE50Drop, GA_GerKingTiger105Drop, ...).
	 * @param bUseFixedApproach True: the glider comes in from ApproachFromYaw; false: from the ability's own side.
	 * @param ApproachFromYaw World yaw in degrees of the side the glider comes from, seen from StopLocation
	 * (0 = from +X, 90 = from +Y, 180 = from -X, -90 = from -Y).
	 * @param OwningPlayer Recipient of the tank in co-op.
	 * @return False when the ability is not a glider drop or the player has no global ability manager.
	 */
	bool DeliverPlayerTankByGlider(const FVector& StopLocation, EGlobalAbility GliderAbility, bool bUseFixedApproach,
	                               float ApproachFromYaw, int32 OwningPlayer = 1);

	static UPlayerAirDropSubsystem* Get(const UObject* WorldContextObject);

	// Blueprint access for mission stages (rewards flown in for the player).
	UFUNCTION(BlueprintPure, Category = "Mission|Air Drop", meta = (WorldContext = "WorldContextObject"))
	static UPlayerAirDropSubsystem* GetPlayerAirDropSubsystem(const UObject* WorldContextObject)
	{
		return Get(WorldContextObject);
	}

	/** @brief Keep guest reinforcements alive through landing, including fixed approach gliders.
	 * @param Point Landing or skid end location.
	 * @param Cargo Vehicle payload, null for a glider.
	 * @param GliderAbility Faction glider template when Cargo is null.
	 * @param bFixedApproach Use the scripted glider direction.
	 * @param Yaw Approach heading in degrees.
	 * @return True when the guest manager launched a copy.
	 */
	bool LaunchGuestCounterattackDrop(const FVector& Point, const FPlayerAirDropPayload* Cargo,
		EGlobalAbility GliderAbility, bool bFixedApproach, float Yaw);

	int32 GetRunningAbilityCount() const { return M_RunningAbilities.Num(); }

private:
	/** One DeliverPlayerUnitsByAirThen call that still has aircraft out. */
	struct FPendingAirDropDelivery
	{
		// Kept alive by M_RunningAbilities; removed here as each one ends.
		TArray<TWeakObjectPtr<UGlobalAbility>> AbilitiesInFlight;
		TFunction<void()> OnDelivered;
	};

	TArray<FPendingAirDropDelivery> M_PendingDeliveries;

	// Copies in flight; the transient package does not keep them alive.
	UPROPERTY()
	TArray<TObjectPtr<UGlobalAbility>> M_RunningAbilities;

	/** @return The ability copies that fly the payload in, not started yet; empty when nothing can be launched. */
	TArray<UGlobalAbility*> CreatePayloadAbilities(const FPlayerAirDropPayload& Payload,
	                                               UGlobalAbilitiesManager*& OutManager) const;
	/** Tells the caller about every unit that the ability brings down. */
	static void ReportUnitsOf(UGlobalAbility& Ability, const TFunction<void(AActor*)>& OnUnitDown);
	void LaunchAbilities(const TArray<UGlobalAbility*>& Abilities, UGlobalAbilitiesManager* Manager,
	                     const FVector& LandingPoint, int32 OwningPlayer);
	/** Drops the ended ability from every pending delivery and runs the deliveries that have nothing left out. */
	void RunFinishedDeliveries(const UGlobalAbility* EndedAbility);
	UGlobalAbility* CreateCargoPlaneCopy(const FPlayerAirDropPayload& Payload) const;
	UGlobalAbility* CreateParachuteCopy(const FPlayerAirDropPayload& Payload) const;
	void StartRunningAbility(UGlobalAbility* Ability, UGlobalAbilitiesManager* Manager, int32 OwningPlayer);
	void HandleAbilityEnded(UGlobalAbility* Ability);
};
