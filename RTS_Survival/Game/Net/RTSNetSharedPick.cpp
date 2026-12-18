// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSharedPick.h"

#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/Crc.h"

bool FRTSNetSharedPick::TryGetSharedNumber(const AActor& Actor, const FString& MountName, uint32& OutNumber)
{
	const UWorld* const World = Actor.GetWorld();
	const UNetDriver* const NetDriver = World != nullptr ? World->GetNetDriver() : nullptr;
	if (NetDriver == nullptr)
	{
		return false;
	}
	if (Actor.IsNetStartupActor())
	{
		// An actor of the map has the same name on both sides.
		OutNumber = FCrc::StrCrc32(*MountName, FCrc::StrCrc32(*Actor.GetName()));
		return true;
	}
	FNetGUIDCache* const GuidCache = NetDriver->GuidCache.Get();
	if (not Actor.GetIsReplicated() || GuidCache == nullptr)
	{
		return false;
	}
	// The host may ask before the actor was first sent: the id it is given now is the one it is sent with. A
	// client only looks: its actor got the id when it arrived.
	const FNetworkGUID NetGuid = World->GetNetMode() == NM_Client
		                             ? GuidCache->GetNetGUID(&Actor)
		                             : GuidCache->GetOrAssignNetGUID(const_cast<AActor*>(&Actor));
	if (not NetGuid.IsValid() || NetGuid.IsDefault())
	{
		return false;
	}
	// The lowest bit only says whether the id is static; ids count up, so the rest is mixed.
	OutNumber = FCrc::StrCrc32(*MountName, ::GetTypeHash(static_cast<uint64>(NetGuid.ObjectId >> 1)));
	return true;
}
