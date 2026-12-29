// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UTexture2D;

namespace WallHoleFieldConstants
{
	// The material unrolls the wall along at most this many path points (two segments: straight walls and L corners).
	inline constexpr int32 MaxPathPoints = 3;
	// Channels of the field texture: front face (path left side), back face, tank breach (both faces).
	inline constexpr int32 FrontChannel = 0;
	inline constexpr int32 BackChannel = 1;
	inline constexpr int32 BreachChannel = 2;
	// Field values are stored as f in [-1, 1] -> byte (f * 0.5 + 0.5) * 255; f > 0 is removed.
	inline constexpr float FieldMin = -1.f;
	inline constexpr float FieldMax = 1.f;
	// Shell holes store f = (radius - distance) / HoleEdgeScale: distance from the edge in cm, not a share of the
	// radius, so the shader's edge noise and scorch ring are the same few cm on every hole. A share of the radius made
	// big holes wobble by most of a metre and ringed them in a metre of soot (they read as melted, not broken).
	inline constexpr float HoleEdgeScale = 40.f;
	// Shell holes are jittered polygons (seeded by the hole's spot, so a field rebuild draws the same shape): broken
	// concrete has straight-ish fracture edges and corners, not a circle.
	inline constexpr int32 HolePolygonCorners = 7;
	inline constexpr float HolePolygonJitter = 0.24f;
	// Material parameter names (Tools/WallChunks/make_wall_field_holes_material.py).
	inline const FName TextureParameter = TEXT("WallFieldTexture");
	inline const FName PathAParameter = TEXT("WallFieldPathA");
	inline const FName PathBParameter = TEXT("WallFieldPathB");
	inline const FName MapParameter = TEXT("WallFieldMap");
}

/** One tank breach: the stretch of the unrolled wall a hull crossed and how far the wall above it has fallen. */
struct FWallHoleFieldBreach
{
	// Along-wall interval the hull covered (cm along the path).
	float UMin = 0.f;
	float UMax = 0.f;
	// Mesh-space Z of the ground under the breach and the hull's height above it.
	float GroundZ = 0.f;
	float HullHeight = 250.f;
	// 0: only the hull-sized gap; 1: the wall above has fallen in a V up to the top.
	float TopCollapse = 0.f;
	// Widening of the V per cm above the hull (each side), and the jagged edge band.
	float VSlope = 0.45f;
	float EdgeBand = 110.f;
	// A ragged stub of wall that stays at the foot of the breach.
	float StubHeight = 18.f;
};

/** One shell hole on the unrolled wall: centre along the path, height, and the radius on each face. */
struct FWallHoleFieldHole
{
	float U = 0.f;
	float Z = 0.f;
	float FrontRadius = 0.f;
	float BackRadius = 0.f;
};

/** Wall left hanging in the air once holes and breaches cut it off from the ground (texel indices of the field). */
struct FWallHoleFieldIsland
{
	TArray<int32> Texels;
	float CentreU = 0.f;
	float CentreZ = 0.f;
	float Area = 0.f;
	// Thin slivers and tongues still joined to the wall (no debris: their texels are scattered).
	bool bIsSlivers = false;
	// Next to a tank breach: it fell with the breach. Written as breach (it does not use up the shell hole budget, and
	// weapon blocks treat it as open), not as shell holes.
	bool bTouchesBreach = false;
	// Still joined to the wall, but over an opening too wide to span (FWallHoleFieldSpanRule).
	bool bLostItsSpan = false;
};

/**
 * @brief When wall over an opening comes down although it still touches the rest of the wall. Masonry carries its load down
 * in a cone: over a wide opening the wall inside the cone's shadow hangs on nothing. Off while MinArea is 0.
 */
struct FWallHoleFieldSpanRule
{
	// How far the load moves sideways per cm of height: 0.5 lets a 3 m gap take the wall down up to 3 m above it.
	float SpreadPerHeight = 0.5f;
	// A pier between two openings narrower than this carries nothing, cm.
	float MinPierWidth = 60.f;
	// Smaller pieces keep hanging, cm2 of wall (window openings do not count).
	float MinArea = 0.f;

