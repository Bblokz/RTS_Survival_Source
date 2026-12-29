// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "CoopParisData.generated.h"

class ASquadController;
class UPurpleDeathTuning;

/** What one difficulty level changes. */
USTRUCT()
struct FCoopParisLevel
{
	GENERATED_BODY()

	// Radixite that each player has when the match begins.
	UPROPERTY(EditAnywhere, Category="Players", meta=(ClampMin="0"))
	int32 Radixite = 600;
	// Metal that each player has when the match begins.
	UPROPERTY(EditAnywhere, Category="Players", meta=(ClampMin="0"))
	int32 Metal = 200;
	// Vehicle parts that each player has when the match begins.
	UPROPERTY(EditAnywhere, Category="Players", meta=(ClampMin="0"))
	int32 VehicleParts = 100;

	// Points the Soviets can lose before they break and the mother nest appears. More = longer match. 800 points at 1 point a
	// second are 13 minutes 20 seconds with two crowns.
	UPROPERTY(EditAnywhere, Category="Hold", meta=(ClampMin="1"))
	float Hold = 800.f;

	// How fast the growth of a nest spreads over open ground, in cm per second. 50 = half a metre. More = crowns are swallowed sooner.
	// Not for the mother nest.
	UPROPERTY(EditAnywhere, Category="Purple Death", meta=(ClampMin="1"))
	float FrontCmPerSecond = 50.f;

	// Income of the Soviet base, harvested and steady. 1 = as in a normal skirmish, 1.5 = half as much again.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="0"))
	float SovietIncome = 1.f;
	// Most Soviet fighting units alive at once; a squad or a vehicle counts as one, garrisons included. At the limit the base trains no
	// more. Until the players hold two crowns only 75 % of it counts.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="1"))
	int32 SovietArmyLimit = 40;
	// Multiplies the size of all garrisons, counterattacks and raids below under Soviets. 1 = as written there, 1.4 = 40 % more units.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="0.1"))
	float SovietStrength = 1.f;
	// Multiplies the time between raids and between counterattacks below under Soviets. 0.75 = they come a quarter sooner; more = more rest.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="0.1"))
	float SovietPauses = 1.f;
};

USTRUCT()
struct FCoopParisHoldNumbers
{
	GENERATED_BODY()

	// Points a second that the hold loses while the players hold two crowns. One crown takes nothing.
	UPROPERTY(EditAnywhere, Category="Hold")
	float LossOfTwoCrowns = 1.f;
	// Points a second that the hold loses while the players hold all three crowns.
	UPROPERTY(EditAnywhere, Category="Hold")
	float LossOfThreeCrowns = 2.f;
	// Points that the hold loses once, when the Soviet headquarters is destroyed.
	UPROPERTY(EditAnywhere, Category="Hold")
	float LossOfSovietHeadquarters = 200.f;
	// Share of the hold at which the first nest wakes. 0.75 = when a quarter of the hold is gone. The nest opens at the crown that the
	// players have held longest.
	UPROPERTY(EditAnywhere, Category="Hold")
	float FirstNest = 0.75f;
	// Share of the hold at which the second nest wakes. It has to be lower than for the first. The metro squads are lost if not freed by then.
	UPROPERTY(EditAnywhere, Category="Hold")
	float SecondNest = 0.5f;
	// Share of the hold at which the third nest wakes. It has to be lower than for the second.
	UPROPERTY(EditAnywhere, Category="Hold")
	float ThirdNest = 0.25f;
	// Seconds of shaking ground before a nest opens. More = more time to pull units away.
	UPROPERTY(EditAnywhere, Category="Hold")
	float NestWarningSeconds = 30.f;
	// Shortest time between two nests, in seconds, however fast the hold falls. When the hold is empty the rest open at once.
	UPROPERTY(EditAnywhere, Category="Hold")
	float SecondsBetweenNests = 60.f;
	// Share of the circle of a crown under growth, from which the crown is swallowed: it then counts for nobody and cannot be captured.
	// 0.5 = half the circle. More = crowns stay in play longer.
	UPROPERTY(EditAnywhere, Category="Hold", meta=(ClampMin="0", ClampMax="1"))
	float SwallowedShare = 0.5f;
	// Off = a swallowed crown counts for nobody. On = a way out for players who cannot kill a nest: once it has been open for Old Nest
	// Seconds, the swallowed crown beside it counts again if its flag is theirs.
	UPROPERTY(EditAnywhere, Category="Hold")
	bool bDrainsBesideOldNest = false;
	// Only with Drains Beside Old Nest: seconds that a nest has to be open before the crown beside it counts again.
	UPROPERTY(EditAnywhere, Category="Hold", meta=(ClampMin="0"))
	float OldNestSeconds = 240.f;
	// Only with Drains Beside Old Nest: points a second that the hold loses when two crowns count only because of it.
	UPROPERTY(EditAnywhere, Category="Hold", meta=(ClampMin="0"))
	float LossBesideOldNest = 0.5f;
};

