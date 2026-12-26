// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

#include "WarsawData.generated.h"

class ASurrenderingCargoTruck;
class UConvoyDefinition;
class USoundBase;
class UWarsawDeathTuning;

/** What a difficulty changes; everything else is the same for everybody. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawDifficulty
{
	GENERATED_BODY()

	// 1 = the food falls as fast as FullFoodSeconds says; 0.8 = a full store lasts longer.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0.1"))
	float HungerSpeed = 1.f;

	// Times the units of every raid, garrison and the late division.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0.1"))
	float EnemyUnits = 1.f;

	// Guard tier of the grain convoys (DA_Warschau_Convoy); it grows by one every ConvoysPerTier convoys.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0"))
	int32 FirstGuardTier = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0"))
	int32 ConvoysPerTier = 5;
};

/** World distances and holds the director watches. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawWorldNumbers
{
	GENERATED_BODY()

	// A landing or side target is taken after this long with own units there and no enemy.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float HoldSeconds = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float LandingRadius = 2000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float SiteRadius = 1800.f;

	// The first unit this close to the Citadel can call the late division.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float NearCitadelRadius = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float BreachRadius = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float VaultRadius = 1500.f;

	// A raid that stands this close to the end of its road blocks the pocket.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float BlockRadius = 4000.f;

	// Where a captured truck waits short of a blocked or not yet reachable pocket.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float TruckWaitDistance = 6000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float BatteryRange = 25000.f;

	// The battery never fires this close to a living pocket yard.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float BatteryYardRadius = 3500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float PowerGunRange = 9700.f;

	// Radius of the bubble that shows the vault from the first minute.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float VaultVisionRadius = 3000.f;
};

/** How the units of the Harvest and the Polish defenders behave on the map. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawFighterNumbers
{
	GENERATED_BODY()

	// Units asked for per director step (about 0.25 s), so a new force never costs one long frame.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawning", meta = (ClampMin = "1"))
	int32 SpawnsPerStep = 2;

	// New raids wait while this many units of garrisons, raids and the late division live.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawning", meta = (ClampMin = "1"))
	int32 MostUnits = 90;

	// Pause between two orders to the same unit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching", meta = (ClampMin = "0.25"))
	float OrderSeconds = 3.f;

	// A unit this close to a point of its path goes on to the next one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float PathPointRadius = 2500.f;

	// A unit this close to its place at the end of the path has arrived.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float ArriveRadius = 1200.f;

	// How far the units of a raid stand from the end of their path.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float RaidSpread = 1800.f;

	// A marching unit that came less than ProgressCm nearer in this time, without a fight, is ordered again.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float StuckSeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float ProgressCm = 500.f;

	// After this many new orders without progress the unit is removed.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching", meta = (ClampMin = "0"))
	int32 StuckOrders = 3;

	// An idle guard further than this from its post walks back.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guarding")
	float GuardLeash = 2000.f;

	// A guard further than this comes back even out of a fight.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guarding")
	float ChaseLeash = 6000.f;

	// An idle unit with a fixed post goes back to it from this far.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guarding")
	float PostLeash = 600.f;

	// An idle vehicle or gun that is turned further than this from its post's facing turns back.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guarding")
	float PostDegrees = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery", meta = (ClampMin = "1"))
	float BatteryVolleySeconds = 20.f;

	// 18 m: at 9 m the first salvo killed two or more of three standing tanks too often.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float BatterySpread = 1800.f;

	// Radius of the ring on the ground in cm: how far a shell of the ML-20 pit damages.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float BatteryBlast = 684.f;

	// On: the battery shells only what the Harvest sees. Off: it knows where everything is.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	bool bBatteryNeedsVision = true;

	// A lost Polish defender is replaced after this long while the pocket has food.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poles")
	float PoleReplaceSeconds = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poles")
	float PowerGunReplaceSeconds = 180.f;

	// An idle defender further than this from its post walks back.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poles")
	float PoleLeash = 600.f;

	// The defenders of a pocket and the Harvest leave each other alone until a unit of the player comes this near to one of them,
	// or the pocket joins. Otherwise the guards beside a pocket shoot it empty before the player has seen it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poles")
	float PoleWakeCm = 8000.f;
};

/** The blueprint payout of a victory: the share of the seed saved picks the row. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawPayoutRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0", ClampMax = "1"))
	float FromSeedShare = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0"))
	int32 Blueprints = 0;
};

/** @brief DA_Warschau_Tuning: every number of the mission. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawTuning : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FWarsawNumbers Clock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FWarsawWorldNumbers World;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FWarsawFighterNumbers Fighters;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TMap<ERTSGameDifficulty, FWarsawDifficulty> Difficulties;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FWarsawPayoutRow> Payout;

	const FWarsawDifficulty& GetDifficulty(ERTSGameDifficulty Difficulty) const;
	/** @return The clock numbers with the difficulty's hunger speed in them. */
	FWarsawNumbers MakeClock(ERTSGameDifficulty Difficulty) const;
	int32 GetPayout(float SeedShare) const;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawPath
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FVector2D> Points;
};

/** @brief DA_Warschau_Layout: positions from warsaw_C.layout.json. Written by the import script only, never by hand. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawLayout : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// By the id of the layout file (hq, vault, slip_n, g_gate ...).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TMap<FName, FVector2D> Points;

	// Compass facing in degrees for the points that have one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TMap<FName, float> Yaws;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TMap<FName, FWarsawPath> Paths;

	/** @return False (reported) when the layout does not know the point. */
	bool TryGetPoint(FName Id, FVector2D& OutPoint) const;
	const FWarsawPath* FindPath(FName Id) const;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawUnits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FEnemyPlacementUnit> Units;
};

