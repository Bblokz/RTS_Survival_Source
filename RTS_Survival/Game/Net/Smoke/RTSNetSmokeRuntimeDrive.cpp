// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeRuntimeDrive.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeVehicleDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeWorldReader.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeRuntime, Log, All);

namespace RTSNetSmokeRuntimeDrivePrivate
{
	const TCHAR* const RemovalsSwitch = TEXT("NetSmokeDriveRemovals");

	constexpr double LineIntervalSeconds = 1.0;
	constexpr double MillisecondsPerSecond = 1000.0;
	// The spare spawns at 6 s. Allow several UNIT samples before the map's bombers can reach the lanes.
	constexpr double SpareRemovalSeconds = 14.0;
	constexpr double MapRemovalSeconds = 30.0;
	// Times the full health: armour and resistances take their share of a hit.
	constexpr float FatalDamageFactor = 100.f;

	struct FRuntimeDriveState
	{
		TWeakObjectPtr<UWorld> World;
		double FirstTickSeconds = 0.0;
		double LastTickSeconds = 0.0;
		double LastLineSeconds = 0.0;
		// Since the last FRAME line.
		double LongestFrameSeconds = 0.0;
		int32 NumFrames = 0;
		bool bHasRemovedSpare = false;
		bool bHasRemovedMapActors = false;
		// How many entries of the host's list of removed map actors, and of the client's list of copies it took
		// out, have a REMOVAL line.
		int32 NumToldLogged = 0;
		int32 NumClientRemovedLogged = 0;
	};

	FRuntimeDriveState& GetState(UWorld& World, const double NowSeconds)
	{
		static FRuntimeDriveState State;
		if (State.World.Get() != &World)
		{
			State = FRuntimeDriveState();
			State.World = &World;
			State.FirstTickSeconds = NowSeconds;
			State.LastTickSeconds = NowSeconds;
			State.LastLineSeconds = NowSeconds;
		}
		return State;
	}

