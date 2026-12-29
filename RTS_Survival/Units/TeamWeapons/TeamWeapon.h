// Copyright (C) 2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Events/RTSNetDeathLook.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/UnitData/ArmorAndResistanceData.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbeddedTurretsMaster.h"
#include "RTS_Survival/Navigation/RTSNavAI/IRTSNavAI.h"
#include "RTS_Survival/GameUI/Healthbar/HealthBarSettings/HealthBarVisibilitySettings.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbededTurretInterface.h"
#include "CrewFormation/TeamWeaponCrewFormation.h"
#include "TowSway/TeamWeaponTowSway.h"
#include "TeamWeapon.generated.h"

class UTeamWeaponAnimationInstance;
enum class ETeamWeaponMontage : uint8;
class UHealthComponent;
class URTSComponent;
class UTeamWeaponMover;
class ATeamWeaponController;
class UTeamWeaponDigInComponent;
class UTowedCarriageComponent;
class UDecalComponent;
class UMaterialInterface;
class UCrewPosition;
enum class ECrewPositionType : uint8;
class UAnimMeshFeedbackComponent;
class URTSOptimizer;
class UAnimMontage;
struct FDestroySpawnActorsParameters;
enum class ESquadSubtype : uint8;

DECLARE_MULTICAST_DELEGATE(FOnTeamWeaponUnitDies);

UENUM(BlueprintType)
enum class ETeamWeaponMovementType : uint8
{
	CrewFollowsWeapon,
	PushedWeaponLeads
};

USTRUCT(BlueprintType)
struct FTeamWeaponYawArcSettings
{
	GENERATED_BODY()

	// Minimum yaw (degrees) relative to the weapon's forward direction.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon")
	float M_MinYaw = -20.f;

	// Maximum yaw (degrees) relative to the weapon's forward direction. If 0, the weapon can rotate full 360.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon")
	float M_MaxYaw = 20.f;
};


USTRUCT(BlueprintType)
struct FTeamWeaponPitchSettings
{
	GENERATED_BODY()

	// Minimum yaw (degrees) relative to the weapon's forward direction.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon")
	float M_MinPitch = -10.f;

	// Maximum yaw (degrees) relative to the weapon's forward direction. If 0, the weapon can rotate full 360.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon")
	float M_MaxPitch = 15.f;
};

USTRUCT(BlueprintType)
struct FTeamWeaponEmbeddedSettings
{
	GENERATED_BODY()

	// how high the weapon of the turret is from the ground.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|EmbeddedTurret")
	float TurretHeight = 50.f;

	// used for pitch calculations.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|EmbeddedTurret")
	bool bIsArtillery = false;
	// used for pitch calculations.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|EmbeddedTurret")
	float ArtilleryDistanceUseMaxPitch = 500;
};


USTRUCT(BlueprintType)
struct FTeamWeaponConfig
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	FTeamWeaponYawArcSettings M_YawArc;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	FTeamWeaponPitchSettings M_PitchSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|EmbeddedTurret")
	FTeamWeaponEmbeddedSettings M_EmbeddedSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	FResistanceAndDamageReductionData M_ResistanceData;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	float TeamWeaponHp = 200.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	float M_DeploymentTime = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	int32 M_OperatorCount = 0;

	// Rotation speed used for when packed and rotating towards a certain position.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	float M_TurnSpeedYaw = 20.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Movement")
	ETeamWeaponMovementType M_MovementType = ETeamWeaponMovementType::CrewFollowsWeapon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Movement", meta = (ClampMin = "0.0"))
	float M_PushedMoveSpeedCmPerSec = 250.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Movement", meta = (ClampMin = "0.0"))
	float M_PathAcceptanceRadiusCm = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Movement", meta = (ClampMin = "0.0"))
	float M_GroundTraceStartHeightCm = 120.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Movement", meta = (ClampMin = "0.0"))
	float M_GroundTraceLengthCm = 400.f;

	// Extra forward distance guards may use while the team weapon repositions to engage a target.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Movement", meta = (ClampMin = "0.0"))
	float M_GuardEngageFlowDistanceCm = 150.f;

	// Used for rotating the weapon within the limits of the turret yaw settings as implemented in the embedded turret base.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon")
	float WeaponYawRotationSpeed = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Text")
	FString M_DeployingAnimatedText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Text")
	FString M_PackingAnimatedText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TeamWeapon|Text")
	FRTSVerticalAnimTextSettings M_AnimatedTextSettings;
};

