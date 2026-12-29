// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "VelbertData.generated.h"

class UMaterialInterface;
class USoundBase;

/** What a difficulty changes; everything else is the same for everybody. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertDifficulty
{
	GENERATED_BODY()

	// Times the units of every attack, garrison and the division.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0.1"))
	float EnemyUnits = 1.f;

	// Added to the shells of a full salvo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	int32 ExtraShells = 0;

	// Times the seconds between two flights.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0.5"))
	float FlightPause = 1.f;
};

/** Distances, holds and prices the director works with. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertWorldNumbers
{
	GENERATED_BODY()

	// The first view of the player looks at a place this far north (X) and east (Y) of the headquarters: there the panels leave
	// the camp free.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVector2D StartViewOffset = FVector2D(800.0, -1600.0);

	// Stand-ins only: a post is taken after this long with own units there and no enemy. The real ones are captured by infantry.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float HoldSeconds = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float SiteRadius = 1800.f;

	// The bomb graveyard is found by walking into it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float GraveyardRadius = 1500.f;

	// Radius of the ring of each lie; written by the layout import.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<float> RingRadii = {6740.f, 6740.f, 5460.f};

	// Own units this near a torn canister have ten seconds to leave: then no film takes the controls away, only the warning is spoken.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float GrowthDangerCm = 2500.f;

	// A unit this close to the road of the column can be seen from it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnSightCm = 4500.f;

	// The strip only counts from a vehicle of the column that is this near.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnLookCm = 9000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnCms = 700.f;

	// How long the first vehicle looks at lie 3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnLookSeconds = 20.f;

	// Distance between two vehicles of the column.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnGapCm = 1800.f;

	// The vehicles that wait for the first one stand at least this far from the last place of the howitzers, out of a fight there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnWaitFromGunsCm = 6500.f;

	// A strike that the player aims this near the road of the column is meant for it. The howitzers of place 3 stand 33 m from the road.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnStrikeCm = 2500.f;

	// So long after its order a strike can still come down on the column.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnStrikeSeconds = 60.f;

	// A point of the road is reached this near.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnTurnCm = 1000.f;

	// This near the end of its road, at the edge of the map, a vehicle that nobody sees counts as gone: victory must not hang on the last metres.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnGoneCm = 1450.f;

	// A vehicle of the column without progress gets a new order each time after this; when StuckOrders of them did not help, it is lifted on.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnStuckSeconds = 10.f;

	// After this the column counts as gone.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnLongestSeconds = 300.f;

	// Dashes on the ground along both sides of the road of the column: how far it sees. Has a vector parameter "Color".
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TSoftObjectPtr<UMaterialInterface> StripMaterial;

	// A quiet ring under the player's own infantry, which is hard to find on the dark heath. Off: soldiers look as on every other map.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bShowsInfantryRings = true;

	// That ring: a decal material. Written by build_data.py, so that it comes into the packaged game with this asset.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TSoftObjectPtr<UMaterialInterface> InfantryRingMaterial;

	// The ring on the ground where the shells of the howitzers will fall. Named here so that it comes into the packaged game with this asset.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TSoftObjectPtr<UMaterialInterface> ShellRingMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/ShellRing/M_Velbert_ShellRing.M_Velbert_ShellRing")));

	// Height of the spotter plane above the valley.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float PlaneHeightCm = 6500.f;

	// How far outside its line the plane appears and vanishes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float PlaneRunCm = 40000.f;

	// A bend of the line is rounded this far before and after it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float PlaneBendCm = 6000.f;

	// Lean in a sharp bend, degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float PlaneMostRoll = 30.f;

	// A unit of the player this near sees the howitzers and the ammunition trucks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ShieldSightCm = 8000.f;

	// Own units at the broken bridge this near can mend it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float BridgeRadius = 5000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<ERTSResourceType, int32> DummyCost;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<ERTSResourceType, int32> BridgeCost;
};

/** How the units of the Shield behave on the map. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertFighterNumbers
{
	GENERATED_BODY()

	// Units asked for per director step (about 0.25 s), so a new force never costs one long frame.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawning", meta = (ClampMin = "1"))
	int32 SpawnsPerStep = 2;

	// New raids wait while this many units of garrisons, raids and the late division live.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawning", meta = (ClampMin = "1"))
	int32 MostUnits = 90;

	// An attack takes its second road when a unit or the camera of the player is this near to the start of the first.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawning", meta = (ClampMin = "0"))
	float HiddenStartCm = 9000.f;

	// With units of the player at both starts an attack waits this long for them to leave, then it takes the farther one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawning", meta = (ClampMin = "0"))
	float HiddenStartWaitSeconds = 20.f;

	// Pause between two orders to the same unit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching", meta = (ClampMin = "0.25"))
	float OrderSeconds = 3.f;

	// A unit this close to a point of its path goes on to the next one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float PathPointRadius = 2500.f;

	// A unit this close to its place at the end of the path has arrived.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float ArriveRadius = 1200.f;

	// A soldier further than this from the middle of his squad finds his own way.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Marching")
	float StragglerCm = 3000.f;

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

	// Between two shells of the same salvo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery", meta = (ClampMin = "0.1"))
	float ShellSeconds = 1.6f;

	// How far the shells fall from the middle of the target.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float BatterySpread = 1800.f;

	// How long every howitzer shell flies.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float ShellFlightSeconds = 6.f;

	// Height of the arc above the line from gun to target.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float ShellApexCm = 7500.f;

	// Salvos that may fall at once.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	int32 MostSalvos = 3;

	// Between two howitzers in a row without posts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float GunGapCm = 1300.f;

	// Between two escorts in a row without posts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float EscortGapCm = 1000.f;

	// Escort behind the guns.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float EscortBehindCm = 1800.f;

	// Where trucks unload, behind the guns.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float UnloadingBehindCm = 900.f;

	// Pause between two units that start on the road.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float ConvoyStartGapSeconds = 4.f;

	// Howitzers come onto their pads, and leave them, through a lane this long that runs due north of the pad.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float LaneCm = 1800.f;

	// The lane is only 4 m wide: a howitzer must come this near to its mouth before it turns into it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battery")
	float LaneMouthRadius = 120.f;

	// Radius of the ring on the ground in cm: how far a shell of the ML-20 pit damages.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float BatteryBlast = 684.f;
};

/** The blueprints of a victory. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertPayout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	int32 PerMill = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	int32 WhenLieHeld = 4;
};

/** @brief DA_Velbert_Tuning: every number of the mission. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertTuning : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertNumbers Clock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertWorldNumbers World;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertFighterNumbers Fighters;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<ERTSGameDifficulty, FVelbertDifficulty> Difficulties;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertPayout Payout;

	const FVelbertDifficulty& GetDifficulty(ERTSGameDifficulty Difficulty) const;
	/** @return The clock numbers with the difficulty in them. */
	FVelbertNumbers MakeClock(ERTSGameDifficulty Difficulty) const;
	int32 GetPayout(const FVelbertState& State) const;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertPath
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FVector2D> Points;
};