	bool GetIsOn() const { return MinArea > 0.f; }
};

/** A piece of a section that comes off: its own small mask, cut out of the wall's field. */
struct FWallHoleFieldChunk
{
	// Texels as the wall's texture has them: R and G with the holes that were in it, B with everything around it removed.
	TArray<FColor> Texels;
	int32 Width = 0;
	int32 Height = 0;
	// Material map of this smaller texture (as GetMapParameter).
	FLinearColor Map = FLinearColor::Transparent;
	// Mesh space, wall thickness included.
	FBox Bounds = FBox(ForceInit);
	float Area = 0.f;
};

/**
 * @brief Wall damage as a small CPU-written texture of the unrolled wall face instead of hole slots, so any number of
 * holes stay apart and the shader pays one sample. Owned by UWallHoleDamageComponent in field mode.
 */
class FWallHoleField
{
public:
	/**
	 * @brief Lays the field over the wall: the path the face unrolls along and the texel grid.
	 * @param InPathPoints Mesh-space XY centre line of the wall, 2 or 3 points.
	 * @param InThickness Wall thickness; a shell punches through to the other face when its radius exceeds it.
	 * @param ZMin Mesh-space bottom of the wall.
	 * @param ZMax Mesh-space top of the wall.
	 * @param InTexelSize Field resolution in cm.
	 * @param MaxTexels Field width and height cap.
	 */
	void Init(const TArray<FVector2D>& InPathPoints, float InThickness, float ZMin, float ZMax, float InTexelSize,
	          int32 MaxTexels);

	bool GetIsInitialised() const { return M_Width > 0; }

	/**
	 * @brief Where a mesh-space point lies on the unrolled wall.
	 * @param MeshPoint Point in the wall mesh's space.
	 * @param OutU Distance along the path.
	 * @param OutOffset Signed distance from the centre line; positive is the front face.
	 */
	void ProjectToPath(const FVector& MeshPoint, float& OutU, float& OutOffset) const;

	/**
	 * @brief Mesh-space point on one face of the unrolled wall.
	 * @param U Distance along the path.
	 * @param Z Mesh-space height.
	 * @param FaceSide +1 front face, -1 back face, 0 the centre line.
	 * @param OutFaceNormal Normal of the front face there (mesh space).
	 */
	FVector GetMeshPoint(float U, float Z, float FaceSide, FVector& OutFaceNormal) const;

	/**
	 * @brief Along-wall interval a footprint (a tank hull seen from above) covers where it crosses the centre line.
	 * @param Centre Footprint centre, mesh XY.
	 * @param AxisX Footprint forward axis (unit), mesh XY.
	 * @param AxisY Footprint right axis (unit), mesh XY.
	 * @param HalfExtent Half length and half width of the footprint.
	 * @param OutUMin Receives the start of the interval along the path.
	 * @param OutUMax Receives the end of the interval along the path.
	 * @return False when the footprint does not reach the centre line.
	 */
	bool GetFootprintInterval(const FVector2D& Centre, const FVector2D& AxisX, const FVector2D& AxisY,
	                          const FVector2D& HalfExtent, float& OutUMin, float& OutUMax) const;

	float GetPathLength() const { return M_PathLength; }
	int32 GetSegmentCount() const { return FMath::Max(0, M_PathPoints.Num() - 1); }

	/**
	 * @brief One straight run of the wall's centre line.
	 * @param SegmentIndex 0 .. GetSegmentCount() - 1.
	 * @param OutStart Mesh-space XY start.
	 * @param OutEnd Mesh-space XY end.
	 * @param OutUStart Distance along the path at the start.
	 * @param OutUEnd Distance along the path at the end.
	 */
	void GetSegment(int32 SegmentIndex, FVector2D& OutStart, FVector2D& OutEnd, float& OutUStart, float& OutUEnd) const;
	float GetThickness() const { return M_Thickness; }
	float GetZMin() const { return M_ZMin; }
	float GetZMax() const { return M_ZMax; }

