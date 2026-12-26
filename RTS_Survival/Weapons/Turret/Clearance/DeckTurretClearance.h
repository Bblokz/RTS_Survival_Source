// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "DeckTurretClearance.generated.h"

/**
 * @brief How the main gun passes over small turrets on the front deck. Measured on the Maus Panzerkreuzer meshes; other
 * vehicles need their own sweep. Yaws are degrees away from straight ahead.
 */
USTRUCT(BlueprintType)
struct FDeckTurretClearanceSettings
{
	GENERATED_BODY()

	// Lowest pitch of the main gun while it points over the front deck; its anim blueprint must reach this pitch.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	float MainGunLiftPitch = 7.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	float FullLiftYawFromFront = 60.f;

	// Between FullLiftYawFromFront and this the lift blends in; further round the main gun is free.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	float NoLiftYawFromFront = 80.f;

	/**
	 * @param MainGunYaw Yaw of the main gun on the vehicle, -180..180, 0 straight ahead.
	 * @param FreeMinPitch Lowest pitch of the main gun away from the deck.
	 */
	float GetLowestMainGunPitch(const float MainGunYaw, const float FreeMinPitch) const
	{
		return FMath::GetMappedRangeValueClamped(FVector2f(FullLiftYawFromFront, NoLiftYawFromFront),
		                                         FVector2f(FMath::Max(MainGunLiftPitch, FreeMinPitch), FreeMinPitch),
		                                         FMath::Abs(MainGunYaw));
	}
};

/** @brief One small turret on the front deck, with the part of its circle that the main turret closes for good. */
USTRUCT(BlueprintType)
struct FDeckTurret
{
	GENERATED_BODY()

	// Name of the child actor component; the clearance component registers this turret on the tank.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	FName ComponentName = NAME_None;

	// Middle of the closed arc on the vehicle, 0 straight ahead, positive to the right.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	float ClosedArcYaw = 180.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets", meta = (ClampMin = "0", ClampMax = "180"))
	float ClosedArcHalfAngle = 0.f;

	// Armour boxes on the turret's RearArmorMeshName; each small turret takes hits by itself.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	TArray<FArmorSettings> Armor;

	/** @return Middle of the closed arc in the vehicle's frame. */
	FVector GetClosedDirection() const { return FRotator(0.0, ClosedArcYaw, 0.0).Vector(); }
};
