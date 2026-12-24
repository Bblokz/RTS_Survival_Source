// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltCurve.h"

#include "ForgeMeltTypes.generated.h"

/** The pieces of the melt channel kit, one mesh slot each. See Docs/Units/ForgeMeltKit.md. */
UENUM(BlueprintType)
enum class EForgeMeltPieceType : uint8
{
	Trough_400,
	TroughRaised_400,
	Melt_400,
	TroughJoint,
	TroughEnd,
	TroughCutEnd_A,
	TroughCutEnd_B,
	TroughDebris_A,
	TroughDebris_B,
	PierHead,
	PierShaft_400,
	PierFoot,
	PoolBase,
	PoolRim_15,
	PoolMouth,
	PoolMelt,
	PoolPier,
	GateFrame,
	GateLeaf,
	FoundryTap,
	MouldInlet,
	Lid_400,
	LidEnd,
	StairBase_280,
	StairBasin,
	StairBasinMelt,
	StairRam,
	StairPour,
	StairPipe_280,
	StairFoot,
	StairHead,
	StairPump,
	StairBaseBroken,
	StairBasinBroken,
	// Keep last: ForgeMeltKit::PieceTypeCount is made from it.
	StairPumpBroken
};

/** How a piece is shown. */
UENUM(BlueprintType)
enum class EForgeMeltLook : uint8
{
	Planned,
	Built,
	// Keep last: ForgeMeltKit::LookCount is made from it.
	Refused
};

/** Why a channel, or a part of it, cannot be laid. */
UENUM(BlueprintType)
enum class EForgeMeltRefusal : uint8
{
	None,
	TooShort,
	TooTight,
	// Steeper than a stair can climb.
	TooSteep,
	// Needs a stair where the line bends.
	StairOnBend,
	// Higher above the ground than piers reach.
	TooHigh,
	Blocked,
	CrossesChannel,
	// Has to start on the foundry's tap or on a channel.
	NotConnected,
	NoRoomForPool
};

UENUM(BlueprintType)
enum class EForgeMeltNodeKind : uint8
{
	// The foundry's tap: the root of the tree.
	Tap,
	Pool,
	// Ends over a casting bed.
	Mould,
	OpenEnd
};

UENUM(BlueprintType)
enum class EForgeMeltChannelKind : uint8
{
	Flow,
	Stair
};

/** The measurements of the kit; keep them equal to Docs/Units/ForgeMeltKit.md. All in centimetres. */
namespace ForgeMeltKit
{
	// The tap's bed stands this far over the ground, so that a stair can follow it on slopes up to about 6 percent. The tap's
	// body reaches 120 below its bed, so more would leave it floating.
	inline constexpr double TapLift = 100.0;

	constexpr int32 PieceTypeCount = static_cast<int32>(EForgeMeltPieceType::StairPumpBroken) + 1;
	constexpr int32 LookCount = static_cast<int32>(EForgeMeltLook::Refused) + 1;

	constexpr double TroughHalfWidth = 250.0;
	constexpr double FoundationHalfWidth = 270.0;
	constexpr double RimHeight = 60.0;
	constexpr double MeltHeight = 42.0;
	constexpr double RaisedUnderside = 70.0;
	constexpr double PieceLength = 400.0;
	constexpr double PierSpacing = 800.0;
	constexpr double PierHeadHeight = 130.0;
	constexpr double PierShaftLength = 400.0;
	constexpr double SmallestRadius = 1200.0;
	constexpr double PoolRadius = 360.0;
	constexpr double PoolInnerRadius = 300.0;
	constexpr double PoolRimDegrees = 15.0;
	constexpr double PoolMouthHalfDegrees = 36.0;
	constexpr double PoolBaseDepth = 120.0;
	constexpr double PoolPierLength = 400.0;
	constexpr double LidLength = 800.0;
	constexpr double LidTop = 74.0;
	constexpr double LidDeckHalfWidth = 260.0;
	constexpr double LidFootHalfWidth = 720.0;
	constexpr double LidEndLength = 50.0;
	constexpr double GateLift = 110.0;
	constexpr double StepSpacing = 280.0;
	constexpr double StairHalfWidth = 310.0;
	constexpr double StairBaseDepth = 400.0;
	constexpr double StairFootLength = 120.0;
	constexpr double StairHeadLength = 160.0;
	constexpr double SectionLength = 800.0;
}

/** Limits of the channel rules that are not measurements of a mesh. Starting values. */
namespace ForgeMeltRules
{
	// Ground trough up to this bed height over the ground; above it the raised trough on piers.
	constexpr double LargestGroundGap = 60.0;
	constexpr double LargestPierHeight = 1200.0;
	// Bed height over the ground from which vehicles pass below.
	constexpr double UnderpassBedHeight = 520.0;
	constexpr double SmallestStepRise = 15.0;
	constexpr double LargestStepRise = 120.0;
	constexpr int32 SmallestStepCount = 2;
	// Shortest flow channel between two pool centres.
	constexpr double ShortestFlowChannel = 1000.0;
	// Two arms of a pool are at least this far apart.
	constexpr double SmallestArmDegrees = 72.0;
	constexpr double SamePointTolerance = 20.0;
	// A lid only lies on a channel whose bed is no higher over the ground than this.
	constexpr double LargestLidGap = 30.0;
	// A detour longer than this around a new channel asks for a lid.
	constexpr double LargestDetour = 6000.0;
}

/** @brief A line that vehicles follow; ground channels that cross it get a lid there. */
struct FForgeMeltRoad
{
	TArray<FVector2D> Points;
};

/**
 * @brief The ground the channels are planned on. The caller collects it; the planning itself never touches the world.
 * Every function has to give the same answer for the same point.
 */
struct FForgeMeltTerrain
{
	// Flat at zero when it is not set.
	TFunction<double(const FVector2D&)> GroundHeight;
	// Whether a heavy tank can stand there without the channels; everywhere when it is not set.
	TFunction<bool(const FVector2D&)> GetIsPassable;
	TArray<FForgeMeltObstacle> BlockedAreas;
	TArray<FForgeMeltRoad> Roads;

	double GetGroundHeight(const FVector2D& Point) const { return GroundHeight ? GroundHeight(Point) : 0.0; }
	bool GetIsOpen(const FVector2D& Point) const { return not GetIsPassable || GetIsPassable(Point); }
};

/** @brief Bed level and ground at one distance along a channel. Linear between two knots. */
struct FForgeMeltKnot
{
	double Distance = 0.0;
	double Bed = 0.0;
	double Ground = 0.0;
};

/** @brief A part of a planned line that cannot be laid, measured along the line as drawn. */
struct FForgeMeltFailure
{
	EForgeMeltRefusal Reason = EForgeMeltRefusal::None;
	double StartDistance = 0.0;
	double EndDistance = 0.0;
};

/** @brief What a planned line is made of, for its price and for the panel beside the mouse. */
struct FForgeMeltAmounts
{
	double GroundLength = 0.0;
	double RaisedLength = 0.0;
	int32 StepCount = 0;
	int32 StairCount = 0;
	int32 LidCount = 0;
	int32 NewPoolCount = 0;
};
