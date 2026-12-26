// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ModeAbilityTypes.generated.h"

UENUM(BlueprintType)
enum class EModeAbilityType : uint8
{
	DefaultSniperOverwatch,
	ArtilleryMode,
	// Added at runtime by Tech_Flak88_GroundRole on the 8.8 cm Flak team weapon.
	Flak88GroundRole,
	// Unit variant batch 4. The values are card keys in Buttons_DataTableb (IdActivateMode / IdDisableMode), so
	// only append.
	// Wespe Camouflaged Nest: dig in under the camo nets; immobile with more range until the mode is left.
	WespeCamouflagedNest,
	// Harvest SU-76 Stork: the gun raised on its lift for more range.
	RaisedGunMount,
	// Sd.Kfz. 251/22 Haubitze: spades down, bins open; immobile with a faster reload until the mode is left.
	Sdkfz251HowitzerDeploy,
	// Puma rolling shields: the crew puts the hull's shields on the ground as cover; no behaviours.
	RollingShields,
	// Pz.Kpfw. IV mine plough: down it clears mines at half speed until the mode is left.
	MinePloughDown
};
