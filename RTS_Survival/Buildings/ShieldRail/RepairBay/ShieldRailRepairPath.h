// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ATankMaster;

/** @brief The hull of a vehicle as the bay sees it: a box in the vehicle's own axes, without turret and barrel. */
struct FShieldRailRepairHull
{
	FBox Box = FBox(ForceInit);
	// Turrets are actors of their own and turn, so they do not count for the fit: they lean between the two rings. Some of them have
	// far too large bounds; the stand is limited for that.
	double TurretHeight = 0.0;

	/** Measures the parts of the vehicle that are drawn now. */
	static FShieldRailRepairHull Measure(const ATankMaster& Vehicle);

	bool GetIsValid() const { return Box.IsValid != 0; }
	double GetHalfLength() const { return Box.GetExtent().X; }
	double GetHalfWidth() const { return Box.GetExtent().Y; }
	double GetHeight() const { return Box.GetSize().Z; }
	/** @return Whether it can turn in the rings without touching them, and is held by both. */
	bool GetFitsRings() const;
	/** @return Where the middle of the hull stands in the rings. */
	double GetParkX() const;
	/** @return Where the middle of the hull stands before the bay, clear of the track. */
	double GetOutsideX() const;
	/** @return How far the work stand can come to the vehicle while it lies on its side. */
	double GetStandY() const;
};

/** @brief The height of what a vehicle drives over on its way through the bay: ground, plate, ramp, cradle. */
class FShieldRailRepairPath
{
public:
	/** @param GetGround Height of the ground at an X before the plate, from the top of the plate. */
	void Build(TFunctionRef<double(double)> GetGround);
	double GetHeight(double X) const;
	/**
	 * @brief Where the vehicle's actor stands, in the axes of the bay, nose to the open side.
	 * @param Hull Its hull.
	 * @param X Where the middle of the hull is.
	 * @param RollDegrees How far the rings have turned it.
	 */
	FTransform GetVehiclePlace(const FShieldRailRepairHull& Hull, double X, double RollDegrees) const;

private:
	static constexpr double GroundStep = 50.0;
	static constexpr int32 GroundCount = 80;

	// From the edge of the plate outwards.
	TArray<double> M_Ground;
};
