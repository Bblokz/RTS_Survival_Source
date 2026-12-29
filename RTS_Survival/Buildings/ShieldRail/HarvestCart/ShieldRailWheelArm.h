// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The sizes of the bucket wheel cart, in the axes of the car: +X along the track, on the ground. They are those of
 * _AssetSource/ShieldRailHarvestCart/parts.py; change both.
 */
namespace ShieldRailWheelLayout
{
	// The house turns about this place, which is on the middle of the track.
	constexpr double PivotAlong = -20.0;
	// Of the boom, in the axes of the house.
	inline const FVector Hinge(30.0, -55.0, 300.0);
	// From the hinge to the hub of the wheel, with the boom slid in.
	constexpr double ShortBoom = 310.0;
	constexpr double LongestSlide = 400.0;
	// The wheel hangs beside the boom.
	constexpr double HubAcross = 98.0;
	constexpr double WheelRadius = 183.0;
	constexpr int32 BucketCount = 10;
	// Of the hub.
	constexpr double StowedHubHeight = 326.0;
	constexpr double LiftedHubHeight = 420.0;
	constexpr double DiggingHubHeight = 200.0;
	// Nearer to the track the wheel would hit the car or its jacks.
	constexpr double SmallestHubReach = 440.0;
	constexpr double SmallestYaw = 35.0;
	constexpr double LargestYaw = 125.0;
	constexpr double JackAlong = 140.0;
	constexpr double JackReach = 130.0;
	constexpr double JackDrop = 44.0;
	constexpr double BeltHeight = 48.0;
	constexpr double BeltStart = -30.0;
	inline const FVector HopperFloor(-332.5, 0.0, 152.0);
	inline const FVector MastTop(-34.0, -55.0, 511.0);
	// On the end of the first section of the boom.
	inline const FVector StayLug(284.0, 40.0, 58.0);
	inline const FVector TurretSeat(-75.0, 55.0, 392.0);
}

/** @brief How the machine on a bucket wheel cart stands. */
struct FShieldRailWheelPose
{
	// Of the house; zero lies along the car.
	double Yaw = 0.0;
	double Slide = 0.0;
	double HubHeight = ShieldRailWheelLayout::StowedHubHeight;
	// From in to on the ground.
	double Jacks = 0.0;
	// Of the wheel, in degrees; it goes on for ever.
	double Turn = 0.0;

	/** @return Up is positive. */
	double GetBoomPitch() const;
	/** @return The middle of the wheel, in the axes of the car. */
	FVector GetHub() const;
};

enum class EShieldRailWheelStep : uint8
{
	// Along the car, inside the outline that fits into the hall.
	Stowed,
	JacksOut,
	Lift,
	// Turns to the ore and slides out.
	Reach,
	Lower,
	Dig,
	Raise,
	Return,
	Lay,
	JacksIn
};

/**
 * @brief Moves the machine of a bucket wheel cart: jacks out, wheel up, round to the ore, down, and the same way back. It knows
 * nothing of the game, so that tests can run it.
 */
class FShieldRailWheelArm
{
public:
	/** Digs at a place in the axes of the car. Ignored when it is out of reach. */
	void DigAt(const FVector2D& Target);
	/** Brings the machine home. */
	void Stow();
	void Tick(double Seconds);

	const FShieldRailWheelPose& GetPose() const { return M_Pose; }
	EShieldRailWheelStep GetStep() const { return M_Step; }
	bool GetIsStowed() const { return M_Step == EShieldRailWheelStep::Stowed; }
	/** @return Whether the wheel turns in the ore. */
	bool GetIsDigging() const { return M_Step == EShieldRailWheelStep::Dig && not M_Next.IsSet(); }

	/**
	 * @brief Finds how the machine has to stand to dig somewhere.
	 * @param Target In the axes of the car.
	 * @return Unset for a place that the wheel cannot get to.
	 */
	static TOptional<FShieldRailWheelPose> FindPose(const FVector2D& Target);
	/** @return How far from the middle of the car ore may lie. */
	static double GetLargestReach();

private:
	FShieldRailWheelPose M_Pose;
	EShieldRailWheelStep M_Step = EShieldRailWheelStep::Stowed;
	// What it digs at now, and where it goes next.
	TOptional<FVector2D> M_Target;
	TOptional<FShieldRailWheelPose> M_Aim;
	TOptional<FShieldRailWheelPose> M_Next;
	double M_WheelSpeed = 0.0;
	double M_DigSeconds = 0.0;

	void TurnWheel(double Seconds);
	/** @return Whether it is there. */
	static bool Approach(double& Value, double Goal, double Speed, double Seconds);
	void TickDig(double Seconds);
};

/** @brief A radixite field that a cart may dig at. */
struct FShieldRailOre
{
	FVector Location = FVector::ZeroVector;
	int32 Amount = 0;
};

namespace ShieldRailWheelRules
{
	/** @return Which ore a cart that stands somewhere digs at: the nearest within its reach; INDEX_NONE without one. */
	int32 FindOre(const FTransform& Car, const TArray<FShieldRailOre>& Ore);
	/** @return How much a cart can dig without moving. */
	int32 GetAmountInReach(const FTransform& Car, const TArray<FShieldRailOre>& Ore);
	/**
	 * @brief Finds where a cart has the most to do.
	 * @param Places Where a cart may stand.
	 * @param Enough More than this at one place does not make it better; then the way there counts.
	 * @return INDEX_NONE when no place has ore in reach.
	 */
	int32 FindBestPlace(const TArray<FTransform>& Places, const TArray<FShieldRailOre>& Ore, int32 Enough, const FVector& From);
	/** Takes whole pieces of ore out of what is due, and leaves the rest for the next time. */
	int32 TakeWholePart(double& Debt);
}
