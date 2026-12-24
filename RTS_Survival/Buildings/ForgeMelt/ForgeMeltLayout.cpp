// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltLayout.h"

#include "ForgeMeltLayoutParts.h"
#include "ForgeMeltRoute.h"
#include "Hash/CityHash.h"

namespace ForgeMeltLayoutPrivate
{
	using namespace ForgeMeltLayoutParts;

	// Half the length of the pump house, half a trough's foundation and room to walk between them.
	constexpr double PumpRoom = 560.0;

	EForgeMeltLook GetBuiltLook(const bool bIsBuilt)
	{
		return bIsBuilt ? EForgeMeltLook::Built : EForgeMeltLook::Planned;
	}

	/** @return Whether channels meet a node at the edge of a pool. A stair always has a pool at both ends. */
	bool GetHasPool(const FForgeMeltNetwork& Network, const FForgeMeltNode& Node)
	{
		return Node.Kind == EForgeMeltNodeKind::Pool ||
			Network.GetChannels().ContainsByPredicate([&Node](const FForgeMeltChannel& Channel)
			{
				return Channel.Kind == EForgeMeltChannelKind::Stair &&
					(Channel.StartNodeId == Node.Id || Channel.EndNodeId == Node.Id);
			});
	}

	FForgeMeltLineEnd GetLineEnd(const FForgeMeltNetwork& Network, const FForgeMeltNode& Node)
	{
		const bool bHasPool = GetHasPool(Network, Node);
		return {Node.Location, bHasPool, not bHasPool && Node.Kind == EForgeMeltNodeKind::OpenEnd};
	}

	FForgeMeltArm GetArm(const FForgeMeltChannel& Channel, const FForgeMeltNode& Node)
	{
		const bool bStartsHere = Channel.StartNodeId == Node.Id;
		FForgeMeltArm Arm;
		Arm.Yaw = GetArmYaw(Channel.Curve, Node.Location, bStartsHere);
		Arm.Look = GetBuiltLook(Channel.bIsBuilt);
		Arm.bHasMelt = Channel.bIsBuilt;
		Arm.bRunsIntoPool = not bStartsHere;
		Arm.ChannelId = Channel.Id;
		Arm.ChannelLength = Channel.GetLength();
		return Arm;
	}

