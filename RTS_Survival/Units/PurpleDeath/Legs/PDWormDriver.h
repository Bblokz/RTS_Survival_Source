// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDWormRig.h"

/** How a worm gets on over open ground. */
enum class EPDWormWay : uint8
{
	// In waves up and down through the ground.
	Humps,
	// On the ground in bends to both sides.
	Snake,
	// Turning like a corkscrew.
	Screw
};

/** The waves of one kind of worm, in cm. */
struct RTS_SURVIVAL_API FPDWormWaves
{
	// Height of the middle of the wave above the ground.
	double Level = 0.0;
	double Up = 0.0;
	double UpLength = 800.0;
	double Side = 0.0;
	double SideLength = 1000.0;
	// The same when it hides under the ground.
	double HiddenLevel = -200.0;
	double HiddenUp = 20.0;
	double TurnRadius = 500.0;

	/** Works them out so that no joint bends more than it can. */
	static FPDWormWaves Make(const FPDWormRig& Rig, EPDWormWay Way);
};

/** Leads one end of a worm after its unit: it steers like a vehicle and swings up and down on its way. */
class RTS_SURVIVAL_API FPDWormDriver
{
public:
	void Init(const FPDWormWaves& Waves) { M_Waves = Waves; }
	/**
	 * @param Place Where it starts; it starts at the lowest place of a wave.
	 * @param Direction Way that it goes, seen from above.
	 * @param bShows Whether the waves come out of the ground.
	 */
	void Restart(const FVector& Place, const FVector& Direction, bool bShows);
	/**
	 * @param Goal Where it wants to be.
	 * @param GoalVelocity How the goal moves.
	 * @param bShows Whether the waves shall come out of the ground.
	 * @param Seconds Time step.
	 */
	void Update(const FVector& Goal, const FVector& GoalVelocity, bool bShows, double Seconds);

	void SetSpeed(const double Speed) { M_Speed = Speed; }
	/** Goes straight on for this way. */
	void GoOn(double Way, bool bShows);

	/** @return Place of the end of the worm when the ground is this high here. */
	FVector GetPlace(double GroundHeight) const;
	/** @return Height above the ground at which it starts after Restart. */
	double GetStartHeight(bool bShows) const;
	FVector GetDirection() const { return FVector(FMath::Cos(M_Yaw), FMath::Sin(M_Yaw), 0.0); }
	double GetSpeed() const { return M_Speed; }
	/** @return Way made since the start, seen from above. */
	double GetWay() const { return M_Way; }

private:
	FPDWormWaves M_Waves;
	FVector M_Place = FVector::ZeroVector;
	double M_Yaw = 0.0;
	double M_Speed = 0.0;
	double M_Way = 0.0;
	// 1 when the waves come out of the ground.
	double M_Shown = 1.0;
};
