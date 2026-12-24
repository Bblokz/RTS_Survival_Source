// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Places on the test maps that more than one file of the automatic builder test works with. */
namespace WorldBuilderEditorTestPlaces
{
	inline const FVector2D BuildingPlace(3000.0, -16000.0);
	inline const FVector2D LandingPlace(0.0, -12000.0);
	inline const FVector2D BoxPlace(-24000.0, -19500.0);
	inline const FVector2D ReliefPlace(-15000.0, -12000.0);
	// The id of the variable that counts what happens in the trap, and what it must hold in the end.
	inline constexpr int32 TrapVariable = 1;
	inline constexpr int32 TrapPoints = 11;
	// Of those: for the unit that set the trap off. The others are for the empty trap after that.
	inline constexpr int32 TrapPointsForUnit = 1;

	// The triggers of the field test: strikes, orders, planes and what the players see. All of them begin with these words
	// and happen without the player.
	inline const TCHAR* const FieldTestName = TEXT("Field test");
	// Far from everybody, so that only the strike can hurt the enemy units there.
	inline const FVector2D StrikePlace(-4000.0, -27000.0);
	inline const FVector2D DropPlace(-15500.0, -17500.0);
	inline const FVector2D GiftPlace(-19000.0, 14000.0);
	inline const FVector2D DigPlace(-19000.0, -13000.0);
	inline const FVector2D CampPlace(12000.0, 25000.0);
	inline const FVector2D RallyPlace(18000.0, 25000.0);
	inline const FVector2D PitPlace(-19500.0, -9000.0);
	inline const FVector2D WayOutPlace(-24500.0, -9000.0);
	// The variable that collects what has worked, and what each part adds to it.
	inline constexpr int32 FieldVariable = 2;
	inline constexpr int32 PointsForStrike = 1;
	inline constexpr int32 PointsForRetreat = 2;
	inline constexpr int32 PointsForPlanes = 4;
	inline constexpr int32 PointsForUnits = 8;
	inline constexpr int32 PointsForPit = 16;
}