	void AddNode(const FForgeMeltNetwork& Network, const FForgeMeltNode& Node, TArray<FForgeMeltPiece>& OutPieces)
	{
		if (Node.Kind == EForgeMeltNodeKind::Tap)
		{
			FForgeMeltPiece Tap = MakeDetail(
				EForgeMeltPieceType::FoundryTap, GetBuiltLook(Node.bIsBuilt), {Node.Location, Node.Yaw, 0.0});
			Tap.NodeId = Node.Id;
			// There is metal in its spout; the mesh only changes its heat.
			Tap.Motion = Node.bIsBuilt ? EForgeMeltMotion::PoolMelt : EForgeMeltMotion::None;
			OutPieces.Add(Tap);
		}
		if (not GetHasPool(Network, Node))
		{
			return;
		}
		FForgeMeltPool Pool;
		Pool.Location = Node.Location;
		Pool.Ground = Node.Ground;
		Pool.Look = GetBuiltLook(Node.bIsBuilt);
		Pool.NodeId = Node.Id;
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			if (Channel.StartNodeId == Node.Id || Channel.EndNodeId == Node.Id)
			{
				Pool.Arms.Add(GetArm(Channel, Node));
			}
		}
		AddPool(Pool, OutPieces);
	}

	/** Closes a channel that does not end in a pool. */
	void AddChannelEnd(
		const FForgeMeltNode& EndNode, const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces)
	{
		const bool bIsCutOff = not Cuts.IsEmpty() && Cuts.Last().Y >= Line.End - 1.0;
		const bool bIsMould = EndNode.Kind == EForgeMeltNodeKind::Mould;
		if (bIsCutOff && not bIsMould)
		{
			return;
		}
		const EForgeMeltPieceType Type = bIsMould ? EForgeMeltPieceType::MouldInlet : EForgeMeltPieceType::TroughEnd;
		FForgeMeltPiece Piece = MakeDetail(Type, Context.GetLook(Line.End, Line.End), Line.GetFrame(Line.End));
		Piece.ChannelId = Context.ChannelId;
		Piece.NodeId = EndNode.Id;
		Piece.Motion = bIsMould && Context.bHasMelt ? EForgeMeltMotion::PoolMelt : EForgeMeltMotion::None;
		Piece.FlowStart = Line.End;
		Piece.FlowEnd = Line.End;
		OutPieces.Add(Piece);
	}

	void AddFlowChannel(
		const FForgeMeltNetwork& Network, const FForgeMeltChannel& Channel, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces)
	{
		const FForgeMeltNode* StartNode = Network.FindNode(Channel.StartNodeId);
		const FForgeMeltNode* EndNode = Network.FindNode(Channel.EndNodeId);
		if (StartNode == nullptr || EndNode == nullptr)
		{
			return;
		}
		const FForgeMeltLineEnd StartEnd = GetLineEnd(Network, *StartNode);
		const FForgeMeltLineEnd EndEnd = GetLineEnd(Network, *EndNode);
		const FForgeMeltLine Line(Channel.Curve, Channel.Knots, StartEnd, EndEnd);
		if (not Line.GetHasRoom())
		{
			return;
		}
		TArray<FVector2D> BrokenRanges;
		for (const int32 PartIndex : Channel.BrokenParts)
		{
			BrokenRanges.Add(Channel.GetPartRange(PartIndex));
		}
		const TArray<FVector2D> Cuts = GetCuts(FVector2D(Line.Start, Line.End), BrokenRanges);
		AddTroughs(Line, Cuts, Context, OutPieces);
		AddPiers(Line, Cuts, Context, OutPieces);
		AddCuts(Line, Cuts, Context, OutPieces);
		AddLids(Line, Channel.LidCentres, Cuts, Context, OutPieces);
		if (StartEnd.bIsPool)
		{
			// A gate comes with its pool, which can still be planned while the channel is not.
			FForgeMeltLayoutContext GateContext = Context;
			if (not StartNode->bIsBuilt)
			{
				GateContext.GetLook = [](double, double) { return EForgeMeltLook::Planned; };
			}
			AddGate(Line, Cuts, GateContext, OutPieces);
		}
		if (not EndEnd.bIsPool)
		{
			AddChannelEnd(*EndNode, Line, Cuts, Context, OutPieces);
		}
	}

	/** @return Distance from a point to the nearest channel other than one. */
	double GetGapToOthers(const FForgeMeltNetwork& Network, const int32 ChannelId, const FVector2D& Point)
	{
		double Gap = TNumericLimits<double>::Max();
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			if (Channel.Id != ChannelId)
			{
				Gap = FMath::Min(Gap, Channel.Curve.GetGapTo(Point));
			}
		}
		return Gap;
	}

	/** @return 1 for +Y, which is taken unless a channel is in the way there and -Y has more room. */
	double GetPumpSide(const FForgeMeltNetwork& Network, const FForgeMeltChannel& Channel, const FForgeMeltStair& Stair)
	{
		const FVector2D Foot(Stair.Foot);
		const double RightGap = GetGapToOthers(
			Network, Channel.Id, GetPumpPoint(Foot, Stair.Yaw, Stair.StepCount, 1.0));
		if (RightGap >= PumpRoom)
		{
			return 1.0;
		}
		const double LeftGap = GetGapToOthers(
			Network, Channel.Id, GetPumpPoint(Foot, Stair.Yaw, Stair.StepCount, -1.0));
		return LeftGap > RightGap ? -1.0 : 1.0;
	}

	void AddStairChannel(
		const FForgeMeltNetwork& Network, const FForgeMeltChannel& Channel, const FForgeMeltLayoutContext& Context,
		TArray<FForgeMeltPiece>& OutPieces)
	{
		const FForgeMeltNode* StartNode = Network.FindNode(Channel.StartNodeId);
		const FForgeMeltNode* EndNode = Network.FindNode(Channel.EndNodeId);
		if (StartNode == nullptr || EndNode == nullptr || Channel.StepCount <= 0)
		{
			return;
		}
		FForgeMeltStair Stair;
		Stair.Foot = StartNode->Location;
		Stair.Yaw = Channel.Curve.GetYawAt(0.0);
		Stair.StepCount = Channel.StepCount;
		Stair.StepRise = (EndNode->Location.Z - StartNode->Location.Z) / Channel.StepCount;
		Stair.BrokenSteps = Channel.BrokenParts;
		Stair.bIsPumpBroken = Channel.bIsPumpBroken;
		Stair.PumpSide = GetPumpSide(Network, Channel, Stair);
		Stair.PumpGround = ForgeMeltRoute::GetGround(Channel.Knots, GetStairMiddle(Channel.StepCount));
		AddStair(Stair, Context, OutPieces);
	}

	void AddChannel(
		const FForgeMeltNetwork& Network, const FForgeMeltChannel& Channel, TArray<FForgeMeltPiece>& OutPieces)
	{
		FForgeMeltLayoutContext Context;
		Context.ChannelId = Channel.Id;
		Context.bHasMelt = Channel.bIsBuilt;
		Context.GetLook = [Look = GetBuiltLook(Channel.bIsBuilt)](double, double) { return Look; };
		if (Channel.Kind == EForgeMeltChannelKind::Stair)
		{
			AddStairChannel(Network, Channel, Context, OutPieces);
			return;
		}
		AddFlowChannel(Network, Channel, Context, OutPieces);
	}

	/** @brief Tells which parts of a refused line are to blame. */
	struct FRefusedLine
	{
		const TArray<FForgeMeltFailure>& Failures;

		/** @return The look of a part of the line; everything is refused when nothing in particular is to blame. */
		EForgeMeltLook GetLook(const double From, const double To) const
		{
			// A failure can be a single point.
			constexpr double Reach = 1.0;
			const bool bIsToBlame = Failures.IsEmpty() ||
				Failures.ContainsByPredicate([From, To](const FForgeMeltFailure& Failure)
				{
					return Failure.StartDistance - Reach < To && Failure.EndDistance + Reach > From;
				});
			return bIsToBlame ? EForgeMeltLook::Refused : EForgeMeltLook::Planned;
		}

		FForgeMeltLayoutContext MakeContext(const FForgeMeltRoutePart& Part) const
		{
			const double Length = FMath::Max(Part.Curve.GetLength(), 1.0);
			const double Scale = (Part.LineEnd - Part.LineStart) / Length;
			FForgeMeltLayoutContext Context;
			Context.GetLook = [Line = *this, LineStart = Part.LineStart, Scale](const double From, const double To)
			{
				return Line.GetLook(LineStart + From * Scale, LineStart + To * Scale);
			};
			return Context;
		}
	};

	FForgeMeltLineEnd GetPartEnd(const FForgeMeltRoutePart& Part, const bool bIsStart, const bool bIsPool)
	{
		const FForgeMeltKnot& Knot = bIsStart ? Part.Knots[0] : Part.Knots.Last();
		const FVector2D Point = Part.Curve.GetPoint(bIsStart ? 0.0 : Part.Curve.GetLength());
		return {FVector(Point, Knot.Bed), bIsPool, not bIsPool};
	}

	void AddRefusedPart(
		const FForgeMeltRoutePart& Part, const FRefusedLine& Line, const bool bStartsInPool, const bool bEndsInPool,
		TArray<FForgeMeltPiece>& OutPieces)
	{
		const FForgeMeltLayoutContext Context = Line.MakeContext(Part);
		if (Part.Kind == EForgeMeltChannelKind::Stair && Part.StepCount > 0)
		{
			FForgeMeltStair Stair;
			Stair.Foot = GetPartEnd(Part, true, true).Location;
			Stair.Yaw = Part.Curve.GetYawAt(0.0);
			Stair.Bend = &Part.Curve;
			Stair.StepCount = Part.StepCount;
			Stair.StepRise = (Part.Knots.Last().Bed - Part.Knots[0].Bed) / Part.StepCount;
			Stair.PumpGround = ForgeMeltRoute::GetGround(Part.Knots, GetStairMiddle(Part.StepCount));
			AddStair(Stair, Context, OutPieces);
			return;
		}
		const FForgeMeltLine Strips(
			Part.Curve, Part.Knots, GetPartEnd(Part, true, bStartsInPool), GetPartEnd(Part, false, bEndsInPool));
		if (not Strips.GetHasRoom())
		{
			return;
		}
		AddTroughs(Strips, {}, Context, OutPieces);
		AddPiers(Strips, {}, Context, OutPieces);
	}

	/** Adds the pool between two parts of a refused line; one of them is null at an end of the line. */
	void AddRefusedPool(
		const FForgeMeltRoutePart* Before, const FForgeMeltRoutePart* After, const FRefusedLine& Line,
		TArray<FForgeMeltPiece>& OutPieces)
	{
		const FForgeMeltRoutePart& Known = After != nullptr ? *After : *Before;
		const double LineDistance = After != nullptr ? After->LineStart : Before->LineEnd;
		FForgeMeltPool Pool;
		Pool.Location = GetPartEnd(Known, After != nullptr, true).Location;
		Pool.Ground = After != nullptr ? After->Knots[0].Ground : Before->Knots.Last().Ground;
		Pool.Look = Line.GetLook(LineDistance, LineDistance);
		const auto AddArm = [&Pool](const FForgeMeltRoutePart& Part, const bool bIsAtStart)
		{
			FForgeMeltArm Arm;
			Arm.Look = Pool.Look;
			Arm.Yaw = GetArmYaw(Part.Curve, Pool.Location, bIsAtStart);
			Pool.Arms.Add(Arm);
		};
		if (Before != nullptr)
		{
			AddArm(*Before, false);
		}
		if (After != nullptr)
		{
			AddArm(*After, true);
		}
		AddPool(Pool, OutPieces);
	}

	/** @return The parts that can be shown; the whole line as one part when no route was made. */
	TArray<FForgeMeltRoutePart> GetShowableParts(const FForgeMeltPlan& Plan)
	{
		TArray<FForgeMeltRoutePart> Parts = Plan.Route.Parts.FilterByPredicate([](const FForgeMeltRoutePart& Part)
		{
			return not Part.Knots.IsEmpty() && not Part.Curve.Segments.IsEmpty();
		});
		if (not Parts.IsEmpty() || Plan.Curve.Segments.IsEmpty())
		{
			return Parts;
		}
		const double Length = Plan.Curve.GetLength();
		FForgeMeltRoutePart Whole;
		Whole.LineEnd = Length;
		Whole.Curve = Plan.Curve;
		// The plan has no ground without a route, so this uses what the curve knows.
		for (const double Distance : {0.0, Length})
		{
			Whole.Knots.Add({Distance, Plan.Curve.GetHeight(Distance), Plan.Curve.GetGround(Distance)});
		}
		Parts.Add(Whole);
		return Parts;
	}

	/** @return How much of a basin's metal has left it, at a moment in the half cycle in which it moves. */
	double GetPouredShare(const double Seconds)
	{
		using namespace ForgeMeltStairMotion;
		return FMath::Clamp((Seconds - PourStart) / (PourEnd - PourStart), 0.0, 1.0);
	}
}

