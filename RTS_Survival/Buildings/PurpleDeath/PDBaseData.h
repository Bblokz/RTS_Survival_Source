// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FBxpData;
enum class EBuildingExpansionType : uint8;
enum class EWeaponName : uint32;
struct FWeaponData;

/**
 * Balance numbers of the Purple Death's base. PLACEHOLDERS: chosen beside the headquarters of the other factions, not
 * looked at by the owner yet.
 */
namespace PDBaseNumbers
{
	namespace Heart
	{
		// The deployed German and Soviet headquarters have 12000 times the overall health multiplier.
		constexpr float HealthShareOfHQ = 1.f;
		// It stands at the start of a match, so this only shows when something else builds one.
		constexpr float ConstructionSeconds = 60.f;
		constexpr int32 Radixite = 1500;
		constexpr int32 Metal = 0;
	}

	namespace Nest
	{
		// It spreads the ground and holds two eggs, so it has to be cheap and easy to kill.
		constexpr float HealthShareOfTier2 = 0.4f;
		constexpr float ConstructionSeconds = 25.f;
		constexpr int32 Radixite = 400;
		constexpr int32 Metal = 0;
	}

	namespace WormWell
	{
		// Between the tier 1 and tier 2 factories of the other factions; the Purple Death pays in radixite.
		constexpr float HealthShareOfTier2 = 0.8f;
		constexpr float ConstructionSeconds = 40.f;
		constexpr int32 Radixite = 1000;
		constexpr int32 Metal = 0;
	}

	namespace GlassKiln
	{
		// The siege factory: beside the tier 2 factories of the other factions, and dearer for the bow it carries.
		constexpr float HealthShareOfTier2 = 1.f;
		constexpr float ConstructionSeconds = 50.f;
		constexpr int32 Radixite = 1600;
		constexpr int32 Metal = 0;
	}

	/** Beside the Pak 40: far fewer shots that each hit much harder. For single heavy vehicles, weak against many. */
	namespace HornBow
	{
		constexpr float TurnRate = 18.f;
		constexpr float DamageMlt = 1.6f;
		constexpr float ArmorPen = 180.f;
		constexpr float ArmorPenMaxRange = 160.f;
		// About 30 m, as proposed with the sketch: medium tanks shoot from 40 m.
		constexpr float RangeMlt = 0.65f;
		// With the draw of 1.2 seconds this makes a shot every 8 seconds.
		constexpr float ReloadSeconds = 6.5f;
		// From the middle of the Kiln, whose body reaches to 7.5 m.
		constexpr float MinimumRangeCm = 1100.f;
	}

	namespace CloudChimney
	{
		// Beside the German airbase: the same health, 1200 radixite and 600 metal; the Purple Death pays in radixite.
		constexpr float HealthShareOfTier2 = 1.f;
		constexpr float ConstructionSeconds = 45.f;
		constexpr int32 Radixite = 1500;
		constexpr int32 Metal = 0;
	}

	namespace NerveKnot
	{
		// Beside the communication centers of the other factions; it opens the late creatures, so it is dear and not strong.
		constexpr float HealthShareOfTier2 = 0.8f;
		constexpr float ConstructionSeconds = 50.f;
		constexpr int32 Radixite = 1600;
		constexpr int32 Metal = 0;
	}
}

namespace PDBaseData
{
	/** Adds the buildings of the Purple Death to the table of the game state. */
	void AddBuildings(TMap<EBuildingExpansionType, FBxpData>& BuildingDataMap);

	/** Adds the weapon of the Glass Kiln, a copy of the Pak 40 with other numbers. */
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
}
