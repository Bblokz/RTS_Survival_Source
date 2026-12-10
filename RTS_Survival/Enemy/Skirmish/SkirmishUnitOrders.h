#pragma once

#include "CoreMinimal.h"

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
	 * @return False when the pool has fewer free units than the minimum.
	 */
	RTS_SURVIVAL_API bool TryTakeGroupFromPool(UEnemyDirectControlComponent& DirectControl, int32 Player,
		int32 MinimumUnits, int32 MaximumUnits, TArray<AActor*>& OutGroup);

	/** @return Every combat unit (GetIsCombatUnit) of the player: squad controllers and tanks. */
	RTS_SURVIVAL_API TArray<AActor*> GetCombatUnitsOfPlayer(const UGameUnitManager& UnitManager, int32 Player);
}
