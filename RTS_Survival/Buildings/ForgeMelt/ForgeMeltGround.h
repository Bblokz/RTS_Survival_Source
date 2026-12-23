// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "ForgeMeltNetwork.h"
#include "ForgeMeltTypes.h"

class ANavigationData;
class AActor;
class UPrimitiveComponent;
class UWorld;
struct FOverlapResult;

/**
 * @brief Collects the terrain for the melt channels from the world and remembers it, so that a preview looks at each spot once.
 * Call Refresh when a line starts, and SetNetwork when the channels change. The terrain is only good while this object lives.
 */
class FForgeMeltGround
{
public:
	explicit FForgeMeltGround(UWorld& World);

	FForgeMeltGround(const FForgeMeltGround&) = delete;
	FForgeMeltGround& operator=(const FForgeMeltGround&) = delete;

	/** Forgets what may have changed and collects buildings and roads round a place. Ground heights are kept. */
	void Refresh(const FVector& Around);

	/** The built channels cut the navmesh themselves; near them the ground is judged by its slope instead. */
	void SetNetwork(const FForgeMeltNetwork& Network) { M_Network = Network; }

	const FForgeMeltTerrain& GetTerrain() const { return M_Terrain; }

private:
	TWeakObjectPtr<UWorld> M_World;
	TWeakObjectPtr<const ANavigationData> M_NavData;
	FForgeMeltTerrain M_Terrain;
	FForgeMeltNetwork M_Network;
	// Traces go up and down from here.
	double M_ReferenceHeight = 0.0;
	TMap<FIntPoint, double> M_Heights;
	TMap<FIntPoint, bool> M_PassableCells;

	double GetHeight(const FVector2D& Point);
	double GetHeightAtCorner(const FIntPoint& Corner);
	double TraceHeight(const FVector2D& Point) const;

	bool GetIsPassable(const FVector2D& Point);
	bool FindIsPassable(const FVector2D& Point);
	bool GetIsNearChannels(const FVector2D& Point) const;
	bool GetIsLevelEnough(const FVector2D& Point);

	void CollectBlockedAreas(const UWorld& World, const FVector& Around);
	static bool GetIsBlocking(const FOverlapResult& Overlap);
	static FForgeMeltObstacle MakeArea(const UPrimitiveComponent& Component, int32 ItemIndex);

	void CollectRoads(const UWorld& World);
};
