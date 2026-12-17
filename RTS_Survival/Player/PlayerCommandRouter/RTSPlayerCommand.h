// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"

enum class ECommandQueueError : uint8;
enum class ETechnology : uint8;

/** The kinds of player orders that travel through FRTSPlayerCommandRouter. */
enum class ERTSPlayerCommandType : uint8
{
	// Every unit moves (or attack-moves) to its own location and takes its own rotation there.
	MoveUnits,
	// Like MoveUnits for squads, with a destination per soldier from the squads-only move preview.
	MoveSquadsPlanned,
	// Every unit gets the ICommands order named by FRTSPlayerCommand::UnitOrderKind.
	UnitOrder
};

/**
 * The ICommands order function a UnitOrder command calls on each of its units.
 * Every value carries the name of the function it calls.
 */
enum class ERTSUnitOrderKind : uint8
{
	None,

	// Orders without a location or target.
	StopCommand,
	DigIn,
	Reinforce,
	FireRockets,
	CancelFireRockets,
	ReturnToBase,
	ExitCargo,
	DetachTow,
	ActivateShield,
	BreakCover,
	EnterCoverAndHold,
	// CustomType: EGrenadeAbilityType.
	CancelThrowingGrenade,
	// CustomType: EAimAbilityType.
	CancelAimAbility,
	// CustomType: ETurretSwapAbility.
	SwapTurret,
	// CustomType: EBehaviourAbilityType.
	ActivateBehaviourAbility,
	// CustomType: EModeAbilityType.
	ActivateModeAbility,
	// CustomType: EModeAbilityType.
	DisableModeAbility,
	ReturnCargo,
	SwitchWeapons,
	// CustomType: ECrewRepairAbilityType.
	CrewRepair,
	CancelHeal,
	// CustomType: ETechnology; uses RequiredTechnologies.
	ResearchTechnology,

	// Orders with a location: the unit entry's Location (RotateTowards: its Rotation).
	RetreatToLocation,
	AttackGround,
	ReverseUnitToLocation,
	PatrolToLocation,
	MarchToLocation,
	GrappleToLocation,
	// CustomType: EGrenadeAbilityType.
	ThrowGrenade,
	// CustomType: EAimAbilityType.
	AimAbility,
	// CustomType: EAttachWeaponAbilitySubType.
	FireAttachedWeaponAbility,
	RotateTowards,

	// Orders with a target actor: FRTSPlayerCommand::Target.
	AttackActor,
	RepairActor,
	HealTarget,
	HarvestResource,
	ScavengeObject,
	// The target is an AItemsMaster.
	PickupItem,
	CaptureActor,
	EnterCargo,
	ManAbandonedTeamWeapon,
	// CustomType: ETowedActorTarget.
	TowActor,
	ReturnCargoToDropOff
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

	/**
	 * @return The actor even when it is already marked as destroyed; null only once it is gone from memory.
	 * Unit orders use this so the order function gets the same pointer the issuer held.
	 */
	AActor* ResolveEvenIfDestroyed() const
	{
		constexpr bool bEvenIfPendingKill = true;
		return Actor.Get(bEvenIfPendingKill);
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

	// The order function of a UnitOrder command; None for every other type.
	ERTSUnitOrderKind UnitOrderKind = ERTSUnitOrderKind::None;

	// Ordered and filtered by the issuer: the order is carried out for these units in this order.
	TArray<FRTSPlayerCommandUnit, TInlineAllocator<16>> Units;

	FRTSCommandActorRef Target;

	FVector Location = FVector::ZeroVector;

	FRotator Rotation = FRotator::ZeroRotator;

	EAbilityID AbilityId = EAbilityID::IdNoAbility;

	// The subtype parameter of a unit order, stored as its integer value; ERTSUnitOrderKind names the enum per order.
	int32 CustomType = 0;

	// ResearchTechnology only: the technologies that must already be researched, copied from the unit's research
	// component. A host has to look these up itself (from Technology and the unit) instead of trusting the issuer.
	TArray<ETechnology> RequiredTechnologies;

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
