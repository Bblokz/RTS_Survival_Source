// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

#include "FieldTrenchLayout.generated.h"

class UStaticMesh;

/** The pieces of the field trench kit (GerDefenses/FieldTrenches/Exports/field_trench_kit.json). */
UENUM(BlueprintType)
enum class EFieldTrenchPiece : uint8
{
	None,
	Straight_125,
	Straight_250_A,
	Straight_250_B,
	Straight_250_C,
	Straight_500_A,
	Straight_500_B,
	Bend_15,
	Bend_30,
	Bend_45,
	Corner_90,
	Tee,
	Cross,
	End,
	// Fills what a junction put into an existing trench leaves over; not planned along a drag.
	Straight_62,
	// A Tee and a Cross that take the place of one 250 cm straight, where there is no room for the long ones.
	Tee_Compact,
	Cross_Compact,
	// The branch leaves at 45 degrees, leaning towards the exit port or back towards the entry port.
	Y_45,
	Y_45_Back,
	// A branch on the outside of a bend; takes the bend and TeeBendLeadCm of straight on both sides of it.
	Tee_Bend_15,
	Tee_Bend_30,
	Tee_Bend_45,
	// A sharp bend with short legs. Two of them, turned opposite ways, move a trench sideways within a few metres; only
	// used to link two joins that nearly line up.
	Bend_45_Tight
};

/**
 * Which faction's dressing the kit pieces wear. Every kit has the same pieces, ports and cover sockets
 * (the Soviet kit is the German generator with its dressing swapped), so the layout planner serves all of them.
 */
UENUM(BlueprintType)
enum class EFieldTrenchKit : uint8
{
	// Pallet revetment, duckboards, German sandbags (GerDefenses/FieldTrenches).
	German,
	// Log revetment with stakes, corduroy pole floor, Soviet sandbags (SovietsStuff/FieldTrenches).
	Soviet,
	// Woven brushwood revetment under an earth and sod parapet; old map trenches, nobody's (Environment/Kursk/FieldTrenches).
	Steppe
};

/**
 * @brief Where two kit pieces join: a point on the centreline at ground level and the yaw pointing out of the
 * piece, in the piece's own Unreal space. Two pieces join where a port of each coincides with opposite yaws.
 */
struct FFieldTrenchPort
{
	FVector2D Location = FVector2D::ZeroVector;
	float Yaw = 0.0f;
};

/** @brief One kit piece as the layout planner sees it. */
struct FFieldTrenchPieceDefinition
{
	EFieldTrenchPiece Piece = EFieldTrenchPiece::None;
	const TCHAR* MeshName = TEXT("");
	TArray<FFieldTrenchPort, TInlineAllocator<4>> Ports;
	// Length of trench the piece adds, along its centreline; what the player pays for.
	float LengthCm = 0.0f;
	// Where the centrelines from its ports meet: the root of a branch, the corner, the middle of a bend.
	FVector2D Middle = FVector2D::ZeroVector;
};

/** @brief A stretch of a trench's centreline in the ground plane. */
struct FFieldTrenchSegment
{
	FVector2D Start = FVector2D::ZeroVector;
	FVector2D End = FVector2D::ZeroVector;

	float GetDistanceTo(const FVector2D& Point) const;
};

/** @brief One piece of a planned trench, in world space. */
USTRUCT(BlueprintType)
struct FFieldTrenchPiecePlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	EFieldTrenchPiece Piece = EFieldTrenchPiece::None;

	// The ground point under the piece origin; the piece only turns about the vertical.
	UPROPERTY(BlueprintReadOnly)
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly)
	float Yaw = 0.0f;

	UPROPERTY(BlueprintReadOnly)
	float LengthCm = 0.0f;

	// Stretches the piece along its length; only a straight that closes a trench onto a port is stretched.
	UPROPERTY(BlueprintReadOnly)
	float LengthScale = 1.0f;

	FTransform GetTransform() const
	{
		return FTransform(FRotator(0.0f, Yaw, 0.0f), Location, FVector(LengthScale, 1.0f, 1.0f));
	}
};

/** @brief The open end of a trench under construction: where the next piece joins and which way it points. */
struct FFieldTrenchOpenPort
{
	FVector2D Location = FVector2D::ZeroVector;
	float Yaw = 0.0f;
};

