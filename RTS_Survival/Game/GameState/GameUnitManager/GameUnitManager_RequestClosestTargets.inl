// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Resume/RTSResumeJobs.h"

void UGameUnitManager::RequestClosestTargets(
	const FVector& SearchLocation,
	float SearchRadius,
	int32 NumTargets,
	int32 OwningPlayer,
	ETargetPreference PrefferedTarget,
	TFunction<void(const TArray<AActor*>&)> Callback,
	const float MinimumSearchRadius)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		Callback(TArray<AActor*>());
		return;
	}
	if (not M_AsyncTargetProcessor)
	{
		// If the async processor is not available, invoke the callback with an empty array
		Callback(TArray<AActor*>());
		return;
	}

	auto WeakThis = TWeakObjectPtr<UGameUnitManager>(this);

	FAsyncTargetRequest Request;
	Request.SearchLocation = SearchLocation;
	Request.SearchRadius = SearchRadius;
	Request.MinimumSearchRadius = MinimumSearchRadius;
	Request.NumTargets = NumTargets;
	Request.TargetPreference = PrefferedTarget;
	// Who asks and who that player fights are copied in here: the thread must not read the relations, which
	// can change while the request waits.
	Request.RequestingPlayer = static_cast<uint8>(FRTSPlayers::NormalizePlayer(OwningPlayer));
	Request.RequesterBit = FRTSPlayers::GetPlayerBit(OwningPlayer);
	Request.HostileMask = FRTSPlayers::GetHostileMask(OwningPlayer);
	Request.Callback = [WeakThis, Callback = MoveTemp(Callback), OwningPlayer](const FAsyncTargetResult& Targets)
	{
		if (WeakThis.IsValid())
		{
			GameUnitManagerAsyncTargets::DeliverTargets(Targets, Callback, OwningPlayer);
		}
	};

	if (FRTSStartGate::Matches)
	{
		Request.Callback = RTSResumeJobs::Guard(*this, MoveTemp(Request.Callback));
	}

	// Forward the request to the async thread
	M_AsyncTargetProcessor->AddTargetRequest(MoveTemp(Request));
}
