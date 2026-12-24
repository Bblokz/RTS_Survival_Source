// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltLayoutParts.h"

#include "ForgeMeltRoute.h"

namespace ForgeMeltLayoutPartsPrivate
{
	using namespace ForgeMeltLayoutParts;

	// Over this length a channel goes over from the level of a pool to its own bed. Longer, and a channel that falls towards
	// its end sinks into the ground before it.
	constexpr double LevelBlendLength = 400.0;
	constexpr double SlopeReach = ForgeMeltKit::PieceLength * 0.5;
	constexpr double SameDistance = 0.01;
	// Less trough than this beside a cut is left out.
	constexpr double SmallestStretch = 150.0;

	constexpr double GateDistance = 60.0;
	constexpr double GateHalfThickness = 45.0;

	constexpr double DebrisSpacing = 700.0;

	// The round metal of a pool is this far from its centre at the sides of a trough; the channel's metal starts there.
	constexpr double MouthMeltStart = 245.0;
	// Just below the metal of the pool, so that the two do not flicker where they overlap.
	constexpr double MouthMeltDrop = 1.0;
	constexpr double SmallestRimDegrees = 1.0;
	// The column of a raised pool goes this deep into the ground, which may slope.
	constexpr double PoolPierSink = 60.0;

	// The lines out of the pump house end where the pipes beside the steps are.
	constexpr double PumpDistance = 503.0;
	// The pump house stands on the level of the stair, so that its lines join, as far as its base reaches the ground.
	constexpr double PumpLargestOverGround = 120.0;
	constexpr double PumpLargestInGround = 20.0;
	constexpr double HiddenScale = 0.001;

	/** @return The length of the tangents with which a spline piece follows an arc: 4 * radius * tan(angle / 4). */
	double GetTangentLength(const double Length, const double Turn)
	{
		constexpr double SmallestAngle = 1.0e-6;
		const double QuarterTurn = FMath::Abs(Turn) * 0.25;
		return QuarterTurn < SmallestAngle ? Length : Length * FMath::Tan(QuarterTurn) / QuarterTurn;
	}

	/** @return Whether a stretched straight piece fits between two frames and joins its neighbours there. */
	bool GetIsStraight(const FForgeMeltFrame& From, const FForgeMeltFrame& Middle, const FForgeMeltFrame& To)
	{
		constexpr double YawTolerance = 0.002;
		constexpr double SlopeTolerance = 0.002;
		constexpr double SagTolerance = 0.5;
		const FVector Chord = To.Location - From.Location;
		const double Yaw = ForgeMeltMath::GetYaw(FVector2D(Chord));
		const double Slope = Chord.Z / FMath::Max(Chord.Size2D(), 1.0);
		const auto GetFits = [Yaw, Slope](const FForgeMeltFrame& Frame)
		{
			return FMath::Abs(ForgeMeltMath::WrapAngle(Frame.Yaw - Yaw)) < YawTolerance &&
				FMath::Abs(Frame.Slope - Slope) < SlopeTolerance;
		};
		return GetFits(From) && GetFits(To) &&
			FVector::Distance(Middle.Location, (From.Location + To.Location) * 0.5) < SagTolerance;
	}

	bool GetIsRaised(const FForgeMeltLine& Line, const double From, const double To)
	{
		constexpr int32 SampleCount = 4;
		for (int32 SampleIndex = 0; SampleIndex <= SampleCount; ++SampleIndex)
		{
			const double Distance = FMath::Lerp(From, To, static_cast<double>(SampleIndex) / SampleCount);
			if (Line.GetBed(Distance) - Line.GetGround(Distance) > ForgeMeltRules::LargestGroundGap)
			{
				return true;
			}
		}
		return false;
	}

	bool GetDoesTouchCut(const TArray<FVector2D>& Cuts, const double From, const double To)
	{
		return Cuts.ContainsByPredicate([From, To](const FVector2D& Cut) { return Cut.X < To && Cut.Y > From; });
	}

	FForgeMeltPiece GetChannelPiece(
		FForgeMeltPiece Piece, const FForgeMeltLayoutContext& Context, const double From, const double To)
	{
		Piece.ChannelId = Context.ChannelId;
		Piece.FlowStart = From;
		Piece.FlowEnd = To;
		return Piece;
	}

	/**
	 * @return Seams between the strips of one stretch, with its ends. The strips of the whole line keep their seams when a part of
	 * it breaks; only the strip beside the break gets another length.
	 */
	TArray<double> GetStretchMarks(const FForgeMeltLine& Line, const FVector2D& Stretch)
	{
		TArray<double> Marks = {Stretch.X};
		for (const double Mark : GetEvenMarks(Line.Start, Line.End))
		{
			if (Mark - Stretch.X >= SmallestStretch && Stretch.Y - Mark >= SmallestStretch)
			{
				Marks.Add(Mark);
			}
		}
		Marks.Add(Stretch.Y);
		return Marks;
	}

