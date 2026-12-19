// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/Events/RTSNetObjectStates.h"

class ARTSNetStateChannel;
class UActorComponent;

struct FRTSNetAudibility
{
	FVector Origin = FVector::ZeroVector;
	FVector Aim = FVector::ZeroVector;
	double RadiusCm = 30000;
	static constexpr double ExitScale = 1.2;
};

struct FRTSNetEventFilter
{
	bool Relevant(const FRTSNetEvent& Event, const FRTSNetAudibility& Sound, const FVector* Ear);
private:
	TSet<uint64> M_Audible;
};

/** @brief Bootstrap-owned collector. Snapshot each client's slot and generation while the actor still exists. */
class FRTSNetHostEvents
{
public:
	static FRTSNetHostEvents* Find(const UWorld* World);
	// Channel registration and teardown must still work when the guest declined events.
	static FRTSNetHostEvents* Registry(const UWorld* World);
	bool HasReader(const UWorld* World) const;
	static bool Requested(const UWorld* World);
	static bool Enabled(const UWorld* World);
	void Attach(ARTSNetStateChannel& Channel);
	void Detach(ARTSNetStateChannel& Channel);
	static void HealthChanged(const UActorComponent& Health);
	bool HoldPawn(AActor& Actor) const;
	uint16 NextShot();
	FRTSNetAddress AddressOf(const AActor& Actor) const;
	/**
	 * @brief Fan out a value snapshot. Channels stamp it with the keyframes of the hook frame.
	 * @param Event Packed data or a preaddressed event.
	 * @param Actor Optional primary address source.
	 * @param Sound Origin and aim for class U.
	 * @param Owner Nonzero restricts delivery to this player.
	 */
	void Collect(const FRTSNetEvent& Event, const AActor* Actor = nullptr,
	             const FRTSNetAudibility& Sound = FRTSNetAudibility(), uint8 Owner = 0);
private:
	friend struct FRTSNetSmokeFight;
	friend struct FRTSNetObjectStates;
	TArray<TWeakObjectPtr<ARTSNetStateChannel>> M_Channels;
	uint16 M_Shot = 0;
};