/** How a team weapon sits on the terrain while deployed or pushed. */
USTRUCT(BlueprintType)
struct FTeamWeaponGroundConformSettings
{
	GENERATED_BODY()

	// Tilts the weapon to the slope under its footprint; off keeps it level and only puts it on the ground.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Ground")
	bool bAlignToSlope = true;

	// Half length of the footprint sampled for the slope; 0 derives it from the mesh bounds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Ground", meta = (ClampMin = "0.0"))
	float FootprintHalfLengthCm = 0.f;

	// Half width of the footprint sampled for the slope; 0 derives it from the mesh bounds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Ground", meta = (ClampMin = "0.0"))
	float FootprintHalfWidthCm = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Ground", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float MaxTiltDegrees = 20.f;

	// How fast the tilt follows the ground while the weapon is pushed; higher is stiffer.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Ground", meta = (ClampMin = "0.1"))
	float TiltFollowSpeed = 8.f;
};

/**
 * A gun without wheels that its operators lift and walk with (for example the Bofors). Only used with the
 * PushedWeaponLeads movement type: the path following, crew formation and wait-for-crew logic stay the same; the gun
 * is lifted before it moves, the operators hold it at their carrier posts and it is set down again when it stops.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCarrySettings
{
	GENERATED_BODY()

	// The operators lift and carry the gun instead of pushing it; needs M_MovementType PushedWeaponLeads.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry")
	bool bCarriedByCrew = false;

	// How far the gun is lifted off the ground while it is carried.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry", meta = (ClampMin = "0.0"))
	float LiftHeightCm = 35.f;

	// How fast the gun is lifted and set down; the gun only moves at full speed once it is fully lifted.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry", meta = (ClampMin = "1.0"))
	float LiftSpeedCmPerSec = 60.f;

	// Where each carrier holds the gun, in the gun's heading space. Posts go to the operators first, then to the
	// guards; soldiers past the end of the list walk on their crew position or behind the gun as usual.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry")
	TArray<FVector> CarrierPosts;

	// Full-body in-place walk loop the carriers play (FullBody slot, first section loops); null keeps the regular walk.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry")
	TObjectPtr<UAnimMontage> CarryWalkMontage = nullptr;

	// Ground speed at which the carry walk loop plays at rate 1 without the feet sliding.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry", meta = (ClampMin = "1.0"))
	float CarryWalkNaturalSpeed = 120.f;
};

USTRUCT(BlueprintType)
struct FTeamWeaponAbandonedHealthBarState
{
	GENERATED_BODY()

	FTeamWeaponAbandonedHealthBarState()
	{
		M_AbandonedHealthBarCustomization.bUseGreenRedGradient = false;
		M_AbandonedHealthBarCustomization.bUseEnemyColorIfEnemy = false;
		M_AbandonedHealthBarCustomization.OverWriteGradientColor = FLinearColor::White;
	}

	// Applied while the team weapon is abandoned so the state is visually distinct from crewed weapons.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|HealthBar")
	FHealthBarCustomization M_AbandonedHealthBarCustomization;

	UPROPERTY(Transient)
	FHealthBarCustomization M_CachedCrewedHealthBarCustomization;

	UPROPERTY(Transient)
	bool bM_HasCachedCrewedHealthBarCustomization = false;
};

USTRUCT(BlueprintType)
struct FTeamWeaponDecalManager
{
	GENERATED_BODY()

public:
	void CreateDecal(ATeamWeapon* TeamWeapon);
	void DestroyDecal(const ATeamWeapon* TeamWeapon);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Decal")
	FVector M_DecalSize = FVector(32.f, 250.f, 250.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Decal")
	FVector M_DecalOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Decal")
	TObjectPtr<UMaterialInterface> M_DecalMaterial = nullptr;

private:
	UPROPERTY(Transient)
	TWeakObjectPtr<UDecalComponent> M_TeamWeaponDecalComponent;
};

// The RTS component of the crew (team weapon controller) the gun follows for owner changes; kept to unbind on hand-over.
struct FTeamWeaponCrewOwnerListener
{
	TWeakObjectPtr<URTSComponent> CrewRTSComponent;
	FDelegateHandle OwnerChangedHandle;
};

/**
 * @brief Team weapon actor used by team-weapon squads to manage turret weapons, health, and crew sockets.
 * @note is derived from embeddedturret for which InitEmbeddedTurret DO NOT CALL IN BP this is done in cpp internally (using settings struct).
 * @note InitChildTurret: call in blueprint to set rotation/pitch limits and idle rotation style.
 * @note ApplyTeamWeaponConfig: call in blueprint to push config data to components (health/resistance/deploy time).
 */