	/**
	 * @brief Adds the seams that get a pier in one raised run: every second one, because the pier head only fits under a seam.
	 * @param Seams The seams of the run, with its ends, which lie on the ground or on a pool.
	 * @param bHangsAtEnd The run ends in the air, so its last pier has to be near that end.
	 */
	void AddPierSeams(const TArray<double>& Seams, const bool bHangsAtEnd, TArray<double>& OutDistances)
	{
		const int32 StripCount = Seams.Num() - 1;
		const int32 FirstSeam = bHangsAtEnd && StripCount % 2 != 0 ? FMath::Min(2, StripCount) : 1;
		// A run of one strip only needs a pier when it hangs.
		const int32 LastSeam = bHangsAtEnd && StripCount == 1 ? StripCount : StripCount - 1;
		for (int32 SeamIndex = FirstSeam; SeamIndex <= LastSeam; SeamIndex += 2)
		{
			OutDistances.Add(Seams[SeamIndex]);
		}
	}

	/** @return Where piers stand under an unbroken line, so that damage does not move the piers that are left. */
	TArray<double> GetPierDistances(const FForgeMeltLine& Line)
	{
		TArray<double> Distances;
		TArray<double> Run;
		const TArray<double> Marks = GetEvenMarks(Line.Start, Line.End);
		for (int32 MarkIndex = 1; MarkIndex < Marks.Num(); ++MarkIndex)
		{
			if (GetIsRaised(Line, Marks[MarkIndex - 1], Marks[MarkIndex]))
			{
				if (Run.IsEmpty())
				{
					Run.Add(Marks[MarkIndex - 1]);
				}
				Run.Add(Marks[MarkIndex]);
				continue;
			}
			AddPierSeams(Run, false, Distances);
			Run.Reset();
		}
		AddPierSeams(Run, Line.GetHasOpenEnd(), Distances);
		return Distances;
	}

	void AddPier(
		const FForgeMeltLine& Line, const double Distance, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces)
	{
		FForgeMeltFrame Frame = Line.GetFrame(Distance);
		Frame.Slope = 0.0;
		const double Ground = Line.GetGround(Distance);
		const double Gap = Frame.Location.Z - Ground;
		if (Gap <= ForgeMeltRules::LargestGroundGap)
		{
			return;
		}
		const EForgeMeltLook Look = Context.GetLook(Distance, Distance);
		const auto AddPart = [&](const EForgeMeltPieceType Type, const double Height, const double HeightScale)
		{
			Frame.Location.Z = Height;
			FForgeMeltPiece Part = MakeDetail(Type, Look, Frame);
			Part.Transform.SetScale3D(FVector(1.0, 1.0, HeightScale));
			OutPieces.Add(GetChannelPiece(Part, Context, Distance, Distance));
		};
		const double Bed = Frame.Location.Z;
		AddPart(EForgeMeltPieceType::PierHead, Bed, 1.0);
		const double ShaftHeight = Gap - ForgeMeltKit::PierHeadHeight;
		if (ShaftHeight <= 1.0)
		{
			return;
		}
		AddPart(EForgeMeltPieceType::PierShaft_400, Bed - ForgeMeltKit::PierHeadHeight,
		        ShaftHeight / ForgeMeltKit::PierShaftLength);
		AddPart(EForgeMeltPieceType::PierFoot, Ground, 1.0);
	}

	void AddRims(const FForgeMeltPool& Pool, const double FromYaw, const double Sweep, TArray<FForgeMeltPiece>& OutPieces)
	{
		if (Sweep < FMath::DegreesToRadians(SmallestRimDegrees))
		{
			return;
		}
		const double WedgeAngle = FMath::DegreesToRadians(ForgeMeltKit::PoolRimDegrees);
		const int32 WedgeCount = FMath::Max(1, FMath::RoundToInt32(Sweep / WedgeAngle));
		const double Step = Sweep / WedgeCount;
		// A little wider or narrower, so that the wedges join without a gap and without lying in each other.
		const double WidthScale = FMath::Tan(Step * 0.5) / FMath::Tan(WedgeAngle * 0.5);
		for (int32 WedgeIndex = 0; WedgeIndex < WedgeCount; ++WedgeIndex)
		{
			FForgeMeltPiece Rim = MakeDetail(
				EForgeMeltPieceType::PoolRim_15, Pool.Look, {Pool.Location, FromYaw + Step * (WedgeIndex + 0.5), 0.0});
			Rim.Transform.SetScale3D(FVector(1.0, WidthScale, 1.0));
			Rim.NodeId = Pool.NodeId;
			OutPieces.Add(Rim);
		}
	}

