// Copyright (C) 2020-2023 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "EmbeddedTurretsMaster.generated.h"

class RTS_SURVIVAL_API IEmbeddedTurretInterface;

enum class EEmbeddedAssaultYawLimitSide : uint8
{
	None,
	Minimum,
	Maximum
};

/** For launchers that lie flat on the vehicle and must rise before they fire (the Wespe Rocket Rack). Off by default. */
USTRUCT(BlueprintType)
struct FEmbeddedRiseToFireSettings
{
	GENERATED_BODY()

	// When set the weapons hold their fire until the gun as it is shown has risen to MinPitchToFire.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rise To Fire")
	bool bUseMinPitchToFire = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rise To Fire", meta = (EditCondition = "bUseMinPitchToFire"))
	float MinPitchToFire = 20.f;

	// Speed at which the animation raises the gun. The target pitch jumps; the shown pitch follows at this speed.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rise To Fire",
		meta = (EditCondition = "bUseMinPitchToFire", ClampMin = "1.0"))
	float PitchDegreesPerSecond = 15.f;

	// Seconds without a target after which the gun is lowered to its minimum pitch again.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rise To Fire",
		meta = (EditCondition = "bUseMinPitchToFire", ClampMin = "0.0"))
	float IdleSecondsBeforeLowering = 4.f;
};

/**
 * Child of TurretMaster: used for turrets that are embedded in a owners's mesh.
 * Uses the interface IEmbededTurretInterface to rotate the turret on that mesh.
 *
 * @note ***********************************************************************************************
 * @note Set in associated owner Blueprint (tank/building ...):
 * @note 1) The turret mesh must be set using InitEmbeddedTurret as well as the owner reference.
 * @note 2) in the same Init function you can specify whether the turret is an assault turret and if so
 * you can set the min and max yaw.
 * @note ***********************************************************************************************
 * @note Set in grandchild (derived) Blueprints:
 * @note 1) implement UpdateWeaponVectors (use the mesh of the owner)
 * @note 2) InitChildTurret in referencecasts.
 * TODO all notes.
 */
UCLASS()
class RTS_SURVIVAL_API AEmbeddedTurretsMaster : public ACPPTurretsMaster
{
	GENERATED_BODY()

public:
	AEmbeddedTurretsMaster();

	bool NetCopy_HasPivot() const
	{
		return GetIsValidEmbeddedOwner() && GetIsValidEmbeddedTurretMesh();
	}
	float NetCopy_Yaw() const
	{
		return GetEmbeddedTurretYaw();
	}
	void NetCopy_SetYaw(float Yaw)
	{
		SetEmbeddedTurretYaw(Yaw);
	}

	/**
	 * @brief Inits the turret mesh and the height of the turret relative to the root location of the tank mesh.
	 * @param NewEmbeddedTurretMesh Mesh of the turret.
	 * @param TurretHeight Height of the turret relative to the root location of the tank mesh.
	 * IMPORTANT: this affects the pitch calculation on the turret as it is used to calculate the turret transform.
	 * @param bIsAssaultTurret True if this turret is an assault turret and uses yaw restrictions.
	 * @param MinTurretYaw Minimum yaw of the assault turret.
	 * @param MaxTurretYaw Maximum yaw of the assault turret.
	 * @param NewEmbeddedOwner The owner of the turret.
	 * @param bIsArtillery If this embedded turret is an artillery piece.
	 * @param ArtilleryDistanceUseMaxPitch The distance at which the artillery piece should use the max pitch when aiming,
	 * below this the turret falls back to regular pitch calculations.
	 */
	UFUNCTION(BlueprintCallable, Category = "ReferenceCasts")
	void InitEmbeddedTurret(
		USkeletalMeshComponent* NewEmbeddedTurretMesh,
		const float TurretHeight,
		const bool bIsAssaultTurret,
		const float MinTurretYaw,
		const float MaxTurretYaw,
		TScriptInterface<IEmbeddedTurretInterface> NewEmbeddedOwner,
		const bool bIsArtillery = false, const float
		ArtilleryDistanceUseMaxPitch = 0.0f);

