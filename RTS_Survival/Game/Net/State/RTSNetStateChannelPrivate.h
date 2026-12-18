// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

// Values the parts of ARTSNetStateChannel share (RTSNetStateChannel.cpp and its _View and _World files).
namespace RTSNetStateChannelPrivate
{
	// What the engine's rate cap of the connection is set to: far above the channel's budget, so that the budget
	// is the limit that counts.
	constexpr int32 EngineRateCapBytesPerSecond = 1000000;
	// Bytes the engine adds around the payload of one RPC (bunch and packet headers); an estimate, counted
	// against the budget with every batch.
	constexpr int32 AssumedRpcOverheadBytes = 16;
	// The channel's only replicated properties are sent once with the actor; after that the engine only has to
	// keep it open.
	constexpr float ChannelNetUpdateFrequency = 1.f;
	// Command line: the host's whole send budget to one client in bytes per second, and the share of it that
	// movement may use.
	const TCHAR* const BudgetOption = TEXT("RTSNetMoveBudget=");
	const TCHAR* const MovementBudgetOption = TEXT("RTSNetMovementBudget=");
	// Command line of the host: the clients' views are taken and held but not given to the optimizer, so units
	// only a client looks at stay throttled. For the test that proves what the view report does.
	const TCHAR* const NoClientViewSwitch = TEXT("RTSNetNoClientView");
	// Command line of a client: it draws behind the host's clock by the fixed delay of a clean line, whatever
	// the line is like (FRTSNetRenderDelayRule is not followed). For the test that proves what following it does.
	const TCHAR* const FixedRenderDelaySwitch = TEXT("RTSNetFixedRenderDelay");
	// Roster messages sent in one frame at most; a join owes one per about 80 squads.
	constexpr int32 MaxRosterMessagesPerFrame = 2;
	// Of those, how many go out before the frame's movement.
	constexpr int32 RosterMessagesBeforeMovement = 1;
	// No roster message is sent while this many reliable bunches of the channel wait for their acknowledgement:
	// the engine closes a connection whose channel holds RELIABLE_BUFFER (512) of them.
	constexpr int32 MaxReliableBunchesUnderWay = 64;
}
