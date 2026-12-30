// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainingQueueItem/QueueItem.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"

enum class ECommandQueueError : uint8;
enum class ETechnology : uint8;
enum class ERTSResourceType : uint8;

/** The kinds of player orders that travel through FRTSPlayerCommandRouter. */
enum class ERTSPlayerCommandType : uint8
{
	// Every unit moves (or attack-moves) to its own location and takes its own rotation there.
	MoveUnits,
	// Like MoveUnits for squads, with a destination per soldier from the squads-only move preview.
	MoveSquadsPlanned,
	// Every unit gets the ICommands order named by FRTSPlayerCommand::UnitOrderKind.
	UnitOrder,

	// Per-unit settings that are not orders: no command queue, no result code of their own. Every unit that the
	// setting was applied to reports NoError.

	// Every unit drops its commands and becomes idle (ICommands::SetUnitToIdle).
	SetUnitToIdle,
	// Every unit takes the aggro stance. CustomType: ERTSAggroBehaviour.
	SetAggroStance,
	// Every unit takes the target preference. CustomType: ETargetPreference.
	SetTargetPreference,
	// Every unit switches one of its resource conversions on (flag Enable) or off. CustomType: the conversion
	// type (EResourceConversionAbilityType).
	SetResourceConversionEnabled,

	// Actions on one object of the player, named by FRTSPlayerCommand::SubObject. They have no units;
	// FRTSPlayerCommandResult::bActionResult holds what the called function returned.

	// The trainer component queues TrainingItem (UTrainerComponent::AddToQueue).
	TrainerQueueAdd,
	// The trainer component drops the last queued item of TrainingOption
	// (UTrainerComponent::RemoveLastInstanceOfTypeFromQueue).
	TrainerQueueRemoveLast,
	// The trainer component holds (flag Enable) or releases the queued items of TrainingOption
	// (UTrainerComponent::SetOptionOnHold).
	TrainerSetOptionOnHold,
	// The trainer component moves its rally point to Location, onto Target when the action is not None
	// (UTrainerComponent::MoveRallyPointToTarget). CustomType: ERallyPointAction.
	SetRallyPoint,
	// The tech manager pays ResourceCosts and researches for Duration seconds
	// (UPlayerTechManager::TryPayAndStartResearch). CustomType: ETechnology.
	StartResearch,
	// Target is sold (RTSSellRules::ExecuteSale); SubObject is the clicked part of it, which matters for a trench.
	SellActor,
	// The weapon loads another shell type (UWeaponState::ChangeWeaponShellType). CustomType: EWeaponShellType;
	// WeaponName is the weapon's name.
	SetWeaponShellType,

	// Placement. The issuer shows the preview, decides where it goes and whether that spot is allowed; the command
	// carries the result of that and is carried out as it stands.

	// The trainer component queues TrainingItem as a field defense (UTrainerComponent::AddFieldDefenseToQueue) at
	// Location with Rotation. CustomType: EBuildingExpansionType; Target: the static preview that marks the spot;
	// SecondSubObject: the requirement of the training option, may be empty.
	TrainerQueueFieldDefense,
	// Target, a trench the issuer laid out as a preview, starts digging the plan it shows
	// (ARTSFieldTrench::StartConstruction). OwningPlayer pays ResourceCosts per piece.
	StartFieldTrench,
	// Target, a barbed wire or hedgehog line the issuer laid out as a preview, starts building the plan it shows
	// (ARTSBarbedWireLine::StartConstruction). OwningPlayer pays ResourceCosts per piece.
	StartBarrierLine,
	// Target, a trench, gets a position on piece PieceIndex near Location (ARTSFieldTrench::AddModification) and the
	// resource manager in SubObject pays ResourceCosts for it; the position is taken off again when the price cannot
	// be paid. CustomType: EBuildingExpansionType. FRTSPlayerCommandResult::SpawnedActor is the position.
	SetTrenchModification,
	// Target, a spawned building expansion, starts its construction at Location with Rotation on socket SocketName
	// (ABuildingExpansion::StartExpansionConstructionAtLocation). With the flag PaidConstruction it pays per
	// construction second from the resource manager in SubObject
	// (ABuildingExpansion::StartPaidExpansionConstructionAtLocation).
	StartBxpConstruction,
	// The building expansion owner in SubObject destroys Target, an expansion that was spawned for placement and not
	// placed (IBuildingExpansionOwner::DestroyBuildingExpansion). Flag PackedExpansion: it goes back to packed.
	CancelBxpPlacement,
	// Target, a building expansion under construction, is cancelled. Flag Refund: the resource manager in
	// SecondSubObject gives back what the expansion paid so far (paid per second) or its full price. Flag
	// DestroyExpansion: the building expansion owner in SubObject destroys it
	// (IBuildingExpansionOwner::DestroyBuildingExpansion); flag PackedExpansion is handed to that call.
	CancelBxpConstruction,