/** @brief How a trench is planned along a drag, beyond the path itself. */
struct FFieldTrenchPlanOptions
{
	// Longer straights are not used; shorter ones follow uneven ground better.
	float MaximumStraightLengthCm = 500.0f;
	// The trench joins something already there, such as a pit's trench anchor: its first piece is put on this
	// port, facing the way the port points, and it gets no start cap. Unset starts the trench with an End cap
	// at the first point of the drag, facing along the drag.
	TOptional<FFieldTrenchOpenPort> StartPort;
	// The trench also ends on something already there, such as another trench: its last piece meets this port, which
	// points out of what it belongs to. Needs a start port; nothing is planned when the kit cannot reach it.
	TOptional<FFieldTrenchOpenPort> EndPort;
	// A little more play at the seams, for a host that checks a plan made on ports rounded to whole centimetres.
	bool bAllowsRoundedPorts = false;
	// Off leaves the end of the trench open, for a caller that joins it to something.
	bool bAddEndCap = true;

	bool GetHasStartCap() const { return not StartPort.IsSet(); }
};

/**
 * @brief Lays a chain of kit pieces along the path the player dragged with the mouse: an End cap at the start,
 * straights and bends that follow the path, and an End cap where the drag stopped.
 * Pure geometry in the ground plane; the caller puts each piece on the ground.
 */
namespace FieldTrenchLayout
{
	// How much straight a branch on a bend takes on both sides of the bend.
	constexpr float TeeBendLeadCm = 62.5f;
	// From a port of the tight bend to its corner.
	constexpr float TightBendLegCm = 62.5f;

	RTS_SURVIVAL_API const FFieldTrenchPieceDefinition& GetPieceDefinition(EFieldTrenchPiece Piece);

	/**
	 * @return The mesh asset of the piece in the kit's folder under /Game/RTS_Survival/Blueprints/Environment/Trenches:
	 * FieldTrench/Meshes/SM_FieldTrench_* for the German kit, SovFieldTrench/Meshes/SM_SovFieldTrench_* for the Soviet one,
	 * SteppeFieldTrench/Meshes/SM_SteppeFieldTrench_* for the Steppe one.
	 */
	RTS_SURVIVAL_API FSoftObjectPath GetPieceMeshPath(EFieldTrenchPiece Piece, EFieldTrenchKit Kit = EFieldTrenchKit::German);

	/**
	 * @return The piece's vehicle ramp next to its mesh (<mesh>_Ramp): convex hulls over the earth bank and the bag
	 * walls that vehicles drive over; empty when the piece has no mesh.
	 */
	RTS_SURVIVAL_API FSoftObjectPath GetPieceRampMeshPath(EFieldTrenchPiece Piece, EFieldTrenchKit Kit = EFieldTrenchKit::German);

	/**
	 * @brief Puts a piece so that one of its ports joins an open port.
	 * @param Piece The piece to place.
	 * @param EntryPortIndex Which port of the piece joins; entering a bend from its second port turns it the other way.
	 * @param OpenPort The open end the piece joins.
	 * @param OutPlacement Receives the piece's ground-plane location and yaw; Z is left at zero.
	 * @param OutExitPort Receives the open end of the trench after the piece; unchanged for an End.
	 */
	RTS_SURVIVAL_API void PlacePieceOnPort(
		EFieldTrenchPiece Piece,
		int32 EntryPortIndex,
		const FFieldTrenchOpenPort& OpenPort,
		FFieldTrenchPiecePlacement& OutPlacement,
		FFieldTrenchOpenPort& OutExitPort);

	/**
	 * @brief Plans a trench along a dragged path.
	 * @param DragPath Ground points the cursor passed, from the press to where it is now; at least two apart.
	 * @param MaximumLengthCm The trench is not planned longer than this.
	 * @param MaximumStraightLengthCm Longer straights are not used; shorter ones follow uneven ground better.
	 * @return The pieces in building order: the start cap first and the end cap last; empty for a drag that is
	 * too short for a single straight.
	 */
	RTS_SURVIVAL_API TArray<FFieldTrenchPiecePlacement> PlanAlongPath(
		const TArray<FVector2D>& DragPath,
		float MaximumLengthCm,
		float MaximumStraightLengthCm = 500.0f);

