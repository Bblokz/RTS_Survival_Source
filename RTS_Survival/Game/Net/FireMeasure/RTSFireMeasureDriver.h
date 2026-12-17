// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class ACPPController;
class UNavigationSystemV1;

namespace RTSFireMeasure
{
	/** One unit the driver spawned. */
	struct FBattleUnit
	{
		TWeakObjectPtr<AActor> Actor;
		// The training option the unit is spawned from: EAllUnitType and the subtype of that type.
		uint8 UnitTypeValue = 0;
		uint8 Subtype = 0;
		int32 OwningPlayer = 0;
		FVector SpawnLocation = FVector::ZeroVector;
		FRotator SpawnRotation = FRotator::ZeroRotator;
		bool bIsSpawnPending = false;
		double LastSpawnRequestSeconds = 0.0;
		// Player 1's units only: when the unit gets its next attack-move, and to which end of its lane.
		double NextOrderSeconds = 0.0;
		bool bIsNextOrderForward = true;
		int32 NumRefusedOrders = 0;
		// The unit gets no attack-move orders.
		bool bHoldsPosition = false;
	};

	/**
	 * @brief Makes a fight for the measurement on a map where nothing fights: with -FireMeasureDrive it spawns
	 * tanks, an anti-tank gun, a machine gun squad, rifle squads and a mortar for player 1 on one side of the ground
	 * the start camera looks at, and tanks and infantry for player 2 on the other side. Player 1's units get
	 * attack-move orders to and fro through the player command router, and every 30 seconds one of its tanks gets an
	 * attack-ground order onto a fixed point. Player 2's units that died are spawned again.
	 * Created and ticked by the measurement; the only part of it that changes the game.
	 */
	class FBattleDriver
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
		/** @return How many units the game's spawner accepted. */
		int32 RequestSpawns(ACPPController& Controller, UNavigationSystemV1& NavigationSystem, double NowSeconds);
		/** @return Whether the game's spawner accepted the unit of this slot of the unit list. */
		bool RequestSpawn(ACPPController& Controller, int32 Slot, double NowSeconds);
		void OrderUnits(ACPPController& Controller, double NowSeconds);
		void RespawnHostileWhenDead(ACPPController& Controller, int32 Slot, double NowSeconds);
		/** @return Whether the unit took the attack-move to the next end of its lane. */
		bool OrderAttackMove(ACPPController& Controller, AActor& UnitActor, FBattleUnit& Unit);
		/** @brief Orders the first living tank of player 1 to shell the fixed point. */
		void OrderAttackGround(ACPPController& Controller, double NowSeconds);
		void LogProgress(double NowSeconds);
		void Fail(const TCHAR* Reason);

		EStage M_Stage = EStage::NotStarted;
		FVector M_Anchor = FVector::ZeroVector;
		// The point the attack-ground orders shell.
		FVector M_AttackGroundPoint = FVector::ZeroVector;
		double M_LastOrderPassSeconds = 0.0;
		double M_LastProgressLogSeconds = 0.0;
		double M_LastAttackGroundSeconds = 0.0;
		int32 M_NumAttackMoves = 0;
		int32 M_NumAttackGroundOrders = 0;
		int32 M_NumHostileRespawns = 0;
		// Shared with the spawn callbacks, which can still be called after this driver is gone.
		TSharedPtr<TArray<FBattleUnit>> M_Units;
	};
}

#endif // RTS_WITH_MAP_TESTS
