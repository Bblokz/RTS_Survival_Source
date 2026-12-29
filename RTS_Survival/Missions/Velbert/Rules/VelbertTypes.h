// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "VelbertTypes.generated.h"

RTS_SURVIVAL_API DECLARE_LOG_CATEGORY_EXTERN(LogVelbert, Log, All);

UENUM(BlueprintType)
enum class EVelbertStageId : uint8
{
	DarkStart,
	Lie1,
	Lie2,
	Lie3,
	// The inspection column looks at the ruins and drives home.
	GoHome,
	// The lie broke: the workshop is held until its tanks drive out.
	HoldWorkshop,
	Ended
};

/** Everything a spotter can report. The baskets belong to the Purple Death and may be missing on the map. */
UENUM(BlueprintType)
enum class EVelbertPlace : uint8
{
	Workshop,
	Lie1,
	Lie2,
	Lie3,
	Basket1,
	Basket2,
	Basket3,
	None
};

/** Same values as the states of VEL_Dummy_<lie>_<number>. */
UENUM(BlueprintType)
enum class EVelbertDummy : uint8
{
	EmptyPlot,
	Standing,
	StandingAndLit,
	Burnt
};

UENUM(BlueprintType)
enum class EVelbertSite : uint8
{
	ControlBunker,
	ObservationPost,
	BombGraveyard
};

UENUM(BlueprintType)
enum class EVelbertClue : uint8
{
	Attacked,
	WorkshopReported,
	WorkshopLit,
	UnitSeen
};

UENUM(BlueprintType)
enum class EVelbertEventType : uint8
{
	StageStarted,
	// The line of the next flight is known. Number = line, Value = seconds until the plane is there.
	FlightAnnounced,
	FlightStarted,
	PlaceReported,
	FlightOver,
	// The guns took a target. Value = seconds until they fire.
	SalvoAimed,
	// Number = shells.
	SalvoFired,
	// Nothing that was reported lies in reach, or the guns are on the road.
	NothingToShell,
	BlackoutOrdered,
	BlackoutChanged,
	LieSwitched,
	DummyRaised,
	DummyLost,
	LieFallen,
	// Number = the place they drive to (0-2).
	GunsLeave,
	GunsReady,
	AttackDeparts,
	TruckDeparts,
	TruckLost,
	SiteDone,
	BridgeMended,
	MillLost,
	// Value = seconds until the column comes.
	ColumnAnnounced,
	ColumnEnters,
	ClueFound,
	ColumnGone,
	LieBroken,
	WorkshopSafe,
	Won,
	Lost,
	// A tank of the workshop is ready. Number = 1 for the first.
	TankRepaired,
	// Told once: no mill works, because of the blackout or because none stands.
	RepairPaused
};

