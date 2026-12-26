// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "BehaviourIcon.generated.h"

UENUM()
enum class EBehaviourIcon : uint8
{
	None,
	RifleAccuracy,
	LifeRegen,
	AimForWeakSpots,
	InCoverResistanceBoost,
	JagerSprint,
	VultureRapidFire,
	ExplosiveShells,
	VultureSniperDamage,
	RepairRadius,
	Repairing,
	HealRadius,
	Healing,
	RadiationRadius,
	RadiationDamage,
	RangeBoostRadius,
	RangeBoost,
	MoraleBoostRadius,
	MoraleBoost,
	BrummbarHugeShells,
	RapidFire20mmAutoCannon,
	LongAmmoBelt,
	OverwatchFireSupport,
	AdrenalineShot,
	FlakShrapnelRounds,
	FlameNapalmAbility,
	PanzerIVArtilleryBarrage,
	FallbackToHQ,
	RocketBarrage,
	LowPower,
	OverpressureRounds,
	SuppresiveShockline,
	HighVoltage,
	SuperCharge,
	EngineOverclocking,
	ArmorPiercingBullets,
	APCR_Rounds,
	InfVeterancy1,
	InfVeterancy2,
	InfVeterancy3,
	InfVeterancy4,
	InfVeterancy5,
	TankVeterancy1,
	TankVeterancy2,
	TankVeterancy3,
	TankVeterancy4,
	TankVeterancy5,
	VehicleStunned,
	TechRadixiteArmor,
	TechLightVehicleTracks,
	TechScavengingSpeed,
	TechScavengingReward,
	TechBarrier,
	TechAutoLoader,
	TechHarvesterCapacity,
	TechHarvesterSpeed,
	TechRepairUpgrade,
	TechSpallLiners,
	TechAutoCannonDamage,
	TechFlameRange,
	TechFlameDamage,
	DamagedAddOnArmor,
	DamagedTracks,
	DamagedEngine,
	DamagedAmmo,
	DamagedTurret,
	DamagedWeapon,
	DamagedWheels,
	DestroyedAddOnArmor,
	DestroyedTracks,
	DestroyedEngine,
	DestroyedAmmo,
	DestroyedTurret,
	DestroyedWeapon,
	DestroyedWheels,
	// Append only: Blueprints and the icon style asset store these.
	TechTungsten88,
	TechStereoRangefinder,
	TechShellHoist,
	TechArmoredTroopBay,
	TechFlak88GroundRole,
	TechInfantryKit,
	TechGhillieSuits,
	TechEntrenchingTools,
	// Unit variant batch.
	Pz38RailOvercharge,
	LongBarrel,
	Unarmed,
	PzJagerAmbush,
	PzJagerBarrage,
	HEAT_Rounds,
	// Unit variant batch 2.
	HastyReload,
	TwinAutocannonOverload,
	// Unit variant batch 4: the JagdPanther Bollwerk barrage behaviour.
	JagdPantherBollwerkBarrage,
	// Ammo resupply (BP_Beh_Weapon_AmmoResupply): the same PBR art as the rising world icon, T_Beh_BeingResupplied.
	AmmoResupply,
	// Campaign tech Harvester Scavenging (TEBP_Ger_HarvesterScavenging).
	TechHarvesterScavenging,
	// Vehicle module states added after the first module batch (T_Damaged/DestroyedTransmission_NoAIGen etc.).
	DamagedTransmission,
	DestroyedTransmission,
	DamagedFuelTank,
	DestroyedFuelTank,
	// Director of Forge and Director of Harvest vehicles, second batch.
	// T-28 Cold Store: chilled by the cold spray.
	CryoChilled,
	// SU-122 Kovsh: molten metal stuck to the armour.
	MoltenMetal,
	// T-70 Crop Duster: spraying Radixite.
	CropDusterSpray,
	// T-70 Seed Drill: sowing Radixite mines.
	SeedDrillSow,
	// Observation mast: guns near a raised mast shoot more accurately (BP_Beh_Weapon_ForwardObserver).
	ForwardObserver,
	// Sd.Kfz. 250 power tug: rail guns near it charge faster.
	RailCharge,
	// Panzer IV G power tug: a rail gun got a fresh capacitor.
	RailDrumSwap,
	// Panzer IV G mine clearing tank: plough lowered.
	MinePloughDown
};
