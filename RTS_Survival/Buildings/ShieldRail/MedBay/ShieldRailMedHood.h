// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief The canvas between the ribs of the hood as triangles, in the axes of the bay. Both sides are drawn. */
struct FShieldRailMedCanvas
{
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<int32> Triangles;
};

/**
 * The folding hood of the med bay as plain geometry, in the axes of the bay: +X is the open side, the origin is the middle of its
 * place on the plate, centimetres and degrees. Every rib turns round one line that runs from hinge to hinge. The numbers are
 * those of _AssetSource/ShieldRail/MedBay/build_medbay.py, which makes the ribs and the half that never moves.
 */
namespace ShieldRailMedHood
{
	// Ribs are at an angle round the hinges: 0 lies on the ground behind, 90 stands up, 180 lies in front.
	constexpr double OpenAngle = 112.0;
	// The bow rests on the floor in front.
	constexpr double ClosedAngle = 186.0;
	// The edge of the moving canvas that stays where it is.
	constexpr double FirstAngle = 93.0;
	constexpr int32 PleatCount = 4;
	const FVector Hinge(-5.0, 0.0, 50.0);

	/**
	 * @param Angle Round the hinges.
	 * @param Side -90 at one hinge, 0 in the middle, 90 at the other hinge.
	 * @param Outwards How far off the plain shell.
	 */
	FVector GetPoint(double Angle, double Side, double Outwards);
	/** @return The angle of the rib before a pleat; the one after the last pleat is the bow. */
	double GetRibAngle(int32 Rib, double BowAngle);
	/** @return How far a pleat hangs in between its ribs: the cloth keeps its length, so it is deep when the hood is open. */
	double GetPleatDepth(double Width);
	void MakeCanvas(double BowAngle, FShieldRailMedCanvas& OutCanvas);
	/** @return How a part that is modelled upright with its origin on the hinges stands at an angle. */
	FQuat GetRibRotation(double Angle);
	/** @return Where a rope of the winches holds the bow. Side is -1 or 1. */
	FVector GetRopeEnd(double BowAngle, int32 Side);

	/**
	 * @return Whether the canvas or the bow goes through a man.
	 * @param Foot Of the man, in the axes of the bay.
	 */
	bool GetCuts(double BowAngle, const FVector& Foot, double Radius, double Height);
	/** @return Whether the hood can go down and up again without touching a man. */
	bool GetIsClear(const FVector& Foot, double Radius, double Height);
	/** @return Whether a man has the half that never moves through him. */
	bool GetShellCuts(const FVector& Foot, double Radius, double Height);
}

/** @brief Turns the bow, with a soft start and end, or fast when somebody has to get out now. */
class FShieldRailMedHoodDrive
{
public:
	/** @param bIsUrgent Skips the soft start and opens as fast as the springs can. */
	void Advance(double Seconds, bool bClose, bool bIsUrgent);
	double GetAngle() const { return M_Angle; }
	bool GetIsOpen() const { return M_Angle <= ShieldRailMedHood::OpenAngle; }
	bool GetIsClosed() const { return M_Angle >= ShieldRailMedHood::ClosedAngle; }

private:
	double M_Angle = ShieldRailMedHood::OpenAngle;
	// Degrees a second, more than zero while it closes.
	double M_Speed = 0.0;
};
