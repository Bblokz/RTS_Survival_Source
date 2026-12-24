// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltLayout.h"

/**
 * How a step of the stair moves, and where its moving parts are. Everything about the movement is here, so that it can be
 * corrected in one place. In every half cycle one half of the steps lifts, pours and sinks while the other half is filled.
 */
namespace ForgeMeltStairMotion
{
	constexpr double CycleSeconds = 6.0;
	constexpr double HalfCycleSeconds = CycleSeconds * 0.5;

	// A basin lifts by the rise of a step and this much more, level.
	constexpr double ExtraLift = 90.0;
	constexpr double PourDegrees = 30.0;

	// Moments in the half cycle in which a step moves.
	constexpr double LiftEnd = 0.9;
	constexpr double TipEnd = 1.35;
	constexpr double PourStart = 1.1;
	constexpr double PourEnd = 2.0;
	constexpr double TipBackEnd = 2.35;
	constexpr double SinkEnd = 2.95;

	// A stair starts this long before its first basin lifts: metal runs up the foot and fills that basin first.
	constexpr double StartSeconds = -2.4;

	// These places were checked with the meshes in _AssetSource/ForgeMelt/check/part3_pose.py. The first step lies on the level
	// of the foot pool, not one rise higher, because the foot could not fill its basin otherwise.
	constexpr double HingeAhead = 125.0;
	// Of a basin at rest, over the level of its step.
	constexpr double HingeHeight = 40.0;
	// The metal sinks this far in a basin that runs empty, measured in the basin.
	constexpr double BasinMetalDrop = 14.0;
	// The rods of the rams start here, from the level of their step.
	constexpr double RamStartHeight = -60.0;
	constexpr double RamMeshLength = 100.0;

	// Scale of the falling metal: length along the stair and height.
	constexpr double PourLengthScale = 1.35;
	constexpr double PourHeightScale = 1.18;
	constexpr double HeadPourHeightScale = 1.04;
	constexpr double FootPourLengthScale = 1.4;
	constexpr double FootPourHeightScale = 0.29;
	// Where metal falls from the foot into the first basin, from the start of the foot and its bed.
	constexpr double FootLipAhead = 118.0;
	constexpr double FootLipHeight = 42.0;
	// The foot pours like a step below the first one would.
	constexpr int32 FootStepIndex = -1;
}

/** Shared by the layout of channels, pools and stairs. */
namespace ForgeMeltLayoutParts
{
	/** @brief A place on a channel: bed level, direction downstream and rise per centimetre. */
	struct FForgeMeltFrame
	{
		FVector Location = FVector::ZeroVector;
		double Yaw = 0.0;
		double Slope = 0.0;
	};

	/** @brief What a channel starts or ends on. */
	struct FForgeMeltLineEnd
	{
		// Centre of the pool, or the point where the channel ends; Z is the bed level there.
		FVector Location = FVector::ZeroVector;
		bool bIsPool = false;
		// An open end keeps the slope of its channel; everything else is level.
		bool bIsOpen = false;
	};

	/**
	 * @brief The part of a channel that is made of strips: from pool edge to pool edge. It joins level pools without a kink,
	 * also when the channel bends or falls right at the pool. Keeps pointers, so use it only while its channel lives.
	 */
	struct FForgeMeltLine
	{
		FForgeMeltLine(
			const FForgeMeltCurve& InCurve, const TArray<FForgeMeltKnot>& InKnots, const FForgeMeltLineEnd& InStartEnd,
			const FForgeMeltLineEnd& InEndEnd);

		double Start = 0.0;
		double End = 0.0;

		bool GetHasRoom() const;
		double GetBed(double Distance) const;
		double GetGround(double Distance) const;
		double GetGroundSlope(double Distance) const;
		FForgeMeltFrame GetFrame(double Distance) const;
		bool GetHasOpenEnd() const { return M_EndEnd.bIsOpen; }

	private:
		const FForgeMeltCurve* M_Curve;
		const TArray<FForgeMeltKnot>* M_Knots;
		FForgeMeltLineEnd M_StartEnd;
		FForgeMeltLineEnd M_EndEnd;

		double GetSlope(double Distance) const;
	};

