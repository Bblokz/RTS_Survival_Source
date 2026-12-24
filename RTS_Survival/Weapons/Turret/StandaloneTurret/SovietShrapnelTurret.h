// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "StandaloneTurret.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "SovietShrapnelTurret.generated.h"

class ASovietShrapnelTurret;
class AEmbeddedShrapnelTurret;

/** @brief Provides stable aim and effect sockets for the articulated static parts. */
UCLASS()
class UShrapnelMountMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()
public:
	virtual bool DoesSocketExist(FName SocketName) const override;
	virtual FTransform GetSocketTransform(FName SocketName, ERelativeTransformSpace Space) const override;
	FRotator Aim = FRotator::ZeroRotator;
};

struct FShrapnelVolley
{
	FVector Muzzle = FVector::ZeroVector;
	FVector Origin = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
	float Reach = 0.f;
	bool bAirburst = false;
};

/** @brief Runs a single magazine through the shared weapon lifecycle and resolves the delayed fan. */
UCLASS()
class UShrapnelWeaponState : public UWeaponState
{
	GENERATED_BODY()
public:
	void Initialize(ASovietShrapnelTurret& Turret, int32 Player);
	void InitializeRoof(AEmbeddedShrapnelTurret& Turret, UStaticMeshComponent& Mesh, int32 Player, EWeaponName Weapon);
	template<typename TurretType>
	void ResolveFan(TurretType& Turret, const FShrapnelVolley& Volley);
	/** @return True on the wall turret, which warns before it fires. The roof kit fires at once. */
	bool GetIsWallGun() const;
	/** @brief Host: the guest plays the whole volley from its warning, and stops when the host gives it up. */
	void NetNoteWarning(bool bStarted, const FVector& Target) const;
	/** @brief Guest: start or drop the warning of the host's wall turret. */
	void NetCopy_ShowWarning(bool bStarted);
private:
	virtual void FireWeaponSystem() override;
	void ResolveHit(const FHitResult& Hit, const FShrapnelVolley& Volley);
};

/** @brief Native wall option. Lock the warned area so moving units can dodge during the charge. */
UCLASS()
class ASovietShrapnelTurret : public AStandaloneTurret
{
	GENERATED_BODY()
public:
	ASovietShrapnelTurret(const FObjectInitializer& Initializer);
	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;
	void Launch();
	void RecordImpact(const FVector& End, bool bHit, bool bMetal);
	/** @brief Guest: play the warning and, when it has run out, the volley. The host decides whom it hurts. */
	void NetCopy_StartWarning(const FVector& Target);
	void NetCopy_DropWarning();
private:
	void StartCharge(const FVector& Target);
	void DropCharge();
	void FinishCharge();
	void ShowLaunch();
	virtual void BeginPlay_InitAnimationInstance() override;
	virtual void FireAllWeapons() override;
	virtual void UnitDies(ERTSDeathType DeathType) override;
	void SetupSelection();
	void CreateModel();
	void CreateEffects();
	void CreateEffectLayers();
	void UpdatePresentationRate(float Age);
	void UpdateFlash(float Age, bool bAirburst);
	void UpdateImpacts(float Age);
	void UpdateEffects(float Age);
	void UpdatePose(float Age);
	void Burst();
	bool GetIsValidRig() const;
	bool GetIsValidGun() const;

	UPROPERTY()
	TObjectPtr<UShrapnelWeaponState> M_Gun;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> M_Rig;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> M_Effects;

	FShrapnelVolley M_Volley;
	TArray<FVector> M_Ends;
	struct FShrapnelImpact
	{
		FVector Position;
		bool bMetal;
	};
	TArray<FShrapnelImpact> M_Hits;
	double M_ChargeStart = -1.;
	double M_LaunchTime = -100.;
	bool bM_InFlight = false;
	bool bM_Ping = false;
};
