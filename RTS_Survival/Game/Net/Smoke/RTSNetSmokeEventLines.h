// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"

class ARTSNetStateChannel;

/** @brief Feed synthetic events to real drive pawns and correlate playback with this frame's draw. */
struct FRTSNetSmokeEventLines
{
	// Only valid inside synchronous presentation. A removal may already have retired the runtime id.
	inline static const AActor* PlaybackActor = nullptr;
	inline static FRTSNetAddress PlaybackAddress;
	static void Track(UWorld& World, uint64 Id);
	// Gate 2 deliberately requests a target synchronously at shutdown.
	inline static bool bProbingTargetSearch = false;
	static void NoteOwnFire(const UWorld* World, const char* Caller, const char* File, int32 Line);
	static void Object(const UWorld* World, FRTSNetAddress Address, uint8 Facet, uint32 Checksum);
	static void Sound(const UWorld* World, FName Name);
	void Init();
	bool IsSyntheticDrive() const
	{
		return bM_Drive;
	}
	void Drive(const ARTSNetStateChannel& Channel, const FRTSNetEventFrame& Frame,
	           FRTSNetEventSender& Events, FRTSNetStateSender& States);
	bool Play(const ARTSNetStateChannel& Channel, const FRTSNetEvent& Event, const AActor* Target, float Late);
	void ClientSummary(double Render, const FRTSNetClientEvents& Queue);
private:
	int32 M_Rate = 20;
	int32 M_Count = 0;
	uint32 M_Start = 0;
	double M_LastSummary = 0;
	bool bM_Drive = false;
	bool bM_Done = false;
};