uint64 FForgeMeltPiece::GetKey() const
{
	// Round numbers are common, so the rounding edge is put where they are not.
	constexpr double RoundingShift = 0.0137;
	constexpr double UnitsPerCentimetre = 10.0;
	constexpr double UnitsPerScale = 1000.0;
	TArray<int64, TInlineAllocator<16>> Values;
	const auto AddVector = [&Values](const FVector& Vector, const double Units)
	{
		for (const double Value : {Vector.X, Vector.Y, Vector.Z})
		{
			Values.Add(FMath::FloorToInt64((Value + RoundingShift) * Units));
		}
	};
	Values.Add(static_cast<int64>(Type));
	Values.Add(static_cast<int64>(Look));
	if (bIsBent)
	{
		AddVector(Start, UnitsPerCentimetre);
		AddVector(StartTangent, UnitsPerCentimetre);
		AddVector(End, UnitsPerCentimetre);
		AddVector(EndTangent, UnitsPerCentimetre);
	}
	else
	{
		AddVector(Transform.GetLocation(), UnitsPerCentimetre);
		AddVector(Transform.GetUnitAxis(EAxis::X), UnitsPerScale);
		AddVector(Transform.GetScale3D(), UnitsPerScale);
	}
	return CityHash64(
		reinterpret_cast<const char*>(Values.GetData()), static_cast<uint32>(Values.Num() * sizeof(int64)));
}

