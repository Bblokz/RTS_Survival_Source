// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "CrewEscapeTypes.generated.h"

// RTS_CREW lines of the crew escape (subsystem and the vehicle hooks that build its requests).
RTS_SURVIVAL_API DECLARE_LOG_CATEGORY_EXTERN(LogRTSCrewEscape, Log, All);

/** Where on a wreck a crew member gets out; matches the <Kind> part of the CrewHatch_<Kind>_<n> socket names. */
UENUM(BlueprintType)
enum class ECrewHatchKind : uint8
{
	TurretTop,
	TurretRear,
	HullTop,
	Belly,
	Rear,
	Side,
	Door,
	OpenTop,
	// Not a socket: the open turret ring (hull socket T_0) after a cook-off threw the turret.
	TurretRing,
};

/** How many crew can survive a vehicle; see GetCrewEscapeSizeClass and Docs/Units/Vehicles/VehicleCrewEscape.md. */
UENUM(BlueprintType)
enum class ECrewEscapeSizeClass : uint8
{
	// Trains and anything else without a crew that could bail out.
	None,
	VerySmall,
	Light,
	Medium,
	Heavy,
	// Two loaders: the biggest crews.
	SpecialHeavy,
};

/** The kind of vehicle death, which decides which hatches can still be used. */
UENUM(BlueprintType)
enum class ECrewEscapeDeathKind : uint8
{
	Regular,
	AmmoCookOff,
	FuelExplosion,
};

/** Everything the escape needs from the dead vehicle, read as it dies: the vehicle may be gone when its wreck spawns. */
struct FCrewEscapeRequest
{
	ECrewEscapeSizeClass SizeClass = ECrewEscapeSizeClass::None;
	ECrewEscapeDeathKind DeathKind = ECrewEscapeDeathKind::Regular;
	// The wreck turret is thrown off (cook-off or big blast): its hatches leave with it.
	bool bTurretThrown = false;
	bool bIsSovietCrew = false;
	uint8 OwningPlayer = 0;
	// Unseen deaths skip the animations: the soldiers appear where they would have ended up.
	bool bIsSeen = true;
	ETankSubtype TankSubtype = ETankSubtype::Tank_None;
	FString VehicleName;
	// Set once a spawned actor of this death took the escape: a death can spawn several actors.
	bool bConsumed = false;
	// Set when the death asked for a wreck spawn (it may load async): no wreck-less fallback is needed then.
	bool bWreckSpawnPending = false;
	// Where the vehicle died, for deaths that leave no wreck (HQ trucks): the crew is thrown clear around it.
	FTransform VehicleTransform = FTransform::Identity;
	// The chassis outline in the vehicle's yaw-only frame, for the same deaths.
	FBox VehicleFootprintBox = FBox(FVector(-250.f), FVector(250.f));
};

namespace CrewEscapeTypes
{
	/** @return The size class the user's survivor table uses for this subtype. */
	RTS_SURVIVAL_API ECrewEscapeSizeClass GetCrewEscapeSizeClass(ETankSubtype TankSubtype);

	/** @return Most crew that can survive a vehicle of this class. */
	RTS_SURVIVAL_API int32 GetMaxSurvivors(ECrewEscapeSizeClass SizeClass);

	/**
	 * @brief Reads a hatch socket name.
	 * @param SocketName A socket name such as CrewHatch_TurretTop_0.
	 * @param OutKind The kind in the name.
	 * @return False when the name is not a crew hatch.
	 */
	RTS_SURVIVAL_API bool TryParseHatchSocketName(FName SocketName, ECrewHatchKind& OutKind);

	RTS_SURVIVAL_API FString GetHatchKindName(ECrewHatchKind Kind);
	RTS_SURVIVAL_API FString GetSizeClassName(ECrewEscapeSizeClass SizeClass);
	RTS_SURVIVAL_API FString GetDeathKindName(ECrewEscapeDeathKind DeathKind);

	// Prefix of every crew hatch socket.
	inline const TCHAR* HatchSocketPrefix = TEXT("CrewHatch_");
}