/** The Soviets on Normal, in units and seconds. Each level scales them with SovietStrength and SovietPauses. */
USTRUCT()
struct FCoopParisSovietNumbers
{
	GENERATED_BODY()

	// Soviet units that stand at the Arc and at the Invalides when the match begins, at each of them.
	UPROPERTY(EditAnywhere, Category="Garrisons", meta=(ClampMin="0"))
	int32 HomeGarrison = 6;
	// Soviet units that stand at the Tower when the match begins. It is meant for both players together.
	UPROPERTY(EditAnywhere, Category="Garrisons", meta=(ClampMin="0"))
	int32 TowerGarrison = 8;
	// Soviet squads at the door of the last metro station.
	UPROPERTY(EditAnywhere, Category="Garrisons", meta=(ClampMin="0"))
	int32 MetroGuards = 2;

	// Units in a group that takes a crown back. One less until the players hold two crowns.
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="1"))
	int32 Counterattack = 4;
	// Units that a counterattack gets on top for each nest that has opened, until the third one opens.
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="0"))
	int32 MorePerNest = 1;
	// Units in a counterattack once the third nest has opened. It replaces the two numbers above.
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="1"))
	int32 LastCounterattack = 4;
	// Seconds between two counterattacks. Half as long again until the players hold two crowns. Less = more pressure on the crowns.
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="10"))
	float CounterattackSeconds = 160.f;

	// Units in a raid on a base. Both player bases are raided at the same time, each by this many. 0 = no raids.
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="0"))
	int32 Raid = 3;
	// Seconds from the arrival of the players until the first raid leaves.
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="0"))
	float FirstRaidSeconds = 150.f;
	// Seconds between two raids. Less = more pressure on the bases.
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="30"))
	float RaidSeconds = 330.f;
	// Seconds that the raid on the northern base leaves later, because its road is shorter. The difficulty does not change it.
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="0"))
	float NorthRaidDelaySeconds = 35.f;
};

USTRUCT()
struct FCoopParisCameraNumbers
{
	GENERATED_BODY()

	// How far the camera can go north and south from the middle of the map, in cm. 24000 = 240 m.
	UPROPERTY(EditAnywhere, Category="Camera", meta=(ClampMin="1000"))
	float LimitXCm = 24000.f;
	// How far the camera can go east and west from the middle of the map, in cm. The fog of war may stop it sooner.
	UPROPERTY(EditAnywhere, Category="Camera", meta=(ClampMin="1000"))
	float LimitYCm = 35000.f;
};

USTRUCT()
struct FCoopParisGrowthNumbers
{
	GENERATED_BODY()

	// How far the growth of a nest can spread, in cm. 9000 = 90 m. The Soviets also keep their groups out of this distance.
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float NestReachCm = 9000.f;
	// How far the growth of the mother nest spreads before its first surge, in cm. 11000 = 110 m.
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float HeartReachCm = 11000.f;
	// How much further the growth of the mother nest reaches after each surge, in cm.
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float SurgeStepCm = 2000.f;
	// The growth of the mother nest never reaches further than this, in cm. 15000 = 150 m. After that it surges no more.
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float SurgeCapCm = 15000.f;
	// Seconds between two surges of the mother nest. Less = its growth reaches its limit sooner.
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float SurgeSeconds = 40.f;
};