TArray<FForgeMeltPiece> ForgeMeltLayout::MakeLayout(const FForgeMeltNetwork& Network)
{
	TArray<FForgeMeltPiece> Pieces;
	for (const FForgeMeltNode& Node : Network.GetNodes())
	{
		ForgeMeltLayoutPrivate::AddNode(Network, Node, Pieces);
	}
	for (const FForgeMeltChannel& Channel : Network.GetChannels())
	{
		ForgeMeltLayoutPrivate::AddChannel(Network, Channel, Pieces);
	}
	return Pieces;
}

TArray<FForgeMeltPiece> ForgeMeltLayout::MakeRefusedLayout(const FForgeMeltPlan& Plan)
{
	using namespace ForgeMeltLayoutPrivate;
	TArray<FForgeMeltPiece> Pieces;
	const TArray<FForgeMeltRoutePart> Parts = GetShowableParts(Plan);
	const FRefusedLine Line{Plan.Route.Failures};
	for (int32 PartIndex = 0; PartIndex < Parts.Num(); ++PartIndex)
	{
		const FForgeMeltRoutePart& Part = Parts[PartIndex];
		const bool bIsStair = Part.Kind == EForgeMeltChannelKind::Stair;
		const bool bIsFirst = PartIndex == 0;
		const bool bIsLast = PartIndex == Parts.Num() - 1;
		AddRefusedPart(Part, Line, bIsStair || not bIsFirst, bIsStair || not bIsLast, Pieces);
		if (bIsStair || not bIsFirst)
		{
			AddRefusedPool(bIsFirst ? nullptr : &Parts[PartIndex - 1], &Part, Line, Pieces);
		}
		if (bIsLast && bIsStair)
		{
			AddRefusedPool(&Part, nullptr, Line, Pieces);
		}
	}
	return Pieces;
}

