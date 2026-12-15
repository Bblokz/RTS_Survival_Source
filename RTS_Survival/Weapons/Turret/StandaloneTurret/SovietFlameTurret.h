// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "StandaloneTurret.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/FlameThrowerInit.h"
#include "SovietFlameTurret.generated.h"

/** @brief Keeps the flame origin aligned to gameplay aim even when animation evaluation is culled. */
UCLASS()
class USovietFlameMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual bool DoesSocketExist(FName SocketName) const override;
	virtual FTransform GetSocketTransform(FName SocketName, ERelativeTransformSpace Space) const override;
	virtual void FinalizeBoneTransform() override;

	FRotator Aim = FRotator::ZeroRotator;
	bool bTracking = false;

private:
	void ApplyTrackingPose();
};

/** @brief Registers mounted units with the same targeting manager as Blueprint turrets. */
UCLASS()
class USovietFlameUnit : public URTSComponent
{
	GENERATED_BODY()

public:
	USovietFlameUnit();
};

/** @brief Supplies the same overhead widget as Blueprint wall turrets. */
UCLASS()
class USovietFlameHealth : public UHealthComponent
{
	GENERATED_BODY()

public:
	USovietFlameHealth();
};

/** @brief Connects the native hit box and selection ring before component BeginPlay. */
UCLASS()
class USovietFlameSelection : public USelectionComponent
{
	GENERATED_BODY()

public:
	USovietFlameSelection(const FObjectInitializer& Initializer);
	using USelectionComponent::InitSelectionComponent;
};

/** @brief Purchased by the Soviet wall controller. Deployment gates firing while the mount remains destructible. */
UCLASS()
class ASovietFlameTurret : public AStandaloneTurret
{
	GENERATED_BODY()

public:
	ASovietFlameTurret(const FObjectInitializer& Initializer);
	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	virtual void BeginPlay_InitAnimationInstance() override;
	virtual void FireAllWeapons() override;
	virtual void PlayWeaponAnimation(int32 WeaponIndex, EWeaponFireMode FireMode, int32 WeaponCalibre) override;
	virtual void UnitDies(ERTSDeathType DeathType) override;
	void UpdatePlacement();
	void ActivateTurret();
	void FinishActivation();
	void ResumeIdle();
	void SetupSelection();
	bool GetIsValidPresentation() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> M_Placement;

	UPROPERTY(EditDefaultsOnly, Category="Flame")
	FInitWeaponStateFlameThrower M_Flame;

	UPROPERTY(EditDefaultsOnly, Category="Flame")
	TObjectPtr<UAnimSequence> M_Activate;

	UPROPERTY(EditDefaultsOnly, Category="Flame")
	TObjectPtr<UAnimSequence> M_Idle;

	UPROPERTY(EditDefaultsOnly, Category="Flame")
	TObjectPtr<UAnimSequence> M_Fire;

	FTimerHandle M_DeploymentTimer;
	FTimerHandle M_FireTimer;
	double M_PlacementStart = 0.;
	bool bM_Active = false;
};
