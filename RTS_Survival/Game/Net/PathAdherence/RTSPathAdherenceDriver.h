// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class ACPPController;
class UNavigationSystemV1;

namespace RTSPathAdherence
{
	/** One unit the driver spawned, with the leg of the loop it is on. */
	struct FDrivenUnit
	{
		TWeakObjectPtr<AActor> Actor;
		// The training option the unit is spawned from: EAllUnitType and the subtype of that type.
		uint8 UnitTypeValue = 0;
		uint8 Subtype = 0;
		FVector SpawnLocation = FVector::ZeroVector;
		FRotator SpawnRotation = FRotator::ZeroRotator;
		int32 OwningPlayer = 0;
		bool bIsSpawnPending = false;
		double LastSpawnRequestSeconds = 0.0;
		// Index into the loop's waypoints the unit is sent to, and whether it walks the loop forwards or backwards.
		int32 WaypointIndex = 0;
		int32 WaypointStep = 1;
		int32 LegsOrdered = 0;
		double LastOrderSeconds = 0.0;
		bool bHasOrder = false;
		// The solo run only: the two ends of the unit's own straight lane; WaypointIndex is the end it was last
		// sent to.
		FVector SoloLaneEnds[2] = {FVector::ZeroVector, FVector::ZeroVector};
		// Orders the unit did not take since the last one it took.
		int32 NumRefusedOrders = 0;
	};

	/** One straight lane of the solo run: a unit drives from one end to the other and back. */
	struct FSoloLane
	{
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
	};

	/**
	 * @brief Gives the measurement something to measure on a map where nothing moves: with -PathAdherenceDriveUnits
	 * it spawns a few tanks, an armoured car, a harvester, two squads and an anti-tank gun for player 1 and two
	 * hostile units, and keeps ordering player 1's units around a figure of eight through the player command router.
	 * Half of them go round the other way, so they meet head-on and cross in the middle. Hostile units that died
	 * are spawned again, so there stays something to fight.
	 * With -PathAdherenceDriveSolo it instead spawns one tank, one wheeled vehicle and one infantry squad for
	 * player 1, each on a straight lane of its own with no hostile unit anywhere, and sends each from one end of its
	 * lane to the other and back with a plain move order every 20 seconds: a unit alone on a straight order shows
	 * what the measurement says when nothing disturbs the unit.
	 * Created and ticked by the measurement; the only part of it that changes the game.
	 */
	class FUnitDriver
	{
	public:
		/**
		 * @param Controller The local player's controller; issues the orders.
		 * @param NowSeconds Game time.
		 */
		void Tick(ACPPController& Controller, double NowSeconds);

	private:
		enum class EStage : uint8
		{
			NotStarted,
			Driving,
			Failed
		};

		void Start(ACPPController& Controller, double NowSeconds);
		bool FindAnchor(const ACPPController& Controller, UNavigationSystemV1& NavigationSystem, FVector& OutAnchor) const;
		void BuildLoop(UNavigationSystemV1& NavigationSystem, const FVector& Anchor);
		/** @return How many units the game's spawner accepted. */
		int32 RequestSpawns(ACPPController& Controller, UNavigationSystemV1& NavigationSystem, const FVector& Anchor,
		                    double NowSeconds);
		/** @return Whether the game's spawner accepted the unit of this slot of the unit list. */
		bool RequestSpawn(ACPPController& Controller, int32 Slot, double NowSeconds);
		void OrderUnits(ACPPController& Controller, double NowSeconds);
		void StartSolo(ACPPController& Controller, UNavigationSystemV1& NavigationSystem, const FVector& Anchor,
		               double NowSeconds);
		/**
		 * @brief Looks for three parallel lanes around the anchor whose ends are on the navigation mesh and whose
		 * line between the ends stays on it; tries shorter lanes, lanes closer together and other directions when
		 * the wanted ones do not fit the map.
		 * @param OutLanes The lanes that were found.
		 * @return Whether three lanes were found.
		 */
		bool FindSoloLanes(ACPPController& Controller, UNavigationSystemV1& NavigationSystem, const FVector& Anchor,
		                   TArray<FSoloLane>& OutLanes) const;
		bool TryBuildSoloLanes(ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
		                       const FVector& Anchor, float LengthCm, float SpacingCm, float YawDegrees,
		                       TArray<FSoloLane>& OutLanes) const;
		void OrderSoloUnits(ACPPController& Controller, double NowSeconds);
		void RespawnHostileWhenDead(ACPPController& Controller, int32 Slot, double NowSeconds);
		/**
		 * @brief Sends the unit along the next waypoints of its loop: the first order replaces its queue, the others
		 * are queued behind it, so it drives on through the corners without waiting for the next order pass.
		 * @param Controller Issues the orders.
		 * @param UnitActor The unit.
		 * @param Unit Its leg of the loop; WaypointIndex ends on the last waypoint that was ordered.
		 * @return Whether the unit took the first order.
		 */
		bool OrderUnitAlongLoop(ACPPController& Controller, AActor& UnitActor, FDrivenUnit& Unit);
		void LogProgress(double NowSeconds);
		void Fail(const TCHAR* Reason);

		EStage M_Stage = EStage::NotStarted;
		bool bM_IsSolo = false;
		double M_LastOrderPassSeconds = 0.0;
		double M_LastProgressLogSeconds = 0.0;
		int32 M_NumOrdersIssued = 0;
		int32 M_NumHostileRespawns = 0;
		TArray<FVector> M_Waypoints;
		// Shared with the spawn callbacks, which can still be called after this driver is gone.
		TSharedPtr<TArray<FDrivenUnit>> M_Units;
	};
}

#endif // RTS_WITH_MAP_TESTS
