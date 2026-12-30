// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "ShieldRailTypes.generated.h"

/** The track kit's pieces, one mesh slot each. See Docs/Units/ShieldRailTrackKit.md. */
UENUM(BlueprintType)
enum class EShieldRailPieceType : uint8
{
	Bed_400,
	BedEnd,
	BedPaved_400,
	BedPavedEnd,
	BedSlab_400,
	PlatformEntry,
	Embankment_400,
	EmbankmentWall_400,
	RailPair_400,
	RailSingle_400,
	Sleeper_460_A,
	Sleeper_460_B,
	Sleeper_460_C,
	Sleeper_560,
	Sleeper_660,
	Sleeper_760,
	Sleeper_860,
	TiePlate,
	JointBar,
	// Four frogs, by the acute angle at which the rails cross: 60 to 90 degrees.
	Frog,
	// 35 to 60 degrees.
	Frog_45,
	// 22 to 35 degrees.
	Frog_30,
	// 15 to 22 degrees.
	Frog_20,
	GuardRail_300,
	SwitchStand,
	BufferStop,
	CutEnd_A,
	CutEnd_B,
	CutDebris_A,
	CutDebris_B,
	Signal
};

/** How a piece is shown. */
UENUM(BlueprintType)
enum class EShieldRailLook : uint8
{
	// Placement preview.
	Planned,
	Built,
	// The missing part of a cut stretch, shown to its owner as a repair preview.
	Cut,
	// Part of a preview that cannot be laid.
	Refused
};

/** Why a track, or a part of it, cannot be laid. */
UENUM(BlueprintType)
enum class EShieldRailRefusal : uint8
{
	None,
	TooShort,
	TooTight,
	TooSteep,
	Blocked,
	// Runs beside other track without room for both.
	TooCloseToTrack,
	CrossingTooShallow,
	CrossesItself,
	NoRoomForJunction,
	InvalidJoin,
	NoRoute,
	// A side of a loop that would hang on nothing.
	NotConnected,
	// No more plates may share the entry of an island.
	IslandFull,
	// In front of the HQ's door, where the cars come out.
	BlocksExit,
	// Its link would be longer than the owner may lay in one go.
	TooFarForLink,
	// A passing track needs a long straight piece.
	NoStraightTrack,
	// The armoured train could not drive out of its roundhouse, a new one or the one that is there.
	NoWayOutForTrain,
	// No way for the track that brings goods from outside the map.
	NoSupplyLine
};

/** Where a track comes from. The loop generator only ever replaces its own track. */
UENUM(BlueprintType)
enum class EShieldRailTrackSource : uint8
{
	Loop,
	Link,
	HandLaid,
	// Out of the HQ's hall; see ShieldRailExit.
	Exit,
	// Where one car lets another one by; see ShieldRailPassing. No car is parked there.
	Passing,
	// From the loop into the plate of a gun, for its ammunition car alone; see ShieldRailSpur.
	Spur,
	// From the edge of the map, for the supply train alone; see ShieldRailSupplyRoute.
	Supply
};

/** What a part of a track lies on or in, instead of plain gravel. */
UENUM(BlueprintType)
enum class EShieldRailRangeKind : uint8
{
	// Concrete plates that vehicles drive over.
	Paved,
	// Set in the floor of a platform.
	Slab,
	// Gravel, but raised track gets a concrete wall instead of an earth slope.
	RetainingWall
};

/** The measurements of the track kit; keep them equal to Docs/Units/ShieldRailTrackKit.md. All in centimetres. */
namespace ShieldRailKit
{
	constexpr double HalfGauge = 150.0;
	constexpr double RailWidth = 26.0;
	constexpr double SleeperLength = 460.0;
	constexpr double SleeperWidth = 66.0;
	constexpr double SleeperSpacing = 160.0;
	constexpr double BedHalfWidthAtGround = 340.0;
	constexpr double SmallestRadius = 1200.0;
	constexpr double SteepestDegrees = 6.0;
	constexpr double PieceLength = 400.0;
	constexpr double RepairSectionLength = 800.0;
	constexpr double EmbankmentMeshHeight = 100.0;
	// Track beside a platform runs this far from its edge.
	constexpr double PlatformOffset = 450.0;
}

/** Limits of the track rules that are not measurements of a mesh. Starting values. */
namespace ShieldRailRules
{
	// Shallower crossings and joins have no frog that fits and need tens of metres.
	constexpr double SmallestJoinDegrees = 15.0;
	// Two arms of a junction get a bend between them when it turns no more than this.
	constexpr double LargestTurnDegrees = 100.0;
	// Track can be raised this far over the ground.
	constexpr double LargestRise = 200.0;
	constexpr double ShortestTrack = 400.0;
	// Two tracks side by side keep their centre lines at least this far apart.
	constexpr double SmallestTrackSpacing = 460.0;
	// Two ends nearer than this are the same point.
	constexpr double SamePointTolerance = 20.0;
}

