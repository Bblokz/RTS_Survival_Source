#pragma once
#include "../Events/RTSNetEventTypes.h"

/** @brief Regenerate canonical world records from installed component state while simulation is fenced. */
struct FRTSFacetReadback
{
	static bool Read(AActor& Actor, ERTSNetFacet Facet, TArray<uint8>& Out);
private:
	static bool Wall(AActor& Actor, ERTSNetFacet Facet, TArray<uint8>& Out);
	static bool Pieces(AActor& Actor, ERTSNetFacet Facet, TArray<uint8>& Out);
	static bool Segments(AActor& Actor, TArray<uint8>& Out);
	static TArray<uint8> Mask(const class ADestructibleSplineActor& Spline);
	static bool Training(AActor& Actor, TArray<uint8>& Out);
	static bool Amount(AActor& Actor, TArray<uint8>& Out);
};
