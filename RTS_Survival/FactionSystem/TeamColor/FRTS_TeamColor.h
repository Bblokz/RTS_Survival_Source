// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class ASquadUnit;
class UActorComponent;

/**
 * @brief Gives the player's vehicles, team weapons and aircraft their team colour: writes it to custom primitive data 4-7
 * of every primitive of the unit and its child actors (turrets), where the German materials (MF_TeamColor_CamoSwap,
 * MF_TeamColor_GreyGlaze) and the Soviet aircraft (MF_TeamColor_MaskGlaze) show it. Called from ATankMaster::BeginPlay,
 * ATeamWeapon (BeginPlay, owner changes), AAircraftMaster::BeginPlay and ACPPTurretsMaster::SetOwningPlayer (guns on
 * building expansions, which no unit colours).
 * Alpha 0, the default, keeps every camo exactly as authored. See Docs/Rendering/TeamColorShaders.md.
 */
class FRTS_TeamColor
{
public:
	static FLinearColor IconForActor(const AActor* Actor, const FLinearColor& Default);
	static int32 ResolveOwner(const AActor* Actor);
	static void RefreshMatchPrimitive(UActorComponent* Component, const TOptional<FVector4>& Paint);
	static void RefreshMatchChild(AActor* Child);
	static void WatchCapture(AActor& Actor);

	/** Writes the game instance's team colour to the actor when the player owns it and picked a colour. */
	static void ApplyPlayerTeamColorToActor(AActor* Actor);

	/**
	 * @brief For units that can change owner (team weapons taken over by another crew): writes the colour when the
	 * player owns the actor and clears it otherwise, so a captured gun never keeps the previous owner's colour.
	 * @param Actor The unit whose owner was just set or changed.
	 */
	static void RefreshPlayerTeamColorOnActor(AActor* Actor);

	/**
	 * @brief For actors without an RTS component of their own (turrets fight for the player of what they are mounted
	 * on): writes the colour when that player is the human player and clears it otherwise.
	 * @param Actor The turret whose player was just resolved or changed.
	 * @param OwningPlayer The player the actor fights for.
	 */
	static void RefreshTeamColorForOwningPlayer(AActor* Actor, const int32 OwningPlayer);

	/**
	 * @brief Single player: gives a soldier's body the colour of the player it fights for, or clears it. Only the
	 * body, where MF_TeamColor_SoldierBands draws the armbands and helmet stripes: some carried equipment uses tank
	 * camo, which would be repainted. A match paints every mesh of its units by itself.
	 * @param Soldier The soldier that began play or changed owner.
	 */
	static void RefreshSoldierTeamColor(const ASquadUnit& Soldier);
	/**
	 * @brief Writes the current team colour to every player vehicle, team weapon, turret and soldier in the world, also when it
	 * went back to the default,
	 * so a colour picked in the faction menu shows on the hangar preview at once.
	 * @param WorldContextObject Any object in the world to update.
	 */
	static void ApplyPlayerTeamColorToWorldVehicles(const UObject* WorldContextObject);

	/** @return The team colour the player picked; alpha 0 when the vehicles keep their camo. */
	static FLinearColor GetPlayerTeamColor(const UObject* WorldContextObject);

	/**
	 * @brief For things that change hands and are not painted through primitive data (the capture line on the ground).
	 * @param WorldContextObject Any object in the world.
	 * @param OwningPlayer Owner index; a neutral or unknown owner has no colour.
	 * @return That owner's team colour; alpha 0 when it has none.
	 */
	static FLinearColor GetTeamColorOfPlayer(const UObject* WorldContextObject, int32 OwningPlayer);

	static constexpr int32 TeamColorPrimitiveDataIndex = 4;

private:
	friend class FRTSMatchPaletteTest;
	static void PaintMatchActor(AActor& Actor, const FLinearColor& Paint);
	static void SetTeamColorOnActorAndChildren(const AActor* TargetActor, const FLinearColor& TeamColor);
	static bool GetIsOwnedByPlayer(const AActor* Actor);
};