	/**
	 * @brief Exit hole of a shell on the far face. A thin wall spalls a wider crater at the back than the entry hole;
	 * a thick one (sandbags) is only punched through by shells wider than it is thick, and then narrower.
	 * @param Radius Entry hole radius.
	 * @return Exit radius; zero when the shell does not get through.
	 */
	float GetThroughRadius(float Radius) const;

	/** @return Half width of a breach at the top of the wall once its top has fully fallen (V included). */
	float GetBreachTopHalfWidth(const FWallHoleFieldBreach& Breach) const;

	void Clear();
	void AddHole(const FWallHoleFieldHole& Hole, bool bIsFrontSide);
	void AddBreach(const FWallHoleFieldBreach& Breach);

	/** @return True when the face at this unrolled point is already gone (hole on that face or breach). */
	bool GetIsRemoved(float U, float Z, bool bIsFrontSide) const;

	/** @return True when a tank breach has removed the wall at this unrolled point. */
	bool GetIsInBreach(float U, float Z) const;

	/**
	 * @return Removed area of the wall face, cm²: shell holes on the front face, plus the breaches when asked.
	 * @param bIncludeBreaches False counts shell holes only (the shell hole budget ignores what tanks broke).
	 */
	float GetRemovedArea(bool bIncludeBreaches = true) const;

	/**
	 * @brief Wall no longer joined to the foot of the wall: cut loose by holes and breaches, or held only by bridges
	 * thinner than the hole edge's noise (they read as floating chunks or melted drips). Nothing is written.
	 * @param OutIslands Receives every unsupported piece.
	 */
	void FindUnsupportedIslands(TArray<FWallHoleFieldIsland>& OutIslands) const;
	/** Removes an island on both faces. */
	void RemoveIsland(const FWallHoleFieldIsland& Island);

	// ---- Sections that fall as pieces (WallHoleFieldSections.cpp) ----
	void SetSpanRule(const FWallHoleFieldSpanRule& Rule) { M_SpanRule = Rule; }
	const FWallHoleFieldSpanRule& GetSpanRule() const { return M_SpanRule; }
	/** @brief Which texels have wall behind them: not the windows, not the air over a ragged top. Null: all of them. */
	void SetMasonry(const TSharedPtr<const TBitArray<>>& Masonry) { M_Masonry = Masonry; }
	int32 GetColumnCount() const { return M_Width; }
	int32 GetRowCount() const { return M_Height; }
	/** @return Middle of a texel on the unrolled wall. */
	FVector2D GetTexelPoint(const int32 Texel) const
	{
		return FVector2D(GetTexelU(Texel % M_Width), GetTexelZ(Texel / M_Width));
	}
	/** @return Wall behind these texels, cm2. */
	float GetMasonryArea(TConstArrayView<int32> Texels) const;
	/** @return Share of the wall that still stands, 0..1, foot below FootHeight not counted. */
	float GetStandingMasonryShare(float FootHeight) const;
	/** @return Texels a breach opened that were still wall in the field before it. */
	TArray<int32> FindNewlyBreached(const FWallHoleField& Before) const;
	/** @return Standing texels above a line along the wall. */
	TArray<int32> FindStandingAbove(TFunctionRef<float(float)> GetCutZ) const;
	/**
	 * @brief Takes a section out of both faces, with a ragged edge. Counts as breach, like islands beside a breach.
	 * @param Texels Texels of the section.
	 */
	void RemoveSection(TConstArrayView<int32> Texels);
	/**
	 * @brief Splits a section into jagged pieces. Call it on the field as it was before the section went.
	 * @param Texels Texels of the section.
	 * @param WantedChunks Pieces at most; texels without wall behind them make none.
	 * @param Seed Same seed, same pieces.
	 * @param OutChunks Receives the pieces.
	 */
	void CutChunks(TConstArrayView<int32> Texels, int32 WantedChunks, int32 Seed, TArray<FWallHoleFieldChunk>& OutChunks) const;
	/** @return A new texture with these texels, set up for the hole material; null when the engine makes none. */
	static UTexture2D* MakeTexture(const TArray<FColor>& Texels, int32 Width, int32 Height);

