// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeWorldReader.h"

#if RTS_WITH_MAP_TESTS

#include "AIController.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Misc/Crc.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSNetSmokeWorldReaderPrivate
{
	using namespace RTSNetSmoke;

	EActorOrigin GetOriginOfActor(const AActor& Actor)
	{
		// Only a client holds proxies: actors the host drives. A map actor that does not replicate has no role at
		// all on a client (its roles are swapped at load): that is the client's own copy, not a proxy.
		const ENetRole LocalRole = Actor.GetLocalRole();
		if (LocalRole == ROLE_SimulatedProxy || LocalRole == ROLE_AutonomousProxy)
		{
			return EActorOrigin::Replicated;
		}
		if (Actor.GetNetMode() == NM_Client)
		{
			// The client's copy of a map actor has no role. An actor with authority there was spawned by the
			// client itself, also when that happened while the map loaded and it carries the startup mark.
			return LocalRole == ROLE_None ? EActorOrigin::MapPlaced : EActorOrigin::Local;
		}
		return Actor.IsNetStartupActor() ? EActorOrigin::MapPlaced : EActorOrigin::Local;
	}

	/** @return Whether the actor is a unit, and of which kind. */
	bool TryGetKindOfActor(const AActor& Actor, EUnitKind& OutKind)
	{
		if (Actor.IsA(ASquadUnit::StaticClass()))
		{
			OutKind = EUnitKind::Soldier;
			return true;
		}
		if (Actor.IsA(ASquadController::StaticClass()))
		{
			OutKind = EUnitKind::Squad;
			return true;
		}
		// A nomadic vehicle is a tank master too: asked first.
		if (Actor.IsA(ANomadicVehicle::StaticClass()))
		{
			OutKind = EUnitKind::Building;
			return true;
		}
		if (Actor.IsA(ATankMaster::StaticClass()))
		{
			OutKind = EUnitKind::Vehicle;
			return true;
		}
		if (Actor.IsA(AAircraftMaster::StaticClass()))
		{
			OutKind = EUnitKind::Aircraft;
			return true;
		}
		if (Actor.IsA(ABuildingExpansion::StaticClass()))
		{
			OutKind = EUnitKind::Bxp;
			return true;
		}
		// Anything else that has an owner and health of its own (standalone turrets, team weapons, ...).
		if (Actor.FindComponentByClass<URTSComponent>() != nullptr
			&& Actor.FindComponentByClass<UHealthComponent>() != nullptr)
		{
			OutKind = EUnitKind::Other;
			return true;
		}
		return false;
	}

	/**
	 * @brief Builds the key two processes can find the same actor with.
	 * @param GuidCache Net id table of this process; null without a net driver.
	 * @param InOutLocalCountPerClass Numbers the actors only this process knows, per class.
	 * @param bOutIsSharedKey Whether the other process can have the same key.
	 */
	FString BuildKeyOfActor(const AActor& Actor, const FNetGUIDCache* GuidCache,
	                        TMap<FName, int32>& InOutLocalCountPerClass, bool& bOutIsSharedKey)
	{
		bOutIsSharedKey = true;
		// A client's own early spawn carries the startup mark too, but the host has no actor of that name.
		if (Actor.IsNetStartupActor() && GetOriginOfActor(Actor) != EActorOrigin::Local)
		{
			return RTSNetSmoke::GetKeyOfMapActor(FRTSNetWorldRules::MakeMapActorKey(Actor));
		}
		if (GuidCache != nullptr)
		{
			const FNetworkGUID NetGuid = GuidCache->GetNetGUID(&Actor);
			if (NetGuid.IsValid())
			{
				return FString::Printf(TEXT("N:%llu"), NetGuid.ObjectId);
			}
		}
		bOutIsSharedKey = false;
		int32& LocalCount = InOutLocalCountPerClass.FindOrAdd(Actor.GetClass()->GetFName());
		return FString::Printf(TEXT("L:%s#%d"), *Actor.GetClass()->GetName(), LocalCount++);
	}

	void FillUnitRow(AActor& Actor, const EUnitKind Kind, FUnitRow& OutRow)
	{
		OutRow.ClassName = Actor.GetClass()->GetName();
		OutRow.Kind = Kind;
		OutRow.Origin = GetOriginOfActor(Actor);
		OutRow.Owner = FRTSPlayers::GetOwningPlayerOfActor(&Actor);
		OutRow.Location = Actor.GetActorLocation();
		OutRow.Yaw = Actor.GetActorRotation().Yaw;
		OutRow.Speed = Actor.GetVelocity().Size();
		const UHealthComponent* const Health = Actor.FindComponentByClass<UHealthComponent>();
		OutRow.Health = Health != nullptr ? Health->GetCurrentHealth() : -1.f;
		OutRow.bIsAlive = RTSFunctionLibrary::RTSIsValid(&Actor);
		OutRow.bIsHidden = Actor.IsHidden();
		const APawn* const Pawn = Cast<APawn>(&Actor);
		OutRow.bHasController = Pawn != nullptr && Pawn->GetController() != nullptr;
		OutRow.bReplicates = Actor.GetIsReplicated();
		if (const ASquadController* const Squad = Cast<ASquadController>(&Actor))
		{
			OutRow.Soldiers = Squad->GetSquadUnitsCount();
		}
	}
}

