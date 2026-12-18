// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeGateProbes.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"

namespace RTSNetSmokeHostPlayback
{
	TMap<FObjectKey, TWeakPtr<RTSNetSmoke::FClientGateWatchCounts>> Watches;
	constexpr float HealthTolerance = 0.01f;
}

void RTSNetSmoke::FHostPlaybackScope::WatchWorld(UWorld& World, const TSharedPtr<FClientGateWatchCounts>& Counts)
{
	auto& Watches = RTSNetSmokeHostPlayback::Watches;
	for (auto Iterator = Watches.CreateIterator(); Iterator; ++Iterator)
	{
		if (not Iterator.Value().IsValid())
		{
			Iterator.RemoveCurrent();
		}
	}
	Watches.Add(FObjectKey(&World), Counts);
}

RTSNetSmoke::FHostPlaybackScope::FHostPlaybackScope(AActor* Actor, const bool bHealth, const bool bDeath)
{
	if ((not bHealth && not bDeath) || not IsValid(Actor) || not Actor->IsUnitAlive())
	{
		return;
	}
	M_Counts = RTSNetSmokeHostPlayback::Watches.FindRef(FObjectKey(Actor->GetWorld())).Pin();
	const FObjectKey Key(Actor);
	if (not M_Counts || not M_Counts->bIsWatching || not M_Counts->WatchedUnits.Contains(Key))
	{
		return;
	}
	const auto* const Health = Actor->FindComponentByClass<UHealthComponent>();
	if (Health)
	{
		M_Before = Health->GetCurrentHealth();
		const float Expected = M_Counts->ExpectedHealth.FindRef(Key);
		M_Counts->UnexpectedLosses += M_Before < Expected - RTSNetSmokeHostPlayback::HealthTolerance ? 1 : 0;
		M_Counts->UnexpectedGains += M_Before > Expected + RTSNetSmokeHostPlayback::HealthTolerance ? 1 : 0;
		M_Target = Actor;
	}
	// The controller or a montage can finish removal after this dispatch returns.
	if (bDeath)
	{
		M_Counts->HostDeaths.Add(Key);
	}
}

RTSNetSmoke::FHostPlaybackScope::~FHostPlaybackScope()
{
	AActor* const Actor = M_Target.Get();
	const auto* const Health = Actor ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
	if (Actor && Actor->IsUnitAlive())
	{
		// A refused or ineffective event cannot excuse a later, unrelated local death.
		M_Counts->HostDeaths.Remove(FObjectKey(Actor));
	}
	if (not Health)
	{
		return;
	}
	const float After = Health->GetCurrentHealth();
	M_Counts->HostLosses += After < M_Before - RTSNetSmokeHostPlayback::HealthTolerance ? 1 : 0;
	M_Counts->HostGains += After > M_Before + RTSNetSmokeHostPlayback::HealthTolerance ? 1 : 0;
	M_Counts->ExpectedHealth.Add(FObjectKey(Actor), After);
}
#endif
