// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

#include "CoopParisData.generated.h"

class ASquadController;

/** What one difficulty level changes. */
USTRUCT()
struct FCoopParisLevel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Players", meta=(ClampMin="0"))
	int32 Radixite = 600;
	UPROPERTY(EditAnywhere, Category="Players", meta=(ClampMin="0"))
	int32 Metal = 200;
	UPROPERTY(EditAnywhere, Category="Players", meta=(ClampMin="0"))
	int32 VehicleParts = 100;

	UPROPERTY(EditAnywhere, Category="Hold", meta=(ClampMin="1"))
	float Hold = 800.f;

	UPROPERTY(EditAnywhere, Category="Purple Death", meta=(ClampMin="1"))
	float FrontCmPerSecond = 50.f;

	// Income of the Soviet base compared with a normal skirmish.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="0"))
	float SovietIncome = 1.f;
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="1"))
	int32 SovietArmyLimit = 40;
	// Multiplies every number of units in FCoopParisSovietNumbers.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="0.1"))
	float SovietStrength = 1.f;
	// Multiplies every wait in FCoopParisSovietNumbers.
	UPROPERTY(EditAnywhere, Category="Soviets", meta=(ClampMin="0.1"))
	float SovietPauses = 1.f;
};

USTRUCT()
struct FCoopParisHoldNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Hold")
	float LossOfTwoCrowns = 1.f;
	UPROPERTY(EditAnywhere, Category="Hold")
	float LossOfThreeCrowns = 2.f;
	UPROPERTY(EditAnywhere, Category="Hold")
	float LossOfSovietHeadquarters = 200.f;
	// Share of the hold at which each nest wakes, the first one first.
	UPROPERTY(EditAnywhere, Category="Hold")
	float FirstNest = 0.75f;
	UPROPERTY(EditAnywhere, Category="Hold")
	float SecondNest = 0.5f;
	UPROPERTY(EditAnywhere, Category="Hold")
	float ThirdNest = 0.25f;
	UPROPERTY(EditAnywhere, Category="Hold")
	float NestWarningSeconds = 30.f;
	UPROPERTY(EditAnywhere, Category="Hold")
	float SecondsBetweenNests = 60.f;
	// A crown with more of its circle under growth than this counts for nobody.
	UPROPERTY(EditAnywhere, Category="Hold", meta=(ClampMin="0", ClampMax="1"))
	float SwallowedShare = 0.5f;
};

/** The Soviets on Normal, in units and seconds. Each level scales them with SovietStrength and SovietPauses. */
USTRUCT()
struct FCoopParisSovietNumbers
{
	GENERATED_BODY()

	// Units that stand at a crown of one player, and at the Tower, which needs both players.
	UPROPERTY(EditAnywhere, Category="Garrisons", meta=(ClampMin="0"))
	int32 HomeGarrison = 6;
	UPROPERTY(EditAnywhere, Category="Garrisons", meta=(ClampMin="0"))
	int32 TowerGarrison = 8;
	// Squads at the door of the last metro station.
	UPROPERTY(EditAnywhere, Category="Garrisons", meta=(ClampMin="0"))
	int32 MetroGuards = 2;

	// A group that takes a crown back: more units for each open nest until the last one, then a weaker army.
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="1"))
	int32 Counterattack = 4;
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="0"))
	int32 MorePerNest = 1;
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="1"))
	int32 LastCounterattack = 4;
	UPROPERTY(EditAnywhere, Category="Counterattacks", meta=(ClampMin="10"))
	float CounterattackSeconds = 160.f;

	// Raids leave for both player bases together, equally strong. Counted from the arrival of the players.
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="0"))
	int32 Raid = 3;
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="0"))
	float FirstRaidSeconds = 150.f;
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="30"))
	float RaidSeconds = 330.f;
	// The road to the northern base is shorter, so its raid leaves this much later.
	UPROPERTY(EditAnywhere, Category="Raids", meta=(ClampMin="0"))
	float NorthRaidDelaySeconds = 35.f;
};

USTRUCT()
struct FCoopParisCameraNumbers
{
	GENERATED_BODY()

	// The camera stays within this distance of the middle, north and south. The fog square alone lets it look past the edge of play.
	UPROPERTY(EditAnywhere, Category="Camera", meta=(ClampMin="1000"))
	float LimitXCm = 24000.f;
	// East and west keep the limit of the fog square.
	UPROPERTY(EditAnywhere, Category="Camera", meta=(ClampMin="1000"))
	float LimitYCm = 35000.f;
};

USTRUCT()
struct FCoopParisGrowthNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Purple Death")
	float NestReachCm = 9000.f;
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float HeartReachCm = 11000.f;
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float SurgeStepCm = 2000.f;
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float SurgeCapCm = 15000.f;
	UPROPERTY(EditAnywhere, Category="Purple Death")
	float SurgeSeconds = 40.f;
};

/** What a crown does for the players while they hold it. */
USTRUCT()
struct FCoopParisGiftNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Gifts")
	float TowerSightCm = 12000.f;
	UPROPERTY(EditAnywhere, Category="Gifts")
	float StrikeSeconds = 180.f;
	UPROPERTY(EditAnywhere, Category="Gifts")
	float RepairRadiusCm = 4000.f;
	// Share of full health per second.
	UPROPERTY(EditAnywhere, Category="Gifts")
	float RepairShare = 0.015f;
	UPROPERTY(EditAnywhere, Category="Gifts")
	float SecondsOutOfCombat = 6.f;
};

USTRUCT()
struct FCoopParisMetroNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Metro")
	float FindRadiusCm = 2500.f;
	UPROPERTY(EditAnywhere, Category="Metro")
	float HoldRadiusCm = 900.f;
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