RTSNetSmoke::EActorOrigin RTSNetSmoke::GetActorOrigin(const AActor& Actor)
{
	return RTSNetSmokeWorldReaderPrivate::GetOriginOfActor(Actor);
}

FString RTSNetSmoke::GetKeyOfMapActor(const FRTSNetMapActorKey& Key)
{
	if (Key.LevelPackage.IsEmpty())
	{
		return FString::Printf(TEXT("M:%s"), *Key.ActorName);
	}
	return FString::Printf(TEXT("M:%s|%s"), *Key.LevelPackage, *Key.ActorName);
}

const TCHAR* RTSNetSmoke::GetOriginName(const EActorOrigin Origin)
{
	switch (Origin)
	{
	case EActorOrigin::MapPlaced: return TEXT("map");
	case EActorOrigin::Replicated: return TEXT("replicated");
	default: return TEXT("local");
	}
}

const TCHAR* RTSNetSmoke::GetKindName(const EUnitKind Kind)
{
	switch (Kind)
	{
	case EUnitKind::Vehicle: return TEXT("vehicle");
	case EUnitKind::Building: return TEXT("building");
	case EUnitKind::Aircraft: return TEXT("aircraft");
	case EUnitKind::Soldier: return TEXT("soldier");
	case EUnitKind::Squad: return TEXT("squad");
	case EUnitKind::Bxp: return TEXT("bxp");
	default: return TEXT("other");
	}
}

void RTSNetSmoke::ReadWorld(UWorld& World, const int32 SampleDivisor, FWorldDigest& OutDigest)
{
	using namespace RTSNetSmokeWorldReaderPrivate;
	const UNetDriver* const NetDriver = World.GetNetDriver();
	const FNetGUIDCache* const GuidCache = NetDriver != nullptr ? NetDriver->GuidCache.Get() : nullptr;
	const uint32 Divisor = static_cast<uint32>(FMath::Max(1, SampleDivisor));
	TMap<FName, int32> LocalCountPerClass;
	OutDigest.bHasNavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World) != nullptr;
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		AActor* const Actor = *Iterator;
		if (not IsValid(Actor))
		{
			continue;
		}
		++OutDigest.Actors;
		OutDigest.AIControllers += Actor->IsA(AAIController::StaticClass()) ? 1 : 0;
		if (const APawn* const Pawn = Cast<APawn>(Actor))
		{
			++OutDigest.Pawns;
			OutDigest.PossessedPawns += Pawn->GetController() != nullptr ? 1 : 0;
		}
		EUnitKind Kind = EUnitKind::Other;
		if (not TryGetKindOfActor(*Actor, Kind))
		{
			continue;
		}
		FUnitRow& Row = OutDigest.Units.AddDefaulted_GetRef();
		FillUnitRow(*Actor, Kind, Row);
		bool bIsSharedKey = false;
		Row.Key = BuildKeyOfActor(*Actor, GuidCache, LocalCountPerClass, bIsSharedKey);
		Row.bIsSampled = bIsSharedKey && FCrc::StrCrc32(*Row.Key) % Divisor == 0;
		++OutDigest.UnitsPerOrigin[static_cast<int32>(Row.Origin)];
		++OutDigest.CountsPerOwner.FindOrAdd(Row.Owner).PerKind[static_cast<int32>(Kind)];
	}
	OutDigest.Units.Sort([](const FUnitRow& Left, const FUnitRow& Right) { return Left.Key < Right.Key; });
	OutDigest.CountsPerOwner.KeySort(TLess<int32>());
}

void RTSNetSmoke::CountActorsByClass(UWorld& World, TMap<FString, FClassCounts>& OutCounts)
{
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		const AActor* const Actor = *Iterator;
		if (not IsValid(Actor))
		{
			continue;
		}
		FClassCounts& Counts = OutCounts.FindOrAdd(Actor->GetClass()->GetName());
		++Counts.PerOrigin[static_cast<int32>(RTSNetSmokeWorldReaderPrivate::GetOriginOfActor(*Actor))];
		Counts.Replicating += Actor->GetIsReplicated() ? 1 : 0;
	}
	OutCounts.KeySort(TLess<FString>());
}

#endif // RTS_WITH_MAP_TESTS
