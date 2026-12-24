// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

enum class ERTSNetCue : uint8;
class UWeaponState;

/** @brief Host: things a weapon shows besides its shots, told to a guest who sees the unit that carries it. */
struct FRTSWeaponCues
{
	/**
	 * @brief Does nothing in single player, on the guest, and for a weapon the guest cannot name.
	 * @param Weapon Named by its mount and index on the unit.
	 * @param Kind Its player is UWeaponState::NetCopy_PlayCue.
	 * @param Milliseconds How long it takes; zero is allowed.
	 * @param Point World position, when the cue needs one.
	 */
	static void Note(const UWeaponState& Weapon, ERTSNetCue Kind, int32 Milliseconds,
	                 const TOptional<FVector>& Point = {});

	/** @brief A reload that something animates or sounds: a turret whose Blueprint or crew listens, or a railgun. */
	static void NoteReload(const UWeaponState& Weapon, float ReloadSeconds);
};
