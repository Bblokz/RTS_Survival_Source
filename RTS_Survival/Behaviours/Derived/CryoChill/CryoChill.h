// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "CryoChill.generated.h"

/** @brief What a cold spray does to whatever it hits, next to its (small) damage. Off while ChillSeconds is 0. */
USTRUCT(BlueprintType)
struct FCryoChillSettings
{
	GENERATED_BODY()

	// How long the target stays chilled after the last spray hit; every hit restarts it.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	float ChillSeconds = 0.f;

	// Share of its speed a chilled vehicle keeps.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	float VehicleSpeedMlt = 1.f;

	bool GetIsActive() const { return ChillSeconds > 0.f; }
};

/** @brief Chills what a cold spray hits, and tells a gun how much harder it hits a chilled (brittle) vehicle. */
struct FCryoChill
{
	/**
	 * @brief Slows a vehicle and makes its armour brittle, or slows the squad of a soldier; anything else is ignored.
	 * Server side only, like all weapon damage.
	 * @param HitActor What the spray hit.
	 * @param Settings Duration and strength from the spraying weapon's data.
	 */
	static void ApplyToActor(AActor* HitActor, const FCryoChillSettings& Settings);

	/** @return True while the vehicle is chilled by any cold spray. */
	static bool GetIsBrittle(const AActor* Target);

	/**
	 * @param Target What the shell penetrated.
	 * @param WeaponBrittleDamageMlt The firing weapon's bonus against brittle armour; 1 for ordinary guns.
	 * @return Factor on the penetrating hit's damage: the bonus against a chilled vehicle, otherwise 1.
	 */
	static float GetPenetrationDamageMlt(const AActor* Target, float WeaponBrittleDamageMlt);
};
