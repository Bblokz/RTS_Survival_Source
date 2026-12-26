// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

class FShieldRailNetwork;

/** The three surfaces of a platform, each with its own material. */
enum class EShieldRailPlateSurface : uint8
{
	Top,
	Kerb,
	Side,
	Count
};

/** @brief A stretch of striped kerb on one side of a platform, in the platform's own axes. */
struct FShieldRailPlateKerb
{
	// 0 to 3 face +X, +Y, -X and -Y. 4 to 7 are the cut corners, each after the side with that number minus four.
	int32 Side = 0;
	// Along the side from its middle, X from, Y to, in the direction from +X to +Y round the platform.
	FVector2D Range = FVector2D::ZeroVector;

	bool operator==(const FShieldRailPlateKerb& Other) const { return Side == Other.Side && Range == Other.Range; }
};

/** @brief What a platform looks like apart from its size; it changes with the plates and the track beside it. */
struct FShieldRailPlateShape
{
	// The corner after side 0, 1, 2 and 3.
	TStaticArray<bool, 4> bIsCornerCut = TStaticArray<bool, 4>(InPlace, false);
	// By side and then along it.
	TArray<FShieldRailPlateKerb> Kerbs;

	bool operator==(const FShieldRailPlateShape& Other) const
	{
		return bIsCornerCut == Other.bIsCornerCut && Kerbs == Other.Kerbs;
	}
};

/** @brief One surface as triangles, around the centre of the platform's top. */
struct FShieldRailPlateSection
{
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FVector> Tangents;
};

/** The shape of a platform: concrete of any size with a striped kerb, as under the Soviet war factory. */
namespace ShieldRailPlateMesh
{
	constexpr double KerbWidth = 30.0;
	constexpr double KerbHeight = 10.0;
	// Half the gap for track; the kerb ends inside the blocks beside the sill, see PlatformEntry in the track kit.
	constexpr double EntryHalfWidth = 330.0;
	// Taken off both sides at a corner, so that a loop can bend round it: that needs 285 at the smallest radius.
	constexpr double CornerCut = 300.0;

	/**
	 * @brief Finds where a platform has a kerb: all round, but not where track comes in and not where its concrete goes on
	 * into the plate beside it. Its corners are cut, except where one of those two is too near.
	 * @param Region The platform.
	 * @param Regions All platforms; it may be one of them.
	 * @param Network The track.
	 */
	FShieldRailPlateShape MakeShape(
		const FShieldRailRegion& Region, const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Network);

	/** @return One section per surface. */
	TStaticArray<FShieldRailPlateSection, static_cast<int32>(EShieldRailPlateSurface::Count)> MakeMesh(
		const FShieldRailRegion& Region, const FShieldRailPlateShape& Shape);
}
