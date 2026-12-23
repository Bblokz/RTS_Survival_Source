// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "RollingShieldsComponent.generated.h"

class ARollingShield;
class ATrackedTankMaster;
class UAddOnArmorPanelsComponent;
class UModeAbilityComponent;

/** @brief What the crew is doing with the shields. */
UENUM(BlueprintType)
enum class ERollingShieldsPhase : uint8
{
	Hung,
	PuttingDown,
	Placed,
	TakingUp
};

/** @brief One shield: its place on the ground and the hull panel that shows it hung up. */
USTRUCT(BlueprintType)
struct FRollingShieldSlot
{
	GENERATED_BODY()

	// Relative to the vehicle actor, ground level. From rolling_shields.json.
	UPROPERTY(EditDefaultsOnly, Category="RollingShields")
	FTransform PlacedOffset;

	// Index in the hull mesh's add-on armour panel layout.
	UPROPERTY(EditDefaultsOnly, Category="RollingShields")
	int32 PanelIndex = INDEX_NONE;

	UPROPERTY()
	TWeakObjectPtr<ARollingShield> PlacedShield;

	float Health = 0.f;

	// Off the hull: standing on the ground, or shot down there and not yet written off by taking the shields up.
	bool bIsDown = false;

	bool GetIsStanding() const;
};

/**
 * @brief Add next to a UModeAbilityComponent of type RollingShields and a UAddOnArmorPanelsComponent. Mode on: once the
 * vehicle stands still for M_WorkTime, every shield that still hangs on the hull is put on the ground as cover and its
 * panel (and side armour) goes. The vehicle may then drive away. Mode off: near the shields, the survivors are hung
 * back with the health they have left. The shields do not move by themselves (pushing is a possible later addition).
 * @note SET IN BP on an ATrackedTankMaster: M_Slots (at most four) and M_ShieldClass.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URollingShieldsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URollingShieldsComponent();

	/** @return Shields that are off the hull now; tests read it. */
	int32 GetNumShieldsDown() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category="RollingShields")
	TArray<FRollingShieldSlot> M_Slots;

	UPROPERTY(EditDefaultsOnly, Category="RollingShields")
	TSubclassOf<ARollingShield> M_ShieldClass;

	UPROPERTY(EditDefaultsOnly, Category="RollingShields", meta=(ClampMin="1"))
	float M_ShieldMaxHealth = 250.f;

	// Seconds the vehicle has to stand still before the shields are down, or hung up again.
	UPROPERTY(EditDefaultsOnly, Category="RollingShields", meta=(ClampMin="0.1"))
	float M_WorkTime = 3.f;

	UPROPERTY(EditDefaultsOnly, Category="RollingShields", meta=(ClampMin="1"))
	float M_TakeUpRadius = 1200.f;

	// A place on ground that is this much higher or lower than the vehicle's is left out; the shield stays hung.
	UPROPERTY(EditDefaultsOnly, Category="RollingShields", meta=(ClampMin="1"))
	float M_MaxGroundStep = 60.f;

	UPROPERTY()
	TWeakObjectPtr<ATrackedTankMaster> M_Tank;

	UPROPERTY()
	TWeakObjectPtr<UModeAbilityComponent> M_ModeAbility;

	UPROPERTY()
	TWeakObjectPtr<UAddOnArmorPanelsComponent> M_ArmorPanels;

	ERollingShieldsPhase M_Phase = ERollingShieldsPhase::Hung;
	FVehicleStandStill M_StandStill;
	FTimerHandle M_WorkTimerHandle;

	bool GetIsValidTank() const;
	bool GetIsValidModeAbility() const;
	bool GetIsValidArmorPanels() const;

	bool GetAreSlotsValid() const;

	void OnModeActiveChanged(bool bIsModeActive);
	void StartWork(ERollingShieldsPhase WorkPhase);
	void OnWorkInterval();
	void StopWork();

	void PutDownShields();
	void PutDownShield(FRollingShieldSlot& Slot);
	/** @return False when the ground there is too uneven or something stands on it. */
	bool GetGroundedPlace(const FRollingShieldSlot& Slot, FTransform& OutPlace) const;

	void TakeUpShields();
	bool GetIsNearShields() const;
	/** @brief Tells the clients which shields are off the hull; the vehicle calls SyncPanels back on every side. */
	void ShareShieldsDown() const;
	/** @brief Tells the armour which panels are on the ground now, so they are hidden and give no armour. */
	void SyncPanels();
};