	/**
	 * @brief Plans a trench along a dragged path, see above.
	 * @param Options With a start port the trench starts on it instead of with a start cap; the first piece is
	 * then the first piece of trench. With an end port as well it is planned by FieldTrenchClosing.
	 */
	RTS_SURVIVAL_API TArray<FFieldTrenchPiecePlacement> PlanAlongPath(
		const TArray<FVector2D>& DragPath,
		float MaximumLengthCm,
		const FFieldTrenchPlanOptions& Options);

	/**
	 * @brief Plans a trench along a dragged path, see above.
	 * @param OutOpenEnd Receives the open end of the trench before its end cap; the start port, or the first
	 * point of the drag, when nothing was planned.
	 */
	RTS_SURVIVAL_API TArray<FFieldTrenchPiecePlacement> PlanAlongPath(
		const TArray<FVector2D>& DragPath,
		float MaximumLengthCm,
		const FFieldTrenchPlanOptions& Options,
		FFieldTrenchOpenPort& OutOpenEnd);

	/**
	 * @brief Replaces the part of a drag next to the port it starts on by a curve the bends can follow: out of the
	 * port, a turn no tighter than a bend, then onto the drag. Without it the trench chases the mouse's last wobbles
	 * by the port and folds back on itself in a knot of corners.
	 * @param Port The port the trench is planned from, such as a pit's trench anchor.
	 * @param JoinRadiusCm The drag this near the port is replaced; it rejoins the drag further on, where it can
	 * without turning more than the drag itself does.
	 * @param InOutPath The drag, starting on the port's location; becomes the path the planner follows.
	 */
	RTS_SURVIVAL_API void LeadPathOutOfPort(
		const FFieldTrenchOpenPort& Port,
		float JoinRadiusCm,
		TArray<FVector2D>& InOutPath);

	/** @return A port of a placed piece in world space, pointing out of the piece; unset for a port it has not. */
	RTS_SURVIVAL_API TOptional<FFieldTrenchOpenPort> GetPlacedPort(
		const FFieldTrenchPiecePlacement& Placement,
		int32 PortIndex);

	/** @return Where the centrelines from the ports of a placed piece meet, in the ground plane. */
	RTS_SURVIVAL_API FVector2D GetPlacedMiddle(const FFieldTrenchPiecePlacement& Placement);

	/**
	 * @brief Adds the centreline of a placed piece, one stretch per arm; a bend is followed to within 10 cm.
	 * Straights and end caps run from their first port, all others from the middle to each port.
	 */
	RTS_SURVIVAL_API void AppendCentreline(
		const FFieldTrenchPiecePlacement& Placement,
		TArray<FFieldTrenchSegment>& OutSegments);

	/**
	 * @return The open port facing back out of the trench at an end cap; a cap put on the port of a joined
	 * trench end, turned round, closes that end.
	 */
	RTS_SURVIVAL_API FFieldTrenchOpenPort GetReversedPort(const FFieldTrenchOpenPort& Port);

	/**
	 * @return The kit's straight of a nominal length (62.5, 125, 250 or 500 cm).
	 * @param VariantIndex Picks among the looks of that length; the same index gives the same piece.
	 */
	RTS_SURVIVAL_API EFieldTrenchPiece GetStraightOfLength(float NominalLengthCm, int32 VariantIndex);

	/**
	 * @brief Fills an exact length with straights that all get the same, smallest possible, stretch.
	 * @param From Where the first straight starts and which way they run.
	 * @param LengthCm The length to fill; from about 44 cm on the stretch does not show.
	 * @param LongestStraightCm Longer straights are not used, before the stretch.
	 * @param FirstVariantIndex Picks the looks of the straights; the same index gives the same pieces.
	 * @param OutPieces The straights are added to these; Z is left at zero.
	 */
	RTS_SURVIVAL_API void AppendStraights(
		const FFieldTrenchOpenPort& From,
		float LengthCm,
		float LongestStraightCm,
		int32 FirstVariantIndex,
		TArray<FFieldTrenchPiecePlacement>& OutPieces);

	/** @return The summed length of the pieces, in centimetres. */
	RTS_SURVIVAL_API float GetTotalLengthCm(const TArray<FFieldTrenchPiecePlacement>& Pieces);
}
