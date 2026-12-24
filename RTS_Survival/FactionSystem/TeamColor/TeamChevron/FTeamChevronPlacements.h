// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UPrimitiveComponent;
struct FTeamChevronPlacement;

/**
 * @brief Tells the Soviet vehicle materials (MF_TeamColor_GuardsChevron) where the chevron goes on a mesh. Called by
 * FRTS_TeamColor each time it writes a team colour; meshes without a placement are left alone and show no chevron.
 * Only vehicles and turrets count: factories show some of the same meshes as decoration and have their own team colour.
 */
class FTeamChevronPlacements
{
public:
	/** Writes the placement of the component's mesh to custom primitive data 24-35. */
	static void WriteToPrimitive(UPrimitiveComponent& Primitive);

	/** @return The placement of the component's mesh, or nullptr when it has none or is not on a vehicle or turret. */
	static const FTeamChevronPlacement* FindForPrimitive(const UPrimitiveComponent& Primitive);

	// The last 12 of the 36 floats. Vehicle materials use 0 (flag), 4-7 (colour) and 8 (shot-off armour panels). Shell
	// holes in walls and wrecks use 8-34, so only the last float, 35, proves that a placement was written: it is always
	// above 0 then, and the material paints nothing while it is 0.
	static constexpr int32 FirstPrimitiveDataIndex = 24;
	static constexpr int32 PrimitiveDataCount = 12;

private:
	static const TMap<FSoftObjectPath, FTeamChevronPlacement>& GetPlacements();
};
