// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "BreachChargeComponent.generated.h"

/** @brief Blueprint defaults for a ground charge. The shock can reach infantry beyond the shrapnel. */
USTRUCT(BlueprintType)
struct FBreachChargeSettings
{
	GENERATED_BODY()

	// Index on the squad card. -1 uses the first available generic slot.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Card", meta=(ClampMin="-1"))
	int32 PreferredAbilityIndex = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Card", meta=(ClampMin="1", Units="s"))
	int32 CooldownSeconds = 200;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Placement", meta=(ClampMin="0.1", Units="s"))
	float CountdownSeconds = 4.f;

	// Maximum distance from a living soldier to the selected location at placement.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Placement", meta=(ClampMin="50", Units="cm"))
	float PlacementRange = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shrapnel", meta=(ClampMin="0"))
	float Damage = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shrapnel", meta=(ClampMin="85", Units="cm"))
	float DamageRadius = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shrapnel", meta=(ClampMin="0.01"))
	float DamageFalloffExponent = 1.f;

	// Full damage up to this rear armour rating, no penetration above it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shrapnel", meta=(ClampMin="0"))
	float ArmorPenetration = 30.f;

	// Enemy soldiers in the open fall away from the blast and their squad cannot move or fire while down.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shock", meta=(ClampMin="0", Units="cm"))
	float ShockRadius = 800.f;

	// Additional ragdoll speed for infantry killed by the shrapnel.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shock", meta=(ClampMin="0"))
	float InfantryThrowScale = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<UStaticMesh> ChargeMesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<UNiagaraSystem> ExplosionEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation")
	TObjectPtr<USoundBase> ExplosionSound = nullptr;

	// Size of the explosion effect only; damage and shock use the radii above.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation", meta=(ClampMin="0.1"))
	float ExplosionEffectScale = 1.f;
};

/** @brief Adds the location-targeted Breach Charge to an infantry squad without replacing its grenade. */
UCLASS(ClassGroup=(Abilities), meta=(BlueprintSpawnableComponent, DisplayName="Breach Charge"), HideCategories=(Setup))
class UBreachChargeComponent : public UGrenadeComponent
{
	GENERATED_BODY()

public:
	UBreachChargeComponent();

	// Variant selection reads the Blueprint template before Init has run.
	FUnitAbilityEntry MakeAbilityEntry() const;
	virtual void Init(ASquadController* SquadController) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Breach Charge")
	FBreachChargeSettings ChargeSettings;
};
