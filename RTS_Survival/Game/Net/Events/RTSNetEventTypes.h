// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetAddress.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"

class AActor;
class UWorld;

namespace RTSNetBurst
{
	// Infantry has one mount. Mount seven carries the origin while the roster suppresses movement.
	constexpr uint8 HiddenMount = 7;
	constexpr int32 OriginBytes = 7;
	inline bool HasOrigin(const ERTSNetAddressKind Kind, const uint8 Packed)
	{
		return Kind == ERTSNetAddressKind::Soldier && (Packed & HiddenMount) == HiddenMount;
	}
	constexpr uint8 Stop = 0x40;
	constexpr uint8 HasRevision = 0x80;
}

enum class ERTSNetEventType : uint8
{
	TraceBurst = 1, ShellLaunch, ShellImpact, Death, Break, OneShot, AbilityCast, PlayerNotice,
	GrenadeThrow, GrenadeExplode, StrafeVolley, Knockdown, CrewEscape,
	ProbeA, ProbeU, ProbeTimed, SoldierState, MountAim, Look, BehaviourFeedback, UnitCue, SoftCue, Count
};

enum class ERTSNetOneShot : uint8
{
	Drop, Landed, MineTrigger, Docked, LoadingStarted, Reward, PickupTaken, CrashImpact, EngineStart
};

enum class ERTSNetNoticeKind : uint8
{
	Voice, Announcer, Spatial, Reward,
	// The line is an EBridgeSiteIssue: why a bridge layer refused an order.
	BridgeRefusal
};

enum class ERTSNetFacet : uint8
{
	Dead, Holes, ChunkMask, Breaches, Slots, Instances, Segments, Stage, IceHoles, Amount, SoldierWeapon, MoreHoles, Parachute, Garrison,
	// The canopies above a load that is not a soldier.
	Canopies,
	// The effects shown in a unit's panel, and what a building trains.
	Effects, Training,
	// Reserved for Merge integration. Existing readers still stop at Training.
	PDMerge, PDMergeSource
};

enum class ERTSNetLookField : uint8
{
	Health, MaxHealth, Shield, Modules, Burning, Level, Mode, Carrier, Timer,
	// Progress to the next level, researched parts on the hull, which turret stands on it, what hangs in its
	// rocket and bomb racks, and the rounds shown above it.
	// The last field is what a harvester carries or a building stores, or the special equipment of a vehicle that has no
	// stock (RTSNetVehicleExtras.cpp). No further field fits the second byte.
	Experience, Fittings, TurretSwap, Racks, Magazine, Stock, Count
};

enum class ERTSNetShellKind : uint8
{
	Straight, Arced, RocketSwing, Vertical, RailRocket, Homing, Railway, Barrage, Bomb, Splitter, ICBM
};

enum class ERTSNetShellResult : uint8
{
	Penetrated, Bounced, OverPenetrated, PassedWall, Shattered, ShieldAbsorbed,
	ExplodedGround, ExplodedActor, AirBurst, Faded
};

enum class ERTSNetPriority : uint8
{
	Assured, State, Burst, Cosmetic
};

struct FRTSNetShellLaunch
{
	FRTSNetAddress Owner;
	uint16 ShotId = 0;
	uint8 Weapon = 0;
	ERTSNetShellKind Kind = ERTSNetShellKind::Straight;
	uint8 ShellType = 0;
	FVector Position = FVector::ZeroVector;
	FRotator Direction = FRotator::ZeroRotator;
	double Speed = 0;
	uint16 FlightMs = 0;
	// Kind-specific packed parameters, see the protocol table. Homing uses Target plus one motion byte.
	uint8 Extra[7] = {};
	FRTSNetAddress Target;
};

struct FRTSNetShellImpact
{
	// Caller supplies the world even for ground hits. Never retained by the collector.
	UWorld* World = nullptr;
	uint16 ShotId = 0;
	ERTSNetShellResult Result = ERTSNetShellResult::Faded;
	uint8 Surface = 0;
	uint8 Flags = 0;
	FVector Position = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	FRTSNetAddress Target;
	FRotator NewDirection = FRotator::ZeroRotator;
};

struct FRTSNetDeathLook
{
	uint8 Flags = 0;
	uint8 Yaw = 0;
	uint8 PitchSpeed = 0;
	uint8 Damage = 0;
	uint16 Seed = 0;
	int16 Velocity[3] = {};
	uint16 CrusherSpeed = 0;
};

struct FRTSNetAbilityCast
{
	UWorld* World = nullptr;
	uint8 Ability = 0;
	uint8 Player = 0;
	uint8 CastId = 0;
	FVector Point = FVector::ZeroVector;
	TOptional<FVector> LineEnd;
	TOptional<uint8> Direction;
	bool bMustArrive = false;
};

/** @brief The queue and sender own their bytes. No pointer into a received batch survives its RPC. */
struct FRTSNetEvent
{
	static constexpr int32 Capacity = 40;
	ERTSNetEventType Type = ERTSNetEventType::TraceBurst;
	FRTSNetAddress Address;
	uint32 StampMs = 0;
	bool bSaturatedAge = false;
	uint16 Sequence = 0;
	uint8 Generation = 0;
	uint8 Size = 0;
	uint8 Body[Capacity] = {};
	// Host staging only. Zero is a real capture time during release.
	bool bCapturedAtStart = false;
	// Host only. Check fog again if the budget deferred the cue.
	TWeakObjectPtr<AActor> FeedbackSubject;

	ERTSNetPriority Priority() const;
	// Zero means unbounded, including every Death.
	uint32 LifetimeMs() const;
	ERTSNetBatchEntryKind BatchKind() const;
	uint8 SubKey() const;
	bool IsAssured() const
	{
		return Priority() == ERTSNetPriority::Assured;
	}
};
