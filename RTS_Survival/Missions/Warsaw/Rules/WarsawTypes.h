// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "WarsawTypes.generated.h"

RTS_SURVIVAL_API DECLARE_LOG_CATEGORY_EXTERN(LogWarsaw, Log, All);

/** The three Polish pockets; the value is also the index into FWarsawState::Pockets. */
UENUM(BlueprintType)
enum class EWarsawPocket : uint8
{
	Brewery,
	Power,
	OldTown,
	None
};

/** Same values as the states of the pocket yards (WAR_Pocket_*). */
UENUM(BlueprintType)
enum class EWarsawPocketLife : uint8
{
	Hungry,
	Joined,
	Fallen
};

UENUM(BlueprintType)
enum class EWarsawRoad : uint8
{
	South,
	River,
	None
};

UENUM(BlueprintType)
enum class EWarsawStageId : uint8
{
	Praga,
	Vistula,
	Pockets,
	Citadel,
	Ended
};

UENUM(BlueprintType)
enum class EWarsawRaidTarget : uint8
{
	IslandNorth,
	IslandSouth,
	Power,
	Brewery,
	OldTown,
	Praga
};

/** One-time side targets of the mission. */
UENUM(BlueprintType)
enum class EWarsawSite : uint8
{
	WeighStation,
	AmmoDump,
	RailJunction,
	PalmHouse,
	Boats
};

UENUM(BlueprintType)
enum class EWarsawEventType : uint8
{
	StageStarted,
	// The food of the pockets starts to fall and the convoy schedule runs.
	HungerStarted,
	PocketJoined,
	PocketFallen,
	// A quarter of the food is left (once until it is fed again).
	PocketStarving,
	PocketFed,
	RoadChosen,
	ConvoyDeparts,
	RaidDeparts,
	SecondWayOpened,
	SiteDone,
	LateDivisionCalled,
	LateDivisionEnters,
	Breached,
	SiloBurns,
	SiloBurnt,
	GateGarrisonToCourt,
	Won,
	Lost
};