	const ARTSNetStateChannel* FindChannel(UWorld& World, const bool bIsHost)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			const ARTSNetStateChannel* const Channel = *Iterator;
			if (IsValid(Channel) && Channel->GetIsHostSide() == bIsHost)
			{
				return Channel;
			}
		}
		return nullptr;
	}

	int32 GetNumRemovalsNotToldForLevel(const UWorld& World)
	{
		const UGameInstance* const GameInstance = World.GetGameInstance();
		const URTSNetMatchBootstrap* const Bootstrap =
			GameInstance != nullptr ? GameInstance->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
		return Bootstrap != nullptr ? Bootstrap->GetNumRemovalsNotToldForLevel() : 0;
	}

	void LogWorldLine(UWorld& World, const bool bIsHost, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = FindChannel(World, bIsHost);
		if (Channel == nullptr)
		{
			return;
		}
		const FRTSNetStateChannelStats& Stats = Channel->GetStats();
		if (bIsHost)
		{
			const FRTSNetHostWorldRecords& Records = Channel->GetHostWorldRecords();
			UE_LOG(LogRTSNetSmokeRuntime, Display,
			       TEXT("RTS_NET_SMOKE WORLD side=host lt=%.3f messages_sent=%lld bytes_sent=%lld sends_held=%lld "
				       "classes=%d class_records=%lld removed_map_actors=%d removed_records=%lld refused=%lld "
				       "unsent=%d plain_actors_enabled=%d plain_actors_set_up=%d moves_held_for_world=%lld "
				       "removals_not_told_for_level=%d"),
			       NowSeconds, Stats.WorldMessagesSent, Stats.WorldBytesSent, Stats.WorldSendsHeld,
			       Records.GetNumClasses(), Records.GetStats().ClassRecords, Records.GetNumRemovedMapActors(),
			       Records.GetStats().MapActorRemovedRecords, Records.GetStats().RecordsRefused,
			       Records.GetHasUnsent() ? 1 : 0, FRTSNetHostPlainActors::GetIsEnabled() ? 1 : 0,
			       Channel->GetHostPlainActors().GetNumSetUp(), Stats.MovePassesHeldForWorld,
			       GetNumRemovalsNotToldForLevel(World));
			return;
		}
		const FRTSNetClientWorld& ClientWorld = Channel->GetClientWorld();
		const FRTSNetClientWorldStats& WorldStats = ClientWorld.GetStats();
		UE_LOG(LogRTSNetSmokeRuntime, Display,
		       TEXT("RTS_NET_SMOKE WORLD side=client lt=%.3f messages_received=%lld applied=%lld refused=%lld "
			       "classes_held=%d classes_loaded=%d loads_requested=%lld loads_refused=%lld over_limit=%lld "
			       "loads_switched_off=%lld "
			       "map_actors_removed=%lld map_actors_not_found=%lld map_actors_refused=%lld "
			       "map_actors_not_destroyed=%lld map_actors_found_later=%lld map_actors_waiting=%d "
			       "engine_background_load=%d map_actors_level_not_loaded=%lld map_actors_waiting_dropped=%lld"),
		       NowSeconds, Stats.WorldMessagesReceived, WorldStats.MessagesApplied, WorldStats.MessagesRefused,
		       ClientWorld.GetNumHeldClasses(), ClientWorld.GetNumLoadedClasses(), WorldStats.ClassLoadsRequested,
		       WorldStats.ClassLoadsRefused, WorldStats.ClassesOverLimit, WorldStats.ClassLoadsSwitchedOff,
		       WorldStats.MapActorsRemoved,
		       WorldStats.MapActorsNotFound, WorldStats.MapActorsRefused, WorldStats.MapActorsNotDestroyed,
		       WorldStats.MapActorsFoundLater, ClientWorld.GetNumWaitingMapActors(),
		       URTSNetMatchBootstrap::GetUsesEngineBackgroundLoad() ? 1 : 0, WorldStats.MapActorsLevelNotLoaded,
		       WorldStats.MapActorsWaitingDropped);
	}

	/** @brief One REMOVAL line per map actor the list got since the last call. */
	void LogNewMapActorKeys(const TArray<FRTSNetMapActorKey>& Keys, int32& InOutNumLogged, const TCHAR* Verb,
	                        const double NowSeconds)
	{
		for (; InOutNumLogged < Keys.Num(); ++InOutNumLogged)
		{
			const FRTSNetMapActorKey& Key = Keys[InOutNumLogged];
			UE_LOG(LogRTSNetSmokeRuntime, Display, TEXT("RTS_NET_SMOKE REMOVAL %s lt=%.3f key=%s"), Verb, NowSeconds,
			       *RTSNetSmoke::GetKeyOfMapActor(Key));
		}
	}

	/**
	 * @brief Every frame: the host says which map actors its list of removed ones got (the moment each was
	 * destroyed, after its death sequence), the client which copies its channel took out.
	 */
	void LogMapActorRemovals(UWorld& World, FRuntimeDriveState& State, const bool bIsHost, const double NowSeconds)
	{
		if (not bIsHost)
		{
			const ARTSNetStateChannel* const Channel = FindChannel(World, false);
			if (Channel != nullptr)
			{
				LogNewMapActorKeys(Channel->GetClientWorld().GetRemovedMapActorKeys(), State.NumClientRemovedLogged,
				                   TEXT("client_removed"), NowSeconds);
			}
			return;
		}
		const UGameInstance* const GameInstance = World.GetGameInstance();
		const URTSNetMatchBootstrap* const Bootstrap =
			GameInstance != nullptr ? GameInstance->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
		if (Bootstrap != nullptr)
		{
			LogNewMapActorKeys(Bootstrap->GetRemovedMapActorKeys(&World), State.NumToldLogged, TEXT("told"), NowSeconds);
		}
	}

	/** @brief Counts this frame and logs the FRAME and WORLD lines once a second. */
	void TickLines(UWorld& World, FRuntimeDriveState& State, const bool bIsHost, const double NowSeconds)
	{
		State.LongestFrameSeconds = FMath::Max(State.LongestFrameSeconds, NowSeconds - State.LastTickSeconds);
		State.LastTickSeconds = NowSeconds;
		++State.NumFrames;
		if (NowSeconds - State.LastLineSeconds < LineIntervalSeconds)
		{
			return;
		}
		// The time between two ticks of the test, which is the frame: every frame in which actors arrive, are
		// spawned or begin play is one of them.
		UE_LOG(LogRTSNetSmokeRuntime, Display,
		       TEXT("RTS_NET_SMOKE FRAME side=%s lt=%.3f run_s=%.1f longest_ms=%.1f frames=%d"),
		       bIsHost ? TEXT("host") : TEXT("client"), NowSeconds, NowSeconds - State.FirstTickSeconds,
		       State.LongestFrameSeconds * MillisecondsPerSecond, State.NumFrames);
		LogWorldLine(World, bIsHost, NowSeconds);
		State.LastLineSeconds = NowSeconds;
		State.LongestFrameSeconds = 0.0;
		State.NumFrames = 0;
	}

	/**
	 * @return The building expansion of the map whose removal a client is told with the name that sorts last, or
	 * null. Only an expansion: both sides write UNIT lines of those, which the check reads.
	 */
	AActor* FindMapActorToRemove(UWorld& World)
	{
		AActor* Last = nullptr;
		for (TActorIterator<ABuildingExpansion> Iterator(&World); Iterator; ++Iterator)
		{
			AActor* const Actor = *Iterator;
			if (not IsValid(Actor) || not FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold(*Actor))
			{
				continue;
			}
			if (Last == nullptr || Actor->GetName() > Last->GetName())
			{
				Last = Actor;
			}
		}
		return Last;
	}

	/** @return The actor of that class in the map whose removal a client is told with the name that sorts last. */
	AActor* FindLastNamedMapActor(UWorld& World, UClass* Class)
	{
		AActor* Last = nullptr;
		for (TActorIterator<AActor> Iterator(&World, Class); Iterator; ++Iterator)
		{
			AActor* const Actor = *Iterator;
			if (not IsValid(Actor) || not FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold(*Actor))
			{
				continue;
			}
			if (Last == nullptr || Actor->GetName() > Last->GetName())
			{
				Last = Actor;
			}
		}
		return Last;
	}

	void RemoveSpareVehicle(UWorld& World, const double NowSeconds)
	{
		// The vehicle drive's spare vehicle: it stands beside the lanes, carries nothing and no lane check
		// needs its rows.
		AActor* const Vehicle = RTSNetSmoke::FindSpareDriveVehicle(World, NowSeconds);
		if (Vehicle == nullptr || RTSNetSmoke::GetNetIdOfActor(World, *Vehicle) == 0)
		{
			UE_LOG(LogRTSNetSmokeRuntime, Display,
			       TEXT("RTS_NET_SMOKE REMOVAL failed lt=%.3f what=runtime_vehicle reason=no_spare_drive_vehicle"),
			       NowSeconds);
			return;
		}
		UE_LOG(LogRTSNetSmokeRuntime, Display,
		       TEXT("RTS_NET_SMOKE REMOVAL removed lt=%.3f what=runtime_vehicle how=destroy key=N:%llu unit=%s class=%s"),
		       NowSeconds, RTSNetSmoke::GetNetIdOfActor(World, *Vehicle), *Vehicle->GetName(),
		       *Vehicle->GetClass()->GetName());
		Vehicle->Destroy();
	}

	/**
	 * @brief Ends a building expansion of the map the way the game does: a fatal hit, so its own death code runs
	 * and destroys it when its death sequence is over. The kill order follows only when the hit left it alive.
	 */
	void KillMapExpansion(UWorld& World, const double NowSeconds)
	{
		AActor* const MapActor = FindMapActorToRemove(World);
		UHealthComponent* const Health = MapActor != nullptr ? MapActor->FindComponentByClass<UHealthComponent>() : nullptr;
		if (Health == nullptr)
		{
			UE_LOG(LogRTSNetSmokeRuntime, Display,
			       TEXT("RTS_NET_SMOKE REMOVAL failed lt=%.3f what=map_actor reason=%s"), NowSeconds,
			       MapActor == nullptr ? TEXT("no_map_building_expansion_of_a_told_kind") : TEXT("map_expansion_has_no_health"));
			return;
		}
		const FRTSNetMapActorKey Key = FRTSNetWorldRules::MakeMapActorKey(*MapActor);
		UE_LOG(LogRTSNetSmokeRuntime, Display,
		       TEXT("RTS_NET_SMOKE REMOVAL removed lt=%.3f what=map_actor how=death key=%s unit=%s class=%s"),
		       NowSeconds, *RTSNetSmoke::GetKeyOfMapActor(Key), *Key.ActorName, *MapActor->GetClass()->GetName());
		const TWeakObjectPtr<AActor> WeakMapActor(MapActor);
		FDamageEvent DamageEvent;
		DamageEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
		MapActor->TakeDamage(Health->GetMaxHealth() * FatalDamageFactor, DamageEvent, nullptr, nullptr);
		AHPActorObjectsMaster* const HealthActor = Cast<AHPActorObjectsMaster>(WeakMapActor.Get());
		const bool bIsLeftAlive = HealthActor != nullptr && IsValid(Health) && Health->GetCurrentHealth() > 0.f;
		if (bIsLeftAlive)
		{
			UE_LOG(LogRTSNetSmokeRuntime, Display,
			       TEXT("RTS_NET_SMOKE REMOVAL note lt=%.3f what=map_actor note=the_hit_left_it_alive_kill_order_given"),
			       NowSeconds);
			HealthActor->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
	}

	/** @brief Destroys one map actor of the class when the map has one: no death code, as a script would. */
	void DestroyMapActorOfClass(UWorld& World, UClass* Class, const TCHAR* What, const double NowSeconds)
	{
		AActor* const MapActor = FindLastNamedMapActor(World, Class);
		if (MapActor == nullptr)
		{
			UE_LOG(LogRTSNetSmokeRuntime, Display, TEXT("RTS_NET_SMOKE REMOVAL none lt=%.3f what=%s note=the_map_has_none"),
			       NowSeconds, What);
			return;
		}
		const FRTSNetMapActorKey Key = FRTSNetWorldRules::MakeMapActorKey(*MapActor);
		UE_LOG(LogRTSNetSmokeRuntime, Display,
		       TEXT("RTS_NET_SMOKE REMOVAL removed lt=%.3f what=%s how=destroy key=%s unit=%s class=%s"),
		       NowSeconds, What, *RTSNetSmoke::GetKeyOfMapActor(Key), *Key.ActorName, *MapActor->GetClass()->GetName());
		MapActor->Destroy();
	}

	void RemoveMapActors(UWorld& World, const double NowSeconds)
	{
		KillMapExpansion(World, NowSeconds);
		DestroyMapActorOfClass(World, AStandaloneTurret::StaticClass(), TEXT("map_turret"), NowSeconds);
		DestroyMapActorOfClass(World, AItemsMaster::StaticClass(), TEXT("map_pickup"), NowSeconds);
	}
}

void RTSNetSmoke::TickRuntimeDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	using namespace RTSNetSmokeRuntimeDrivePrivate;
	if (not IsValid(World))
	{
		return;
	}
	FRuntimeDriveState& State = GetState(*World, NowSeconds);
	TickLines(*World, State, bIsHost, NowSeconds);
	LogMapActorRemovals(*World, State, bIsHost, NowSeconds);
	static const bool bDrivesRemovals = FParse::Param(FCommandLine::Get(), RemovalsSwitch);
	if (not bIsHost || not bDrivesRemovals || State.bHasRemovedMapActors)
	{
		return;
	}
	const double RunSeconds = NowSeconds - State.FirstTickSeconds;
	if (not State.bHasRemovedSpare && RunSeconds >= SpareRemovalSeconds)
	{
		State.bHasRemovedSpare = true;
		RemoveSpareVehicle(*World, NowSeconds);
	}
	if (RunSeconds >= MapRemovalSeconds)
	{
		State.bHasRemovedMapActors = true;
		RemoveMapActors(*World, NowSeconds);
	}
}

#endif // RTS_WITH_MAP_TESTS
