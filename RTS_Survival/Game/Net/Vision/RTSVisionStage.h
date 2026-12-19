#pragma once

#include "RTSVisionOrders.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "Engine/World.h"

/** @brief Run after M1 on the S1 post-actor boundary. A detached host keeps its local picture. */
struct FRTSVisionStage
{
	template<class MatchStart>
	static bool Step(MatchStart& Start, UWorld& World, uint64& DrawMs)
	{
		auto* Vision = FRTSVisionBindings::Find(&World);
		if (not Vision)
		{
			return Start.bLegacyFight;
		}
		auto* Stream = Start.Channel.Get();
		if (Stream && Start.Orders && not FRTSVisionOrders::Sync(*Vision, Start.Orders->Resolver, *Stream))
		{
			return false;
		}
		constexpr double Milliseconds = 1000;
		DrawMs = uint64(World.GetTimeSeconds() * Milliseconds);
		if (not Start.bHost)
		{
			if (not Stream || not Start.HostTick)
			{
				DrawMs = 0;
				return true;
			}
			DrawMs = not Stream->GetClientUnits().GetHasRenderTime() ? Start.SimulationMs :
				FRTSVisionBindings::DrawTime(Start.SimulationMs, Start.MovementMs, Start.RateMilli,
				Stream->GetClientUnits().GetRenderHostSeconds());
		}
		Vision->Refresh(World, DrawMs);
		return Vision->Healthy();
	}
};