	virtual float GetTurretYawLimit() const override;

	/** @return The way the gun points in the world: its tracked yaw on top of the yaw of its own mesh. */
	float GetEmbeddedTurretWorldYaw() const;
	/**
	 * @brief Reads the yaw the idle gun rests at again from the turret mesh as it is attached now. A turret spawned
	 * as a child actor is initialised before it is attached, and then keeps its world yaw as that resting yaw.
	 */
	void RefreshIdleBaseLocalYaw();
	virtual float GetIdleAnimationYawTarget() const override;

	/** @return The hull's front in the mesh's local yaw space, kept inside the yaw limits of an assault turret. */
	virtual float GetIdleFrontYaw() const override;

	/** @copydoc ACPPTurretsMaster::GetCanTraverseToLocation */
	virtual bool GetCanTraverseToLocation(const FVector& TargetLocation) const override;

	// Set on emplacements that cannot turn (a sector gun pit): with assault turret yaw limits from
	// InitEmbeddedTurret the limits become a fixed arc; targets outside it are never picked and no base turn is asked.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Yaw Limits")
	bool bIsFixedEmplacement = false;

	/**
	 * When true the turret keeps its own yaw (the last angle it sent through SetTurretAngle) instead of reading it
	 * back with GetCurrentTurretAngle. For owners whose GetCurrentTurretAngle does not report the set angle: the
	 * SU-122's returned 0 forever, so its gun never counted as aimed and almost never fired.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Yaw Limits")
	bool bTrackYawOnTurret = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rise To Fire")
	FEmbeddedRiseToFireSettings RiseToFire;

protected:
	virtual bool GetIsElevatedToFire() override;

	virtual bool GetHasFixedTraverseArc() const override;

	virtual void Tick(float DeltaSeconds) override;

	virtual void BeginPlay() override;

	// The gun sits in the owner's hull mesh; a casemate Weapon module stays a Blueprint SetupModule call.
	virtual bool GetHasOwnVehicleModuleMount() const override { return false; }
	
	/** @brief Uses the EmbeddedTurretMesh to obtain the turret transform with yaw in local space!.
	 * @copydoc ACPPTurretsMaster::GetTurretTransform
	 */
	virtual FTransform GetTurretTransform() const override;

	/**
	 * @brief Calculates the local Rotater needed to face the target position, in a basis with respect to the
	 * skeletal mesh of which the turret part.
	 *
	 * @param TargetLocation The location to face in world space.
	 * @param TurretLocation The location of the turret in world space.
	 */
	virtual FRotator GetTargetRotation(const FVector& TargetLocation, const FVector& TurretLocation) const override;

	/** @brief Rotates the embedded turret by setting the target angle for the animation using the interface.
	 * @copydoc ACPPTurretsMaster::RotateTurret
	 */
	virtual void RotateTurret(const float DeltaTime) override;

	/** @brief Overwritten to use the interface rather than the function on blueprint child instance.
	 * @copydoc ACPPTurretsMaster::UpdateTargetPitchCPP
	 */
	virtual void UpdateTargetPitchCPP(float NewPitch) override final;

	/** @brief Set to access the mesh for updating weapon vectors for the weapon sockets.*/
	UPROPERTY(BlueprintReadOnly, Category = "Reference")
	USkeletalMeshComponent* EmbeddedTurretMesh;

	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly, Category = "Reference")
	TScriptInterface<IEmbeddedTurretInterface> EmbeddedOwner;