	void AddMouth(const FForgeMeltPool& Pool, const FForgeMeltArm& Arm, TArray<FForgeMeltPiece>& OutPieces)
	{
		const bool bIsBuilt = Pool.Look == EForgeMeltLook::Built && Arm.Look == EForgeMeltLook::Built;
		// A planned channel at a built pool shows a planned mouth in it.
		const EForgeMeltLook Look = Arm.Look == EForgeMeltLook::Built ? Pool.Look : Arm.Look;
		FForgeMeltPiece Mouth = MakeDetail(EForgeMeltPieceType::PoolMouth, Look, {Pool.Location, Arm.Yaw, 0.0});
		Mouth.NodeId = Pool.NodeId;
		OutPieces.Add(Mouth);
		if (not bIsBuilt || not Arm.bHasMelt)
		{
			return;
		}
		// The metal between the round surface of the pool and the first strip of the channel.
		const double StartReach = Arm.bRunsIntoPool ? ForgeMeltKit::PoolRadius : MouthMeltStart;
		const double Yaw = Arm.bRunsIntoPool ? Arm.Yaw + UE_DOUBLE_PI : Arm.Yaw;
		const double Length = ForgeMeltKit::PoolRadius - MouthMeltStart;
		const FVector Start = Pool.Location +
			FVector(ForgeMeltMath::GetDirection(Arm.Yaw) * StartReach, -MouthMeltDrop);
		FForgeMeltPiece Melt = MakeDetail(EForgeMeltPieceType::Melt_400, Look, {Start, Yaw, 0.0});
		Melt.Transform.SetScale3D(FVector(Length / ForgeMeltKit::PieceLength, 1.0, 1.0));
		Melt.Motion = EForgeMeltMotion::Melt;
		Melt.ChannelId = Arm.ChannelId;
		Melt.FlowStart = Arm.bRunsIntoPool ? Arm.ChannelLength - ForgeMeltKit::PoolRadius : MouthMeltStart;
		Melt.FlowEnd = Melt.FlowStart + Length;
		OutPieces.Add(Melt);
	}

	/** @brief Places the pieces of one stair on its centre line. */
	struct FStairPlacer
	{
		const FForgeMeltStair& Stair;
		const FForgeMeltLayoutContext& Context;
		TArray<FForgeMeltPiece>& OutPieces;

		FForgeMeltFrame GetFrame(const double Distance, const double Height) const
		{
			if (Stair.Bend != nullptr)
			{
				return {FVector(Stair.Bend->GetPoint(Distance), Height), Stair.Bend->GetYawAt(Distance), 0.0};
			}
			const FVector2D Direction = ForgeMeltMath::GetDirection(Stair.Yaw);
			return {FVector(FVector2D(Stair.Foot) + Direction * Distance, Height), Stair.Yaw, 0.0};
		}

		FForgeMeltPiece& Add(
			const EForgeMeltPieceType Type, const FForgeMeltFrame& Frame, const FVector2D& Range, const bool bFacesBack = false) const
		{
			FForgeMeltPiece Piece = MakeDetail(Type, Context.GetLook(Range.X, Range.Y), Frame, bFacesBack);
			Piece.StepRise = Stair.StepRise;
			return OutPieces.Add_GetRef(GetChannelPiece(Piece, Context, Range.X, Range.Y));
		}
	};

	void AddMovingParts(
		const FStairPlacer& Placer, const int32 StepIndex, const FForgeMeltFrame& StepFrame, const FVector2D& Range)
	{
		using namespace ForgeMeltStairMotion;
		const auto AddMoving = [&](
			const EForgeMeltPieceType Type, const EForgeMeltMotion Motion, const FForgeMeltFrame& Frame)
			-> FForgeMeltPiece&
		{
			FForgeMeltPiece& Piece = Placer.Add(Type, Frame, Range);
			Piece.Motion = Motion;
			Piece.StepIndex = StepIndex;
			return Piece;
		};
		const double Centre = (Range.X + Range.Y) * 0.5;
		const double Level = StepFrame.Location.Z;
		const FForgeMeltFrame Hinge = Placer.GetFrame(Centre + HingeAhead, Level + HingeHeight);
		AddMoving(EForgeMeltPieceType::StairBasin, EForgeMeltMotion::Basin, Hinge);
		AddMoving(
			EForgeMeltPieceType::StairRam, EForgeMeltMotion::Ram, Placer.GetFrame(
				Centre + HingeAhead, Level + RamStartHeight))
			.Transform.SetScale3D(FVector(1.0, 1.0, (HingeHeight - RamStartHeight) / RamMeshLength));
		if (not Placer.Context.bHasMelt)
		{
			return;
		}
		AddMoving(EForgeMeltPieceType::StairBasinMelt, EForgeMeltMotion::BasinMelt, Hinge);
		// The last step pours into the head, which lies higher than a basin at rest would.
		const bool bIsLast = StepIndex == Placer.Stair.StepCount - 1;
		AddMoving(EForgeMeltPieceType::StairPour, EForgeMeltMotion::Pour, Hinge)
			.Transform.SetScale3D(FVector(PourLengthScale, 1.0, bIsLast ? HeadPourHeightScale : PourHeightScale));
	}

