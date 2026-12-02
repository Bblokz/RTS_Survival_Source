// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBehaviour.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "TimerManager.h"

#include "BehaviourWeapon.generated.h"

class UWeaponState;
class AAircraftMaster;
class ASquadController;
class ATankMaster;
class ABuildingExpansion;
class UBombComponent;

USTRUCT(BlueprintType)
struct FBehaviourWeaponMultipliers
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float DamageMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float RangeMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float WeaponCalibreMlt = 0.0f;

    // Base cooldown time between individual shots, measured in seconds.
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float BaseCooldownMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float ReloadSpeedMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float AccuracyMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float MagSizeMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float ArmorPenetrationMlt = 0.0f;

    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float TnTGramsMlt = 0.0f;

    // Range of the Area of Effect (AOE) explosion in centimeters, applicable for AOE-enabled projectiles.
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float ShrapnelRangeMlt = 0.0f;

    // Damage dealt by each projectile in an AOE attack, relevant for AOE-enabled projectiles.
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float ShrapnelDamageMlt = 0.0f;

    // Number of shrapnel particles generated in an AOE attack, applicable for AOE-enabled projectiles.
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float ShrapnelParticlesMlt = 0.0f;

    // Factor used for armor penetration calculations before damage application in AOE attacks.
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float ShrapnelPenMlt = 0.0f;

    // The angle cone of the flame weapon in degrees.
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float FlameAngleMlt = 0.0f;

    // Used by flame and laser weapons for damage per burst (one full iteration).
    UPROPERTY(BlueprintReadWrite, EditAnywhere)
    float DamageTicksMlt = 0.0f;
};


/**
 * @brief Weapon behaviour base that applies changes to mounted weapons once owners are ready.
 * @note Uses async-aware initialisation so weapons that load after BeginPlay still receive behaviour changes.
 */
UCLASS()
class RTS_SURVIVAL_API UBehaviourWeapon : public UVehicleModuleBehaviour
{
        GENERATED_BODY()

public:
        UBehaviourWeapon();
        const FBehaviourWeaponMultipliers& GetBehaviourWeaponMultipliers() const;

        /**
         * @brief The weapon-name filter rule of WeaponNamesToApplyTo.
         * @param WeaponNameFilter Exact EWeaponName entry names; empty means every weapon passes.
         * @param WeaponName The weapon to test.
         * @return True when the filter is empty or holds the weapon's name.
         */
        static bool GetIsWeaponNameInFilter(const TArray<FName>& WeaponNameFilter, const EWeaponName WeaponName);

protected:
        virtual void OnAdded(AActor* BehaviourOwner) override;
        virtual void OnRemoved(AActor* BehaviourOwner) override;
        virtual void OnStack(UBehaviour* StackedBehaviour) override;

	bool GetIsWeaponCalibreLargeEnough(const UWeaponState* ValidWeapon) const;
	bool GetIsWeaponCalibreWithinMaximum(const UWeaponState* ValidWeapon) const;
	bool GetIsWeaponNameAllowed(const UWeaponState* ValidWeapon) const;
        

        /** @brief Determine whether this behaviour should be applied to the provided weapon. */
        virtual bool CheckRequirement(UWeaponState* WeaponState) const;

        /** @brief Apply the behaviour to the target weapon. */
        virtual void ApplyBehaviourToWeapon(UWeaponState* WeaponState);

        /** @brief Remove the behaviour from the target weapon. */
        virtual void RemoveBehaviourFromWeapon(UWeaponState* WeaponState);

	/**
	 * @brief Takes the behaviour off every tracked weapon and applies it again to the owner's current weapons
	 * (module context changes, reinforced soldiers with new weapons).
	 * @param StackCount How many times the behaviour is stacked; each stack is applied once.
	 */
	void RefreshAppliedWeaponEffects(const int32 StackCount = 1);

        /** @brief Hook executed when a new stack is added; override for stack-specific logic. */
        virtual void OnWeaponBehaviourStack(UWeaponState* WeaponState);

        // If set <=0 then the behaviour is applied to all weapons regardless of calibre.
        // Otherwise; only weapons with a calibre equal to or larger than this value will receive the behaviour.
        UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour Rules")
        float MinimalWeaponCalibreToApplyTo = 0.f;

        // If set <=0 then no maximum calibre limit is applied.
        // Otherwise; only weapons with a calibre equal to or smaller than this value will receive the behaviour.
        UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour Rules")
        float MaximumWeaponCalibreToApplyTo = 0.f;

        // If empty the behaviour is applied to all weapons (that pass the calibre rules).
        // Otherwise; only weapons whose EWeaponName entry name is in this list receive the behaviour,
        // e.g. Laser_60MM_PzIIIM so an overcharge buffs only the laser and not the coax.
        UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour Rules",
                meta = (GetOptions = "RTSBlueprintFunctionLibrary.GetWeaponNameOptions"))
        TArray<FName> WeaponNamesToApplyTo;

        UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour Attributes")
        FBehaviourWeaponAttributes BehaviourWeaponAttributes;
        UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Behaviour Attributes")
        FBehaviourWeaponMultipliers BehaviourWeaponMultipliers;

private:
        FBehaviourWeaponAttributes CalculateBehaviourAttributesWithMultipliers(UWeaponState* WeaponState) const;
        void CacheAppliedAttributes(UWeaponState* WeaponState, const FBehaviourWeaponAttributes& AppliedAttributes);
        bool TryGetCachedAttributes(UWeaponState* WeaponState, FBehaviourWeaponAttributes& OutCachedAttributes) const;
        void ClearCachedAttributesForWeapon(UWeaponState* WeaponState);

        void PostBeginPlayLogicInitialized();
        void ApplyBehaviourToMountedWeapons(const TArray<UWeaponState*>& Weapons);
        void RemoveBehaviourFromTrackedWeapons();
        void SetupInitializationForOwner();
        void SetupInitializationForSquadController();
        void RegisterSquadFullyLoadedCallback(ASquadController* SquadController);
        void SchedulePostBeginPlayLogic();
        bool TryGetAircraftWeapons(TArray<UWeaponState*>& OutWeapons) const;
        bool TryGetTankWeapons(TArray<UWeaponState*>& OutWeapons) const;
        bool TryGetSquadWeapons(TArray<UWeaponState*>& OutWeapons) const;
        bool TryGetBxpWeapons(TArray<UWeaponState*>& OutWeapons) const;
        bool TryGetAircraftMaster(AAircraftMaster*& OutAircraftMaster) const;
        bool TryGetTankMaster(ATankMaster*& OutTankMaster) const;
        bool TryGetSquadController(ASquadController*& OutSquadController) const;
        bool TryGetBuildingExpansion(ABuildingExpansion*& OutBuildingExpansion) const;
        void ClearTimers();

        UPROPERTY()
        TArray<TWeakObjectPtr<UWeaponState>> M_AffectedWeapons;

        UPROPERTY()
        TMap<TWeakObjectPtr<UWeaponState>, FBehaviourWeaponAttributes> M_AppliedAttributesPerWeapon;

        FTimerHandle M_PostBeginPlayTimerHandle;
        bool bM_HasInitializedPostBeginPlayLogic = false;
	bool bM_IsActive = false;
};
