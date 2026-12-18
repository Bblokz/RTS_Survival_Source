// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSNetEventWire.h"

class ARTSNetStateChannel;

struct FRTSNetAudibility
{
	FVector Origin = FVector::ZeroVector;
	FVector Aim = FVector::ZeroVector;
	double RadiusCm = 30000;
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
	static bool Enabled(const UWorld* World);
	void Attach(ARTSNetStateChannel& Channel);
	void Detach(ARTSNetStateChannel& Channel);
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
	TArray<TWeakObjectPtr<ARTSNetStateChannel>> M_Channels;
	uint16 M_Shot = 0;
};

// Stage 2 builds the checked map table and refills object facets after overflow.
struct FRTSNetMapIds
{
	static uint32 Find(const AActor&)
	{
		return 0;
	}
	static AActor* Resolve(UWorld&, uint32)
	{
		return nullptr;
	}
};

struct FRTSNetObjectStates
{
	static void Resync(ARTSNetStateChannel&)
	{
	}
	static void Note(const AActor&, uint8, TConstArrayView<uint8>)
	{
	}
};