UCLASS()
class RTS_SURVIVAL_API ATeamWeapon : public AEmbeddedTurretsMaster, public IRTSNavAIInterface,
                                     public IAimOffsetProvider, public IHealthBarOwner, public IEmbeddedTurretInterface, public IRTSNetDeathLook
{
	GENERATED_BODY()

public:
	ATeamWeapon();
	// To be called at beginplay; to init the various settings.
	void BeginPlay_ApplyTeamWeaponConfig(const FTeamWeaponConfig& NewConfig);
	void PlayFireAnim() const;
	const FTeamWeaponConfig& GetTeamWeaponConfig() const { return M_TeamWeaponConfig; }
	int32 GetRequiredOperators() const { return M_TeamWeaponConfig.M_OperatorCount; }
	float GetDeploymentTime() const { return M_TeamWeaponConfig.M_DeploymentTime; }
	float GetTurnSpeedYaw() const { return M_TeamWeaponConfig.M_TurnSpeedYaw; }
	ETeamWeaponMovementType GetMovementType() const { return M_TeamWeaponConfig.M_MovementType; }
	float GetPushedMoveSpeedCmPerSec() const { return M_TeamWeaponConfig.M_PushedMoveSpeedCmPerSec; }
	float GetPathAcceptanceRadiusCm() const { return M_TeamWeaponConfig.M_PathAcceptanceRadiusCm; }
	float GetGroundTraceStartHeightCm() const { return M_TeamWeaponConfig.M_GroundTraceStartHeightCm; }
	float GetGroundTraceLengthCm() const { return M_TeamWeaponConfig.M_GroundTraceLengthCm; }
	float GetGuardEngageFlowDistanceCm() const { return M_TeamWeaponConfig.M_GuardEngageFlowDistanceCm; }
	void OnTeamWeaponAbandoned();
	void OnTeamWeaponRemanned();
	UFUNCTION(BlueprintCallable, Category = "TeamWeapon|Abandoned")
	bool ForceSetAbandonedStateForCapture(
		TSubclassOf<ATeamWeaponController> DefaultLastTeamWeaponControllerClass = nullptr);
	// A gun that the Purple Death takes has no crew either, but nobody can man it.
	bool GetIsAbandoned() const { return bM_IsAbandoned && not bM_IsSwallowed; }
	/** @brief The Purple Death has this gun for good: its crew leaves it. Host and guest, see ATankMaster::BeginSwallowed. */
	void BeginSwallowed();
	/** @brief Host: the gun is lost without a wreck. */
	void DieSwallowed();
	bool GetIsSwallowed() const { return bM_IsSwallowed; }
	/** @brief Network guest: the host's gun has no crew, so a squad can be ordered to man it. */
	void NetCopy_SetAbandoned(bool bAbandoned);
	TSubclassOf<ATeamWeaponController> GetLastTeamWeaponControllerClass() const { return M_LastTeamWeaponControllerClass; }
	ESquadSubtype GetSquadSubtypeFromRTSComponent() const;
	bool SetOwningPlayerRuntime(const uint8 NewOwningPlayer);

	void SetTeamWeaponController(ATeamWeaponController* NewController);
	ATeamWeaponController* GetTeamWeaponController() const { return M_TeamWeaponController.Get(); }
	UTeamWeaponMover* GetTeamWeaponMover() const { return M_TeamWeaponMover; }

	void SetTurretOwnerActor(AActor* NewOwner);
	void GetCrewPositions(TArray<UCrewPosition*>& OutCrewPositions) const;
	/** Role of the crew position closest to this world location; the guest is not sent the role during a transition. */
	ECrewPositionType GetCrewRoleNearestTo(const FVector& Location) const;
	void PlayPackingMontage(const bool bWaitForMontage) const;
	void PlayDeployingMontage(const bool bWaitForMontage) const;
	/**
	 * @brief Folds the gun's deploy leg components (guns whose mesh has no leg bones) in step with the pack/deploy montage.
	 * @param bDeployed True to spread them, false to fold them in.
	 * @param bAnimate False snaps them, like a montage applied without waiting.
	 */
	void FoldDeployLegs(const bool bDeployed, const bool bAnimate) const;
	void NotifyMoverMovementState(const bool bIsMoving, const FVector& WorldVelocity);
	virtual bool GetUsesWheelMovementMontage() const;
	void SetWeaponsEnabledForTeamWeaponState(const bool bEnableWeapons);
	void SetSpecificEngageTarget(AActor* TargetActor);
	AActor* GetSpecificEngageTarget() const { return M_SpecificEngageTarget.Get(); }
	void SetDigInHullRotationLocked(const bool bLocked);
	UTeamWeaponDigInComponent* GetDigInComponent() const { return M_DigInComponent; }
	// Null for a gun whose mesh has no carriage: that one keeps the old sway and wheel animation.
	UTowedCarriageComponent* GetTowedCarriage() const { return M_TowedCarriage; }

	/**
	 * @brief Sets the weapon on the terrain: origin on the ground and tilted to the slope under its footprint.
	 * The heading is kept; movement, rotation and aiming code only read the weapon's yaw.
	 * @param DeltaSeconds Frame time used to ease the tilt while the weapon moves.
	 * @param bInstant Snaps the tilt instead of easing it (spawn, deploy, detach).
	 * @return False when there is no ground below the weapon.
	 */
	bool ConformToGround(const float DeltaSeconds, const bool bInstant);

	// Ground below a location, stepping through units; the team weapon mesh itself blocks the landscape channel.
	bool TryGetGroundHeightAt(const FVector& Location, float& OutGroundZ) const;

	// Half length (X) and width (Y) of the part of the weapon that rests on the ground.
	FVector2D GetFootprintHalfExtent() const;
	const FTeamWeaponPushedCrewSettings& GetPushedCrewSettings() const { return M_PushedCrewSettings; }

	// True for a gun its operators lift and carry (pushed movement with bCarriedByCrew).
	bool GetIsCarriedByCrew() const;
	const FTeamWeaponCarrySettings& GetCarrySettings() const { return M_CarrySettings; }
	// The gun is lifted while true and set down when false; ignored for a gun that is not carried.
	void SetCarryLifted(const bool bLifted);
	// Eases the lift towards its target and keeps the gun on (or above) the ground while it changes.
	void TickCarryLift(const float DeltaSeconds);
	// Fraction of its carry speed the gun may move at: 0 while still on the ground, 1 once fully lifted.
	float GetCarryMoveSpeedScale() const;
	// Puts a carried gun straight back on the ground (abandoned, hooked to a truck).
	void DropCarryLiftInstantly();

	// Called when a truck hooks the weapon; the sway starts from the attach pose.
	void StartTowSway();
	void TickTowSway(const float DeltaSeconds);
	// The weapon keeps where it swung to but stands upright on its heading again; call after detaching.
	void EndTowSway();

	virtual float TakeDamage(
		float DamageAmount,
		FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;

	// Delegate called when the team weapon dies.
	FOnTeamWeaponUnitDies OnUnitDies;

	// Embedded turret interface ---------------------------
	virtual float GetCurrentTurretAngle_Implementation() const override;
    virtual void SetTurretAngle_Implementation(float NewAngle) override;
    virtual void UpdateTargetPitch_Implementation(float NewPitch) override;
    virtual bool TurnBase_Implementation(float Degrees) override;
    virtual void PlaySingleFireAnimation_Implementation(int32 WeaponIndex) override;
    virtual void PlayBurstFireAnimation_Implementation(int32 WeaponIndex) override;


	/**
	 * @brief Guards fire logic by enforcing the configured yaw arc for this emplacement.
	 * Prevents firing when the target would require exceeding the intended mechanical limits.
	 *
	 * @details Converts the target vector into local space and compares the yaw to the min/max
	 *          arc values so the gunner logic can keep predictable constraints.
	 *
	 * @param TargetLocation World location to evaluate against the yaw arc.
	 * @return True when the target location is inside the permitted yaw arc.
	 */
	bool GetIsTargetWithinYawArc(const FVector& TargetLocation) const;

	virtual void SetDefaultQueryFilter(const TSubclassOf<UNavigationQueryFilter> NewDefaultFilter) override;
	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;
	virtual void OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing) override;

protected:
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;

	/**
	 * @brief Yaw in the gun's level heading frame, pitch in its tilted frame: on a slope the tilted yaw disagrees with
	 * the planar yaw arc check by degrees, which made the turret ask the crew to turn the gun for targets inside the arc.
	 * @param TargetLocation World location to aim at.
	 * @param TurretLocation World location of the turret.
	 * @return Local aim rotation (pitch for the barrel, yaw for the traverse).
	 */
	virtual FRotator GetTargetRotation(const FVector& TargetLocation, const FVector& TurretLocation) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Decal")
	FTeamWeaponDecalManager M_TeamWeaponDecalManager;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|HealthBar")
	FTeamWeaponAbandonedHealthBarState M_AbandonedHealthBarState;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Ground")
	FTeamWeaponGroundConformSettings M_GroundConformSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Tow")
	FTeamWeaponTowSwaySettings M_TowSwaySettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Movement")
	FTeamWeaponPushedCrewSettings M_PushedCrewSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon|Carry")
	FTeamWeaponCarrySettings M_CarrySettings;

	// A gun placed on a map without its squad: it turns abandoned on the first tick after BeginPlay, so any infantry
	// squad with enough men can re-crew it (IdManAbandonedTeamWeapon). Keeps the owner set on its RTS component.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "TeamWeapon|Abandoned")
	bool bStartAbandoned = false;

	// The squad Blueprint that is spawned around the soldiers who re-crew it (for example Ger_SquadTW_Flak88).
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "TeamWeapon|Abandoned",
		meta = (EditCondition = "bStartAbandoned"))
	TSubclassOf<ATeamWeaponController> StartAbandonedCrewClass = nullptr;

	UFUNCTION(BlueprintImplementableEvent, Category = "TeamWeapon")
	void BP_OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing);

	UFUNCTION(BlueprintImplementableEvent, Category = "TeamWeapon")
	void BP_OnUnitDies();

	/** @brief Used to call death for this unit, override in childs*/
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	virtual void UnitDies(const ERTSDeathType DeathType);

	
	/**
	 * @brief Destroy the bxp and spawn actors around the location.
	 * @param SpawnParams Defines what actors to spawn and where.
	 * @param CollapseFX Optional FX to play.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	virtual void DestroyAndSpawnActors(
		const FDestroySpawnActorsParameters& SpawnParams,
		FCollapseFX CollapseFX);

private:
	// bStartAbandoned: waits one tick, because BeginPlay applies the config and the packed pose after the Blueprint event.
	void BeginPlay_StartAbandonedNextTick();
	void ApplyAbandonedHealthBarCustomization();
	void RestoreCrewedHealthBarCustomization();
	[[nodiscard]] bool GetIsValidHealthComponent() const;
	[[nodiscard]] bool GetIsValidRTSComponent() const;
	[[nodiscard]] bool GetIsValidTeamWeaponMover() const;
	[[nodiscard]] bool GetIsValidOptimizationComponent() const;
	[[nodiscard]] bool GetIsValidAnimMeshFeedbackComponent() const;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UHealthComponent> M_HealthComponent;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URTSComponent> M_RTSComponent;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTeamWeaponMover> M_TeamWeaponMover;

	UPROPERTY()
	TObjectPtr<URTSOptimizer> M_OptimizationComponent;

	// Sandbag pit around the gun; started and removed by the squad controller's dig-in and break-cover commands.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTeamWeaponDigInComponent> M_DigInComponent;

	UPROPERTY()
	TWeakObjectPtr<ATeamWeaponController> M_TeamWeaponController;

	UPROPERTY()
	TSubclassOf<ATeamWeaponController> M_LastTeamWeaponControllerClass = nullptr;

	UPROPERTY()
	bool bM_IsAbandoned = false;

	bool bM_IsSwallowed = false;
	void EndSwallowedActor();

	[[nodiscard]] bool GetIsValidTeamWeaponController() const;
	[[nodiscard]] bool GetIsControllerReadyDeployed() const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamWeapon", meta = (AllowPrivateAccess = "true"))
	FTeamWeaponConfig M_TeamWeaponConfig;

	UPROPERTY()
	TSubclassOf<UNavigationQueryFilter> M_DefaultQueryFilter = nullptr;

	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_TeamWeaponMesh;

	UPROPERTY()
	TWeakObjectPtr<UAnimMeshFeedbackComponent> M_AnimMeshFeedbackComponent;

	[[nodiscard]] bool GetIsValidTeamWeaponMesh() const;

	void BeginPlay_InitAnimInstance();
	void BeginPlay_InitTeamWeaponCollision();
	void BeginPlay_ForceStartPackedState();

	/**
	 * @brief The gun fights for the player of its crew: its own RTS component and mesh collision take over the
	 * crew's owner now and whenever it changes. The turret base already moves the weapon states along.
	 * @param NewTurretOwner Team weapon controller that now crews the gun.
	 */
	void FollowOwningPlayerOfCrew(const AActor& NewTurretOwner);
	void OnCrewChangedOwningPlayer(uint8 OldOwningPlayer, uint8 NewOwningPlayer);
	void MatchOwningPlayerOfCrew(uint8 CrewOwningPlayer);

	FTeamWeaponCrewOwnerListener M_CrewOwnerListener;

	UPROPERTY()
	TWeakObjectPtr<UTeamWeaponAnimationInstance> M_AnimInstance = nullptr;
	[[nodiscard]] bool GetIsValidAnimInstance() const;

	UPROPERTY()
	bool bM_IsMoverMoving = false;

	UPROPERTY()
	bool bM_LastForwardMovement = true;

	// Cached target used to re-enter specific engage after packing/moving temporarily disables turret logic.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_SpecificEngageTarget;
	// Mirrors assault tank behavior: while dug in the embedded turret cannot rotate the weapon base.
	UPROPERTY()
	bool bM_IsHullRotationLocked = false;

	/**
	 * @brief Fits a plane through the ground under the footprint corners so the weapon rests on all of them.
	 * @param Location Weapon origin.
	 * @param HeadingRotation Yaw-only rotation of the weapon.
	 * @param OutNormalInHeadingSpace Ground normal in the weapon's heading space.
	 * @param OutPlaneCentreZ Height of the fitted plane below the origin.
	 * @return False when a corner has no ground below it.
	 */
	bool TryGetFootprintGroundPlane(const FVector& Location, const FQuat& HeadingRotation,
	                                FVector& OutNormalInHeadingSpace, float& OutPlaneCentreZ) const;
	/**
	 * @brief Pitch and roll that lay the weapon on a ground normal, without any yaw twist: an axis-angle tilt carries a
	 * little yaw that, read back as the heading every frame, turns the gun against the mover on slopes.
	 * @param NormalInHeadingSpace Ground normal in the weapon's heading space.
	 * @return Rotator with yaw 0, pitch and roll clamped to the maximum tilt.
	 */
	FRotator GetClampedGroundTilt(const FVector& NormalInHeadingSpace) const;

	// Ground tilt (pitch and roll, yaw always 0) in heading space; eased while pushed so the gun rocks over bumps.
	FRotator M_GroundTilt = FRotator::ZeroRotator;

	FTeamWeaponTowSwaySimulation M_TowSway;

	UPROPERTY()
	TObjectPtr<UTowedCarriageComponent> M_TowedCarriage;
	// True for a gun that rolls on its own wheels, on the hook and pushed by its crew.
	bool GetRollsOnCarriage() const;

	// Current lift above the ground of a carried gun; added to the grounded height in ConformToGround.
	float M_CarryLiftCm = 0.f;
	bool bM_IsCarryLiftWanted = false;
};