/** One standing guard of the Harvest. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawGarrison
{
	GENERATED_BODY()

	// Layout point, for example g_gate; checkpoints name dead garrisons by it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FName Point;

	// Layout point the units stand round when it is not Point: a side target only counts as guarded with units inside
	// World.SiteRadius of it (weigh, dump, junction). None = Point.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FName StandAt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float Radius = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	bool bIsDugIn = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FEnemyPlacementUnit> Units;
};

UENUM(BlueprintType)
enum class EWarsawPostFit : uint8
{
	Gun,
	Vehicle,
	Squad
};

/** One place of one unit, for example behind sandbags. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawPost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FVector2D At = FVector2D::ZeroVector;

	// 0 = north, 90 = east.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	EWarsawPostFit Fits = EWarsawPostFit::Squad;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawPosts
{
	GENERATED_BODY()

	// In the order of use: an easy difficulty has fewer units and takes only the first ones.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FWarsawPost> Posts;
};

/** @brief DA_Warschau_Forces: every unit list of the mission. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawForces : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TArray<FWarsawGarrison> Garrisons;

	// Fixed places by garrison, by path of a raid that blocks a road, and g_gate_court for the gate garrison in the
	// courtyard. Written from posts.json. Units without a post stand in a ring round the point of their group.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TMap<FName, FWarsawPosts> Posts;

	// Units of a raid by its weight: entry 0 = weight 1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TArray<FWarsawUnits> RaidsByWeight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	FWarsawUnits PragaProbe;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	FWarsawUnits LateDivision;

	// The grain convoy: three AWarsawGrainTruck children and the guard tiers.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TSoftObjectPtr<UConvoyDefinition> Convoy;

	// Numbers of the grain that grows. The mission sets its phase before the first grain truck is on the map.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TSoftObjectPtr<UWarsawDeathTuning> PurpleDeath;

	// The stranded truck in Praga and trucks a checkpoint gives.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TSoftClassPtr<ASurrenderingCargoTruck> GrainTruck;

	// Guns of the Citadel battery.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	FWarsawUnits BatteryGuns;

	// Gun pits of the battery by exact class, because a pit is no training option. They take the gun places first.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
	TArray<TSoftClassPtr<AActor>> BatteryPits;

	// Polish defenders per pocket, on the yard's Defender points. Exact classes, because they are no training options.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poles")
	TArray<TSoftClassPtr<AActor>> PocketDefenders;

	// Guns on the roof of the power station once it has joined, on its GunMount points.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Poles")
	TArray<TSoftClassPtr<AActor>> PowerGuns;
};

/** One place to start from. What the clock knows is computed; only what a player would have done is written here. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawCheckpoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FName Name;

	// One line for the list: what to look at here.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FString LookAt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	EWarsawStageId Stage = EWarsawStageId::Praga;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float Clock = 0.f;

	// Mission clock at which the landing was held; negative = not yet.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float LandingHeldAt = FWarsawState::NotYet;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	bool bIsHqDeployed = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	bool bIsGrainTruckCaptured = true;

	// Brewery, power station, Old Town.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FWarsawPocketState> Pockets;

	// How long the Old Town has been digging.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float DugSeconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TSet<EWarsawSite> Sites;

	// Layout points of garrisons that are dead already.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FName> DeadGarrisons;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	bool bIsBreached = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	bool bIsBreachedBySecondWay = false;

	// Seconds the vault has burned already.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	float BurnedSeconds = 0.f;

	// The player's units, spread round ForcePoint.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FEnemyPlacementUnit> Force;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FName ForcePoint;

	// Captured trucks that still wait for a choice of pocket.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0"))
	int32 WaitingTrucks = 0;
};

/** @brief DA_Warschau_Checkpoints. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawCheckpoints : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (TitleProperty = "Name"))
	TArray<FWarsawCheckpoint> Checkpoints;

	const FWarsawCheckpoint* Find(FName Name) const;
};

/** One recording with its words. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawCueLine
{
	GENERATED_BODY()

	// What the subtitle shows while there is no recording; with one, the transcript table has the words.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (MultiLine = "true"))
	FText Text;

	// May be empty until the line is recorded.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TSoftObjectPtr<USoundBase> Voice;

	UPROPERTY(EditAnywhere, Category = "Warsaw")
	ERTSPortraitTypes Portrait = ERTSPortraitTypes::GermanAnnouncer;

	// Length of the recording, or the estimate from lines.json.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0"))
	float Seconds = 0.f;
};

/** How a cue picks one of its variants. */
UENUM(BlueprintType)
enum class EWarsawVariantRule : uint8
{
	InTurn,
	// The first for the first truck of the pocket, the second for the second, the last from then on.
	ByDeliveries,
	Random
};

/** One message of the mission: a group of lines.json with its variants. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawCue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FWarsawCueLine> Variants;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	EWarsawVariantRule VariantRule = EWarsawVariantRule::InTurn;

	// 1 cuts in, 2 goes to the front of the queue, 3 to the back, 4 plays only when nobody speaks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "1", ClampMax = "4"))
	int32 Priority = 2;

	// Shortest pause before the same message plays again.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw", meta = (ClampMin = "0"))
	float RepeatSeconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	bool bOncePerMatch = false;
};

/** @brief DA_Warschau_Cues: messages by the group name of lines.json (Warsaw_Convoy_South). A missing one is silent. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawCues : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TMap<FName, FWarsawCue> Cues;
};
