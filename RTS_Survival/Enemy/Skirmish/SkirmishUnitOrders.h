#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

class ANavigationData;
class UEnemyDirectControlComponent;
class UGameUnitManager;

/** What became of an order a skirmish side gave a unit; a refused order is logged with its cause. */
enum class ESkirmishOrderResult : uint8
{
	Issued,
	NoCommandInterface,
	UnitBusy,
	CannotAttack,
	OffNavmesh,
	CommandRefused
};

/**
 * @brief The unit orders the skirmish attack, base defence and supply capture systems share, so all three pick and
 * command units the same way.
 * The pool is the side's direct-control blackboard: a unit taken from it is given back with ReturnToPoolWhenDone.
 */
namespace SkirmishUnitOrders
{
	/** On units that follow an order of the mission: the side has no orders for them until it is taken off. */
	RTS_SURVIVAL_API extern const FName MissionOrderTag;

	RTS_SURVIVAL_API const TCHAR* ToString(ESkirmishOrderResult Result);

	/** @return Centre of a squad's soldiers, else the actor location; a squad controller does not walk with its squad. */
	RTS_SURVIVAL_API FVector GetUnitLocation(AActor& Unit);

	/** @return True for a unit that is idle or only walking somewhere (stand spot, defense position): it can take a new order. */
	RTS_SURVIVAL_API bool GetIsFreeForOrders(AActor& Unit);

	/** @return True for an alive squad or tank that can attack and is no harvester, truck, escort or team weapon. */
	RTS_SURVIVAL_API bool GetIsCombatUnit(AActor& Unit);

	/**
	 * @brief Projects a location onto the navmesh the unit walks on (infantry and vehicles use different ones).
	 * @param Unit The unit that will go there.
	 * @param Location The wanted location.
	 * @param Extent Half size of the search box around the location.
	 * @param OutLocation Receives the navmesh point.
	 * @return False when no navmesh lies inside the box.
	 */
	RTS_SURVIVAL_API bool TryProjectForUnit(AActor& Unit, const FVector& Location, double Extent, FVector& OutLocation);

	/**
	 * @brief Replaces the unit's orders with an attack-move to the location.
	 * @param Unit The unit to order.
	 * @param Location Where it must go; projected onto the unit's navmesh.
	 * @param ProjectionExtent Half size of the navmesh search box around the location.
	 * @return Issued, or the reason the order did not go out.
	 */
	RTS_SURVIVAL_API ESkirmishOrderResult IssueAttackMove(AActor& Unit, const FVector& Location, double ProjectionExtent);

	/**
	 * @brief Sends a unit the caller already holds at a structure: at the actor while it is in sight, else on an
	 * attack-move to where it was last seen. Unlike a wave order it also replaces a running order.
	 * @param Unit The unit to order.
	 * @param VisibleTarget The structure when the side sees it now, else null.
	 * @param LastSeenLocation Where the structure lies.
	 * @param ProjectionExtent Half size of the navmesh search box around that location.
	 * @return Issued, or the reason the order did not go out.
	 */
	RTS_SURVIVAL_API ESkirmishOrderResult IssueAttackOnTarget(AActor& Unit, AActor* VisibleTarget,
		const FVector& LastSeenLocation, double ProjectionExtent);

	/**
	 * @brief Finds a point near the wanted one where a group can gather before it attacks: on the unit's navmesh, on
	 * the map's landscape (navmesh can hang over the map border) and joined by a full path to a place the side's
	 * units are known to reach.
	 * @param Unit The unit whose navmesh is used.
	 * @param WantedLocation Where the group should gather.
	 * @param Extent Half size of the navmesh search box around it.
	 * @param ConnectedTo A location units of the side attack-move to anyway (the target structure).
	 * @param OutLocation Receives the navmesh point.
	 * @return False when no such point lies inside the box.
	 */
	RTS_SURVIVAL_API bool TryFindGatherPoint(AActor& Unit, const FVector& WantedLocation, double Extent,
		const FVector& ConnectedTo, FVector& OutLocation);

	/** @brief Queues the unit's return to its side's pool behind the orders it already has. */
	RTS_SURVIVAL_API void ReturnToPoolWhenDone(AActor& Unit);

	/** @return The pool units of the player that are free for orders, can attack and are not on a repair retreat. */
	RTS_SURVIVAL_API TArray<AActor*> GetFreePoolUnits(const UEnemyDirectControlComponent& DirectControl, int32 Player);

	/**
	 * @brief Takes a random group of free units out of the pool; Hazmat Engineers go last.
	 * @param DirectControl The side's pool.
	 * @param Player The side.
	 * @param MinimumUnits Fewer free units than this takes nothing.
	 * @param MaximumUnits The most units to take.
	 * @param OutGroup Receives the units; each must be handed back (ReturnToPoolWhenDone or a direct register).
	 * @param bTakeRaidVehiclesLast Light tanks and armoured cars go only when nothing else is free (just before the
	 * engineers), so a harvester raid still finds them.
	 * @return False when the pool has fewer free units than the minimum.
	 */
	RTS_SURVIVAL_API bool TryTakeGroupFromPool(UEnemyDirectControlComponent& DirectControl, int32 Player,
		int32 MinimumUnits, int32 MaximumUnits, TArray<AActor*>& OutGroup, bool bTakeRaidVehiclesLast = false);

	/** @return Whether the unit is a light tank or armoured car: the vehicles a harvester raid takes. */
	bool GetIsRaidVehicle(const AActor& Unit);

	/**
	 * @brief Replaces the unit's orders with a plain move (no fighting on the way): how a wave leaves a lost fight.
	 * @param Unit The unit to order.
	 * @param Location Where it must go; projected onto the unit's navmesh.
	 * @param ProjectionExtent Half size of the navmesh search box around the location.
	 * @return Issued, or the reason the order did not go out.
	 */
	ESkirmishOrderResult IssueMove(AActor& Unit, const FVector& Location, double ProjectionExtent);

	/**
	 * @brief Sends a unit home from a lost fight: squads use the real retreat command (the player's Retreat button:
	 * retreat behaviour, no stopping to fight), everything else a plain move. Clears the unit's queue either way.
	 * @param Unit The unit to send home.
	 * @param Location Where home is; projected onto the unit's navmesh.
	 * @param ProjectionExtent How far the projection may search.
	 * @param bOutUsedRetreat Set when the squad retreat command was issued, not the move.
	 * @return Issued when either order was accepted.
	 */
	ESkirmishOrderResult IssueRetreatHome(AActor& Unit, const FVector& Location, double ProjectionExtent,
		bool& bOutUsedRetreat);

	/**
	 * @brief Takes a random group of free units that match the filter out of the pool.
	 * @param DirectControl The side's pool.
	 * @param Player The side.
	 * @param MinimumUnits Fewer matching free units than this takes nothing.
	 * @param MaximumUnits The most units to take.
	 * @param Matches Which free units may join the group.
	 * @param OutGroup Receives the units; each must be handed back (ReturnToPoolWhenDone or a direct register).
	 * @return False when the pool has fewer matching free units than the minimum.
	 */
	bool TryTakeMatchingGroupFromPool(UEnemyDirectControlComponent& DirectControl, int32 Player, int32 MinimumUnits,
		int32 MaximumUnits, TFunctionRef<bool(AActor&)> Matches, TArray<AActor*>& OutGroup);

	/** @return Every combat unit (GetIsCombatUnit) of the player without an order of the mission: squad controllers and tanks. */
	RTS_SURVIVAL_API TArray<AActor*> GetCombatUnitsOfPlayer(const UGameUnitManager& UnitManager, int32 Player);
}
