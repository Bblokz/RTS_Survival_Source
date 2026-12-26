// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/RailDrumStock/RailDrumRack.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RailDrumStockComponent.generated.h"

struct FRTSNetCuePlayArgs;
class ACPPTurretsMaster;
class ATrackedTankMaster;
class UAnimSequence;
class UBehaviour;
class UNiagaraSystem;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UWeaponState;

UENUM()
enum class ERailDrumSwapState : uint8
{
	Idle,
	// The crane takes the next drum out of the rack.
	Fetching,
	// The drum hangs on the crane until a rail gun nearby needs it.
	Waiting,
	Delivering
};

/** @brief One place in the rack: the drum mesh by component tag and the crane clip that takes it out. */
USTRUCT(BlueprintType)
struct FRailDrumPlace
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums")
	FName DrumTag = NAME_None;

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums")
	TObjectPtr<UAnimSequence> FetchAnimation = nullptr;
};

/**
 * @brief Stock of charged drums with a crane (Panzer IV Stromschlepper). One use of the ability takes one drum out and
 * gives one friendly rail gun nearby a full magazine at once. Near its own headquarters the rack fills up again. The
 * button leaves the command card while the rack is empty.
 * @note Blueprint: a UApplyBehaviourAbilityComponent of type RailDrumSwap that applies a child of UBehRailDrumSwap.
 * @note Every weapon that fires rail gun shells counts as a rail gun, so new ones need no entry in a list.
 * @note Clients of a networked match follow the rack and the crane through the plates and deployed parts of the tank;
 * this vehicle can have no row of folding plates beside it.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URailDrumStockComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URailDrumStockComponent();

	/**
	 * @brief Starts one swap; ignored while a swap runs.
	 * @param SwapBehaviour Behaviour to take off the vehicle when the swap is over.
	 */
	void BeginSwap(TSubclassOf<UBehaviour> SwapBehaviour);

	/** @return Drums left in the rack; also right on clients. */
	UFUNCTION(BlueprintPure, Category = "Rail Drums")
	int32 GetDrumsLeft() const { return M_Rack.GetDrumsLeft(); }

	ERailDrumSwapState GetSwapState() const { return M_SwapState; }

	/** @brief Shows the arc of the host's charge on the client. */
	static void NetCopy_ShowCharge(const FRTSNetCuePlayArgs& Args);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// In order of use, at most eight; the first entry is taken first.
	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums")
	TArray<FRailDrumPlace> M_Places;

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums")
	FName M_CraneTag = TEXT("DrumCrane");

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums")
	TObjectPtr<UAnimSequence> M_WaitAnimation = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums")
	TObjectPtr<UAnimSequence> M_DeliverAnimation = nullptr;

	// Into the fetch clip: the drum in the rack is hidden as the one on the crane appears.
	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums", meta = (ClampMin = "0", Units = "Seconds"))
	float M_DrumTakenSeconds = 0.8f;

	// Into the deliver clip: the gun is charged as the drum on the crane disappears.
	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums", meta = (ClampMin = "0", Units = "Seconds"))
	float M_ChargeGivenSeconds = 1.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_ChargeRadius = 1500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums|Refill", meta = (ClampMin = "0", Units = "Centimeters"))
	float M_RefillRadius = 2500.f;

	// Near the headquarters one drum comes back each time.
	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums|Refill", meta = (ClampMin = "0.5", Units = "Seconds"))
	float M_RefillSeconds = 8.f;

	// Arc from the vehicle to the charged gun; optional.
	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums|Effects")
	TObjectPtr<UNiagaraSystem> M_ChargeArc = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "Rail Drums|Effects")
	FName M_ArcEndParameter = TEXT("BeamEnd");

private:
	UPROPERTY()
	TWeakObjectPtr<ATrackedTankMaster> M_Tank;
	bool GetIsValidTank() const;
	/** @return Whether the host's vehicle still lives; no error, because its timers can outlast it by a moment. */
	bool GetCanWork() const;

	// Reported once at BeginPlay when missing; the swap then works without a visible crane.
	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Crane;

	// Same order as M_Places.
	UPROPERTY()
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_Drums;

	UPROPERTY()
	TSubclassOf<UBehaviour> M_SwapBehaviour;

	UPROPERTY()
	TWeakObjectPtr<ACPPTurretsMaster> M_TargetTurret;

	// The button while it is off the card; unset while it is on it.
	TOptional<FUnitAbilityEntry> M_RemovedButton;
	int32 M_RemovedButtonSlot = INDEX_NONE;

	FTimerHandle M_StepTimer;
	FTimerHandle M_RackTimer;
	FTimerHandle M_RefillTimer;
	FRailDrumRack M_Rack;
	ERailDrumSwapState M_SwapState = ERailDrumSwapState::Idle;

	void BeginPlay_FindParts();

	void TakeDrumFromRack();
	void BeginWaiting();
	void SearchTarget();
	void OnActorInReach(AActor& Actor);
	void BeginDelivery(ACPPTurretsMaster& Turret);
	void GiveCharge();
	void EndSwap();
	void TryRefill();

	void SetTimer(FTimerHandle& Timer, void (URailDrumStockComponent::*Step)(), float Seconds, bool bLoops = false);

	bool GetNeedsCharge(ACPPTurretsMaster& Turret) const;

	/** @brief Shows the rack here and tells the clients. */
	void OnRackChanged();
	void ApplyRack() const;
	/** @brief An empty rack takes the button off the card, so nobody spends its cooldown on nothing. */
	void UpdateButton();

	void NetCopy_OnPartsChanged();
	float PlayFetchClip() const;
	void PlayWaitClip();
	float PlayCraneClip(UAnimSequence* Clip, bool bLoops) const;
	FVector GetArcStart() const;
	void ShowArc(const FVector& Start, const FVector& End) const;
};
