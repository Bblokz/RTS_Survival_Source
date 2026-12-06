// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTSBarbedWireLine.h"

#include "RTSHedgehogLine.generated.h"

/**
 * @brief A row of Czech hedgehogs the player drags out from the HQ's Barriers tab, laid and paid for one by one like the
 * barbed wire line (ARTSBarbedWireLine does all of it). Every hedgehog becomes the squads' own
 * Ger_Hedgehog_FieldConstruction, so it is crushed by heavy tanks only, its nav area keeps light and medium vehicles
 * out, and each hedgehog publishes two crouch sockets on either side of the row (bPiecesGiveSocketCover) on top of
 * what the cover scan finds around it. The hedgehogs stand close enough
 * that light and medium vehicles find no way between them.
 * Spawned by UBarbedWirePlacementComponent when the player picks the hedgehog line.
 */
UCLASS()
class RTS_SURVIVAL_API ARTSHedgehogLine : public ARTSBarbedWireLine
{
	GENERATED_BODY()

public:
	ARTSHedgehogLine();
};