	void AddStep(const FStairPlacer& Placer, const int32 StepIndex)
	{
		const FForgeMeltStair& Stair = Placer.Stair;
		const double From = ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength + ForgeMeltKit::StepSpacing * StepIndex;
		const FVector2D Range(From, From + ForgeMeltKit::StepSpacing);
		const FForgeMeltFrame Frame = Placer.GetFrame(
			(Range.X + Range.Y) * 0.5, Stair.Foot.Z + Stair.StepRise * StepIndex);
		if (Stair.BrokenSteps.Contains(StepIndex))
		{
			Placer.Add(EForgeMeltPieceType::StairBaseBroken, Frame, Range).StepIndex = StepIndex;
			Placer.Add(EForgeMeltPieceType::StairBasinBroken, Frame, Range).StepIndex = StepIndex;
			return;
		}
		Placer.Add(EForgeMeltPieceType::StairBase_280, Frame, Range).StepIndex = StepIndex;
		AddMovingParts(Placer, StepIndex, Frame, Range);

		// Turned round rather than mirrored for the other side; then it runs down along its own X.
		FForgeMeltFrame PipeFrame = Frame;
		PipeFrame.Slope = Stair.StepRise / ForgeMeltKit::StepSpacing;
		FForgeMeltPiece& Pipe = Placer.Add(EForgeMeltPieceType::StairPipe_280, PipeFrame, Range, Stair.PumpSide < 0.0);
		Pipe.StepIndex = StepIndex;
		Pipe.Transform.SetScale3D(FVector(FMath::Sqrt(1.0 + FMath::Square(PipeFrame.Slope)), 1.0, 1.0));
	}
}

ForgeMeltLayoutParts::FForgeMeltLine::FForgeMeltLine(
	const FForgeMeltCurve& InCurve, const TArray<FForgeMeltKnot>& InKnots, const FForgeMeltLineEnd& InStartEnd,
	const FForgeMeltLineEnd& InEndEnd)
	: Start(InStartEnd.bIsPool ? ForgeMeltKit::PoolRadius : 0.0)
	, End(InCurve.GetLength() - (InEndEnd.bIsPool ? ForgeMeltKit::PoolRadius : 0.0))
	, M_Curve(&InCurve)
	, M_Knots(&InKnots)
	, M_StartEnd(InStartEnd)
	, M_EndEnd(InEndEnd)
{
}

bool ForgeMeltLayoutParts::FForgeMeltLine::GetHasRoom() const
{
	return not M_Knots->IsEmpty() && End - Start > 1.0;
}

double ForgeMeltLayoutParts::FForgeMeltLine::GetBed(const double Distance) const
{
	double Bed = ForgeMeltRoute::GetBed(*M_Knots, Distance);
	const double BlendLength = FMath::Min(ForgeMeltLayoutPartsPrivate::LevelBlendLength, (End - Start) * 0.5);
	if (not M_StartEnd.bIsOpen)
	{
		Bed = FMath::Lerp(M_StartEnd.Location.Z, Bed, FMath::SmoothStep(Start, Start + BlendLength, Distance));
	}
	if (not M_EndEnd.bIsOpen)
	{
		Bed = FMath::Lerp(Bed, M_EndEnd.Location.Z, FMath::SmoothStep(End - BlendLength, End, Distance));
	}
	return Bed;
}

double ForgeMeltLayoutParts::FForgeMeltLine::GetGround(const double Distance) const
{
	return ForgeMeltRoute::GetGround(*M_Knots, Distance);
}

double ForgeMeltLayoutParts::FForgeMeltLine::GetGroundSlope(const double Distance) const
{
	const double From = FMath::Max(Distance - ForgeMeltLayoutPartsPrivate::SlopeReach, Start);
	const double To = FMath::Min(Distance + ForgeMeltLayoutPartsPrivate::SlopeReach, End);
	return (GetGround(To) - GetGround(From)) / FMath::Max(To - From, 1.0);
}

double ForgeMeltLayoutParts::FForgeMeltLine::GetSlope(const double Distance) const
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const bool bIsAtLevelStart = not M_StartEnd.bIsOpen && Distance <= Start + SameDistance;
	const bool bIsAtLevelEnd = not M_EndEnd.bIsOpen && Distance >= End - SameDistance;
	if (bIsAtLevelStart || bIsAtLevelEnd)
	{
		return 0.0;
	}
	const double From = FMath::Max(Distance - SlopeReach, Start);
	const double To = FMath::Min(Distance + SlopeReach, End);
	return (GetBed(To) - GetBed(From)) / FMath::Max(To - From, 1.0);
}

ForgeMeltLayoutParts::FForgeMeltFrame ForgeMeltLayoutParts::FForgeMeltLine::GetFrame(const double Distance) const
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const auto GetPoolEdge = [](const FVector& PoolLocation, const double ArmYaw)
	{
		return PoolLocation + FVector(ForgeMeltMath::GetDirection(ArmYaw) * ForgeMeltKit::PoolRadius, 0.0);
	};
	// At a pool the strip follows the mouth, which points straight at the edge, and not the curve, which may bend there.
	if (M_StartEnd.bIsPool && Distance <= Start + SameDistance)
	{
		const double ArmYaw = GetArmYaw(*M_Curve, M_StartEnd.Location, true);
		return {GetPoolEdge(M_StartEnd.Location, ArmYaw), ArmYaw, 0.0};
	}
	if (M_EndEnd.bIsPool && Distance >= End - SameDistance)
	{
		const double ArmYaw = GetArmYaw(*M_Curve, M_EndEnd.Location, false);
		return {GetPoolEdge(M_EndEnd.Location, ArmYaw), ArmYaw + UE_DOUBLE_PI, 0.0};
	}
	return {FVector(M_Curve->GetPoint(Distance), GetBed(Distance)), M_Curve->GetYawAt(Distance), GetSlope(Distance)};
}

