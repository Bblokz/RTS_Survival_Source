// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"

struct FRTSNetEventPlayArgs;

namespace RTSNoticeRouting
{
	inline void Count(const UWorld* World, const TCHAR* Name)
	{
#if RTS_WITH_MAP_TESTS
		if (FRTSNetRole::GetIsNetworkedMatch(World))
		{
			FRTSNetSmokeEventLines::Sound(World, FName(Name));
		}
#endif
	}

	bool RouteAnnouncer(const UActorComponent& Manager, uint8 Line);
	bool RouteResearch(const UActorComponent& Manager, const AActor* Source, uint8 Technology);
	bool RouteTraining(const AActor& Trained);
	void Play(const FRTSNetEventPlayArgs& Args);
}