FForgeMeltStepPose ForgeMeltLayout::GetStepPose(const int32 StepIndex, const double StepRise, const double Seconds)
{
	using namespace ForgeMeltStairMotion;
	using namespace ForgeMeltLayoutPrivate;
	FForgeMeltStepPose Pose;
	// Every step starts half a cycle after the one below it, so the metal climbs one step in every half cycle.
	const double StepSeconds = Seconds - StepIndex * HalfCycleSeconds;
	if (StepSeconds < 0.0)
	{
		// Waits for its first metal: the step below may be pouring it in now.
		Pose.Fill = GetPouredShare(StepSeconds + HalfCycleSeconds);
		return Pose;
	}
	const double CycleTime = FMath::Fmod(StepSeconds, CycleSeconds);
	if (CycleTime >= HalfCycleSeconds)
	{
		Pose.Fill = GetPouredShare(CycleTime - HalfCycleSeconds);
		return Pose;
	}
	Pose.Fill = 1.0 - GetPouredShare(CycleTime);
	Pose.bIsPouring = CycleTime > PourStart && CycleTime < PourEnd;
	if (StepIndex == FootStepIndex)
	{
		return Pose;
	}
	Pose.Lift = (StepRise + ExtraLift) *
		(FMath::SmoothStep(0.0, LiftEnd, CycleTime) - FMath::SmoothStep(TipBackEnd, SinkEnd, CycleTime));
	Pose.TiltDegrees = PourDegrees *
		(FMath::SmoothStep(LiftEnd, TipEnd, CycleTime) - FMath::SmoothStep(PourEnd, TipBackEnd, CycleTime));
	return Pose;
}

FTransform ForgeMeltLayout::GetPosedTransform(const FForgeMeltPiece& Piece, const FForgeMeltStepPose& Pose)
{
	using namespace ForgeMeltStairMotion;
	constexpr double SmallestFill = 0.02;
	FTransform Lifted = Piece.Transform;
	Lifted.AddToTranslation(FVector(0.0, 0.0, Pose.Lift));
	// Nose down: the lip is ahead of the basin, so its back goes up.
	const FTransform Tilt(FRotator(-Pose.TiltDegrees, 0.0, 0.0));
	switch (Piece.Motion)
	{
	case EForgeMeltMotion::Basin:
		return Tilt * Lifted;
	case EForgeMeltMotion::BasinMelt:
		return Pose.Fill < SmallestFill
			       ? ForgeMeltLayoutParts::GetHidden(Lifted)
			       : FTransform(FVector(0.0, 0.0, (Pose.Fill - 1.0) * BasinMetalDrop)) * Tilt * Lifted;
	case EForgeMeltMotion::Ram:
		// It stands on its step and only gets longer.
		Lifted = Piece.Transform;
		Lifted.SetScale3D(FVector(1.0, 1.0, (HingeHeight - RamStartHeight + Pose.Lift) / RamMeshLength));
		return Lifted;
	case EForgeMeltMotion::Pour:
		return Pose.bIsPouring ? Lifted : ForgeMeltLayoutParts::GetHidden(Lifted);
	default:
		return Piece.Transform;
	}
}