double ForgeMeltLayoutParts::GetArmYaw(
	const FForgeMeltCurve& Curve, const FVector& PoolLocation, const bool bIsAtStart)
{
	const double Distance = bIsAtStart ? ForgeMeltKit::PoolRadius : Curve.GetLength() - ForgeMeltKit::PoolRadius;
	return ForgeMeltMath::GetYaw(Curve.GetPoint(Distance) - FVector2D(PoolLocation));
}

TArray<double> ForgeMeltLayoutParts::GetEvenMarks(const double From, const double To)
{
	const int32 PieceCount = FMath::Max(1, FMath::RoundToInt32((To - From) / ForgeMeltKit::PieceLength));
	TArray<double> Marks;
	Marks.Reserve(PieceCount + 1);
	for (int32 MarkIndex = 0; MarkIndex < PieceCount; ++MarkIndex)
	{
		Marks.Add(From + (To - From) * MarkIndex / PieceCount);
	}
	Marks.Add(To);
	return Marks;
}

TArray<FVector2D> ForgeMeltLayoutParts::GetCuts(const FVector2D& Range, const TArray<FVector2D>& BrokenRanges)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	TArray<FVector2D> Sorted = BrokenRanges;
	Sorted.Sort([](const FVector2D& First, const FVector2D& Second) { return First.X < Second.X; });
	TArray<FVector2D> Cuts;
	for (const FVector2D& Broken : Sorted)
	{
		const FVector2D Cut(FMath::Max(Broken.X, Range.X), FMath::Min(Broken.Y, Range.Y));
		if (Cut.Y - Cut.X < 1.0)
		{
			continue;
		}
		if (not Cuts.IsEmpty() && Cut.X - Cuts.Last().Y < SmallestStretch)
		{
			Cuts.Last().Y = FMath::Max(Cuts.Last().Y, Cut.Y);
			continue;
		}
		Cuts.Add(Cut);
	}
	if (Cuts.IsEmpty())
	{
		return Cuts;
	}
	if (Cuts[0].X - Range.X < SmallestStretch)
	{
		Cuts[0].X = Range.X;
	}
	if (Range.Y - Cuts.Last().Y < SmallestStretch)
	{
		Cuts.Last().Y = Range.Y;
	}
	return Cuts;
}

TArray<FVector2D> ForgeMeltLayoutParts::GetStretches(const FVector2D& Range, const TArray<FVector2D>& Cuts)
{
	TArray<FVector2D> Stretches;
	double From = Range.X;
	const auto AddUpTo = [&Stretches, &From, &Range](const double To)
	{
		const double End = FMath::Min(To, Range.Y);
		if (End - From > 1.0)
		{
			Stretches.Add(FVector2D(From, End));
		}
	};
	for (const FVector2D& Cut : Cuts)
	{
		AddUpTo(Cut.X);
		From = FMath::Max(From, Cut.Y);
	}
	AddUpTo(Range.Y);
	return Stretches;
}

FForgeMeltPiece ForgeMeltLayoutParts::MakeDetail(
	const EForgeMeltPieceType Type, const EForgeMeltLook Look, const FForgeMeltFrame& Frame, const bool bFacesBack)
{
	const double Slope = bFacesBack ? -Frame.Slope : Frame.Slope;
	const double Yaw = bFacesBack ? Frame.Yaw + UE_DOUBLE_PI : Frame.Yaw;
	FForgeMeltPiece Piece;
	Piece.Type = Type;
	Piece.Look = Look;
	Piece.Transform = FTransform(
		FRotator(FMath::RadiansToDegrees(FMath::Atan(Slope)), FMath::RadiansToDegrees(Yaw), 0.0), Frame.Location);
	return Piece;
}

FForgeMeltPiece ForgeMeltLayoutParts::MakeStrip(
	const EForgeMeltPieceType Type, const EForgeMeltLook Look, const FForgeMeltLine& Line, const double From, const double To)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const FForgeMeltFrame StartFrame = Line.GetFrame(From);
	const FForgeMeltFrame EndFrame = Line.GetFrame(To);
	FForgeMeltPiece Piece;
	Piece.Type = Type;
	Piece.Look = Look;
	if (GetIsStraight(StartFrame, Line.GetFrame((From + To) * 0.5), EndFrame))
	{
		const FVector Chord = EndFrame.Location - StartFrame.Location;
		Piece.Transform = FTransform(
			Chord.Rotation(), StartFrame.Location, FVector(Chord.Size() / ForgeMeltKit::PieceLength, 1.0, 1.0));
		return Piece;
	}
	const double TangentLength = GetTangentLength(To - From, ForgeMeltMath::WrapAngle(EndFrame.Yaw - StartFrame.Yaw));
	Piece.bIsBent = true;
	Piece.Start = StartFrame.Location;
	Piece.End = EndFrame.Location;
	Piece.StartTangent = FVector(ForgeMeltMath::GetDirection(StartFrame.Yaw), StartFrame.Slope) * TangentLength;
	Piece.EndTangent = FVector(ForgeMeltMath::GetDirection(EndFrame.Yaw), EndFrame.Slope) * TangentLength;
	return Piece;
}

