// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"

enum class ECommandQueueError : uint8;

/** The kinds of player orders that travel through FRTSPlayerCommandRouter. */
enum class ERTSPlayerCommandType : uint8
{
	// Every unit moves (or attack-moves) to its own location and takes its own rotation there.
	MoveUnits,
	// Like MoveUnits for squads, with a destination per soldier from the squads-only move preview.
	MoveSquadsPlanned
};

namespace RTSPlayerCommandFlags
{
	// The order replaces the unit's command queue instead of being appended to it.
	inline constexpr uint8 ResetQueue = 1 << 0;
	// The move stops to fight enemies on the way.
	inline constexpr uint8 AttackMove = 1 << 1;
	// The final rotation is kept even when a vehicle arrives in reverse.
	inline constexpr uint8 ForceFinalRotation = 1 << 2;
}

/**
 * @brief Names one actor inside a player command.
 * Everything in a command that points at an actor goes through this struct, so how an actor is identified is
 * decided in one place.
 */
struct FRTSCommandActorRef
{
	TWeakObjectPtr<AActor> Actor;

	/** @return The actor, or null when it no longer exists. */
	AActor* Resolve() const
	{
		return Actor.Get();
	}
};

/** One unit of a player command with the values that differ per unit. */
struct FRTSPlayerCommandUnit
{
	FRTSCommandActorRef Unit;

	FVector Location = FVector::ZeroVector;

	FRotator Rotation = FRotator::ZeroRotator;

	// This unit's slice of FRTSPlayerCommand::SoldierDestinations; only used by MoveSquadsPlanned.
	int32 FirstSoldierDestination = 0;
	int32 NumSoldierDestinations = 0;
};

/**
 * @brief One order of one player, complete enough to be carried out without the issuer's input state.
 * The issuer decodes the input, picks and orders the units and computes the locations; it then fills this struct
 * and hands it to FRTSPlayerCommandRouter::Submit.
 */
struct FRTSPlayerCommand
{
	// Owner index of the player that gives the order; 0 lets the router fill it in from the issuing controller.
	uint8 IssuingPlayer = 0;

	ERTSPlayerCommandType Type = ERTSPlayerCommandType::MoveUnits;

	// Ordered and filtered by the issuer: the order is carried out for these units in this order.
	TArray<FRTSPlayerCommandUnit, TInlineAllocator<16>> Units;

	FRTSCommandActorRef Target;

	FVector Location = FVector::ZeroVector;

	FRotator Rotation = FRotator::ZeroRotator;

	EAbilityID AbilityId = EAbilityID::IdNoAbility;

	int32 CustomType = 0;

	// Combination of RTSPlayerCommandFlags.
	uint8 Flags = 0;

	// Per-soldier destinations of MoveSquadsPlanned; every unit entry names its own slice.
	TArray<FSquadUnitPlannedDestination> SoldierDestinations;

	void SetFlag(const uint8 Flag, const bool bEnabled)
	{
		Flags = bEnabled ? static_cast<uint8>(Flags | Flag) : static_cast<uint8>(Flags & ~Flag);
	}

	bool HasFlag(const uint8 Flag) const
	{
		return (Flags & Flag) != 0;
	}
};

/** What happened to a submitted player command. */
struct FRTSPlayerCommandResult
{
	// Number of units that accepted the order.
	uint32 NumAccepted = 0;

	// One entry per unit of the command, in the command's unit order.
	TArray<ECommandQueueError, TInlineAllocator<16>> PerUnit;
};
