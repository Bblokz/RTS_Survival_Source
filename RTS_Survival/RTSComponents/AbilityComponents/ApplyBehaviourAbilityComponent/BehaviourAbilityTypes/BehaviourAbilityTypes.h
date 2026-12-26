#pragma once

#include "CoreMinimal.h"

#include "BehaviourAbilityTypes.generated.h"

UENUM(BlueprintType)
enum class EBehaviourAbilityType : uint8
{
	// This will use the default icon and description from the Action UI data table.
	// Which is the implementation for the sprint ability.
	DefaultSprint,
	WeakSpotAim,
	VultureRapidFire,
	EnhancedShells,
	BrummbarHugeShells,
	VultureSnipeDamage,
	// Pz II , jaguar, sdkfz 140.
	RapidFireAutoCannon,
	// Stug
	OverwatchFireSupport,
	// PZ 3 AA.
	LongAmmoBelt,
	// Used on pz 38t.
	AdrenalineShot,
	FlakShrapnelRounds,
	FlameNapalmAbility,
	PulseRepair,
	SuperCharge,
	HighVoltage,
	SuppressiveShockline,
	OverpressureRounds,
	EngineOverclocking,
	ArmorPiercingBullets,
	APCR_Rounds,
	// Soviet PPSh assault squads: faster fire and reloads at close range. The values are card keys in
	// Buttons_DataTableb (IdApplyBehaviour), so new types are only appended.
	RusCloseAssault,
	// Soviet mortar teams: rapid barrage, the mortar fires and reloads faster for a short time.
	RusMortarBarrage,
	// Panzerjager I Ambush Shield: short burst of extra mag size, faster shots and faster reloads.
	PzJagerAmbush,
	// Panzerjager I Mobile Battery: faster rate of fire while the vehicle stays immobile.
	PzJagerBarrage,
	// Marder Dual Barrel: both barrels load HEAT rounds and reload faster for a short time.
	HEATOverload,
	// Unit variant batch 2.
	// Brummbar Direct Siege: the crew rams shells in faster for a short time (faster reload).
	HastyReload,
	// E25 Hunter: its own ambush volley (own card and duration; otherwise like PzJagerAmbush).
	E25HunterAmbush,
	// Tiger II Rocketeer: only the twin 35mm barrels; less accurate, but faster reload and shorter cooldown.
	TwinAutocannonOverload,
	// Unit variant batch 3.
	// Sd.Kfz. 140 Bunker: overwatch with the driver helping to load (faster reload, more range, immobile).
	Sdkfz140BunkerOverwatch,
	// Pz III J Radixite Cannon: overcharged radixite coils, much faster reload but far less accurate.
	PzIIIRadixiteOvercharge,
	// Director of Harvest T-70 versions.
	// T-70 Crop Duster: sprays a Radixite cloud behind the tank for a short time.
	RadixiteSpray,
	// T-70 Seed Drill: sows Radixite mines behind the tank while it drives.
	SowRadixiteMines,
	// Panzer IV Stromschlepper: the crane gives one rail gun nearby a full magazine (URailDrumStockComponent).
	RailDrumSwap,
	// Sunken magazine of the Shield rail base: the shells for the next cart.
	RailShellsArmourPiercing,
	RailShellsHighExplosive,
	RailShellsRadixite,
};