/** @brief DA_Velbert_Layout: positions from decoy_C.layout.json. Written by the import script only, never by hand. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertLayout : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// hq, workshop, lie_1, control, guns_1 ...; see Tools/VelbertMap/mission/content/plan.py.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<FName, FVector2D> Points;

	// Compass facing in degrees for the points that have one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<FName, float> Yaws;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<FName, FVelbertPath> Paths;

	/** @return False (reported) when the layout does not know the point. */
	bool TryGetPoint(FName Id, FVector2D& OutPoint) const;
	const FVelbertPath* FindPath(FName Id) const;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertUnits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FEnemyPlacementUnit> Units;
};

/** One standing guard of Shield. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertGarrison
{
	GENERATED_BODY()

	// Layout point, for example g_control; checkpoints name dead garrisons by it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FName Point;

	// Layout point the units stand round when it is not Point. None = Point.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FName StandAt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float Radius = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bIsDugIn = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FEnemyPlacementUnit> Units;
};

UENUM(BlueprintType)
enum class EVelbertPostFit : uint8
{
	Gun,
	Vehicle,
	Squad
};

/** One place of one unit, for example behind sandbags. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertPost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVector2D At = FVector2D::ZeroVector;

	// 0 = north, 90 = east.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	EVelbertPostFit Fits = EVelbertPostFit::Squad;
};

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertPosts
{
	GENERATED_BODY()

	// In the order of use: an easy difficulty has fewer units and takes only the first ones.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FVelbertPost> Posts;
};

/** @brief DA_Velbert_Forces: every unit list of the mission. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertForces : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	TArray<FVelbertGarrison> Garrisons;

	// Fixed places by the point of the garrison. Written from posts.json. Units without a post stand in a ring round the
	// point of their group.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	TMap<FName, FVelbertPosts> Posts;

	// First attack on each lie, along the paths attack_1 to attack_3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	TArray<FVelbertUnits> Attacks;

	// Every later attack on the same lie.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	TArray<FVelbertUnits> SmallAttacks;

	// Enters from the north when the lie broke and goes for the workshop.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	FVelbertUnits Division;

	// Follows the division every DivisionAgainSeconds while the workshop is held.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	FVelbertUnits DivisionReserve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	float DivisionAgainSeconds = 110.f;

	// The howitzers; they drive from place to place.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	FVelbertUnits Howitzers;

	// Drives in front of and behind the howitzers.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	FVelbertUnits HowitzerEscort;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	FVelbertUnits AmmoTruck;

	// The six vehicles of the inspection column, in the order they drive.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	FVelbertUnits Column;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shield")
	TSoftClassPtr<AActor> SpotterPlane;

	/** @return What the workshop gives a player of this division; null when the data names nothing. */
	const FVelbertUnits* FindRepairedTanks(ERTSFaction Faction) const;

	// What the workshop gives the player, first to last. Only tanks from the menus of that division.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player")
	TMap<ERTSFaction, FVelbertUnits> RepairedTanks;

	// Comes once, when the player has no infantry for the control bunker and nothing that trains any.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player")
	FVelbertUnits RescueSquad;
};

