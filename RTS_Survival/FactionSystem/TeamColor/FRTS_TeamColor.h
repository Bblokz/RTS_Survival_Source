// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * @brief Gives the player's vehicles and team weapons their team colour: writes it to custom primitive data 4-7 of every
 * primitive of the unit and its child actors (turrets), where the German materials (MF_TeamColor_CamoSwap,
 * MF_TeamColor_GreyGlaze) show it. Called from ATankMaster::BeginPlay and ATeamWeapon (BeginPlay, owner changes).
 * Alpha 0, the default, keeps every camo exactly as authored. See Docs/Rendering/TeamColorShaders.md.
 */
class RTS_SURVIVAL_API FRTS_TeamColor
{
public:
	/** Writes the game instance's team colour to the actor when the player owns it and picked a colour. */
	static void ApplyPlayerTeamColorToActor(AActor* Actor);

	/**
	 * @brief For units that can change owner (team weapons taken over by another crew): writes the colour when the
	 * player owns the actor and clears it otherwise, so a captured gun never keeps the previous owner's colour.
	 * @param Actor The unit whose owner was just set or changed.
	 */
	static void RefreshPlayerTeamColorOnActor(AActor* Actor);

	/**
	 * @brief Writes the current team colour to every player vehicle in the world, also when it went back to the default,
	 * so a colour picked in the faction menu shows on the hangar preview at once.
	 * @param WorldContextObject Any object in the world to update.
	 */
	static void ApplyPlayerTeamColorToWorldVehicles(const UObject* WorldContextObject);

	/** @return The team colour the player picked; alpha 0 when the vehicles keep their camo. */
	static FLinearColor GetPlayerTeamColor(const UObject* WorldContextObject);

	static constexpr int32 TeamColorPrimitiveDataIndex = 4;

private:
	static void SetTeamColorOnActorAndChildren(const AActor* TargetActor, const FLinearColor& TeamColor);
	static bool GetIsOwnedByPlayer(const AActor* Actor);
};
