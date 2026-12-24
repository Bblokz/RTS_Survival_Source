// AttachedRockets.h
// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRocketsData/AttachedRocketsData.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/HideableInstancedStaticMeshComponent/RTSHidableInstancedStaticMeshComponent.h"
#include "RTS_Survival/Physics/RTSSurfaceSubtypes.h"
#include "RTS_Survival/Weapons/Projectile/ProjectileVfxSettings/ProjectileVfxSettings.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/RocketAbilityTypes.h"
#include "AttachedRockets.generated.h"

struct FProjectileVfxSettings;
enum class ERTSSurfaceType : uint8;
class ICommands;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMeshComponent;
struct FStreamableHandle;
struct FUnitAbilityEntry;

/** One rocket left the rack; the target is null when it flies unguided. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRocketLaunched, AActor* /*HomingTarget*/);

// Find the mesh to attach to based on the socket name or use SetupMeshManually.
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UAttachedRockets : public UActorComponent
{
	GENERATED_BODY()

public:
	void NetCopy_Shell(class AProjectile& Shell, const struct FRTSNetShellLaunch& Launch) const;
	UAttachedRockets();
	void ExecuteFireAllRockets();
	// Triggered if unit goes to other command before finishing fire.
	void TerminateFireAllRockets();
	void CancelFireRockets();
	// The fire-rockets entry of RocketAbilityType (IdNoAbility while it is None); the unit variant screen reads it
	// from Blueprint templates.
	FUnitAbilityEntry MakeAbilityEntry() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Constructor")
	void SetupMeshManually(UStaticMeshComponent* MeshComp);

	/**
	 * @brief Homing salvos only take targets ahead of the vehicle so the missiles do not turn around after launch.
	 * @param Origin Where the cone starts (the vehicle).
	 * @param Heading Forward direction of the cone; only its horizontal part is used.
	 * @param TargetLocation Location to test.
	 * @param HalfAngleDegrees Allowed angle between the heading and the direction to the target.
	 * @param Range Maximum distance to the target.
	 * @return True when the target is within range and inside the cone (horizontal angle).
	 */
	static bool GetIsWithinHomingCone(const FVector& Origin, const FVector& Heading, const FVector& TargetLocation,
	                                  const float HalfAngleDegrees, const float Range);

	/** @return True when this rocket system is switched off (bDisabled) and builds nothing. */
	bool GetIsDisabled() const { return bDisabled; }

	/** Also fires on the clients' copies of a networked match, for the launches the host sends. */
	FOnRocketLaunched OnRocketLaunched;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;

	/**
	 * Set in a child (variant) Blueprint to drop the inherited rocket system: BeginPlay then does nothing (no socket
	 * search, no frame or rocket meshes, no game-state data, no ability, no error reports).
	 * The IdFireRockets card that comes from the unit data is NOT removed here: remove it with a
	 * URemoveRestoreAbilitiesComponent (IdFireRockets) or replace it with bReplaceAbilityInPreferredSlot.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup")
	bool bDisabled = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup", meta=(EditCondition="!bDisabled"))
	ERocketAbility RocketAbilityType = ERocketAbility::None;

	// Opt-in for units whose unit data has no IdFireRockets entry (e.g. a variant that shares its base's abilities):
	// adds the fire-rockets ability of RocketAbilityType on the next tick. Leave off when the unit data already has it,
	// adding a duplicate ability reports an error.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Ability")
	bool bAddAbilityOnBeginPlay = false;

	// Card slot for the added ability; INDEX_NONE picks the first free generic slot.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Ability",
		meta=(EditCondition="bAddAbilityOnBeginPlay"))
	int32 PreferredAbilityIndex = INDEX_NONE;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Frame")
	FName FrameSocketName = "AttachRockets";

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Frame")
	TSoftObjectPtr<UStaticMesh> FrameMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Frame")
	FVector LocalFrameOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Rockets")
	TSoftObjectPtr<UStaticMesh> RocketMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Frame")
	TObjectPtr<UMaterialInterface> Optional_RocketMaterial = nullptr;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Rockets")
	FVector LocalRocketOffsetPerSocket = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Rockets")
	int32 MaxRockets = 5;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Launch")
	TObjectPtr<USoundBase> RocketLaunchSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Launch")
	TObjectPtr<USoundAttenuation> RocketLaunchSoundAttenuation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Launch")
	TObjectPtr<USoundConcurrency> RocketLaunchSoundConcurrency = nullptr;


	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Launch")
	TObjectPtr<UNiagaraSystem> RocketLaunchEffect = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Launch")
	FVector LaunchScale = FVector(1.0f, 1.0f, 1.0f);
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> ImpactSurfaceData;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	FVector ImpactScale = FVector(1.0f, 1.0f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	TObjectPtr<USoundAttenuation> ImpactAttenuation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	TObjectPtr<USoundConcurrency> ImpactConcurrency = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	TObjectPtr<UNiagaraSystem> BounceEffect = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	TObjectPtr<USoundCue> BounceSound = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup|Impact")
	FVector BounceScale = FVector(1.0f, 1.0f, 1.0f);

private:
	TWeakInterfacePtr<ICommands> M_Owner;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_FrameMeshComponent = nullptr;
	bool EnsureFrameMeshCompIsValid()const;
	UPROPERTY()
	TObjectPtr<URTSHidableInstancedStaticMeshComponent> M_RocketsInstances = nullptr;
	bool EnsureRocketInstancerIsValid() const;

	UPROPERTY()
	int32 M_OwningPlayer = -1;

	
	FProjectileVfxSettings M_ProjectileVfxSettings;
	
	TArray<FName> M_FrameSocketNames;
	int32 M_NumSockets = 0;
	bool bIsLoadingFrame = false;
	bool bIsLoadingRocket = false;
	TSharedPtr<FStreamableHandle> FrameMeshHandle;
	TSharedPtr<FStreamableHandle> RocketMeshHandle;

	bool EnsureOwnerIsValid() const;
	bool EnsureRocketEnumIsValid() const;

	bool SetupOwningPlayer();
	void BeginPlay_LoadDataFromGameState(const int32 PlayerOwningRockets);
	bool SetupOnOwner_InitInterface();
	void BeginPlay_SetupSystemOnOwner();
	// Waits a tick so the owner's command data holds its unit-data abilities before the rocket ability is added.
	void BeginPlay_AddAbility();
	void AddAbilityToCommands() const;
	void FindMeshComponentWithSocket();
	void OnFoundMeshComponentForFrame(UMeshComponent* MeshComponent);

	void StartAsyncLoadFrameMesh();
	void OnFrameLoadedAsync();
	void OnFrameSetupManually();

	void StartAsyncLoadRocketMesh();
	void OnRocketLoadedAsync();
	void CreateRocketInstances();

	UPROPERTY(Transient)
	FAttachedRocketsData M_RocketData;

	void ReportError(const FString& Message) const;

	FRotator ApplyAccuracyDeviation(const FRotator& BaseRotation, const int32 Accuracy) const;

	bool ExecuteFire_EnsureFireReady() const;
	void ExecuteFire_FinishCommandWhileDisabled() const;

	FRotator FireRocket_GetLaunchRotation(const FRotator& SocketRotationInWorld)const;
	void OnFireRocketInSalvo();
	void FireRocket() const;
	void CreateLaunchFX(const FVector& LaunchLocation, const FRotator& LaunchRotation, const int32 RocketInstanceIndex) const;
	bool FireRocket_LaunchPoolProjectile(const FVector& LaunchLocation, const FRotator& LaunchRotation) const;
	void OnSalvoFinished();

	// Homing salvos: the target picked when the salvo starts; every rocket of the salvo homes onto it.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_SalvoHomingTarget;

	void ExecuteFire_PickHomingTarget();
	AActor* FindHomingTarget_OwnerWeaponTarget() const;
	AActor* FindHomingTarget_ClosestEnemyInCone() const;
	bool GetIsValidHomingTargetCandidate(AActor* Candidate) const;

	
	/** @brief Registers the OnProjectileManagerLoaded callback to the ProjectileManager.
	 * This registers the reference on the weapon state if that weapon state is of Trace type.
	 */
	void BeginPlay_SetupCallbackToProjectileManager();

	TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;
	bool EnsureIsValidProjectileManager() const;
	void OnProjectileManagerLoaded(const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager);
	float GetDamageFromFlux() const;
	float GetArmorPenFromFlux() const;
	float GetCoolDownFromFlux() const;
	float GetReloadFromFlux() const;
	UPROPERTY()
	FTimerHandle M_CooldownTimerHandle;

	int32 M_RocketsRemainingToFire = 0;

	UPROPERTY()
	FTimerHandle M_ReloadTimerHandle;
	void StartReload();
	void OnReloadFinished() const;
	void ClearAllTimers();
	void SetAllRocketsVisible() const;

	UPROPERTY()
	TMap<int32, FName> M_RocketIndexToSocketName;

	void SetFrameMeshCollision() const;
	void SetRocketInstancesCollision() const;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ManuallySetupMesh = nullptr;

	bool bM_WasSetupManually = false;

};