private:
	// The mesh of the owner on which this turret is placed.
	UPROPERTY()
	UMeshComponent* M_OwnerBaseMesh;

	// The height of the turret relative to the root location of the tank mesh.
	float M_TurretHeight;

	// True if this turret is an assault turret and uses yaw restrictions.
	bool bM_IsAssaultTurret;

	// Maximum yaw for the assault turret.
	float M_MaxYaw;
	// Minimum yaw for the assault turret.
	float M_MinYaw;

	bool bM_IsArtillery;
	float M_ArtilleryDistanceUseMaxPitch;

	// The pitch the animation shows, which trails TargetPitch; only kept with RiseToFire.bUseMinPitchToFire.
	float M_ShownPitch = 0.f;
	double M_ShownPitchTimeSeconds = 0.0;
	float M_SecondsWithoutTarget = 0.f;
	void AdvanceShownPitch();
	void LowerWhenIdle(float DeltaSeconds);

	// Keeps a hull correction from making the gun jump to the opposite stop when the hull crosses its target yaw.
	EEmbeddedAssaultYawLimitSide M_LatchedYawLimitSide = EEmbeddedAssaultYawLimitSide::None;
	TOptional<float> M_LastRequestedHullWorldYaw;

	/**
	 * @brief Calculate the degrees needed to turn the turret to face the target. Uses the interface to turn the turret.
	 * @param CurrentYaw The current yaw of the turret. (In local space)
	 * @param LocalTargetYaw The target yaw of the turret. (In local space)
	 * @param DeltaAngle The angle to turn the turret.
	 * @param DeltaTime The time since the last frame.
	 * @note Embedded Owner is check for validity beforehand.
	 */
	FORCEINLINE void NormalTurretRotation(
		const float& CurrentYaw,
		const float& LocalTargetYaw,
		const float& DeltaAngle,
		const float& DeltaTime);

	/**
	 * @brief Calculates the degrees needed to turn the turret and possibly the hull for the weapons to face the target.
	 * @param CurrentYaw The current yaw of the turret. (In local space)
	 * @param LocalTargetYaw The target yaw of the turret. (In local space)
	 * @param DeltaAngle The angle to turn the turret.
	 * @param DeltaTime The time since the last frame.
	 * @note Embedded Owner is check for validity beforehand.
	 */
	FORCEINLINE void AssaultTurretRotation(
		const float& CurrentYaw,
		const float& LocalTargetYaw,
		const float& DeltaAngle,
		const float& DeltaTime);

	void RequestHullTurnForOutOfBoundsTarget(float LocalTargetYaw);

	/** Sends the yaw to the embedded owner and, with bTrackYawOnTurret, keeps it as the turret's current yaw. */
	void SetEmbeddedTurretYaw(float NewYaw);
	float GetEmbeddedTurretYaw() const;
	float M_TrackedTurretYaw = 0.f;
	void ResetAssaultHullTurnState();

	    // Cached once; local "forward" in tank space for Idle_Base
        float M_EmbeddedBaseLocalYaw = 0.f;
    
        // Whether Idle_Base is currently driving a fixed local yaw
        bool bM_UseLocalIdleBaseTarget_Embedded = false;
    
        /** @brief Derive the embedded turret's base yaw (prefer owner angle; fallback to mesh). */
        float ComputeEmbeddedBaseLocalYaw() const;
    
        /** @brief For Idle_Base: set M_TargetRotator.Yaw to the cached local base yaw (set once). */
        void SetEmbeddedIdleBaseTarget();
    
        /** @brief Clamp to yaw limits if those are used (assault turret / constrained designs). */
        float ClampYawToLimits(const float InYaw) const;

	/** @return The owner's forward as a yaw in the mesh's local space: the front the idle animation stays near. */
	float GetEmbeddedFrontLocalYaw() const;
    
        // Validators (no spammy logging; just return false if absent)
        bool GetIsValidEmbeddedOwner() const
        {
            return EmbeddedOwner.GetObject() != nullptr;
        }
        bool GetIsValidEmbeddedTurretMesh() const
        {
            return IsValid(EmbeddedTurretMesh);
        }
};
