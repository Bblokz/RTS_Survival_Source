#pragma once

#include "CoreMinimal.h"

UENUM(BlueprintType)
enum class EAimAbilityType : uint8
{
	DefaultBrummbarFire,
	PanzerIVArtilleryExplosiveShot,
	HeArtilleryBarrage,
	SmallRocketBarrage,
	MortarBarrage,
	// Fires a parachute flare that lights up an area in the fog of war (UFlareAimAbilityComponent).
	// The values are card keys in Buttons_DataTableb (IdAimAbility / IdCancelAimAbility), so only append.
	FlareLaunch,
	// Unit variant batch 4: JagdPanther Bollwerk's sFH 18 HE barrage; its own card row and icon.
	JagdPantherBollwerkBarrage,
	// Rifle-Grenade Gunner kit: the rifleman on the deck lobs Schiessbecher grenades at the aimed spot, shaped charges
	// when an enemy vehicle is there (URifleGrenadeVolleyAimAbilityComponent).
	RifleGrenadeVolley,
	// Forge KV-2 Kuvalda: the rockets on the turret frames, fired at one area.
	ForgeRocketFrames,
	// Harvest T-26 Weevils: releases the crawlers towards the aimed spot.
	WeevilRelease,
	// Panzer I charge layer: drives to the aimed spot and sets down a heavy charge (UChargeLayerAimAbilityComponent).
	LayHeavyCharge,
};
