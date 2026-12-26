// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathTypes.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "PurpleDeathTarget.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/** @brief RTS component of a growth target: a building in the unit lists, so units find and attack it by themselves. */
UCLASS()
class UPurpleDeathRTSComponent : public URTSComponent
{
	GENERATED_BODY()

public:
	UPurpleDeathRTSComponent();
};

/** @brief Health component of a growth target: picks the health bar widget, which a Blueprint normally sets. */
UCLASS()
class UPurpleDeathHealthComponent : public UHealthComponent
{
	GENERATED_BODY()

public:
	UPurpleDeathHealthComponent();

	/** Height of the bar above the actor's origin; call before BeginPlay creates the bar. */
	void SetHealthBarHeight(float HeightAboveOrigin);
};

/**
 * @brief The part of the growth that weapons hit: a box with health at a nest, a weak spot, the open heart or a boil.
 * What the player sees of nests, arteries and the heart is APurpleDeathOrganism; only a boil draws itself.
 * The host spawns it; the runtime actor channel of the match copies it to the guest.
 * @note Spawned by UPurpleDeathGrowthSubsystem with its owner set before BeginPlay.
 */
UCLASS(Abstract, NotBlueprintable)
class RTS_SURVIVAL_API APurpleDeathTarget : public AHPActorObjectsMaster, public IAimOffsetProvider
{
	GENERATED_BODY()

public:
	APurpleDeathTarget(const FObjectInitializer& ObjectInitializer);

	static UClass* GetClassOfKind(EPurpleDeathTargetKind Kind);
	EPurpleDeathTargetKind GetTargetKind() const { return M_Kind; }
	void SetHealth(float MaxHealth, float ShareLeft);
	// Scales fire damage. Only the grain blooms of Ger_Warschau change it; everywhere else it stays 1.
	void SetFlameDamageMultiplier(const float Multiplier) { M_FlameDamageMultiplier = Multiplier; }
	float GetHealthShare() const;
	// Player slot of the last hit, INDEX_NONE when nobody hit it.
	int32 GetLastAttacker() const { return M_LastAttacker; }
	bool GetHasBeenHit() const { return bM_HasBeenHit; }
	FVector GetHalfSize() const { return M_HalfSize; }

	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;
	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	EPurpleDeathTargetKind M_Kind = EPurpleDeathTargetKind::Nest;

	// Half size of what weapons hit, around the actor's origin.
	FVector M_HalfSize = FVector(300.f, 300.f, 150.f);

private:
	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UBoxComponent> M_HitBox;

	// Only a boil has one.
	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UStaticMeshComponent> M_BoilMesh;

	UPROPERTY()
	TObjectPtr<UPurpleDeathRTSComponent> M_TargetRTSComponent;

	UPROPERTY()
	TObjectPtr<UPurpleDeathHealthComponent> M_TargetHealthComponent;

	float M_Age = 0.f;
	int32 M_LastAttacker = INDEX_NONE;
	float M_FlameDamageMultiplier = 1.f;
	bool bM_HasBeenHit = false;

	void BeginPlay_SetupHitBox();
	void BeginPlay_SetupBoil();
};

UCLASS()
class APurpleDeathNestTarget final : public APurpleDeathTarget
{
	GENERATED_BODY()

public:
	APurpleDeathNestTarget(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class APurpleDeathWeakSpotTarget final : public APurpleDeathTarget
{
	GENERATED_BODY()

public:
	APurpleDeathWeakSpotTarget(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class APurpleDeathHeartTarget final : public APurpleDeathTarget
{
	GENERATED_BODY()

public:
	APurpleDeathHeartTarget(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class APurpleDeathBoilTarget final : public APurpleDeathTarget
{
	GENERATED_BODY()

public:
	APurpleDeathBoilTarget(const FObjectInitializer& ObjectInitializer);
};