	// The global ability in SubObject is fired at Location (UGlobalAbility::OnClickedAbilityLocation), or with the
	// flag AbilityLine along the line from Location to SecondLocation (UGlobalAbility::OnClickedAbilityLine).
	ExecuteGlobalAbility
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
	ConvertToVehicle,
	PickUpBridge,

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
	ReturnCargoToDropOff,
	// The unit is an aircraft and the target a deployed airfield, which becomes its new home.
	ChangeHomeAirfield,

	// Placement orders: the unit entry's Location and Rotation plus FRTSPlayerCommand::Target, the static preview
	// the issuer left at the spot.

	// CustomType: EFieldConstructionType.
	FieldConstruction,
	// The unit is a nomadic vehicle: it takes the static preview (ANomadicVehicle::SetStaticPreviewMesh) and gets
	// ICommands::CreateBuildingAtLocation; when the order is refused the static preview is taken off it again.
	CreateBuildingAtLocation,

	// Target and a local immutable offer.
	PDMerge,
	// FRTSPlayerCommand::Location and Crawler CustomType.
	PDGift
};

namespace RTSPlayerCommandFlags
{
	// The order replaces the unit's command queue instead of being appended to it.
	inline constexpr uint16 ResetQueue = 1 << 0;
	// The move stops to fight enemies on the way.
	inline constexpr uint16 AttackMove = 1 << 1;
	// The final rotation is kept even when a vehicle arrives in reverse.
	inline constexpr uint16 ForceFinalRotation = 1 << 2;
	// The setting is switched on (resource conversion) or the option is put on hold (training queue); not set
	// means off or released.
	inline constexpr uint16 Enable = 1 << 3;
	// StartBxpConstruction: the expansion pays per construction second instead of being built without payment.
	inline constexpr uint16 PaidConstruction = 1 << 4;
	// ExecuteGlobalAbility: the ability is fired along a line instead of at one location.
	inline constexpr uint16 AbilityLine = 1 << 5;
	// CancelBxpPlacement and CancelBxpConstruction: the expansion is a packed one and goes back to packed.
	inline constexpr uint16 PackedExpansion = 1 << 6;
	// CancelBxpConstruction: the price of the expansion is given back.
	inline constexpr uint16 Refund = 1 << 7;
	// CancelBxpConstruction: the owner of the expansion destroys it.
	inline constexpr uint16 DestroyExpansion = 1 << 8;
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

/**
 * @brief Names one object that belongs to an actor inside a player command: a trainer component, the player's tech
 * manager, a weapon, the clicked part of a structure.
 */
struct FRTSCommandSubObjectRef
{
	// The actor the object belongs to; empty when the issuer does not know it.
	FRTSCommandActorRef Owner;

	// The object itself, as a pointer that only means something on this machine. The networking phase replaces it
	// by an id that the host looks up on Owner.
	TWeakObjectPtr<UObject> LocalObjectPointer;

