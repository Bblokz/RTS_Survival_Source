#pragma once

#include "CoreMinimal.h"

/** The pieces of the Soviet walkable wall ring the skirmish AI raises around its base. */
enum class ESkirmishWallPiece : uint8
{
	Straight,
	// A straight with the banner; stands on both sides of the giant gate.
	FlagStraight,
	// Rus_Building_WallLeftConnection: an outward corner; its stub starts the next run.
	Corner,
	// Rus_Building_WallInnerCorner: an inward corner (two straights mitred), where the wall steps in toward the base.
	InnerCorner,
	// BP_RusWallGateC: opens by itself for its player's units; fills one wall slot.
	Gate,
	// The gate at twice its size over two slots; one per base ring, toward the enemy.
	GiantGate,
	// Rus_Building_WallHalf / WallQuarter: a straight cut to a half or a quarter of its length, same end faces. A slot
	// whose straight would stand on a crater, a crystal or a ruin is filled with these where the ground is clear.
	HalfStraight,
	QuarterStraight
};

/** Which ring: the base ring (giant gate at the front), the keep around the HQ, or an annex. */
enum class ESkirmishWallRingStyle : uint8
{
	Base,
	// One gate toward each of the four grid directions, no giant gate.
	Keep,
	// Around a group of buildings away from the base: one gate toward its field or the base ring, one opposite.
	Annex
};

/** One piece of a planned ring: where its actor stands. */
struct FSkirmishWallPiecePlan
{
	ESkirmishWallPiece Kind = ESkirmishWallPiece::Straight;
	// World XY of the actor origin.
	FVector2D Pivot = FVector2D::ZeroVector;
	// World yaw of the actor in degrees. Walls: their local +X looks out of the base. Gates: their local +X runs along
	// the walk (their outside is local -Y). Use Outward for the way out, never the yaw.
	float Yaw = 0.f;
	float Scale = 1.f;
	// Height of the actor origin against the ring's ground level.
	float ZOffset = 0.f;
	// Unit world direction out of the base, across the piece.
	FVector2D Outward = FVector2D(1., 0.);
	// The outward grid direction: 0 +X, 1 +Y, 2 -X, 3 -Y.
	int32 Side = INDEX_NONE;
	// The lattice edge (start point and walk direction 0 +X, 1 +Y, 2 -X, 3 -Y) the piece stands on; for a corner the
	// last edge of its run. Gates are kept by it, a blocked piece moves its outside cell into the ring.
	FIntPoint EdgeStart = FIntPoint::ZeroValue;
	int32 EdgeDir = 0;
	// Where the piece's body begins and ends along the walls' inner face line (world XY): the joints.
	FVector2D InnerStart = FVector2D::ZeroVector;
	FVector2D InnerEnd = FVector2D::ZeroVector;

	/** @return Whether both describe the same actor in the same place (2 cm, 0.5 degrees). */
	bool GetIsSamePlacement(const FSkirmishWallPiecePlan& Other) const;
};

/** An oriented box on the ground plane, world XY. */
struct FSkirmishWallBox
{
	FVector2D Centre = FVector2D::ZeroVector;
	// Unit vector of the box's local X.
	FVector2D AxisX = FVector2D(1., 0.);
	FVector2D HalfExtent = FVector2D::ZeroVector;
};

/** A gate's place on the outline, by the lattice edge it stands on (the first of two for the giant gate). */
struct FSkirmishWallGateSite
{
	FIntPoint EdgeStart = FIntPoint::ZeroValue;
	int32 EdgeDir = 0;
	bool bGiant = false;

	bool operator==(const FSkirmishWallGateSite& Other) const
	{
		return EdgeStart == Other.EdgeStart && EdgeDir == Other.EdgeDir && bGiant == Other.bGiant;
	}
};

/** What a ring must enclose: every box (a building with its exit lane, the core) and their union. */
struct FSkirmishWallContain
{
	FBox2D Bounds = FBox2D(ForceInit);
	TArray<FBox2D> Boxes;

	void Add(const FBox2D& Box);
	void Add(const FSkirmishWallContain& Other);
	bool IsEmpty() const { return Boxes.IsEmpty(); }
};

/**
 * @brief A closed wall ring as a set of square cells, one straight long, on a lattice fixed when the ring is first
 * planned. The walls run round the cells' outline, their inner faces SkirmishWallLayout::InnerFaceOffset outside it:
 * every outline edge is one wall slot, outward corners hold the corner piece, inward ones the inner corner piece, so
 * every outline closes with whole pieces. Cells are only ever added: the ring grows locally where the base does.
 */
struct FSkirmishWallRing
{
	// World XY of lattice point (0, 0); world aligned.
	FVector2D Origin = FVector2D::ZeroVector;
	TSet<FIntPoint> Cells;
	ESkirmishWallRingStyle Style = ESkirmishWallRingStyle::Base;
	// The grid direction (0 +X, 1 +Y, 2 -X, 3 -Y) closest to FrontDirection.
	int32 FrontSide = 0;
	// World XY the gate directions are measured from: the middle of what the ring first enclosed.
	FVector2D Centre = FVector2D::ZeroVector;
	// Unit world direction toward the enemy (base ring) or the annex's field or the base ring.
	FVector2D FrontDirection = FVector2D(1., 0.);
	TArray<FSkirmishWallGateSite> Gates;
};