/** One thing the rules decided; only the fields that belong to its type are set. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertEventType Type = EVelbertEventType::StageStarted;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertStageId Stage = EVelbertStageId::DarkStart;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertPlace Place = EVelbertPlace::None;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertSite Site = EVelbertSite::ControlBunker;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertClue Clue = EVelbertClue::Attacked;

	// Line, shells, gun place, attack or dummy number, or how many clues there are now; see the event type.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 Number = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float Value = 0.f;
};

/** One line a spotter plane can fly. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertFlightLine
{
	GENERATED_BODY()

	// Written by the layout import: x north, y east, cm.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FVector2D> Points;
};

/** Which lines are flown in a stage, in turn; after the last the row starts again. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertStageFlights
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	EVelbertStageId Stage = EVelbertStageId::DarkStart;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<int32> Lines;
};

/** What makes a place glow and when a glow is seen. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertGlowNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float WorkshopLit = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float WorkshopDark = 5.f;

	// Ring lights and the train.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float LieRing = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float PerDummy = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float Basket = 120.f;

	// A place darker than this is never reported.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float LeastSeen = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glow")
	float BlackoutSeconds = 3.f;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertFlightNumbers
{
	GENERATED_BODY()

	// Mission clock at which the first plane is there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights")
	float FirstSeconds = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights", meta = (ClampMin = "30"))
	float EverySeconds = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights")
	float AnnounceSeconds = 25.f;

	// Added to AnnounceSeconds while the observation post is ours.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights")
	float ObservationSeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights", meta = (ClampMin = "100"))
	float PlaneCms = 4500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights")
	float SightCm = 12000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights")
	TArray<FVelbertFlightLine> Lines;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flights")
	TArray<FVelbertStageFlights> Stages;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertGunNumbers
{
	GENERATED_BODY()

	// From the nearest howitzer to the target. Slightly more than 300 m, so that the first place reaches all three mills.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	float RangeCm = 30500.f;

	// From the report to the first shot.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	float AimSeconds = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	int32 Shells = 6;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	int32 ShellsPerTruck = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	int32 LeastShells = 2;

	// Ammunition trucks; none drives while the guns do.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	float FirstTruckSeconds = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns", meta = (ClampMin = "10"))
	float TruckEverySeconds = 110.f;

	// The first truck to a new gun place.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	float TruckAfterMoveSeconds = 30.f;

	// The guns count as in place after this long, whatever happened on the road.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	float LongestMoveSeconds = 230.f;

	// Written by the layout import: the middle of VEL_GunPlace_1..3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	TArray<FVector2D> Places;

	static constexpr int32 PadsPerPlace = 3;

	// Written by the layout import: where the single howitzers stand, three per place in the order of Places.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guns")
	TArray<FVector2D> Pads;
};

/** How sure Shield becomes that a lie is a destroyed base: 0-100. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertConvictionNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float Full = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float PerDummy = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float PerWreck = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float MostFromWrecks = 40.f;

	// Shield troops alone in the ring.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float AlonePerSecond = 2.f;

	// No dummy stands and nobody fights there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float EmptyPerSecond = 1.f;

	// So that the mission never stands still: after this long in a stage every second counts, whatever the player does.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float PatienceSeconds = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conviction")
	float ImpatientPerSecond = 0.5f;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertAttackNumbers
{
	GENERATED_BODY()

	// After the stage of the lie began.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	float FirstSeconds = 110.f;

	// For each lie on top of that, so that a shorter road does not bring its attacks earlier.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	TArray<float> LaterSeconds;

	// A smaller one follows while the lie still stands.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks", meta = (ClampMin = "30"))
	float AgainSeconds = 210.f;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertColumnNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column")
	float WarnSeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column", meta = (ClampMin = "1"))
	int32 CluesToBreak = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column")
	int32 CluesPerAttack = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column", meta = (ClampMin = "1"))
	float LitSecondsPerClue = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column", meta = (ClampMin = "1"))
	float SeenSecondsPerClue = 10.f;

	// After such a clue this many seconds in sight do not count: the player hears of it and gets the time to move the unit away.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column", meta = (ClampMin = "0"))
	float SeenGraceSeconds = 15.f;

	// Hold the workshop this long after the lie broke.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Column")
	float HoldSeconds = 360.f;
};

/** The workshop gives tanks back: every lit mill works on the next one. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertRepairNumbers
{
	GENERATED_BODY()

	// Per second, for every mill that stands and is lit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repair", meta = (ClampMin = "0"))
	float PointsPerMill = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repair", meta = (ClampMin = "1"))
	float PointsPerTank = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Repair", meta = (ClampMin = "0"))
	int32 MostTanks = 6;
};

/** Every number of the mission clock. Seconds and cm. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertGlowNumbers Glow;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertFlightNumbers Flights;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertGunNumbers Guns;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertConvictionNumbers Conviction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertAttackNumbers Attacks;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertColumnNumbers Column;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertRepairNumbers Repair;

	// Written by the layout import: the middle of every place, by EVelbertPlace.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FVector2D> Places;

	// Written by the layout import: the three mills. The workshop is a target as long as one of them stands in reach.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FVector2D> Mills;
};

/** One of the three false works. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertLieState
{
	GENERATED_BODY()

	static constexpr int32 DummyCount = 4;

	FVelbertLieState();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bIsLit = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bHasFallen = false;

	// Never StandingAndLit in here: that is Standing with bIsLit, see GetDummyState.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<EVelbertDummy> Dummies;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float Conviction = 0.f;

	// Conviction that came from wrecks; it has an upper limit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float FromWrecks = 0.f;

	int32 CountStanding() const;
	/** @return The state of VEL_Dummy_<lie>_<Index + 1>. */
	EVelbertDummy GetDummyState(int32 Index) const;
	/** @return The state of VEL_Lie_<n>: 0 dark, 1 lit, 2 fallen. */
	int32 GetActorState() const { return bHasFallen ? 2 : bIsLit ? 1 : 0; }
};

