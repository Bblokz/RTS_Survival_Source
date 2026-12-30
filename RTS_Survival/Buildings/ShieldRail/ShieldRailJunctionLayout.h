// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailJunctions.h"
#include "ShieldRailLayout.h"

/**
 * @brief Lays out one junction in layers. Its lines are taken in order of importance: the main route first, bends last.
 * A line keeps its sleepers where they do not overlap those of a line before it, and makes them longer to carry the ones
 * after it.
 */
class FShieldRailJunctionLayout
{
public:
	/**
	 * @param Network The track.
	 * @param Junction The junction.
	 * @param SleeperZones Per arm how far this junction lays the sleepers.
	 * @param Crossings Passing tracks that go straight over its arms; they get their frogs and sleepers here, because the
	 * bends of the junction can lie over them.
	 */
	FShieldRailJunctionLayout(
		const FShieldRailNetwork& Network, const FShieldRailJunction& Junction, const TArray<double>& SleeperZones,
		const TArray<FShieldRailCrossingOver>& Crossings);

	void AddPieces(TArray<FShieldRailPiece>& OutPieces);

private:
	// An arm from where its first bend leaves it, or a bend.
	struct FLine
	{
		FShieldRailCurve Curve;
		// None for a bend.
		int32 ArmIndex = INDEX_NONE;
		// Where an arm's line starts, along the arm.
		double ArmStart = 0.0;
		EShieldRailLook Look = EShieldRailLook::Built;
		// Order among the bends.
		int32 BendIndex = INDEX_NONE;
	};

	struct FSleeper
	{
		double Distance = 0.0;
		double Yaw = 0.0;
		EShieldRailLook Look = EShieldRailLook::Built;
		int32 GridIndex = 0;
	};

	// The ground a sleeper takes.
	struct FFootprint
	{
		FVector2D Centre = FVector2D::ZeroVector;
		FVector2D Along = FVector2D::ZeroVector;
		double HalfWidth = 0.0;
		double HalfLength = 0.0;

		bool GetDoesOverlap(const FFootprint& Other) const;
	};

	struct FFrog
	{
		FVector2D Location = FVector2D::ZeroVector;
		int32 LineIndex = INDEX_NONE;
		// Which rail of that line; minus one is the left one.
		double RailSide = 1.0;
		double RailYaw = 0.0;
		double Angle = 0.0;
	};

	const FShieldRailNetwork& M_Network;
	const FShieldRailJunction& M_Junction;
	// The arms of the junction, and after them those of the passing tracks that cross it.
	TArray<FShieldRailArm> M_Arms;
	TArray<double> M_SleeperZones;
	TArray<double> M_SmallestTrims;
	TArray<int32> M_MainArms;
	TArray<FLine> M_Lines;
	TArray<FFootprint> M_Footprints;
	TArray<FFrog> M_Frogs;

	TArray<int32> GetSortedRoutes() const;
	void MakeLines();
	void AddBendLine(const FShieldRailRoute& Route, int32 BendIndex);
	// The stretch under a distance along an arm, and the distance along that stretch.
	const FShieldRailStretch* FindStretchUnder(int32 ArmIndex, double ArmDistance, double& OutDistance) const;
	EShieldRailLook GetArmLook(int32 ArmIndex) const;
	bool GetIsCut(int32 ArmIndex, double ArmDistance) const;
	bool GetHasSleepers(int32 ArmIndex, double ArmDistance) const;

	void AddBendBed(const FLine& Line, TArray<FShieldRailPiece>& OutPieces) const;
	void AddBendRail(int32 LineIndex, double RailOffset, TArray<FShieldRailPiece>& OutPieces) const;
	/**
	 * @brief How far a rail of a bend runs on top of a rail that is there already, from one of the bend's ends. It is left
	 * out there, because two rails in one place flicker.
	 */
	double GetSharedRailLength(int32 LineIndex, double RailOffset, bool bFromStart) const;
	TArray<FSleeper> GetSleepers(const FLine& Line) const;
	void AddArmSleepers(const FLine& Line, const FShieldRailArmSpan& Span, TArray<FSleeper>& OutSleepers) const;
	void AddSleeperPiece(int32 LineIndex, const FSleeper& Sleeper, TArray<FShieldRailPiece>& OutPieces);
	FVector2D GetSleeperReach(int32 LineIndex, const FSleeper& Sleeper, EShieldRailLook& InOutLook) const;
	void AddFrogs(int32 FirstLine, int32 SecondLine, TArray<FShieldRailPiece>& OutPieces);
	void AddGuardRails(TArray<FShieldRailPiece>& OutPieces) const;
	void AddSwitchStand(int32 ArmIndex, TArray<FShieldRailPiece>& OutPieces) const;
	void AddSignal(int32 ArmIndex, TArray<FShieldRailPiece>& OutPieces) const;
};
