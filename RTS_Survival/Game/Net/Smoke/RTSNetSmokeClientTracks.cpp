// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeClientTracks.h"

#if RTS_WITH_MAP_TESTS

#include "Components/PrimitiveComponent.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeTracks, Log, All);

namespace RTSNetSmokeClientTracksPrivate
{
	constexpr int32 MaxClientTrackRows = 24;

	const ARTSNetStateChannel* FindClientChannel(UWorld& World)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			const ARTSNetStateChannel* const Channel = *Iterator;
			if (IsValid(Channel) && not Channel->GetIsHostSide())
			{
				return Channel;
			}
		}
		return nullptr;
	}
}

uint64 RTSNetSmoke::GetNetIdOfActor(const UWorld& World, const AActor& Actor)
{
	const UNetDriver* const NetDriver = World.GetNetDriver();
	const FNetGUIDCache* const GuidCache = NetDriver != nullptr ? NetDriver->GuidCache.Get() : nullptr;
	if (GuidCache == nullptr)
	{
		return 0;
	}
	const FNetworkGUID NetGuid = GuidCache->GetNetGUID(&Actor);
	return NetGuid.IsValid() ? NetGuid.ObjectId : 0;
}

void RTSNetSmoke::LogClientTracks(UWorld& World, const double NowSeconds)
{
	using namespace RTSNetSmokeClientTracksPrivate;
	const ARTSNetStateChannel* const Channel = FindClientChannel(World);
	const FRTSNetClientUnits* const ClientUnits = Channel != nullptr ? &Channel->GetClientUnits() : nullptr;
	const bool bHasRenderTime = ClientUnits != nullptr && ClientUnits->GetHasRenderTime();
	const double RenderHostSeconds = bHasRenderTime ? ClientUnits->GetRenderHostSeconds() : -1.0;
	int32 NumRows = 0;
	for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
	{
		const APawn* const Pawn = *Iterator;
		if (not IsValid(Pawn) || not FRTSNetHostPawnRegistry::GetIsUnitPawn(*Pawn))
		{
			continue;
		}
		const uint64 NetId = GetNetIdOfActor(World, *Pawn);
		if (NetId == 0 || ++NumRows > MaxClientTrackRows)
		{
			continue;
		}
		const FVector Location = Pawn->GetActorLocation();
		const UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Pawn->GetRootComponent());
		UE_LOG(LogRTSNetSmokeTracks, Display,
		       TEXT("RTS_NET_SMOKE TRACK side=client lt=%.3f t=%.4f has_t=%d key=N:%llu x=%.1f y=%.1f z=%.1f yaw=%.2f "
			       "driven=%d repl_move=%d phys=%d attached=%d"),
		       NowSeconds, RenderHostSeconds, bHasRenderTime ? 1 : 0, NetId, Location.X, Location.Y, Location.Z,
		       Pawn->GetActorRotation().Yaw, ClientUnits != nullptr && ClientUnits->GetIsDrawn(Pawn) ? 1 : 0,
		       Pawn->IsReplicatingMovement() ? 1 : 0, Root != nullptr && Root->IsSimulatingPhysics() ? 1 : 0,
		       Pawn->GetAttachParentActor() != nullptr ? 1 : 0);
	}
}

#endif // RTS_WITH_MAP_TESTS