/** The spotter plane: known, in the air, or still far away. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertFlightState
{
	GENERATED_BODY()

	// Mission clock at which the next plane is at the start of its line.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float StartsAt = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 Line = 0;

	// How many flights this stage has had; picks the next line.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 FlownInStage = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsAnnounced = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsFlying = false;

	// How far along its line, cm.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float FlownCm = 0.f;

	// What this flight reported, with the glow it had then.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	TMap<EVelbertPlace, float> Reports;
};

/** The howitzers and their next salvo. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertGunState
{
	GENERATED_BODY()

	// Index of the gun place they stand at or drive to.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 Place = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float MovingSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsDestroyed = false;

	// By howitzer, in the order of the pads. True = destroyed: its pad reaches nothing any more. Empty = all stand.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	TArray<bool> LostGuns;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertPlace Target = EVelbertPlace::None;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float AimLeft = 0.f;

	// Shot since the last salvo.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 TrucksLost = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float NextTruckAt = 0.f;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertColumnState
{
	GENERATED_BODY()

	// Seconds until it comes; only counts in the last stage.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float WarnLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsOnMap = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsGone = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 Clues = 0;

	// Only means something when there is one. The film of the broken lie names it.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertClue LastClue = EVelbertClue::WorkshopLit;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float LitSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float SeenSeconds = 0.f;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertRepairState
{
	GENERATED_BODY()

	// For the next tank.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float Points = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 TanksDone = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsPauseTold = false;
};

/**
 * @brief The whole state of the mission clock. A checkpoint is one of these, so everything that must survive a jump
 * belongs in here and nowhere else.
 */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertState
{
	GENERATED_BODY()

	static constexpr int32 LieCount = 3;
	static constexpr int32 MillCount = 3;
	static constexpr int32 BasketCount = 3;
	static constexpr float NotYet = -1.f;

	FVelbertState();

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	EVelbertStageId Stage = EVelbertStageId::DarkStart;

	// Seconds since the mission began.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float Clock = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float StageClock = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsHqDeployed = false;

	// What the player wants; the valley follows BlackoutSeconds later.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bWantsBlackout = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsDark = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float SwitchLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	TArray<FVelbertLieState> Lies;

	// True = destroyed.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	TArray<bool> LostMills;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	TArray<bool> LitBaskets;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	TSet<EVelbertSite> Sites;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsBridgeMended = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	FVelbertFlightState Flight;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	FVelbertGunState Guns;

	// In the present stage.
	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	int32 AttacksSent = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	FVelbertColumnState Column;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	FVelbertRepairState Repair;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsLieBroken = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	float HoldLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsHqLost = false;

	UPROPERTY(BlueprintReadOnly, Category = "Velbert")
	bool bIsWon = false;

	bool GetIsOver() const { return Stage == EVelbertStageId::Ended; }
	bool GetIsSiteDone(const EVelbertSite Site) const { return Sites.Contains(Site); }
	/** @return Index of the lie this stage is about, or INDEX_NONE. */
	int32 GetActiveLie() const { return GetLieOfStage(Stage); }
	int32 CountStandingMills() const;
	/** @return The state of VEL_Mill_<Index + 1>: 0 lit, 1 dark, 2 destroyed. */
	int32 GetMillState(int32 Index) const;
	/** @return The state of VEL_Evacuation: 0 repair, 1 ready, 2 gone. */
	int32 GetEvacuationState() const;
	/** @return The state of VEL_GunPlace_<Index + 1>: 0 empty, 1 in use, 2 destroyed. */
	int32 GetGunPlaceState(int32 Index) const;

	static int32 GetLieOfStage(EVelbertStageId Stage);
	static EVelbertPlace GetPlaceOfLie(int32 Lie);
	/** @return Index of the lie, or INDEX_NONE for a place that is none. */
	static int32 GetLieOfPlace(EVelbertPlace Place);
	static int32 GetBasketOfPlace(EVelbertPlace Place);
};