/** What a crown does for the players while they hold it. */
USTRUCT()
struct FCoopParisGiftNumbers
{
	GENERATED_BODY()

	// Tower: how far both players see around it while they hold it, in cm. 12000 = 120 m.
	UPROPERTY(EditAnywhere, Category="Gifts")
	float TowerSightCm = 12000.f;
	// Arc: seconds until a player can use its free air strike again. Each player has a strike of their own.
	UPROPERTY(EditAnywhere, Category="Gifts")
	float StrikeSeconds = 180.f;
	// Invalides: the players' vehicles and soldiers are healed within this distance, in cm. 4000 = 40 m.
	UPROPERTY(EditAnywhere, Category="Gifts")
	float RepairRadiusCm = 4000.f;
	// Invalides: share of full health that a unit gets back each second. 0.015 = 1.5 %, so 67 seconds from nearly dead to full.
	UPROPERTY(EditAnywhere, Category="Gifts")
	float RepairShare = 0.015f;
	// Invalides: seconds without a fight before a unit is healed.
	UPROPERTY(EditAnywhere, Category="Gifts")
	float SecondsOutOfCombat = 6.f;
};

USTRUCT()
struct FCoopParisMetroNumbers
{
	GENERATED_BODY()

	// A unit of a player that comes this close to the last metro station discovers it, in cm. 2500 = 25 m.
	UPROPERTY(EditAnywhere, Category="Metro")
	float FindRadiusCm = 2500.f;
	// Players' infantry has to stand this close to the door to open it, in cm. A Soviet unit within the same distance blocks it.
	UPROPERTY(EditAnywhere, Category="Metro")
	float HoldRadiusCm = 900.f;
	// Seconds that infantry has to stand at the door to free the metro squads. The time runs back slowly while nobody stands there.
	UPROPERTY(EditAnywhere, Category="Metro")
	float HoldSeconds = 20.f;
};

/** @brief Every number and class of Coop_Paris in one asset, so the match can be tuned without code. */
UCLASS()
class UCoopParisData : public UDataAsset
{
	GENERATED_BODY()

public:
	UCoopParisData();

	/** @return The asset of the map; the built-in numbers when it is missing, with an error in the log. */
	static UCoopParisData* Load();

	const FCoopParisLevel& GetLevel(ERTSGameDifficulty Difficulty) const;

	// How hard the nests and the mother nest are: health, healing, spines, swallowed vehicles. Open this asset to change them. Without it
	// the project settings (RTS Purple Death) count, with an error in the log.
	UPROPERTY(EditAnywhere, Category="Nests")
	TObjectPtr<UPurpleDeathTuning> NestTuning;

	// All numbers that depend on the difficulty of the match. A missing level uses the built-in Normal values.
	UPROPERTY(EditAnywhere, Category="Difficulty")
	TMap<ERTSGameDifficulty, FCoopParisLevel> Levels;

	UPROPERTY(EditAnywhere, Category="Rules")
	FCoopParisHoldNumbers Hold;
	UPROPERTY(EditAnywhere, Category="Rules")
	FCoopParisGrowthNumbers Growth;
	UPROPERTY(EditAnywhere, Category="Rules")
	FCoopParisGiftNumbers Gifts;
	UPROPERTY(EditAnywhere, Category="Rules")
	FCoopParisMetroNumbers Metro;
	UPROPERTY(EditAnywhere, Category="Rules")
	FCoopParisSovietNumbers Soviets;
	UPROPERTY(EditAnywhere, Category="Rules")
	FCoopParisCameraNumbers Camera;

	// The squad that each player gets from the last metro station.
	UPROPERTY(EditAnywhere, Category="Classes")
	TSoftClassPtr<ASquadController> BurrowerSquad;

private:
	FCoopParisLevel M_Fallback;
};