/** One place to start from. What the clock knows is computed; only what a player would have done is written here. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertCheckpoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FName Name;

	// One line for the list: what to look at here.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FString LookAt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	EVelbertStageId Stage = EVelbertStageId::DarkStart;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float Clock = 0.f;

	// Seconds this stage has run already.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float StageClock = 0.f;

	// Seconds until the next plane is there; negative = as the clock would have it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float FlightIn = FVelbertState::NotYet;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bIsHqDeployed = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bIsDark = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TSet<EVelbertSite> Sites;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bIsBridgeMended = false;

	// The lie of this stage, or the one that stood when the lie broke; the earlier ones have fallen, the later ones are untouched.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FVelbertLieState Lie;

	// The main attack of this stage is over.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	int32 AttacksSent = 0;

	// The howitzers are still on the road to the place of this stage.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bAreGunsMoving = false;

	// All howitzers are dead: that breaks the lie in any stage.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bAreGunsDestroyed = false;

	// How many lies have fallen; negative = as many as the stage says. The lie can break before the third one is down.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMax = "3"))
	int32 LiesFallen = INDEX_NONE;

	// Numbers of the destroyed mills, 1 to 3.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TSet<int32> LostMills;

	// Last stage: seconds until the column comes. 0 = it is entering.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float ColumnIn = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	int32 Clues = 0;

	// After the lie broke: how long the workshop must still be held.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	float HoldLeft = 360.f;

	// How far the workshop is with the next tank, and how many have left it. The tanks themselves belong into Force.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	float RepairPoints = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	int32 TanksRepaired = 0;

	// Layout points of garrisons that are dead already.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FName> DeadGarrisons;

	// The player's units, spread round ForcePoint.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FEnemyPlacementUnit> Force;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FName ForcePoint;
};

/** @brief DA_Velbert_Checkpoints. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertCheckpoints : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (TitleProperty = "Name"))
	TArray<FVelbertCheckpoint> Checkpoints;

	const FVelbertCheckpoint* Find(FName Name) const;
};

/** One recording with its words. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertCueLine
{
	GENERATED_BODY()

	// What the subtitle shows while there is no recording; with one, the transcript table has the words.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (MultiLine = "true"))
	FText Text;

	// May be empty until the line is recorded.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TSoftObjectPtr<USoundBase> Voice;

	UPROPERTY(EditAnywhere, Category = "Velbert")
	ERTSPortraitTypes Portrait = ERTSPortraitTypes::GermanAnnouncer;

	// Length of the recording, or the estimate from lines.json.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	float Seconds = 0.f;
};

/** How a cue picks one of its variants. */
UENUM(BlueprintType)
enum class EVelbertVariantRule : uint8
{
	InTurn,
	Random,
	// The first for the first lie or mill, the second for the second; whoever asks knows the number.
	ByNumber
};

/** One message of the mission: a group of lines.json with its variants. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertCue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FVelbertCueLine> Variants;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	EVelbertVariantRule VariantRule = EVelbertVariantRule::InTurn;

	// 1 cuts in, 2 goes to the front of the queue, 3 to the back, 4 plays only when nobody speaks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "1", ClampMax = "4"))
	int32 Priority = 2;

	// Shortest pause before the same message plays again.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert", meta = (ClampMin = "0"))
	float RepeatSeconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	bool bOncePerMatch = false;
};

/** @brief DA_Velbert_Cues: messages by the group name of lines.json (Velbert_Flight_Announced). A missing one is silent. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertCues : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<FName, FVelbertCue> Cues;
};