void ForgeMeltLayoutParts::AddTroughs(
	const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	for (const FVector2D& Stretch : GetStretches(FVector2D(Line.Start, Line.End), Cuts))
	{
		const TArray<double> Marks = GetStretchMarks(Line, Stretch);
		bool bWasRaised = GetIsRaised(Line, Marks[0], Marks[1]);
		for (int32 MarkIndex = 1; MarkIndex < Marks.Num(); ++MarkIndex)
		{
			const double From = Marks[MarkIndex - 1];
			const double To = Marks[MarkIndex];
			const EForgeMeltLook Look = Context.GetLook(From, To);
			const bool bIsRaised = GetIsRaised(Line, From, To);
			if (bIsRaised != bWasRaised)
			{
				OutPieces.Add(GetChannelPiece(
					MakeDetail(EForgeMeltPieceType::TroughJoint, Look, Line.GetFrame(From)), Context, From, From));
			}
			bWasRaised = bIsRaised;
			const EForgeMeltPieceType Type =
				bIsRaised ? EForgeMeltPieceType::TroughRaised_400 : EForgeMeltPieceType::Trough_400;
			const FForgeMeltPiece Trough = GetChannelPiece(MakeStrip(Type, Look, Line, From, To), Context, From, To);
			OutPieces.Add(Trough);
			if (not Context.bHasMelt)
			{
				continue;
			}
			FForgeMeltPiece Melt = Trough;
			Melt.Type = EForgeMeltPieceType::Melt_400;
			Melt.Motion = EForgeMeltMotion::Melt;
			OutPieces.Add(Melt);
		}
	}
}

void ForgeMeltLayoutParts::AddPiers(
	const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	for (const double Distance : GetPierDistances(Line))
	{
		// Right beside a cut there is no seam any more.
		if (not GetDoesTouchCut(Cuts, Distance - SmallestStretch, Distance + SmallestStretch))
		{
			AddPier(Line, Distance, Context, OutPieces);
		}
	}
}

void ForgeMeltLayoutParts::AddCuts(
	const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const auto AddCutEnd = [&](const EForgeMeltPieceType Type, const double Distance, const bool bFacesBack)
	{
		const EForgeMeltLook Look = Context.GetLook(Distance, Distance);
		OutPieces.Add(GetChannelPiece(
			MakeDetail(Type, Look, Line.GetFrame(Distance), bFacesBack), Context, Distance, Distance));
	};
	for (const FVector2D& Cut : Cuts)
	{
		AddCutEnd(EForgeMeltPieceType::TroughCutEnd_A, Cut.X, false);
		const bool bEndsWithLine = Line.GetHasOpenEnd() && Cut.Y >= Line.End - SameDistance;
		if (not bEndsWithLine)
		{
			AddCutEnd(EForgeMeltPieceType::TroughCutEnd_B, Cut.Y, true);
		}
		const int32 DebrisCount = FMath::Max(1, FMath::FloorToInt32((Cut.Y - Cut.X) / DebrisSpacing));
		for (int32 DebrisIndex = 0; DebrisIndex < DebrisCount; ++DebrisIndex)
		{
			const double Distance = Cut.X + (Cut.Y - Cut.X) * (DebrisIndex + 0.5) / DebrisCount;
			FForgeMeltFrame Frame = Line.GetFrame(Distance);
			Frame.Location.Z = Line.GetGround(Distance);
			Frame.Slope = Line.GetGroundSlope(Distance);
			// By its place along the channel, so that it stays the same one when the part beside it breaks too.
			const bool bIsFirstVersion = FMath::FloorToInt32(Distance / ForgeMeltKit::SectionLength) % 2 == 0;
			const EForgeMeltPieceType Type =
				bIsFirstVersion ? EForgeMeltPieceType::TroughDebris_A : EForgeMeltPieceType::TroughDebris_B;
			OutPieces.Add(GetChannelPiece(
				MakeDetail(Type, Context.GetLook(Distance, Distance), Frame), Context, Distance, Distance));
		}
	}
}