	/** @return Face area of the unrolled wall, cm². */
	float GetFaceArea() const { return M_PathLength * (M_ZMax - M_ZMin); }

	/**
	 * @brief Creates the texture on first use and uploads the field.
	 * @param InOutTexture The component's texture; created (transient) when null.
	 */
	void Upload(TObjectPtr<UTexture2D>& InOutTexture) const;

	// Material parameters: path points (A: P0, P1; B: P2, segment count) and the texel map (UMin, ZMin, 1/W, 1/H).
	FLinearColor GetPathAParameter() const;
	FLinearColor GetPathBParameter() const;
	FLinearColor GetMapParameter() const;

private:
	void BuildPath(const TArray<FVector2D>& InPathPoints);
	// Texels are allocated on the first write: hundreds of wall pieces on a map are never damaged.
	void EnsureTexels();
	/** @return True when a texel within Reach texels (4 directions) of this one is in a breach. */
	bool GetIsNearBreach(int32 TexelIndex, int32 Reach) const;
	// Writes max(existing, f) into one channel for every texel in the U/Z rectangle, f from the callback.
	template <typename FieldFunction>
	void WriteMax(int32 Channel, float UFrom, float UTo, float ZFrom, float ZTo, FieldFunction&& GetField);
	void WriteHoleChannel(int32 Channel, float U, float Z, float Radius, uint32 ShapeSeed);
	/** @return Mesh-space height above the ground where a breach's V starts (lower on a wall barely taller than the hull). */
	float GetBreachVStart(const FWallHoleFieldBreach& Breach) const;
	float GetTexelU(int32 Column) const { return M_UMin + (Column + 0.5f) * M_TexelSize; }
	float GetTexelZ(int32 Row) const { return M_ZMin + (Row + 0.5f) * M_TexelSize; }
	uint8 GetChannel(int32 Column, int32 Row, int32 Channel) const;
	static uint8 EncodeField(float Field);
	/**
	 * @brief Adds the wall that lost its span (FWallHoleFieldSpanRule) to the islands.
	 * @param Solid Texels that can carry.
	 * @param Held Solid texels still joined to the foot.
	 * @param OutIslands Receives every piece of at least the rule's area.
	 */
	// Threads of wall left between two sections that fell one after the other.
	void RemoveLeftRims();
	void AddLostSpans(const TBitArray<>& Solid, const TBitArray<>& Held, TArray<FWallHoleFieldIsland>& OutIslands) const;
	bool GetIsMasonry(const int32 Texel) const { return not M_Masonry.IsValid() || (*M_Masonry)[Texel]; }
	/** @return Mesh box of a stretch of the unrolled wall, both faces. */
	FBox GetMeshBox(const FBox2D& Stretch) const;

	TArray<FVector2D, TInlineAllocator<WallHoleFieldConstants::MaxPathPoints>> M_PathPoints;
	// Path length up to each point.
	TArray<float, TInlineAllocator<WallHoleFieldConstants::MaxPathPoints>> M_PathDistances;
	float M_PathLength = 0.f;
	float M_Thickness = 20.f;
	float M_UMin = 0.f;
	float M_ZMin = 0.f;
	float M_ZMax = 0.f;
	float M_TexelSize = 6.f;
	int32 M_Width = 0;
	int32 M_Height = 0;
	// BGRA texels as the texture stores them: R front, G back, B breach.
	TArray<FColor> M_Texels;
	FWallHoleFieldSpanRule M_SpanRule;
	TSharedPtr<const TBitArray<>> M_Masonry;
};
