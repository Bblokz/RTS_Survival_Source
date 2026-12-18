// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "ColdMortarBattery.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** @brief RTS component of the Cold Mortar: a building in the unit lists, so the player's units find and attack it. */
UCLASS()
class UColdMortarRTSComponent : public URTSComponent
{
	GENERATED_BODY()

public:
	UColdMortarRTSComponent();
};

/** @brief Health component of the Cold Mortar: picks the health bar widget, which a Blueprint normally sets. */
UCLASS()
class UColdMortarHealthComponent : public UHealthComponent
{
	GENERATED_BODY()

public:
	UColdMortarHealthComponent();

	/** Height of the bar above the actor's origin; call before BeginPlay creates the bar. */
	void SetHealthBarHeight(float HeightAboveOrigin);
};

/**
 * @brief The Cold Mortar as it stands in a mission: the one thing the player must destroy when attacking a relay of
 * the freeze chain. AEnemyItemSiteDirector spawns it for the enemy; UFreezeStrikeSubsystem fires for as long as it
 * lives. It has no weapon of its own. On death it stays as a wreck.
 * @note Spawn with FRTSUnitOwnerSpawning::SpawnUnitForPlayer so the owner is known before BeginPlay.
 */
UCLASS(NotBlueprintable)
class AColdMortarBattery : public AHPActorObjectsMaster, public IAimOffsetProvider
{
	GENERATED_BODY()

public:
	AColdMortarBattery(const FObjectInitializer& ObjectInitializer);

	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;

protected:
	virtual void BeginPlay() override;

	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Cold Mortar")
	TObjectPtr<UStaticMeshComponent> M_MortarMesh;

	// Takes the weapon hits: the mesh itself has no collision.
	UPROPERTY(VisibleAnywhere, Category = "Cold Mortar")
	TObjectPtr<UBoxComponent> M_HitBox;

	UPROPERTY()
	TObjectPtr<UColdMortarRTSComponent> M_MortarRTSComponent;

	UPROPERTY()
	TObjectPtr<UColdMortarHealthComponent> M_MortarHealthComponent;

	// Half size of the scaled mesh, in the actor's space; set in BeginPlay.
	FVector M_ScaledHalfSize = FVector::ZeroVector;

	// Centre of the scaled mesh above the actor's origin; set in BeginPlay.
	FVector M_ScaledCentre = FVector::ZeroVector;

	/** Loads the map piece of the relay and scales it up to the mission height from the settings. */
	void BeginPlay_SetupMesh();

	/** Sizes the hit box around the scaled mesh and gives it the enemy's weapon collision. */
	void BeginPlay_SetupHitBox();

	void UnitDies_SwapToWreck();
};
