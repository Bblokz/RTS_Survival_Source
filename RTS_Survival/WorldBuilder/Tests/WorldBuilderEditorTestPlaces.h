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
	inline const TCHAR* const PlanesTestName = TEXT("the planes were here");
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
	// How often the event test calls that strike for the player.
	inline constexpr int32 CalledTimes = 1;
	inline const TCHAR* const TitleWords = TEXT("The last village");
	inline const TCHAR* const EndWords = TEXT("The village is safe. Well done, commander.");
	inline constexpr int32 FilmVariable = 4;
	inline constexpr int32 PointsForCapture = 1;

	// The triggers of the place test: actions that find their place in the match, at places of the tests above. All of them
	// begin with these words and happen without the player.
	inline const TCHAR* const PlaceTestName = TEXT("Place test");
	inline const TCHAR* const PlaceInRegion = TEXT("in the clearing");
	inline const TCHAR* const PlaceBetween = TEXT("between two points");
	inline const TCHAR* const PlaceOnLine = TEXT("on a line");
	inline const TCHAR* const PlaceOfForce = TEXT("at a force");
	inline const TCHAR* const PlaceOfFound = TEXT("at the nearest unit");
	inline const TCHAR* const PlaceOfEnemy = TEXT("at the enemy");
	inline const TCHAR* const PlaceOfNobody = TEXT("at nobody");
	inline constexpr int32 PlaceTests = 7;
	inline constexpr float PlaceTestMinutes = 0.2f;
	inline constexpr float EnemySearchMinutes = 0.05f;
	// The metal in each crate of the test; no two are the same.
	inline constexpr int32 RegionCrate = 110;
	inline constexpr int32 SameCrate = 120;
	inline constexpr int32 BetweenCrate = 130;
	inline constexpr int32 LineCrate = 140;

	// The triggers of the value test: units that an action has just made, and who attacked. All of them begin with these words
	// and happen without the player: an enemy tank appears beside units of the player.
	inline const TCHAR* const ValueTestName = TEXT("Value test");
	inline const TCHAR* const ValueOfMade = TEXT("a new enemy");
	inline const TCHAR* const ValueOfFlown = TEXT("a landing");
	inline const TCHAR* const ValueOfAttacker = TEXT("who attacks");
	inline const FVector2D DuelPlace(26000.0, -26000.0);
	inline const FVector2D DuelEnemyPlace(23500.0, -26000.0);

	// The triggers of the flow test: numbers, a timer, a wait and loops. All of them happen without the player.
	inline const TCHAR* const FlowTestName = TEXT("Flow test");
	inline const TCHAR* const FlowVariable = TEXT("Flow");
	inline const TCHAR* const FlowUnits = TEXT("Flow units");
	inline const TCHAR* const FlowMatching = TEXT("Flow matching");
	inline const TCHAR* const FlowTimer = TEXT("Fuse");
	// (1 + 2 + 3 of the rounds + 100 of the timer) x 10.
	inline constexpr int32 FlowResult = 1060;

	// The triggers of the order test: a row of orders for a tank, a patrol that is stopped, and a squad that goes into a
	// bunker. All of them happen without the player, far from the other tests.
	inline const TCHAR* const OrderTestName = TEXT("Order test");
	inline const TCHAR* const OrderRow = TEXT("a row");
	inline const TCHAR* const OrderPatrol = TEXT("a patrol");
	inline const TCHAR* const OrderEnter = TEXT("into the bunker");
	inline const TCHAR* const OrderVariable = TEXT("Orders");
	inline const FVector2D RowStart(7000.0, -24500.0);
	inline const FVector2D RowCorner(14500.0, -24500.0);
	inline const FVector2D RowFoe(14500.0, -30000.0);
	inline const FVector2D RowEnd(7000.0, -30500.0);
	inline const FVector2D PatrolStart(-30500.0, -29500.0);
	inline const FVector2D PatrolEnd(-25000.0, -29500.0);
	inline const FVector2D SquadStart(-30000.0, -19000.0);
	inline const FVector2D BunkerPlace(-30000.0, -15500.0);
	// The variable gets this for the squad in the bunker, and 1 each time the patrol comes to its far end.
	inline constexpr int32 PointsForBunker = 100;

	// The triggers of the event test: what happens to any unit, and what a player does. An enemy tank and squad appear and are
	// destroyed again; the play test does the rest in the name of the player.
	inline const TCHAR* const EventTestName = TEXT("Event test");
	inline const TCHAR* const EventTargets = TEXT("targets");
	inline const TCHAR* const EventLost = TEXT("a tank is lost");
	inline const TCHAR* const EventEnters = TEXT("somebody comes");
	inline const TCHAR* const EventAttacked = TEXT("somebody is hit");
	inline const TCHAR* const EventBuilt = TEXT("a base building");
	inline const TCHAR* const EventTrained = TEXT("a new unit");
	inline const TCHAR* const EventStarted = TEXT("training begins");
	inline const TCHAR* const EventResearched = TEXT("a technology");
	inline const TCHAR* const EventScavenged = TEXT("a wreck");
	inline const TCHAR* const EventStrike = TEXT("a strike");
	inline const FVector2D EventPlace(-9500.0, -22000.0);
	inline const FVector2D EventSquadPlace(-10500.0, -14500.0);

	// The co-op map: one crate for each of the two players, where nobody goes.
	inline const FVector2D CoopCratePlace(-26000.0, -24000.0);
	// Where the second player gets a squad that is destroyed again.
	inline const FVector2D CoopLossPlace(-29000.0, 27000.0);
	// What its intro and the flight of its trigger show, far from the headquarters of both players.
	inline const FVector2D CoopIntroPlace(0.0, 12000.0);
	inline const FVector2D CoopFlightPlace(0.0, -14000.0);
	// The intro, the flight and the title.
	inline constexpr int32 CoopFilms = 3;
	// The same map with a German enemy, and where its air drop lands, its wave comes and its strike falls. The transport of
	// the drop comes from the enemy base: a flight past the players would sometimes be shot down.
	inline const TCHAR* const GermanEnemyName = TEXT("WBCoopGermanTest");
	inline const FVector2D GermanDropPlace(9000.0, 15000.0);
	inline const FVector2D GermanWavePlace(0.0, -25000.0);
	inline const FVector2D GermanStrikePlace(30000.0, -28000.0);
}
