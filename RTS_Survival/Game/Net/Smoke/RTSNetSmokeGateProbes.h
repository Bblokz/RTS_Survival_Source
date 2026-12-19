// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/ObjectKey.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class UPlayerTechManager;
class UTrainerComponent;
class UWorld;

/**
 * @brief The damage and timer gate checks of the two-process net smoke test (-NetSmokeHost / -NetSmokeClient).
 * A client that only watches proves little while nothing replicates: its copies get no orders and fire no shots,
 * so nothing would change with or without a gate. The client therefore tries the gated things itself on its own
 * copies (a heal, damage, a fatal hit, a crush, shield and module damage, a queued training item, a research) and
 * then looks whether anything happened. A check that could try nothing is reported as vacuous, not as passed.
 */
namespace RTSNetSmoke
{
	enum class EGateCheckOutcome : uint8
	{
		Passed,
		Failed,
		// Nothing on this client could show the gate open or closed; the check says nothing in this run.
		Vacuous
	};

	struct FGateCheckResult
	{
		FString Name;
		FString Details;
		EGateCheckOutcome Outcome = EGateCheckOutcome::Vacuous;
	};

	struct FClientSpawnWatch;

	/** What the listeners of the watch count; shared with them so a late call finds valid memory. */
	struct FClientGateWatchCounts
	{
		bool bIsWatching = false;
		// Every loss of health the health component applied on this client, and how many of those killed.
		int32 DamageReports = 0;
		int32 KillReports = 0;
		// Watched units that were removed from the world: after their death, or while they still counted as alive.
		int32 RemovedAfterDeath = 0;
		int32 RemovedWhileAlive = 0;
		TSet<FObjectKey> WatchedUnits;
		TMap<FObjectKey, float> ExpectedHealth;
		TSet<FObjectKey> HostDeaths;
		int32 HostLosses = 0;
		int32 HostGains = 0;
		int32 UnexpectedLosses = 0;
		int32 UnexpectedGains = 0;
	};

	/** @brief Compare the watched actor immediately before and after the authoritative playback call. */
	struct FHostPlaybackScope
	{
		FHostPlaybackScope(AActor* Actor, bool bHealth, bool bDeath);
		~FHostPlaybackScope();
		static void WatchWorld(UWorld& World, const TSharedPtr<FClientGateWatchCounts>& Counts);
	private:
		TWeakObjectPtr<AActor> M_Target;
		TSharedPtr<FClientGateWatchCounts> M_Counts;
		float M_Before = 0.f;
	};

	struct FWatchedUnitHealth
	{
		TWeakObjectPtr<AActor> Unit;
		float HealthAtBegin = 0.f;
		// Report max changes separately. Only a scoped host application rebases expected health.
		float MaxHealthAtBegin = 0.f;
	};

	/** What the client remembers between the start of its watch and its end. */
	struct FClientGateWatch
	{
		bool bHasBegun = false;

		// Gate 3.
		TWeakObjectPtr<UWorld> World;
		FDelegateHandle DamageAppliedHandle;
		FDelegateHandle ActorDestroyedHandle;
		TSharedPtr<FClientGateWatchCounts> Counts;
		// Units (no squad controllers, no props) that were alive when the watch began, with their health then.
		TArray<FWatchedUnitHealth> UnitsAliveAtBegin;

		// Gate 4.
		// Trainers of this client that took the item the client queued itself.
		TArray<TWeakObjectPtr<UTrainerComponent>> TrainersWithQueuedItem;
		int32 TrainersSeen = 0;
		TWeakObjectPtr<UPlayerTechManager> TechManager;
		// Technology the client asked its own tech manager to research; Tech_NONE (0) when none was asked.
		int32 ProbedTechnology = 0;
		bool bResearchWasAccepted = false;
		// Nomadic vehicles with the status they had when the watch began.
		TArray<TPair<TWeakObjectPtr<AActor>, int32>> NomadicStatusAtBegin;
		int32 LocalDeploymentChanges = 0;
		// Amount per resource when the watch began; empty without a resource manager on this client.
		TArray<TPair<int32, int32>> ResourceAmountsAtBegin;

		// Gates 5 and 6: see RTSNetSmokeSpawnProbes.h.
		TSharedPtr<FClientSpawnWatch> SpawnWatch;
	};

	/**
	 * @brief Starts the client's watch: counts damage from now on, remembers who lives, and tries to start a
	 * training item and a research on the client's own copies (a research only if the client has a tech manager).
	 */
	void BeginClientGateWatch(UWorld& World, FClientGateWatch& Watch);

	/**
	 * @brief Ends the watch: tries a heal, damage, a fatal hit, a kill order and a crush on the client's own units
	 * and reports the checks of client gates 3 and 4, then those of gates 5 and 6 (RTSNetSmokeSpawnProbes.h).
	 * @param OutResults One entry per check, in a fixed order.
	 * @param OutNotes Findings that are no check: what the test left behind and what it could not judge.
	 */
	void EndClientGateWatch(UWorld& World, FClientGateWatch& Watch, TArray<FGateCheckResult>& OutResults,
	                        TArray<FString>& OutNotes);

	/** @brief Stops counting damage; safe to call when the watch never began. */
	void ReleaseClientGateWatch(FClientGateWatch& Watch);

	/**
	 * @brief Host: queues one training item on the human player's trainer that comes first by name, through the
	 * function the player command router calls, so a host timer runs while the client watches. No research: which
	 * technology has an effect for the host's faction cannot be asked from code.
	 * @return A note for the log: what was started.
	 */
	FString StartHostTimerActivity(UWorld& World);
}

#endif // RTS_WITH_MAP_TESTS