/** One thing the rules decided; only the fields that belong to its type are set. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawEventType Type = EWarsawEventType::StageStarted;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawStageId Stage = EWarsawStageId::Praga;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawPocket Pocket = EWarsawPocket::None;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawRoad Road = EWarsawRoad::None;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawRaidTarget Raid = EWarsawRaidTarget::Praga;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawSite Site = EWarsawSite::WeighStation;

	// Convoy number, raid weight or silo number (from 1).
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	int32 Number = 0;

	// Seconds until it happens, or the seed share (0-1) of a victory.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float Value = 0.f;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawPocketState
{
	GENERATED_BODY()

	// 1 = full.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warsaw", meta = (ClampMin = "0", ClampMax = "1"))
	float Food = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warsaw", meta = (ClampMin = "0"))
	int32 Trucks = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warsaw")
	EWarsawPocketLife Life = EWarsawPocketLife::Hungry;

	// A raid has dug in on its truck road.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warsaw")
	bool bIsBlocked = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsStarving = false;

	bool GetIsAlive() const { return Life != EWarsawPocketLife::Fallen; }
	bool GetHasJoined() const { return Life == EWarsawPocketLife::Joined; }
};

/** Where one raid goes and how heavy it is. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawRaidRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	EWarsawRaidTarget Target = EWarsawRaidTarget::Praga;

	// Chance against the other rows, and how many raid parties it is worth.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "1"))
	int32 Weight = 1;

	// Written by the layout import: the end of the raid's path.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FVector2D Place = FVector2D::ZeroVector;

	// Path of the layout asset the raid drives.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FName Path;
};

/** Every number of the mission clock. Seconds, shares of a full food store, cm. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawNumbers
{
	GENERATED_BODY()

	// Praga ends here even when the headquarters or the grain truck is not done.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clock")
	float PragaSeconds = 300.f;

	// Food falls from here on even when no landing is held, so waiting in Praga costs something.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clock")
	float LatestHungerSeconds = 840.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food", meta = (ClampMin = "0", ClampMax = "1"))
	float FoodAtStart = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food", meta = (ClampMin = "1"))
	float FullFoodSeconds = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food")
	float FoodPerTruck = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food")
	float FoodPerTruckWithBrewery = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food")
	float StarvingFood = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food", meta = (ClampMin = "1"))
	int32 TrucksToJoin = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Second Way")
	float DigSeconds = 480.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Second Way")
	float SecondWayEarliestSeconds = 1140.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys")
	int32 ConvoyCount = 10;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys")
	int32 TrucksPerConvoy = 3;

	// After the hunger starts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys")
	float FirstConvoySeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys", meta = (ClampMin = "1"))
	float ConvoySeconds = 120.f;

	// How long before a convoy its road is chosen and shown by the weigh station.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys")
	float ForecastSeconds = 60.f;

	// Chance of the road that last got through against 1 for the other road.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys", meta = (ClampMin = "0"))
	float ThroughRoadWeight = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Convoys", meta = (ClampMin = "1"))
	int32 SameRoadMostTimes = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Raids")
	float LandingRaidSeconds = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Raids", meta = (ClampMin = "1"))
	int32 ConvoysPerRaidPair = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Raids")
	float RaidPairDelaySeconds = 60.f;

	// The two raids of a pair end at least this far from each other.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Raids")
	float RaidPairApartCm = 15000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Raids")
	float PragaProbeSeconds = 960.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Raids")
	TArray<FWarsawRaidRow> Raids;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Late Division")
	float LateDivisionSeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Late Division")
	float LateDivisionWithoutJunctionSeconds = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vault")
	float VaultSeconds = 120.f;

	// Per joined pocket that still lives.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vault")
	float VaultSecondsPerPocket = 120.f;

	// After a breach by the second way.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vault")
	float GateGarrisonSeconds = 45.f;
};

/**
 * @brief The whole state of the mission clock. A checkpoint is one of these, so everything that must survive a jump
 * belongs in here and nowhere else.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawState
{
	GENERATED_BODY()

	static constexpr int32 PocketCount = 3;
	static constexpr int32 SiloCount = 4;
	static constexpr float NotYet = -1.f;

	FWarsawState()
	{
		Pockets.SetNum(PocketCount);
	}

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawStageId Stage = EWarsawStageId::Praga;

	// Seconds since the mission began.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float Clock = 0.f;

	// Seconds since the food began to fall; the convoys and raid pairs hang on this clock.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float HungerClock = NotYet;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsHqDeployed = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsGrainTruckCaptured = false;

	// Mission clock at which a landing was held.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float LandingHeldAt = NotYet;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawRaidTarget LandingRaid = EWarsawRaidTarget::IslandNorth;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsLandingRaidSent = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsPragaProbeSent = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	TArray<FWarsawPocketState> Pockets;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float DugSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsSecondWayOpen = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	int32 ConvoysSent = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	int32 RaidPairsSent = 0;

	// Chosen ForecastSeconds before the convoy leaves; None before that.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawRoad NextRoad = EWarsawRoad::None;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawRoad ThroughRoad = EWarsawRoad::None;

	// Roads of the convoys that left, oldest first.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	TArray<EWarsawRoad> Roads;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	TSet<EWarsawSite> Sites;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsNearCitadel = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsGateGarrisonDead = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsCourtGarrisonDead = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float LateDivisionCalledAt = NotYet;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsLateDivisionIn = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsBreached = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsBreachedBySecondWay = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsGateGarrisonInCourt = false;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float VaultTotal = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	float VaultLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bIsWon = false;

	// Kept in the state so that a jump and a replay roll the same dice.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	int32 Seed = 1;

	const FWarsawPocketState& GetPocket(const EWarsawPocket Pocket) const { return Pockets[static_cast<int32>(Pocket)]; }
	FWarsawPocketState& GetPocket(const EWarsawPocket Pocket) { return Pockets[static_cast<int32>(Pocket)]; }

	bool GetIsHungerRunning() const { return HungerClock >= 0.f && not bIsBreached; }
	bool GetIsVaultBurnt() const { return bIsBreached && VaultLeft <= 0.f; }
	bool GetIsOver() const { return Stage == EWarsawStageId::Ended; }
	bool GetIsLandingHeld() const { return LandingHeldAt >= 0.f; }
	bool GetIsSiteDone(const EWarsawSite Site) const { return Sites.Contains(Site); }
	/** @return Pockets that joined and still live. */
	int32 CountFriends() const;
	/** @return 0 whole, 1 burning, 2 burnt: the state of WAR_Silo_<Silo + 1>. */
	int32 GetSiloState(int32 Silo) const;
	/** @return The state of WAR_Weigh: 0 Harvest, 1 captured, 2 next convoy south road, 3 next convoy river road. */
	int32 GetWeighState() const;
	/** @return Share of the seed that is left, 0-1. */
	float GetSeedShare() const;
	/** @return The share in whole percent as the player reads it: rounded down, so that 59.7 % never looks like the 60 % of the next payout. */
	int32 GetShownSeedPercent() const;
};