/**
 * @brief The measured geometry of the Soviet walkable wall pieces and the stepped ring layout built from it. Every
 * distance comes from the meshes (Tools/SkirmishAI/Walls/solve_wall_joints.py, wall_outline_proto.py): a piece is placed
 * as far back as it goes with no gap at the joint; the walkway lips of one piece reach over the next by design.
 */
namespace SkirmishWallLayout
{
	/** Pivot to pivot of two straights (the straight's end caps, 1181.16 apart): the lattice pitch. */
	inline constexpr double StraightPitch = 1181.16;
	/** The walls' inner faces stand this far outside the cells' outline. */
	inline constexpr double InnerFaceOffset = 553.42;

	/** @return The Blueprint class path of the piece. */
	const TCHAR* GetPieceClassPath(ESkirmishWallPiece Kind);

	/** @return Whether the piece is a gate (an AWallGate, not a building expansion). */
	bool GetIsGate(ESkirmishWallPiece Kind);

	/** @return Whether the piece is a half or a quarter straight. */
	bool GetIsStraightPart(ESkirmishWallPiece Kind);

	/** @return The length along the walk of a straight, a flag straight, a half or a quarter (cm). */
	double GetStraightLength(ESkirmishWallPiece Kind);

	/**
	 * @brief One part of a straight's slot, for filling the clear ground of a slot the whole straight cannot take.
	 * @param Straight The straight (or flag straight) whose slot is cut.
	 * @param PartKind HalfStraight or QuarterStraight.
	 * @param Index Which part, 0 at the slot's start (the walk's rear end); halves 0..1, quarters 0..3.
	 * @return The part's plan: same edge, side and pose as the straight, its pivot at the part's own front end.
	 */
	FSkirmishWallPiecePlan MakeStraightPart(const FSkirmishWallPiecePlan& Straight, ESkirmishWallPiece PartKind, int32 Index);

	/** @return The world direction of grid axis X (the grid's yaw). */
	FVector2D GetGridAxisX(float GridYaw);
	FVector2D GridToWorld(const FVector2D& Grid, float GridYaw);
	FVector2D WorldToGrid(const FVector2D& World, float GridYaw);

	/** @return The unit world direction of grid direction 0 +X, 1 +Y, 2 -X, 3 -Y. */
	FVector2D GetDirection(int32 Direction);

	/**
	 * @brief Plans the ring whose inner faces keep Margin clear round every box, as tight as whole cells allow.
	 * @param Contain What the ring must enclose.
	 * @param FrontDirection Toward the enemy (or an annex's field): that side keeps room for the giant gate.
	 * @param Margin Clear ground between a box and the inner faces.
	 * @param Style Base ring, keep or annex (see FSkirmishWallRing).
	 */
	FSkirmishWallRing MakeRing(const FSkirmishWallContain& Contain, const FVector2D& FrontDirection, double Margin,
	                           ESkirmishWallRingStyle Style = ESkirmishWallRingStyle::Base);

	/**
	 * @brief Adds the cells the boxes (plus Margin) need; the outline then moves out only where they reach past it.
	 * @return How many cells were added (0 when the ring already contains them).
	 */
	int32 GrowRing(FSkirmishWallRing& Ring, const FSkirmishWallContain& Contain, double Margin);

	/** @return How many cells were added: these and the ones that keep the outline closed and straight-sided. */
	int32 AddCells(FSkirmishWallRing& Ring, const TArray<FIntPoint>& NewCells);

	/** @return The cell outside the lattice edge (start point, walk direction). */
	FIntPoint GetOutsideCell(const FIntPoint& EdgeStart, int32 EdgeDir);

	/** @brief Tests: moves every edge that looks out toward Side out by Steps cells, as if the base had grown. */
	void PushSide(FSkirmishWallRing& Ring, int32 Side, int32 Steps);

	/** @return Every piece of the ring in walk order, its gates where Ring.Gates puts them (where they fit). */
	TArray<FSkirmishWallPiecePlan> LayoutRing(const FSkirmishWallRing& Ring);

	/** @return A gate piece for every place one fits on the outline (one slot clear of every corner). */
	TArray<FSkirmishWallPiecePlan> GetGateCandidates(const FSkirmishWallRing& Ring, bool bGiant);

	/** @return The worst gap (cm) between one piece's inner face end and the next one's start; 0 for a closed ring. */
	double GetWorstJointGap(const TArray<FSkirmishWallPiecePlan>& Layout);

	/** @return The bounding rectangle of the ring's inner faces, world XY. */
	FBox2D GetInnerRect(const FSkirmishWallRing& Ring);

	/** @return The inner face outline's corner points in world XY, in walk order. */
	TArray<FVector2D> GetInnerCorners(const FSkirmishWallRing& Ring);

	/** @return The ground the piece covers, as boxes (two for the corner piece). */
	TArray<FSkirmishWallBox> GetPieceBoxes(const FSkirmishWallPiecePlan& Piece);

	/** @return Whether the point lies inside the ring's inner faces. */
	bool GetIsInside(const FSkirmishWallRing& Ring, const FVector2D& World);

	/** @return Where the straight way from From (inside the ring) to To leaves it; From when it starts outside. */
	FVector2D FindExitPoint(const FSkirmishWallRing& Ring, const FVector2D& From, const FVector2D& To);
}