	/**
	 * @return The object as ObjectType even when it is already marked as destroyed, so the action is called on the
	 * same pointer the issuer held; null when it is gone from memory or of another type.
	 */
	template <typename ObjectType>
	ObjectType* ResolveEvenIfDestroyed() const
	{
		constexpr bool bEvenIfPendingKill = true;
		return Cast<ObjectType>(LocalObjectPointer.Get(bEvenIfPendingKill));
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

struct FPDMergeOffer;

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

	// Local consent. A network order uses roster identities.
	TSharedPtr<const FPDMergeOffer> MergeOffer;

	FVector Location = FVector::ZeroVector;

	FRotator Rotation = FRotator::ZeroRotator;

	EAbilityID AbilityId = EAbilityID::IdNoAbility;

	// The subtype parameter of a unit order, stored as its integer value; ERTSUnitOrderKind names the enum per order.
	int32 CustomType = 0;

	// ResearchTechnology only: the technologies that must already be researched, copied from the unit's research
	// component. A host has to look these up itself (from Technology and the unit) instead of trusting the issuer.
	TArray<ETechnology> RequiredTechnologies;

	// Combination of RTSPlayerCommandFlags.
	uint16 Flags = 0;

	// Per-soldier destinations of MoveSquadsPlanned; every unit entry names its own slice.
	TArray<FSquadUnitPlannedDestination> SoldierDestinations;

	// The object an action command is carried out on; ERTSPlayerCommandType names it per type.
	FRTSCommandSubObjectRef SubObject;

	// A second object of an action command, for the types that name one: the requirement of a field defense, the
	// resource manager that refunds a cancelled building expansion.
	FRTSCommandSubObjectRef SecondSubObject;

	// ExecuteGlobalAbility with the flag AbilityLine: the end of the line that starts at Location.
	FVector SecondLocation = FVector::ZeroVector;

	// StartBxpConstruction only: the socket of the owner the expansion is attached to; None for a free placement.
	FName SocketName = NAME_None;

	// Sampled drag path for a match. Only populated by placement and formation input.
	TArray<FVector> OrderPath;

	// SetTrenchModification only: the trench piece that gets the position.
	int32 PieceIndex = INDEX_NONE;

	// StartFieldTrench and StartBarrierLine: the player index handed to the construction as its paying owner,
	// exactly as the placement passes it. It is not derived from IssuingPlayer.
	int32 OwningPlayer = 0;

	// TrainerQueueAdd and TrainerQueueFieldDefense: the queue item exactly as the training menu made it. For
	// TrainerQueueAdd, RequirementKey names a requirement snapshot the issuer registered on the trainer before the
	// command; a host has to make that snapshot, and work out time and costs, itself.
	FTrainingQueueItem TrainingItem;

	// TrainerQueueRemoveLast and TrainerSetOptionOnHold: the training option.
	FTrainingOption TrainingOption;

	// StartResearch: what the research costs, as the tech tree item states it. StartFieldTrench and
	// StartBarrierLine: the price of one piece. SetTrenchModification: the price of the position. A host has to look
	// the costs (and Duration) up itself instead of trusting the issuer.
	TMap<ERTSResourceType, int32> ResourceCosts;

	// StartResearch only: the research time in seconds.
	float Duration = 0.f;

	// SetWeaponShellType only: the EWeaponName of the weapon as its integer value.
	uint32 WeaponName = 0;

	void SetFlag(const uint16 Flag, const bool bEnabled)
	{
		Flags = bEnabled ? static_cast<uint16>(Flags | Flag) : static_cast<uint16>(Flags & ~Flag);
	}

	bool HasFlag(const uint16 Flag) const
	{
		return (Flags & Flag) != 0;
	}
};

/** What happened to a submitted player command. */
struct FRTSPlayerCommandResult
{
	// Nonzero while a match receipt is outstanding.
	uint32 PendingId = 0;

	// Number of units that accepted the order.
	uint32 NumAccepted = 0;

	// One entry per unit of the command, in the command's unit order.
	TArray<ECommandQueueError, TInlineAllocator<16>> PerUnit;

	// What the function of an action command (ERTSPlayerCommandType, the types without units) returned; false for
	// every other command and when the object of the action could not be found.
	bool bActionResult = false;

	// SetTrenchModification only: the trench position that was set and paid for; empty when none was set.
	TWeakObjectPtr<AActor> SpawnedActor;
};
