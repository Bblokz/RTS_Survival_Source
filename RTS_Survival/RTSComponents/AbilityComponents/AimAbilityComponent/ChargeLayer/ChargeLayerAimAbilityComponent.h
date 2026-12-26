// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "ChargeLayerAimAbilityComponent.generated.h"

class ATrackedTankMaster;
class UAnimSequence;
class USkeletalMeshComponent;

/** What the charge layer shows. The numbers go over the wire: append only. */
UENUM()
enum class EChargeLayerStep : uint8
{
	LoweringArms,
	SettingDown,
	RaisingEmptyArms,
	// Called back before the charge was on the ground.
	RaisingLoadedArms,
	// The charge stands on the ground and counts down.
	ChargePlaced,
	// The vehicle was destroyed with the charge still on its arms.
	ChargeBlewUpOnArms
};

/** @brief Settings of the heavy charge layer: arms, placing, blast and what happens when it dies loaded. */
USTRUCT(BlueprintType)
struct FChargeLayerSettings
{
	GENERATED_BODY()

	// Tag of the skeletal mesh component with arms, ropes and charge.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName GearComponentTag = TEXT("ChargeGear");

	// Bone of the carried charge; hidden while the vehicle has none.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ChargeBone = TEXT("B_Charge");

	// Pose with a charge on the arms, shown again when a new charge is ready.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UAnimSequence> StowedAnim = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UAnimSequence> LowerAnim = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UAnimSequence> SetDownAnim = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UAnimSequence> RaiseEmptyAnim = nullptr;

	// Raises the arms with the charge still on them, after a cancel.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UAnimSequence> RaiseLoadedAnim = nullptr;

	// Where the underside of the charge touches the ground, in the space of the vehicle actor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector PlaceOffset = FVector(293.f, 0.f, 0.f);

	// A wall in front may push the charge back to this distance from the middle of the vehicle, not further.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float LeastPlaceDistance = 235.f;

	// The vehicle stops when the aimed place is this far away from its middle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "100"))
	float PlaceRange = 340.f;

	// How far it backs away afterwards; 0 = it stays.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float BackAwayDistance = 1100.f;

	// Countdown, damage, radius, mesh, effect and sound of the charge on the ground.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGrenadeComponentSettings Blast;

	// Soldiers this near are thrown down; never those of the charge's own side.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float ShockRadius = 1300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float InfantryThrowScale = 1.6f;

	// 203 leaves the giant shell crater; 0 = no crater.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float CraterCalibreMm = 203.f;

	// Share of the damage when the vehicle is destroyed with the charge on its arms; 0 = the charge does not go off.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", ClampMax = "1"))
	float DestroyedWhileLoadedShare = 0.5f;
};

/**
 * @brief Aim ability of the heavy charge layer: drives to the aimed place, turns to it, swings its arms forward, sets
 * the charge down and backs away; the charge counts down and explodes. One charge, refilled by the cooldown.
 * @note The charge is an AGrenadeActor with the rules of the engineers' breach charge: it never hurts its own side. It
 * belongs to nobody once it stands, so it also goes off when the vehicle is gone.
 * @note Clients of a networked match play the arm clips and the charge from cues. Whether a charge hangs on the arms
 * follows the deployed parts of the tank, so a player who joins late sees it right as well.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UChargeLayerAimAbilityComponent : public UAimAbilityComponent
{
	GENERATED_BODY()

public:
	UChargeLayerAimAbilityComponent();

	virtual float GetAimAbilityRadius() const override;

	/** @return True while a charge hangs on the arms. */
	bool GetIsLoaded() const { return bM_IsLoaded; }

	/** @brief Shows a step of the host on the client's copy of the vehicle. */
	static void NetCopy_PlayStep(const struct FRTSNetCuePlayArgs& Args);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual bool GetUsesWeaponBehaviour() const override;
	virtual bool GetAbilityMaxRange(float& OutMaxRange) const override;
	virtual void ExecuteAbilityInRange(const FVector& TargetLocation) override;
	virtual void OnAbilityInRangeFinished() override;
	virtual bool GetStartsCooldownWhenFinished() const override;
	virtual void ClearDerivedTimers() override;
	virtual void RequestMoveToLocation(const FVector& MoveToLocation) override;
	virtual void StopMovementForAbility() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Charge Layer")
	FChargeLayerSettings M_ChargeSettings;

private:
	UPROPERTY()
	TWeakObjectPtr<ATrackedTankMaster> M_Tank;
	bool GetIsValidTank() const;

	// Reported once at BeginPlay when missing; the ability then works without visible arms.
	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Gear;

	bool bM_IsLoaded = true;
	// Whether this use of the ability really put a charge down; only that costs the cooldown.
	bool bM_HasPlacedCharge = false;
	bool bM_AreArmsOut = false;
	bool bM_AreArmsDown = false;
	bool bM_IsTurning = false;
	float M_SecondsTurning = 0.f;
	FVehicleStandStill M_ApproachStandStill;

	FTimerHandle M_StepTimerHandle;
	FTimerHandle M_ApproachTimerHandle;
	FTimerHandle M_ReloadTimerHandle;

	void BeginPlay_FindGear();

	/** @brief The way to the place can be blocked; the vehicle then lays the charge where it stands or gives up. */
	void CheckApproach();
	void CheckFacing();
	void StopTurning();
	void SetIsHullTurnReserved(bool bIsReserved) const;

	void LowerArms();
	void OnArmsLowered();
	void OnChargeOnGround();
	void OnReloaded();
	void StartStepTimer(float Seconds, void (UChargeLayerAimAbilityComponent::*Next)());

	/** @return Where the charge stands on the ground, or unset when something is in the way. */
	TOptional<FVector> FindPlace() const;
	float GetFreeDistanceAhead(const FVector& Start, const FVector& End) const;

	void PlaceCharge(const FVector& Place);
	/**
	 * @brief Spawns a charge that explodes by itself.
	 * @param Location Middle of its underside.
	 * @param FuseSeconds Seconds until it explodes; 0 = at once.
	 * @param DamageShare Multiplier on the damage.
	 * @param ShotId Number the clients know this charge by; 0 when they are told in another way.
	 */
	void SpawnCharge(const FVector& Location, float FuseSeconds, float DamageShare, uint16 ShotId) const;
	FGrenadeComponentSettings MakeBlastSettings(float FuseSeconds, float DamageShare) const;
	int32 GetOwningPlayer() const;

	void BackAway() const;
	void OnVehicleDies();

	/** @brief Changes the carried charge here and tells the clients. */
	void SetIsLoaded(bool bIsLoaded);
	void NetCopy_OnDeployedPartsChanged();
	void ShowCarriedCharge(bool bIsVisible) const;

	/**
	 * @brief Plays the clip of a step on the arms, here and on the clients.
	 * @param Step Which clip.
	 * @param StartShare Part of the clip to skip, 0 to 1.
	 * @return Seconds until the clip ends.
	 */
	float PlayStep(EChargeLayerStep Step, float StartShare = 0.f) const;
	float PlayClip(EChargeLayerStep Step, float StartShare, float LateSeconds) const;
	UAnimSequence* GetClip(EChargeLayerStep Step) const;
	/** @return How far the arms are down, 0 to 1. */
	float GetLoweredShare() const;
	void NoteStep(EChargeLayerStep Step, int32 Amount, const TOptional<FVector>& Point) const;
	void NetCopy_ShowCharge(const struct FRTSNetCuePlayArgs& Args, bool bExplodesNow) const;
};