	/** @brief Everything the pieces of one channel have in common. */
	struct FForgeMeltLayoutContext
	{
		int32 ChannelId = INDEX_NONE;
		// Only built channels have metal.
		bool bHasMelt = false;
		// The look of the pieces between two distances.
		TFunction<EForgeMeltLook(double From, double To)> GetLook;
	};

	/** @brief A channel at a pool. */
	struct FForgeMeltArm
	{
		// Away from the pool, in radians.
		double Yaw = 0.0;
		EForgeMeltLook Look = EForgeMeltLook::Built;
		bool bHasMelt = false;
		bool bRunsIntoPool = false;
		int32 ChannelId = INDEX_NONE;
		double ChannelLength = 0.0;
	};

	struct FForgeMeltPool
	{
		FVector Location = FVector::ZeroVector;
		double Ground = 0.0;
		EForgeMeltLook Look = EForgeMeltLook::Built;
		int32 NodeId = INDEX_NONE;
		TArray<FForgeMeltArm> Arms;
	};

	struct FForgeMeltStair
	{
		// Centre of the foot pool at its bed level.
		FVector Foot = FVector::ZeroVector;
		double Yaw = 0.0;
		// Only for a refused stair, which can lie on a bend; the pieces then follow it. It has to outlive this.
		const FForgeMeltCurve* Bend = nullptr;
		double StepRise = 0.0;
		int32 StepCount = 0;
		TArray<int32> BrokenSteps;
		bool bIsPumpBroken = false;
		// 1 has the pump and pipes on +Y, -1 on -Y.
		double PumpSide = 1.0;
		// Ground beside the middle of the stair.
		double PumpGround = 0.0;
	};

	/** @return Yaw from a pool's centre to where a channel reaches its edge. */
	double GetArmYaw(const FForgeMeltCurve& Curve, const FVector& PoolLocation, bool bIsAtStart);

	/** @return Distances from From to To that divide it into equal pieces of about one piece length. */
	TArray<double> GetEvenMarks(double From, double To);
	/** @brief Makes the destroyed parts of a line ready to use: within it, joined, and without slivers of trough between them. */
	TArray<FVector2D> GetCuts(const FVector2D& Range, const TArray<FVector2D>& BrokenRanges);
	/** @return What is left of a range between the cuts. */
	TArray<FVector2D> GetStretches(const FVector2D& Range, const TArray<FVector2D>& Cuts);

	FForgeMeltPiece MakeDetail(
		EForgeMeltPieceType Type, EForgeMeltLook Look, const FForgeMeltFrame& Frame, bool bFacesBack = false);
	/** @return A 400 piece between two distances: stretched when that part is straight and even, otherwise bent. */
	FForgeMeltPiece MakeStrip(
		EForgeMeltPieceType Type, EForgeMeltLook Look, const FForgeMeltLine& Line, double From, double To);

	void AddTroughs(
		const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces);
	void AddPiers(
		const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces);
	void AddCuts(
		const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces);
	void AddLids(
		const FForgeMeltLine& Line, const TArray<double>& Centres, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces);
	void AddGate(
		const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces);
	void AddPool(const FForgeMeltPool& Pool, TArray<FForgeMeltPiece>& OutPieces);
	void AddStair(const FForgeMeltStair& Stair, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces);

	/** @return Distance of the middle of a stair from its foot pool; the pump stands beside it. */
	double GetStairMiddle(int32 StepCount);
	FVector2D GetPumpPoint(const FVector2D& Foot, double Yaw, int32 StepCount, double PumpSide);

	// Heat falls by this much per centimetre at a front: 5 over a whole piece, as the melt material wants it.
	constexpr double FrontSlope = 5.0 / ForgeMeltKit::PieceLength;
	// From the front, where heat is a half, to where metal is all hot on one side and set hard on the other.
	constexpr double FrontReach = 0.5 / FrontSlope;
	/**
	 * @brief Gives the two numbers of the melt material for a stretch of metal; near the front they lie outside 0 to 1 on purpose.
	 * @param Front Where the front is along the channel.
	 * @param Heat Of the metal behind the front, 0 to 1.
	 * @return X is heat at the start of the stretch, Y at its end.
	 */
	FVector2D GetMeltHeats(double FlowStart, double FlowEnd, double Front, double Heat);

	/** @return The same place, but too small to see. Not zero, which gives instances without a valid normal. */
	FTransform GetHidden(const FTransform& Transform);
}