/** @brief A blocked area on the ground plan: an oriented box or any simple polygon. Build it with the Make functions. */
struct FShieldRailObstacle
{
	TArray<FVector2D> Corners;
	FVector2D BoundsCentre = FVector2D::ZeroVector;
	double BoundsRadius = 0.0;

	static FShieldRailObstacle MakePolygon(const TArray<FVector2D>& InCorners);
	static FShieldRailObstacle MakeBox(const FVector2D& Centre, double YawDegrees, const FVector2D& HalfExtent);

	/** @return Distance to the outline; zero inside. */
	double GetDistance(const FVector2D& Point) const;
	bool GetIsWithin(const FVector2D& Point, double Clearance) const;
	/** @return Whether a line stretch comes nearer than the clearance anywhere. */
	bool GetIsStretchWithin(const FVector2D& Start, const FVector2D& End, double Clearance) const;
	/** @return Whether the areas cover each other or come nearer than the clearance. */
	bool GetDoesOverlap(const FShieldRailObstacle& Other, double Clearance) const;
};

/** @brief The whole map, for track that leaves it. */
struct FShieldRailWholeMap
{
	FBox2D PlayArea = FBox2D(ForceInit);
	TArray<FShieldRailObstacle> BlockedAreas;
};

/**
 * @brief The ground the track is planned on. The caller collects it once per preview; the planning itself never touches
 * the world.
 */
struct FShieldRailTerrain
{
	TArray<FShieldRailObstacle> BlockedAreas;
	// Ground height at a point; flat at zero when it is not set. Has to give the same answer for the same point. On a
	// platform it is the height of the platform's top, because track set in a platform lies on that.
	TFunction<double(const FVector2D&)> GroundHeight;
	// Only set while a building with a supply line is planned.
	TSharedPtr<const FShieldRailWholeMap> WholeMap;

	double GetGroundHeight(const FVector2D& Point) const
	{
		return GroundHeight ? GroundHeight(Point) : 0.0;
	}
};

/** @brief A part of a planned track that cannot be laid, measured along its centre line. */
struct FShieldRailFailure
{
	EShieldRailRefusal Reason = EShieldRailRefusal::None;
	double StartDistance = 0.0;
	double EndDistance = 0.0;
};

/**
 * @brief A second dead end of a plate, square to one of its edges. It comes and goes with the loop: it is only laid where the
 * loop runs along that edge, and nothing is refused because of it.
 */
struct FShieldRailSecondSpur
{
	// Where the buffer stop stands, in the platform's own axes.
	FVector2D InnerEnd = FVector2D::ZeroVector;
	// From there to the edge, in the platform's own axes: 0, 90, 180 or 270 degrees.
	double YawDegrees = 0.0;
	// From the buffer stop to the edge; zero without one.
	double Length = 0.0;
	// For the armoured train: the plate is refused where the train could not drive out over either end.
	bool bIsForTrain = false;
};

/** @brief A platform that was bought with its building. Sizes and offsets are free; the yaw is in degrees. */
struct FShieldRailRegion
{
	int32 Id = INDEX_NONE;
	FVector2D Centre = FVector2D::ZeroVector;
	double YawDegrees = 0.0;
	FVector2D HalfExtent = FVector2D::ZeroVector;
	bool bIsHQ = false;
	// The building on the platform, in the platform's own axes; track set in the platform keeps off it. A zero size means
	// that nothing is in the way.
	FVector2D BuildingCentre = FVector2D::ZeroVector;
	FVector2D BuildingHalfExtent = FVector2D::ZeroVector;
	// The dead end for an ammunition car: how far it comes in over the -X edge, zero without one, and where it lies along
	// that edge, in the platform's own axes.
	double SpurLength = 0.0;
	double SpurOffset = 0.0;
	// Only for a plate that has the first one.
	FShieldRailSecondSpur SecondSpur;
	// Goods come in from the edge of the map, to the inner end of the first spur.
	bool bHasSupplyLine = false;

	bool GetHasSecondSpur() const { return SecondSpur.Length > 0.0; }
	bool GetIsForTrain() const { return SecondSpur.bIsForTrain; }
	bool GetHasSpur() const { return SpurLength > 0.0; }
	FShieldRailObstacle GetOutline() const { return FShieldRailObstacle::MakeBox(Centre, YawDegrees, HalfExtent); }
	bool GetHasBuildingFootprint() const { return BuildingHalfExtent.GetMin() > 0.0; }
	FShieldRailObstacle GetBuildingOutline() const
	{
		return FShieldRailObstacle::MakeBox(
			Centre + BuildingCentre.GetRotated(YawDegrees), YawDegrees, BuildingHalfExtent);
	}
};
