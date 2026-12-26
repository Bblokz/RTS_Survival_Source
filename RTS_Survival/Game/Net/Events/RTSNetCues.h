// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;
struct FRTSNetEventPlayArgs;

/**
 * What a cue shows. The numbers go over the wire: a new cue goes before Count and needs a new protocol version.
 * Every cue has one player on the guest, registered in the file of the feature it belongs to.
 */
enum class ERTSNetCue : uint8
{
	None,
	// Texts that float above a unit.
	DropOffIncome, HarvesterText, TeamWeaponText, ConverterText,
	// Weapons and abilities.
	TankFlare, VehicleGrenadeThrow, VehicleGrenadeExplode, AirburstLaunch, AirburstBurst,
	// Buildings and deliveries.
	SaleStarted, SaleRefund, ColdMortarShell, ColdMortarWreck,
	// Sounds.
	InfantryChatter, StressShout, AmbushWarning,
	// What a weapon shows besides its shots. Param names the weapon on the unit.
	WeaponReload, WeaponCharge, SniperAim, MineDamage,
	// Small effects and sounds. EffectAt and SoundAt carry the key of the asset, see RTSNetLoadedAsset.h.
	HealIcon, EffectAt, SoundAt, ResourceGain, AircraftRearmed, WeaponPickedUp, AircraftDropOff, FireHeat, GrappleReel, WreckHole,
	// Arms and charge of the heavy charge layer. Param is EChargeLayerStep, Amount the skipped percent or the shot id.
	ChargeLayerStep,
	// Arc from the drum crane to the rail gun that got the charge: Point is its start, End the gun.
	RailDrumCharge,
	Count
};

/** Who may be told about a cue. */
enum class ERTSNetCueAudience : uint8
{
	// Only the player who owns the unit, like the texts and voices of one's own units.
	Owner,
	// Everybody who sees the unit through the fog of war at this moment.
	Seers,
	// Everybody, seen or not. Only for things the host shows without looking at the fog as well.
	Everyone
};

/** @brief One thing the host shows once. What Param, Amount and the points mean is up to the cue. */
struct FRTSNetCue
{
	ERTSNetCue Kind = ERTSNetCue::None;
	uint8 Param = 0;
	int32 Amount = 0;
	TOptional<FVector> Point;
	TOptional<FVector> End;
};

/** @brief Valid only during the call. */
struct FRTSNetCuePlayArgs
{
	UWorld& World;
	// The guest's copy of the unit. Null when the cue was sent without one, or when the copy has already gone.
	AActor* Target = nullptr;
	const FRTSNetCue& Cue;
	// How long ago this happened on the host, for effects that must catch up.
	float LateSeconds = 0;
	// Too late to show or play anything. Only settle what stays.
	bool bEndStateOnly = false;
};

namespace RTSNetCueWire
{
	constexpr uint8 HasAmount = 1;
	constexpr uint8 HasPoint = 2;
	constexpr uint8 HasEnd = 4;
	constexpr uint8 FlagsEnd = 8;
	constexpr int32 AmountBytes = 4;
}

/**
 * @brief Tell the guest about something the host shows once: a text, a sound, an effect.
 * What stays visible belongs in a Look field or a runtime actor state, because a player who rejoins gets no old cues.
 */
struct FRTSNetCues
{
	using FPlayer = void (*)(const FRTSNetCuePlayArgs&);

	/**
	 * @brief Call on the host where it shows the thing itself, before any check of the host's own camera or player.
	 * Does nothing in single player and on the guest.
	 * @param Subject The unit it belongs to. A unit the guest does not know is refused: use NoteAt for those.
	 * @param Cue Packed at once; nothing is kept.
	 * @param Audience Who may learn of it.
	 * @param bMayGetLost For sounds and other things nobody misses once. They are not sent again after packet loss.
	 */
	static void Note(const AActor& Subject, const FRTSNetCue& Cue, ERTSNetCueAudience Audience, bool bMayGetLost = false);

	/** @brief For things without a unit of their own. Everybody is told, so never use it for something in the fog. */
	static void NoteAt(UWorld* World, const FRTSNetCue& Cue);

	static void Register(ERTSNetCue Kind, FPlayer Player);
	static void Play(const FRTSNetEventPlayArgs& Args);

	static bool Pack(const FRTSNetCue& Cue, struct FRTSNetEvent& OutEvent);
	static bool Unpack(const struct FRTSNetEvent& Event, FRTSNetCue& OutCue);

	/**
	 * @brief Log one line per side that the check script compares, only with -RTSNetCueLines.
	 * @param Actor Named by its network address, which is equal on both sides.
	 * @param What Short name of the thing, equal on both sides.
	 * @param Value What this side really shows now.
	 */
	static void Proof(const AActor* Actor, const TCHAR* What, const FString& Value);
	/** @brief The same for what happens many times a second: the first few of each kind, then one in every hundred. */
	static void ProofSome(const AActor* Actor, const TCHAR* What);
	static bool GetIsProofOn();
};
