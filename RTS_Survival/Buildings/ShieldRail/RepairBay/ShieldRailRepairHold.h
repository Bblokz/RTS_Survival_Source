// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailRepairPath.h"

class ACPPTurretsMaster;
class ATrackedTankMaster;

/**
 * @brief The hold of the bay on one real vehicle: while it lasts the bay moves it, its physics rest, its weapons are silent
 * and its orders wait. Release gives everything back; the vehicle then stands level where it was put and goes on with the
 * order that waited. Whoever takes a vehicle must release it, also when he is destroyed.
 */
class FShieldRailRepairHold
{
public:
	/**
	 * @brief Takes over a vehicle that stands still.
	 * @param Vehicle The vehicle; it must not be dug in, towed or held by something else.
	 * @param Source Object that holds its orders. When it is destroyed the orders go on by themselves.
	 * @param Hull Its hull, measured by the caller.
	 * @return False when its physics cannot be stopped; nothing was changed then.
	 */
	bool Take(ATrackedTankMaster& Vehicle, UObject& Source, const FShieldRailRepairHull& Hull);
	/** Gives it back at once, level at this place, which must be on open ground. */
	void Release(const FTransform& Place);
	/** For a vehicle that dies in the hold: puts it level at this place, so that its wreck lies there. */
	void LetDie(const FTransform& Place);

	/** Keeps weapons quiet and the turret to the front; an order that comes in meanwhile would wake them. */
	void Tick(float DeltaSeconds);
	void Place(const FTransform& Transform) const;
	/** Lets wheels or tracks turn. @param Speed Forwards, below zero backwards. */
	void ShowDriving(double Speed) const;

	bool GetIsHolding() const { return bM_IsHolding; }
	ATrackedTankMaster* GetVehicle() const { return M_Vehicle.Get(); }
	const FShieldRailRepairHull& GetHull() const { return M_Hull; }

private:
	TWeakObjectPtr<ATrackedTankMaster> M_Vehicle;
	TWeakObjectPtr<UObject> M_Source;
	// The turrets that stopped thinking for the hold.
	TArray<TWeakObjectPtr<ACPPTurretsMaster>> M_Turrets;
	FShieldRailRepairHull M_Hull;
	double M_QuietAgain = 0.0;
	bool bM_IsHolding = false;

	void KeepQuiet(ATrackedTankMaster& Vehicle) const;
	void WakeTurrets();
	void SetNavigationObstacle(const ATrackedTankMaster& Vehicle, bool bIsObstacle) const;
};