void ForgeMeltLayoutParts::AddLids(
	const FForgeMeltLine& Line, const TArray<double>& Centres, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context,
	TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const auto AddLidEnd = [&](const double Distance, const bool bFacesBack)
	{
		const EForgeMeltLook Look = Context.GetLook(Distance, Distance);
		OutPieces.Add(GetChannelPiece(
			MakeDetail(
				EForgeMeltPieceType::LidEnd, Look, Line.GetFrame(Distance), bFacesBack), Context, Distance, Distance));
	};
	for (const double Centre : Centres)
	{
		const FVector2D Range(
			FMath::Max(Centre - ForgeMeltKit::LidLength * 0.5, Line.Start),
			FMath::Min(Centre + ForgeMeltKit::LidLength * 0.5, Line.End));
		for (const FVector2D& Stretch : GetStretches(Range, Cuts))
		{
			AddLidEnd(Stretch.X, true);
			const TArray<double> Marks = GetEvenMarks(Stretch.X, Stretch.Y);
			for (int32 MarkIndex = 1; MarkIndex < Marks.Num(); ++MarkIndex)
			{
				const double From = Marks[MarkIndex - 1];
				const double To = Marks[MarkIndex];
				const EForgeMeltLook Look = Context.GetLook(From, To);
				OutPieces.Add(GetChannelPiece(
					MakeStrip(EForgeMeltPieceType::Lid_400, Look, Line, From, To), Context, From, To));
			}
			AddLidEnd(Stretch.Y, false);
		}
	}
}

void ForgeMeltLayoutParts::AddGate(
	const FForgeMeltLine& Line, const TArray<FVector2D>& Cuts, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const double Distance = Line.Start + GateDistance;
	const double From = Distance - GateHalfThickness;
	const double To = Distance + GateHalfThickness;
	if (To > Line.End || GetDoesTouchCut(Cuts, From, To))
	{
		return;
	}
	const EForgeMeltLook Look = Context.GetLook(From, To);
	FForgeMeltFrame Frame = Line.GetFrame(Distance);
	Frame.Slope = 0.0;
	OutPieces.Add(GetChannelPiece(MakeDetail(EForgeMeltPieceType::GateFrame, Look, Frame), Context, From, To));
	FForgeMeltPiece Leaf = GetChannelPiece(MakeDetail(EForgeMeltPieceType::GateLeaf, Look, Frame), Context, From, To);
	Leaf.Motion = EForgeMeltMotion::GateLeaf;
	OutPieces.Add(Leaf);
}

void ForgeMeltLayoutParts::AddPool(const FForgeMeltPool& Pool, TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	const auto AddCentred = [&Pool, &OutPieces](const EForgeMeltPieceType Type) -> FForgeMeltPiece&
	{
		FForgeMeltPiece& Piece = OutPieces.Add_GetRef(MakeDetail(Type, Pool.Look, {Pool.Location, 0.0, 0.0}));
		Piece.NodeId = Pool.NodeId;
		return Piece;
	};
	AddCentred(EForgeMeltPieceType::PoolBase);
	if (Pool.Look == EForgeMeltLook::Built)
	{
		AddCentred(EForgeMeltPieceType::PoolMelt).Motion = EForgeMeltMotion::PoolMelt;
	}
	const double PierHeight = Pool.Location.Z - Pool.Ground - ForgeMeltKit::PoolBaseDepth;
	if (PierHeight > 1.0)
	{
		// The mesh hangs below its origin; it is moved so that its head stays under the pool when it is scaled.
		const double HeightScale = (PierHeight + PoolPierSink) / ForgeMeltKit::PoolPierLength;
		FTransform& Transform = AddCentred(EForgeMeltPieceType::PoolPier).Transform;
		Transform.SetScale3D(FVector(1.0, 1.0, HeightScale));
		Transform.AddToTranslation(FVector(0.0, 0.0, ForgeMeltKit::PoolBaseDepth * (HeightScale - 1.0)));
	}

	TArray<double> Yaws;
	for (const FForgeMeltArm& Arm : Pool.Arms)
	{
		AddMouth(Pool, Arm, OutPieces);
		const double Yaw = FMath::Fmod(Arm.Yaw, UE_DOUBLE_TWO_PI);
		Yaws.Add(Yaw < 0.0 ? Yaw + UE_DOUBLE_TWO_PI : Yaw);
	}
	if (Yaws.IsEmpty())
	{
		AddRims(Pool, 0.0, UE_DOUBLE_TWO_PI, OutPieces);
		return;
	}
	Yaws.Sort();
	const double MouthHalfAngle = FMath::DegreesToRadians(ForgeMeltKit::PoolMouthHalfDegrees);
	for (int32 ArmIndex = 0; ArmIndex < Yaws.Num(); ++ArmIndex)
	{
		const bool bIsLast = ArmIndex == Yaws.Num() - 1;
		const double NextYaw = bIsLast ? Yaws[0] + UE_DOUBLE_TWO_PI : Yaws[ArmIndex + 1];
		AddRims(Pool, Yaws[ArmIndex] + MouthHalfAngle, NextYaw - Yaws[ArmIndex] - MouthHalfAngle * 2.0, OutPieces);
	}
}

double ForgeMeltLayoutParts::GetStairMiddle(const int32 StepCount)
{
	return ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength + ForgeMeltKit::StepSpacing * StepCount * 0.5;
}

