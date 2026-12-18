#pragma once

#include "CoreMinimal.h"

class ABuildingExpansion;

/**
 * The skirmish AI's fuel depot (BTX_RusFuelDepot): the long camo bunker with a fuel crane and barrel stack. Once the
 * depot stands its UFuelDeliveryDepotComponent starts on its own; this hands it a truck route from the map edge
 * behind the AI's base and keeps its trucks out of the AI's unit pools.
 */
namespace SkirmishFuelDepot
{
	/**
	 * @brief Called when the AI's depot stands: every truck comes from (and returns to) the map edge on the far side of
	 * the base from the map centre. The route is searched again before each truck, as walls and buildings go up.
	 * @param Depot The standing depot building.
	 * @param BaseHome The AI's home anchor (its controller's location).
	 */
	void Establish(ABuildingExpansion& Depot, const FVector& BaseHome);

	/**
	 * @brief World-free: where a ray leaves the square map, pulled back inside by Inset.
	 * @param MapCentre Centre of the square playable area.
	 * @param HalfExtent Half the square's side.
	 * @param Origin Start of the ray; inside the square.
	 * @param Direction Ray direction (normalised).
	 * @param Inset Distance back along the ray from the edge.
	 * @return The point Inset short of the edge; unset when the ray is degenerate or the point would lie behind Origin.
	 */
	TOptional<FVector2D> GetEdgePoint(const FVector2D& MapCentre, double HalfExtent, const FVector2D& Origin,
	                                  const FVector2D& Direction, double Inset);
}
