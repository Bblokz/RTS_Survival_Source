// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetDeathLook.h"

class ARTSNetStateChannel;

/** @brief Valid only during the call. Body excludes the primary address and event prefix. */
struct FRTSNetEventPlayArgs
{
	UWorld* World = nullptr;
	AActor* Target = nullptr;
	const uint8* Body = nullptr;
	int32 NumBytes = 0;
	double HostSeconds = 0;
	float LateSeconds = 0;
	bool bEndStateOnly = false;
	const FRTSNetEvent* Event = nullptr;
	const ARTSNetStateChannel* Channel = nullptr;
	class FRTSNetClientEvents* ClientEvents = nullptr;
	AActor* Resolve(FRTSNetAddress Secondary) const;
	bool HasScheduledDeath(uint64 Key, uint32 Start, uint32 Deadline) const;
	bool HasNewerSoldierState() const;
};

using FRTSNetEventPlayer = void (*)(const FRTSNetEventPlayArgs&);
using FRTSNetReadState = int32 (*)(const AActor&, uint8, TArrayView<uint8>);
using FRTSNetApplyState = void (*)(AActor&, TConstArrayView<uint8>, float);
using FRTSNetApplyFacet = void (*)(AActor&, uint16, TConstArrayView<uint8>);

struct FRTSNetEventPlayers
{
	static void Register(ERTSNetEventType Type, ERTSNetAddressKind Kind, FRTSNetEventPlayer Player);
	static void Play(const FRTSNetEventPlayArgs& Args);
	static void PlayTraceBurst(const FRTSNetEventPlayArgs& Args);
	static void PlayShellLaunch(const FRTSNetEventPlayArgs& Args);
	static void PlayShellImpact(const FRTSNetEventPlayArgs& Args);
	static void PlayDeath(const FRTSNetEventPlayArgs& Args);
	static void PlayBreak(const FRTSNetEventPlayArgs& Args);
	static void PlayOneShot(const FRTSNetEventPlayArgs& Args);
	static void PlayAbilityCast(const FRTSNetEventPlayArgs& Args);
	static void PlayPlayerNotice(const FRTSNetEventPlayArgs& Args);
	static void PlayGrenadeThrow(const FRTSNetEventPlayArgs& Args);
	static void PlayGrenadeExplode(const FRTSNetEventPlayArgs& Args);
	static void PlayStrafeVolley(const FRTSNetEventPlayArgs& Args);
	static void PlayKnockdown(const FRTSNetEventPlayArgs& Args);
	static void PlayCrewEscape(const FRTSNetEventPlayArgs& Args);
};

struct FRTSNetFacetHandlers
{
	static void Register(ERTSNetFacet Facet, FRTSNetApplyFacet Apply);
	static void Apply(ERTSNetFacet Facet, AActor& Actor, uint16 Version, TConstArrayView<uint8> Bytes);
};

struct FRTSNetStateFns
{
	FRTSNetReadState Read = nullptr;
	FRTSNetApplyState Apply = nullptr;
};

struct FRTSNetLookFields
{
	// Multiple owners can register the same field. Readers return zero for unsupported actors.
	static void Register(ERTSNetLookField Field, FRTSNetReadState Read, FRTSNetApplyState Apply);
	static TConstArrayView<FRTSNetStateFns> Get(ERTSNetLookField Field);
};

struct FRTSNetSoldierStateFns
{
	// A send asks for the transition destination. Live readers still see the current pose.
	static constexpr uint8 PresentationTarget = 1;
	// Game thread only. Scope restores the previous stamp on nested callbacks.
	inline static const FRTSNetEvent* Applying = nullptr;
	static void Set(FRTSNetReadState Read, FRTSNetApplyState Apply);
	static FRTSNetStateFns Get();
};

struct FRTSNetMountAimFns
{
	static void Set(FRTSNetReadState Read, FRTSNetApplyState Apply);
	static FRTSNetStateFns Get();
};

struct FRTSNetDressingBlock
{
	uint8 Variant = 0;
	uint8 Flags = 0;
	uint16 Seed = 0;
	uint8 Yaw = 0;
	FRTSNetAddress Source;
};

struct FRTSNetRemnantDressing
{
	using FHandler = void (*)(AActor&, const FRTSNetDressingBlock&);
	static void Register(FHandler OnSet, FHandler OnApply);
	static void Set(AActor& Wreck, const FRTSNetDressingBlock& Block);
	static void Apply(AActor& Copy, const FRTSNetDressingBlock& Block);
};

struct FRTSNetClientDeaths
{
	static void EndActor(AActor& Actor);
	static AActor* FindDeparted(UWorld& World, FRTSNetAddress Address, int64 Generation);
	static bool IsPlaying(const AActor& Actor);
};
