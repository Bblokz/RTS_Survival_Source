// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSNetStateChannel that tells the client of the actors the host made during the match.

#include "RTSNetStateChannel.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostRuntimeActors.h"

namespace RTSNetStateChannelRuntimeActorsPrivate
{
	// World records that wait to be sent before more are collected. What is not collected yet is read from the
	// ledger when its turn comes, so a client that is behind is told the newest look and not every look on the way.
	constexpr int32 MaxUnsentRecords = 48;
	constexpr int32 MaxChangesPerFrame = 64;
}

void ARTSNetStateChannel::FeedRuntimeActors(const UWorld& World, const double NowSeconds)
{
	using namespace RTSNetStateChannelRuntimeActorsPrivate;
	FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(&World);
	if (Watch == nullptr)
	{
		return;
	}
	Watch->Update(NowSeconds);
	M_HostWorldRecords.CollectPools(Watch->GetPools(), M_FrameHostSeconds, World.GetTimeSeconds());
	const FRTSNetRuntimeActorLedger& Ledger = Watch->GetLedger();
	if (not M_RuntimeActorFeed.GetIsBehind(Ledger) || M_HostWorldRecords.GetNumUnsent() >= MaxUnsentRecords)
	{
		return;
	}
	M_RuntimeActorFeed.Collect(Ledger, [this](const TArray<uint8>& Body)
	{
		M_HostWorldRecords.AddRuntimeActorRecord(Body);
	}, MaxChangesPerFrame);
}
