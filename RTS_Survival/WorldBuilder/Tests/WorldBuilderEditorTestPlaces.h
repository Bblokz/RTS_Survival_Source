// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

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

	// The triggers of the atmosphere test: how the map looks and sounds, and ranks, repairs, ore and energy. All of them begin
	// with these words and happen without the player; the play test hurts the units and empties the ore.
	inline const TCHAR* const AtmosphereTestName = TEXT("Atmosphere test");
	// Units of the player, with lights that are off at the start and hidden fog around them.
	inline const FVector2D CarePlace(-17000.0, -26500.0);
	inline const FVector2D LightsOffPlace(-12000.0, 27000.0);
	inline const FVector2D OrePlace(-5000.0, 27000.0);
	inline const FVector2D FreezePlace(3000.0, 27000.0);
	inline constexpr int32 CareRank = 3;
	inline constexpr int32 RepairedPercent = 90;
	inline constexpr EWorldBuilderAmbience LastAmbience = EWorldBuilderAmbience::Horror;
	inline constexpr int32 LastSunHeight = 30;
	inline constexpr int32 LastSunYaw = 120;
	inline constexpr int32 AtmosphereVariable = 3;
	inline constexpr int32 PointsForRepair = 1;
	inline constexpr int32 PointsForLowOre = 2;
	inline constexpr int32 PointsForNoOre = 4;
	inline constexpr int32 PointsForEnergy = 8;

	// The triggers of the film test: a camera flight, a title, the end screen, a crate, strikes and a capture point. All of
	// them begin with these words and happen without the player; the play test captures the bunker.
	inline const TCHAR* const FilmTestName = TEXT("Film test");
	// Far from the enemy, so that the bunker shoots at nobody the other tests count.
	inline const FVector2D CapturePlace(-25000.0, 14000.0);
	inline const FVector2D CratePlace(-12000.0, 16000.0);
	// Strikes for the player at the edges of the map, where nobody else is.
	inline const FVector2D MinePlace(-32000.0, 4000.0);
	inline const FVector2D FirePlace(-32000.0, 28000.0);
	inline const FVector2D JumpPlace(31000.0, 28000.0);
	// What lands there goes round the stops.
	inline const FVector2D AirPatrolPlace(24000.0, 12000.0);
	inline const FVector2D AirPatrolStops[] = {FVector2D(24000.0, 16000.0), FVector2D(20500.0, 12000.0)};
	inline const FVector2D FlightPlace(0.0, 20000.0);
	inline constexpr int32 TestFlight = 1;
	inline constexpr int32 CrateAmount = 250;
	inline constexpr EWorldBuilderStrike GivenStrike = EWorldBuilderStrike::FireBarrage;
	inline constexpr int32 GivenTimes = 2;
	inline const TCHAR* const TitleWords = TEXT("The last village");
	inline const TCHAR* const EndWords = TEXT("The village is safe. Well done, commander.");
	inline constexpr int32 FilmVariable = 4;
	inline constexpr int32 PointsForCapture = 1;

	// The co-op map: one crate for each of the two players, where nobody goes.
	inline const FVector2D CoopCratePlace(-26000.0, -24000.0);
}
