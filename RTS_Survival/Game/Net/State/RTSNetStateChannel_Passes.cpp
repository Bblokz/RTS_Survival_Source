// Copyright (C) Bas Blokzijl - All rights reserved.

// The host's movement pass of ARTSNetStateChannel: the two move senders (vehicles and aircraft, soldiers) run
// as one pass against the one send budget.

#include "RTSNetStateChannel.h"

#include "Engine/NetConnection.h"
#include "RTS_Survival/DeveloperSettings.h"

void ARTSNetStateChannel::RunSenderPasses(UNetConnection& Connection, const double NowSeconds)
{
	M_MovePassConnection = &Connection;
	M_MovePassNowSeconds = NowSeconds;
	// What this client can see goes first when the budget cannot carry everything. The cone the optimizer
	// tests is not used: it is cut to the screen's width, and a unit at the top or bottom edge of the screen
	// is as visible as one in the middle.
	FRTSNetMoveWatchRule WatchRule;
	if (bM_HasClientView)
	{
		WatchRule = FRTSNetMoveWatchRule::Make(M_ClientView.Location, M_ClientView.Forward, M_ClientView.CosHalfFov,
		                                       DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOV);
	}
	M_MoveSender.SetWatchRule(WatchRule);
	M_SoldierSender.SetWatchRule(WatchRule);
	bM_SoldiersPassFirst = not bM_SoldiersPassFirst;
	FRTSNetMoveSender::RunPassesTogether(
		M_MoveSender, M_SoldierSender, M_FrameHostSeconds, not bM_SoldiersPassFirst, *this,
		[this](const bool bIsSoldierBatch)
		{
			M_MovePassEntryKind = bIsSoldierBatch
				                      ? ERTSNetBatchEntryKind::SquadSlotPrediction
				                      : ERTSNetBatchEntryKind::MovePrediction;
		});
	M_MovePassConnection.Reset();
}
