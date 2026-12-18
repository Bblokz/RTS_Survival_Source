// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadLines.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"

bool RTSWorldEvent::IsSmoke()
{
	static const bool bActive = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvents"))
		|| FRTSNetSmokeFight::Enabled();
	return bActive;
}

void RTSWorldEvent::Report(const AActor& Actor, const EFacet Facet, const FBytes State)
{
	if (not IsSmoke())
	{
		return;
	}
	FRTSNetAddress Address{FRTSNetMapIds::Find(Actor), ERTSNetAddressKind::Map};
#if RTS_WITH_MAP_TESTS
	if (FRTSNetSmokeEventLines::PlaybackActor == &Actor)
	{
		Address = FRTSNetSmokeEventLines::PlaybackAddress;
	}
	if (not Address.Id && FRTSNetRole::GetIsConnectedClient(Actor))
	{
		const auto* const Channel = RTSNetSmoke::FindSquadDriveChannel(*Actor.GetWorld(), false);
		if (Channel)
		{
			Channel->GetClientWorld().GetRuntimeActors().ForEachCopy(
				[&Actor, &Address](const AActor& Copy, const uint32 Id, ERTSNetRuntimeActorKind, const FRTSNetRuntimeActorState&)
				{
					if (&Copy == &Actor)
					{
						Address = FRTSNetAddress{Id, ERTSNetAddressKind::Runtime};
					}
				});
		}
	}
#endif
	if (not Address.Id)
	{
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE OBJ_UNRESOLVED actor=%s"), *Actor.GetName());
		return;
	}
	FRTSNetSmokeEventLines::Object(Actor.GetWorld(), Address, uint8(Facet), FCrc::MemCrc32(State.GetData(), State.Num()));
}
