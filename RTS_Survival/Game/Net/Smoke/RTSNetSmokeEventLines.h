// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"

class ARTSNetStateChannel;

/** @brief Feed synthetic events to real drive pawns and correlate playback with this frame's draw. */
struct FRTSNetSmokeEventLines
{
	static void Track(UWorld& World, uint64 Id);
	static void NoteOwnFire(const UWorld* World);
	static void Object(const UWorld* World, FRTSNetAddress Address, uint8 Facet, uint32 Checksum);
	static void Sound(const UWorld* World, FName Name);
	void Init();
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