FVector2D ForgeMeltLayoutParts::GetPumpPoint(
	const FVector2D& Foot, const double Yaw, const int32 StepCount, const double PumpSide)
{
	return Foot + ForgeMeltMath::GetDirection(Yaw) * GetStairMiddle(StepCount) +
		ForgeMeltMath::GetRight(Yaw) * (PumpSide * ForgeMeltLayoutPartsPrivate::PumpDistance);
}

void ForgeMeltLayoutParts::AddStair(
	const FForgeMeltStair& Stair, const FForgeMeltLayoutContext& Context, TArray<FForgeMeltPiece>& OutPieces)
{
	using namespace ForgeMeltLayoutPartsPrivate;
	if (Stair.StepCount <= 0)
	{
		return;
	}
	const FStairPlacer Placer{Stair, Context, OutPieces};
	const double FootStart = ForgeMeltKit::PoolRadius;
	const double FootEnd = FootStart + ForgeMeltKit::StairFootLength;
	const double HeadStart = FootEnd + ForgeMeltKit::StepSpacing * Stair.StepCount;
	const double HeadEnd = HeadStart + ForgeMeltKit::StairHeadLength;
	const double HeadLevel = Stair.Foot.Z + Stair.StepRise * Stair.StepCount;

	// The foot and the head have metal in their mesh, which only changes its heat.
	const EForgeMeltMotion EndMotion = Context.bHasMelt ? EForgeMeltMotion::Melt : EForgeMeltMotion::None;
	const FVector2D FootRange(FootStart, FootEnd);
	Placer.Add(EForgeMeltPieceType::StairFoot, Placer.GetFrame(FootStart, Stair.Foot.Z), FootRange).Motion = EndMotion;
	if (Context.bHasMelt && not Stair.BrokenSteps.Contains(0))
	{
		using namespace ForgeMeltStairMotion;
		FForgeMeltPiece& Pour = Placer.Add(
			EForgeMeltPieceType::StairPour,
			Placer.GetFrame(FootStart + FootLipAhead, Stair.Foot.Z + FootLipHeight), FootRange);
		Pour.Motion = EForgeMeltMotion::Pour;
		Pour.StepIndex = FootStepIndex;
		Pour.Transform.SetScale3D(FVector(FootPourLengthScale, 1.0, FootPourHeightScale));
	}
	for (int32 StepIndex = 0; StepIndex < Stair.StepCount; ++StepIndex)
	{
		AddStep(Placer, StepIndex);
	}
	Placer.Add(EForgeMeltPieceType::StairHead, Placer.GetFrame(HeadStart, HeadLevel), FVector2D(HeadStart, HeadEnd))
		.Motion = EndMotion;

	const double Middle = GetStairMiddle(Stair.StepCount);
	const double PumpHeight = FMath::Clamp(
		Stair.Foot.Z + Stair.StepRise * (Stair.StepCount - 1) * 0.5,
		Stair.PumpGround - PumpLargestInGround, Stair.PumpGround + PumpLargestOverGround);
	FForgeMeltFrame PumpFrame = Placer.GetFrame(Middle, PumpHeight);
	PumpFrame.Location += FVector(ForgeMeltMath::GetRight(PumpFrame.Yaw) * (Stair.PumpSide * PumpDistance), 0.0);
	const EForgeMeltPieceType PumpType =
		Stair.bIsPumpBroken ? EForgeMeltPieceType::StairPumpBroken : EForgeMeltPieceType::StairPump;
	// Its pipes leave on -Y, so on the other side of the stair it is turned round.
	Placer.Add(PumpType, PumpFrame, FVector2D(Middle, Middle), Stair.PumpSide < 0.0);
}

FVector2D ForgeMeltLayoutParts::GetMeltHeats(
	const double FlowStart, const double FlowEnd, const double Front, const double Heat)
{
	constexpr double Tolerance = 1.0e-6;
	// Below this heat the sharp front has faded, so that metal that cools does so evenly.
	constexpr double FadedHeat = 0.8;
	const FVector2D Sharp(0.5 + (Front - FlowStart) * FrontSlope, 0.5 + (Front - FlowEnd) * FrontSlope);
	if (Sharp.Y >= 1.0 - Tolerance)
	{
		return FVector2D(Heat, Heat);
	}
	if (Sharp.X <= Tolerance)
	{
		return FVector2D::ZeroVector;
	}
	const FVector2D Even(FMath::Clamp(Sharp.X, 0.0, 1.0) * Heat, FMath::Clamp(Sharp.Y, 0.0, 1.0) * Heat);
	const double SharpShare = FMath::Clamp((Heat - FadedHeat) / (1.0 - FadedHeat), 0.0, 1.0);
	return FMath::Lerp(Even, Sharp, SharpShare);
}

FTransform ForgeMeltLayoutParts::GetHidden(const FTransform& Transform)
{
	FTransform Hidden = Transform;
	Hidden.SetScale3D(FVector(ForgeMeltLayoutPartsPrivate::HiddenScale));
	return Hidden;
}
