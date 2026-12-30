// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailLayout.h"

#include "Hash/CityHash.h"
#include "ShieldRailJunctionLayout.h"
#include "ShieldRailJunctions.h"
#include "ShieldRailLayoutParts.h"

namespace ShieldRailLayoutPrivate
{
	// Overlapping gravel of two tracks lies this much apart in height, against flicker.
	constexpr double BedHeightStep = 0.4;
	constexpr int32 BedHeightCount = 4;
	constexpr double SmallestPart = 1.0;
	// Parts of a straight at its ends are between half and one and a half pieces long.
	constexpr double SmallestEndPiece = 200.0;
	// Track lengths are often round; without this a rounding error would decide on how a straight is divided.
	constexpr double GridTolerance = 0.5;
	constexpr double SmallestDropForEmbankment = 30.0;
	constexpr double RailLength = 1200.0;
	// Sleepers of two tracks that meet lie at least this far apart.
	constexpr double SmallestSleeperGap = 100.0;
	constexpr double CutEndMargin = 1.0;
	// The two broken ends of a cut take this much; debris only fits in a longer one.
	constexpr double SmallestCutForDebris = 500.0;

	/** @brief A stretch as it is laid out: its curve with everything that differs along it, measured along the curve. */
	struct FStretchStyle
	{
		const FShieldRailCurve* Curve = nullptr;
		EShieldRailLook Look = EShieldRailLook::Built;
		// Parts that are cut or refused.
		TArray<FVector2D> MarkedParts;
		EShieldRailLook MarkedLook = EShieldRailLook::Cut;
		bool bIsBedMarked = false;
		TArray<FShieldRailTrackRange> Ranges;
		// Position on the grid of pieces at the start of the curve.
		double PieceStart = 0.0;
		double BedHeightOffset = 0.0;
		// The part between the first bends of the junctions at both ends.
		double BodyStart = 0.0;
		double BodyEnd = 0.0;
		// Where a junction lays the sleepers.
		TArray<FVector2D> JunctionParts;
		// Sleepers nearer to the ends than this are left out.
		double FirstSleeper = 0.0;
		double LastSleeper = 0.0;

		bool GetIsMarked(const double Distance) const
		{
			return ShieldRailLayoutParts::GetIsInAny(MarkedParts, Distance);
		}

		EShieldRailLook GetLook(const double Distance) const { return GetIsMarked(Distance) ? MarkedLook : Look; }

		bool GetIsOn(const EShieldRailRangeKind Kind, const double Distance) const
		{
			return ShieldRailLayoutParts::GetIsOnRange(Ranges, Kind, Distance);
		}

		bool GetHasSleepers(const double Distance) const
		{
			return ShieldRailLayoutParts::GetHasRoomForSleeper(Ranges, Distance);
		}
	};

	EShieldRailPieceType GetBedType(const FStretchStyle& Style, const double Distance)
	{
		if (Style.GetIsOn(EShieldRailRangeKind::Slab, Distance))
		{
			return EShieldRailPieceType::BedSlab_400;
		}
		return Style.GetIsOn(EShieldRailRangeKind::Paved, Distance)
			       ? EShieldRailPieceType::BedPaved_400
			       : EShieldRailPieceType::Bed_400;
	}

	/** @return Everywhere the track changes along its body: bends, cuts and other ground. */
	TArray<double> GetPartEnds(const FStretchStyle& Style)
	{
		TArray<double> PartEnds = {Style.BodyStart, Style.BodyEnd};
		double Distance = 0.0;
		for (const FShieldRailSegment& Segment : Style.Curve->Segments)
		{
			Distance += Segment.Length;
			PartEnds.Add(Distance);
		}
		for (const FVector2D& Part : Style.MarkedParts)
		{
			PartEnds.Add(Part.X);
			PartEnds.Add(Part.Y);
		}
		for (const FShieldRailTrackRange& Range : Style.Ranges)
		{
			PartEnds.Add(Range.StartDistance);
			PartEnds.Add(Range.EndDistance);
		}
		PartEnds.RemoveAll([&Style](const double End) { return End < Style.BodyStart || End > Style.BodyEnd; });
		PartEnds.Sort();
		return PartEnds;
	}

	/** @return Where the pieces of one part begin and end: even in a bend, on the track's grid on a straight. */
	TArray<double> GetPieceEnds(const FStretchStyle& Style, const double From, const double To, const bool bIsBend)
	{
		TArray<double> PieceEnds;
		PieceEnds.Add(From);
		if (bIsBend)
		{
			const int32 PieceCount = FMath::Max(1, FMath::RoundToInt32((To - From) / ShieldRailKit::PieceLength));
			for (int32 PieceIndex = 1; PieceIndex < PieceCount; ++PieceIndex)
			{
				PieceEnds.Add(From + (To - From) * PieceIndex / PieceCount);
			}
		}
		else
		{
			int32 GridIndex = FMath::CeilToInt32(
				(From + SmallestEndPiece - GridTolerance + Style.PieceStart) / ShieldRailKit::PieceLength);
			for (;; ++GridIndex)
			{
				const double Distance = GridIndex * ShieldRailKit::PieceLength - Style.PieceStart;
				if (Distance > To - SmallestEndPiece + GridTolerance)
				{
					break;
				}
				PieceEnds.Add(Distance);
			}
		}
		PieceEnds.Add(To);
		return PieceEnds;
	}

	void AddEmbankment(const FStretchStyle& Style, const double From, const double To, TArray<FShieldRailPiece>& OutPieces)
	{
		const FShieldRailCurve& Curve = *Style.Curve;
		const double StartDrop = Curve.GetHeight(From) - Curve.GetGround(From);
		const double EndDrop = Curve.GetHeight(To) - Curve.GetGround(To);
		const double Middle = (From + To) * 0.5;
		if (FMath::Max(StartDrop, EndDrop) < SmallestDropForEmbankment || Style.GetIsOn(EShieldRailRangeKind::Slab, Middle))
		{
			return;
		}
		const EShieldRailPieceType Type = Style.GetIsOn(EShieldRailRangeKind::RetainingWall, Middle)
			                                  ? EShieldRailPieceType::EmbankmentWall_400
			                                  : EShieldRailPieceType::Embankment_400;
		const EShieldRailLook Look = Style.bIsBedMarked ? Style.GetLook(Middle) : Style.Look;
		FShieldRailPiece Piece = ShieldRailLayoutParts::MakeBentPiece(Type, Look, Curve, From, To, 0.0);
		constexpr double SmallestScale = 0.02;
		Piece.Start.Z = Curve.GetGround(From);
		Piece.End.Z = Curve.GetGround(To);
		Piece.StartTangent.Z = Piece.End.Z - Piece.Start.Z;
		Piece.EndTangent.Z = Piece.StartTangent.Z;
		Piece.StartScale.Y = FMath::Max(SmallestScale, StartDrop / ShieldRailKit::EmbankmentMeshHeight);
		Piece.EndScale.Y = FMath::Max(SmallestScale, EndDrop / ShieldRailKit::EmbankmentMeshHeight);
		OutPieces.Add(Piece);
	}

	void AddBedAndRails(const FStretchStyle& Style, TArray<FShieldRailPiece>& OutPieces)
	{
		using namespace ShieldRailLayoutParts;
		const TArray<double> PartEnds = GetPartEnds(Style);
		for (int32 PartIndex = 0; PartIndex + 1 < PartEnds.Num(); ++PartIndex)
		{
			const double From = PartEnds[PartIndex];
			const double To = PartEnds[PartIndex + 1];
			if (To - From < SmallestPart)
			{
				continue;
			}
			const double Middle = (From + To) * 0.5;
			const bool bIsBend = FMath::Abs(Style.Curve->GetCurvatureAt(Middle)) > 1.0e-9;
			const EShieldRailLook RailLook = Style.GetLook(Middle);
			const EShieldRailLook BedLook = Style.bIsBedMarked ? RailLook : Style.Look;
			const EShieldRailPieceType BedType = GetBedType(Style, Middle);
			// The broken ends and the debris bring their own gravel; the floor of a platform stays.
			const bool bHasBed = RailLook != EShieldRailLook::Cut || BedType == EShieldRailPieceType::BedSlab_400;
			const TArray<double> PieceEnds = GetPieceEnds(Style, From, To, bIsBend);
			for (int32 PieceIndex = 0; PieceIndex + 1 < PieceEnds.Num(); ++PieceIndex)
			{
				const FVector2D Range(PieceEnds[PieceIndex], PieceEnds[PieceIndex + 1]);
				if (bHasBed)
				{
					OutPieces.Add(MakeTrackPiece(
						BedType, BedLook, *Style.Curve, Range, bIsBend, Style.BedHeightOffset));
				}
				OutPieces.Add(MakeTrackPiece(
					EShieldRailPieceType::RailPair_400, RailLook, *Style.Curve, Range, bIsBend, 0.0));
				AddEmbankment(Style, Range.X, Range.Y, OutPieces);
			}
		}
	}

	void AddSleepers(const FStretchStyle& Style, const FShieldRailLayoutOptions& Options, TArray<FShieldRailPiece>& OutPieces)
	{
		using namespace ShieldRailLayoutParts;
		for (const FSleeperSpot& Spot : GetSleeperSpots(Style.PieceStart, Style.BodyStart, Style.BodyEnd))
		{
			const bool bIsLeftOut = Spot.Distance < Style.FirstSleeper || Spot.Distance > Style.LastSleeper ||
				not Style.GetHasSleepers(Spot.Distance) || GetIsInAny(Style.JunctionParts, Spot.Distance);
			if (bIsLeftOut)
			{
				continue;
			}
			const FVector Location = Style.Curve->GetLocation(Spot.Distance);
			const double Yaw = Style.Curve->GetYawAt(Spot.Distance);
			const EShieldRailLook Look = Style.GetLook(Spot.Distance);
			const double Slope = GetSlope(*Style.Curve, Spot.Distance);
			OutPieces.Add(MakeDetail(GetWornSleeper(Spot.GridIndex), Look, Location, Yaw, Slope));
			if (Options.bHasSmallDetails && Look == EShieldRailLook::Built)
			{
				AddTiePlates(Location, Yaw, Slope, OutPieces);
			}
		}
	}

	void AddJointBars(const FStretchStyle& Style, TArray<FShieldRailPiece>& OutPieces)
	{
		int32 GridIndex = FMath::CeilToInt32((Style.BodyStart - GridTolerance + Style.PieceStart) / RailLength);
		for (;; ++GridIndex)
		{
			const double Distance = GridIndex * RailLength - Style.PieceStart;
			if (Distance >= Style.BodyEnd - GridTolerance)
			{
				return;
			}
			if (Style.GetLook(Distance) != EShieldRailLook::Built || Style.GetIsOn(EShieldRailRangeKind::Paved, Distance) ||
				ShieldRailLayoutParts::GetIsInAny(Style.JunctionParts, Distance))
			{
				continue;
			}
			const double Yaw = Style.Curve->GetYawAt(Distance);
			const FVector Aside(ShieldRailMath::GetRight(Yaw) * ShieldRailKit::HalfGauge, 0.0);
			const FVector Location = Style.Curve->GetLocation(Distance);
			const double Slope = ShieldRailLayoutParts::GetSlope(*Style.Curve, Distance);
			OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
				EShieldRailPieceType::JointBar, EShieldRailLook::Built, Location - Aside, Yaw, Slope));
			OutPieces.Add(ShieldRailLayoutParts::MakeDetail(
				EShieldRailPieceType::JointBar, EShieldRailLook::Built, Location + Aside, Yaw, Slope));
		}
	}

	/** Adds the thrown sleepers and scraps, about one heap for every section that is cut. */
	void AddDebris(const FStretchStyle& Style, const double From, const double To, TArray<FShieldRailPiece>& OutPieces)
	{
		if (To - From < SmallestCutForDebris)
		{
			return;
		}
		const int32 HeapCount = FMath::Max(1, FMath::RoundToInt32((To - From) / ShieldRailKit::RepairSectionLength));
		for (int32 HeapIndex = 0; HeapIndex < HeapCount; ++HeapIndex)
		{
			const double Distance = From + (To - From) * (HeapIndex + 0.5) / HeapCount;
			const bool bIsEven =
				FMath::RoundToInt32((Distance + Style.PieceStart) / ShieldRailKit::PieceLength) % 2 == 0;
			OutPieces.Add(ShieldRailLayoutParts::MakeDetailOnTrack(
				bIsEven ? EShieldRailPieceType::CutDebris_A : EShieldRailPieceType::CutDebris_B, Style.Look, *Style.Curve,
				Distance, false));
		}
	}

	void AddCutPieces(const FStretchStyle& Style, TArray<FShieldRailPiece>& OutPieces)
	{
		using namespace ShieldRailLayoutParts;
		for (const FVector2D& Cut : Style.MarkedParts)
		{
			const double From = FMath::Max(Cut.X, Style.BodyStart);
			const double To = FMath::Min(Cut.Y, Style.BodyEnd);
			if (To - From < SmallestPart)
			{
				continue;
			}
			// Each end sits on the last good point and is broken towards the cut.
			if (Cut.X > Style.BodyStart + CutEndMargin)
			{
				OutPieces.Add(MakeDetailOnTrack(EShieldRailPieceType::CutEnd_A, Style.Look, *Style.Curve, From, false));
			}
			if (Cut.Y < Style.BodyEnd - CutEndMargin)
			{
				OutPieces.Add(MakeDetailOnTrack(EShieldRailPieceType::CutEnd_B, Style.Look, *Style.Curve, To, true));
			}
			AddDebris(Style, From, To, OutPieces);
		}
	}

	/** Adds the ramps where plates end on gravel, which face the gravel, and the sills at a platform's edge. */
	void AddRangeEnds(const FStretchStyle& Style, TArray<FShieldRailPiece>& OutPieces)
	{
		using namespace ShieldRailLayoutParts;
		for (const FShieldRailTrackRange& Range : Style.Ranges)
		{
			const FVector2D Ends(Range.StartDistance, Range.EndDistance);
			for (int32 EndIndex = 0; EndIndex < 2; ++EndIndex)
			{
				const double Distance = Ends[EndIndex];
				const bool bIsStart = EndIndex == 0;
				if (Distance < Style.BodyStart + SmallestPart || Distance > Style.BodyEnd - SmallestPart)
				{
					continue;
				}
				if (Range.Kind == EShieldRailRangeKind::Paved && Style.GetLook(Distance) != EShieldRailLook::Cut)
				{
					OutPieces.Add(MakeDetailOnTrack(
						EShieldRailPieceType::BedPavedEnd, Style.Look, *Style.Curve, Distance, bIsStart,
						Style.BedHeightOffset));
				}
				if (Range.Kind == EShieldRailRangeKind::Slab)
				{
					// Faces into the platform, and stays level with it where the track outside climbs.
					const double Yaw = Style.Curve->GetYawAt(Distance) + (bIsStart ? 0.0 : UE_DOUBLE_PI);
					OutPieces.Add(MakeDetail(
						EShieldRailPieceType::PlatformEntry, Style.Look, Style.Curve->GetLocation(Distance), Yaw));
				}
			}
		}
	}

	void AddStretchPieces(
		const FStretchStyle& Style, const FShieldRailLayoutOptions& Options, TArray<FShieldRailPiece>& OutPieces)
	{
		AddBedAndRails(Style, OutPieces);
		AddSleepers(Style, Options, OutPieces);
		AddRangeEnds(Style, OutPieces);
		if (Options.bHasSmallDetails)
		{
			AddJointBars(Style, OutPieces);
		}
		if (Style.MarkedLook == EShieldRailLook::Cut)
		{
			AddCutPieces(Style, OutPieces);
		}
	}

	/** @brief Which parts of each stretch the junctions take over. */
	struct FJunctionClaims
	{
		// Junction lays bends here instead of the stretch.
		TMap<int32, TArray<FVector2D>> Bends;
		// Junction lays the sleepers here.
		TMap<int32, TArray<FVector2D>> Sleepers;
	};

	void AddClaim(
		const FShieldRailArm& Arm, const double From, const double To, TMap<int32, TArray<FVector2D>>& OutClaims)
	{
		for (const FShieldRailArmSpan& Span : Arm.Spans)
		{
			const double SpanFrom = FMath::Max(From, Span.ArmStart) - Span.ArmStart;
			const double SpanTo = FMath::Min(To, Span.ArmStart + Span.Length) - Span.ArmStart;
			if (SpanTo - SpanFrom > 1.0e-6)
			{
				OutClaims.FindOrAdd(Span.StretchId).Add(
					Span.bRunsOutward
						? FVector2D(SpanFrom, SpanTo)
						: FVector2D(Span.Length - SpanTo, Span.Length - SpanFrom));
			}
		}
	}

	FJunctionClaims GetClaims(const FShieldRailNetwork& Network, const FShieldRailJunctionSolver& Solver)
	{
		FJunctionClaims Claims;
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
			if (Junction == nullptr || Solver.GetIsDrawnByOther(Node.Id))
			{
				continue;
			}
			for (const FShieldRailCrossingOver& Crossing : Solver.GetCrossingsOver(*Junction))
			{
				for (int32 ArmIndex = 0; ArmIndex < Crossing.PassingArms.Num(); ++ArmIndex)
				{
					AddClaim(Crossing.PassingArms[ArmIndex], 0.0, Crossing.Reaches[ArmIndex], Claims.Sleepers);
				}
			}
			const TArray<double> Zones = Solver.GetSleeperZones(*Junction);
			for (int32 ArmIndex = 0; ArmIndex < Zones.Num(); ++ArmIndex)
			{
				const FShieldRailArm& Arm = Junction->GetArms()[ArmIndex];
				const double BendStart = Junction->SmallestTrims[ArmIndex];
				AddClaim(Arm, 0.0, BendStart, Claims.Bends);
				AddClaim(Arm, BendStart, Zones[ArmIndex], Claims.Sleepers);
			}
		}
		return Claims;
	}

	/** @return How far from a node the first sleeper of a stretch lies. */
	double GetFirstSleeperDistance(const FShieldRailNetwork& Network, const FShieldRailStretchEnd& End)
	{
		const FShieldRailStretch* Stretch = Network.FindStretch(End.StretchId);
		const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : Network.FindTrack(Stretch->TrackId);
		if (Track == nullptr)
		{
			return ShieldRailKit::SleeperSpacing;
		}
		const double Length = Stretch->Curve.GetLength();
		const TArray<ShieldRailLayoutParts::FSleeperSpot> Spots = ShieldRailLayoutParts::GetSleeperSpots(
			Track->Phase + Stretch->TrackStart, 0.0, Length);
		if (Spots.IsEmpty())
		{
			return ShieldRailKit::SleeperSpacing;
		}
		return End.bAtStart ? Spots[0].Distance : Length - Spots.Last().Distance;
	}

	/** @return How much of an end has to stay free of sleepers, for those of the track that runs on there. */
	double GetSleeperMargin(
		const FShieldRailNetwork& Network, const FShieldRailJunctionSolver& Solver, const FShieldRailStretch& Stretch,
		const bool bAtStart)
	{
		const int32 NodeId = bAtStart ? Stretch.StartNodeId : Stretch.EndNodeId;
		const TArray<FShieldRailStretchEnd>& Ends = Solver.GetEnds(NodeId);
		if (Ends.Num() != 2 || Solver.FindJunction(NodeId) != nullptr)
		{
			return 0.0;
		}
		const FShieldRailStretchEnd& Other = Ends[0].StretchId == Stretch.Id ? Ends[1] : Ends[0];
		const FShieldRailStretch* OtherStretch = Network.FindStretch(Other.StretchId);
		// Within one track the grid runs on; between two the older one keeps its sleepers.
		if (OtherStretch == nullptr || OtherStretch->TrackId >= Stretch.TrackId)
		{
			return 0.0;
		}
		return FMath::Max(0.0, SmallestSleeperGap - GetFirstSleeperDistance(Network, Other));
	}

	FStretchStyle MakeStyle(
		const FShieldRailNetwork& Network, const FShieldRailJunctionSolver& Solver, const FShieldRailStretch& Stretch,
		const FShieldRailTrack& Track, const FJunctionClaims& Claims)
	{
		const double Length = Stretch.Curve.GetLength();
		FStretchStyle Style;
		Style.Curve = &Stretch.Curve;
		Style.Look = Track.bIsBuilt ? EShieldRailLook::Built : EShieldRailLook::Planned;
		Style.MarkedParts = Network.GetCutsOnStretch(Stretch);
		Style.Ranges = Track.Ranges;
		for (FShieldRailTrackRange& Range : Style.Ranges)
		{
			Range.StartDistance -= Stretch.TrackStart;
			Range.EndDistance -= Stretch.TrackStart;
		}
		Style.PieceStart = Track.Phase + Stretch.TrackStart;
		Style.BedHeightOffset = (Track.Id % BedHeightCount) * BedHeightStep;
		Style.BodyEnd = Length;
		if (const TArray<FVector2D>* Bends = Claims.Bends.Find(Stretch.Id))
		{
			for (const FVector2D& Bend : *Bends)
			{
				Style.BodyStart = Bend.X < SmallestPart ? FMath::Max(Style.BodyStart, Bend.Y) : Style.BodyStart;
				Style.BodyEnd = Bend.Y > Length - SmallestPart ? FMath::Min(Style.BodyEnd, Bend.X) : Style.BodyEnd;
			}
		}
		Style.BodyEnd = Style.BodyEnd - Style.BodyStart < SmallestPart ? Style.BodyStart : Style.BodyEnd;
		if (const TArray<FVector2D>* Sleepers = Claims.Sleepers.Find(Stretch.Id))
		{
			Style.JunctionParts = *Sleepers;
		}
		Style.FirstSleeper = GetSleeperMargin(Network, Solver, Stretch, true);
		Style.LastSleeper = Length - GetSleeperMargin(Network, Solver, Stretch, false);
		return Style;
	}

	void AddDeadEnd(
		const FShieldRailJunctionSolver& Solver, const FShieldRailStretch& Stretch, const FStretchStyle& Style,
		const bool bAtStart, TArray<FShieldRailPiece>& OutPieces)
	{
		using namespace ShieldRailLayoutParts;
		if (Solver.GetEnds(bAtStart ? Stretch.StartNodeId : Stretch.EndNodeId).Num() != 1)
		{
			return;
		}
		const double Length = Stretch.Curve.GetLength();
		const double Distance = bAtStart ? 0.0 : Length;
		OutPieces.Add(MakeDetailOnTrack(
			EShieldRailPieceType::BufferStop, Style.Look, Stretch.Curve, Distance, bAtStart));
		// On a platform there is no gravel to round off.
		if (not Style.GetIsOn(EShieldRailRangeKind::Slab, bAtStart ? SmallestPart : Length - SmallestPart))
		{
			OutPieces.Add(MakeDetailOnTrack(
				EShieldRailPieceType::BedEnd, Style.Look, Stretch.Curve, Distance, bAtStart, Style.BedHeightOffset));
		}
	}
}

uint64 FShieldRailPiece::GetKey() const
{
	// Round numbers are common, so the rounding edge is put where they are not.
	constexpr double RoundingShift = 0.0137;
	constexpr double UnitsPerCentimetre = 10.0;
	constexpr double UnitsPerScale = 1000.0;
	TArray<int64, TInlineAllocator<24>> Values;
	const auto AddValue = [&Values](const double Value, const double Units)
	{
		Values.Add(FMath::FloorToInt64((Value + RoundingShift) * Units));
	};
	const auto AddVector = [&AddValue](const FVector& Vector, const double Units)
	{
		AddValue(Vector.X, Units);
		AddValue(Vector.Y, Units);
		AddValue(Vector.Z, Units);
	};
	Values.Add(static_cast<int64>(Type));
	Values.Add(static_cast<int64>(Look));
	if (bIsBent)
	{
		AddVector(Start, UnitsPerCentimetre);
		AddVector(StartTangent, UnitsPerCentimetre);
		AddVector(End, UnitsPerCentimetre);
		AddVector(EndTangent, UnitsPerCentimetre);
		AddVector(FVector(StartScale, 0.0), UnitsPerScale);
		AddVector(FVector(EndScale, 0.0), UnitsPerScale);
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

TArray<FShieldRailPiece> ShieldRailLayout::MakeLayout(
	const FShieldRailNetwork& Network, const FShieldRailLayoutOptions& Options)
{
	using namespace ShieldRailLayoutPrivate;
	TArray<FShieldRailPiece> Pieces;
	const FShieldRailJunctionSolver Solver(Network);
	const FJunctionClaims Claims = GetClaims(Network, Solver);
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		if (Track == nullptr)
		{
			continue;
		}
		const FStretchStyle Style = MakeStyle(Network, Solver, Stretch, *Track, Claims);
		AddStretchPieces(Style, Options, Pieces);
		// A supply line comes out of a tunnel, without a buffer stop.
		if (Track->Source != EShieldRailTrackSource::Supply)
		{
			AddDeadEnd(Solver, Stretch, Style, true, Pieces);
		}
		AddDeadEnd(Solver, Stretch, Style, false, Pieces);
	}
	for (const FShieldRailNode& Node : Network.GetNodes())
	{
		const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
		if (Junction != nullptr && not Solver.GetIsDrawnByOther(Node.Id))
		{
			FShieldRailJunctionLayout JunctionLayout(
				Network, *Junction, Solver.GetSleeperZones(*Junction), Solver.GetCrossingsOver(*Junction));
			JunctionLayout.AddPieces(Pieces);
		}
	}
	return Pieces;
}

TArray<FShieldRailPiece> ShieldRailLayout::MakeRefusedLayout(
	const FShieldRailCurve& Curve, const TArray<FShieldRailFailure>& Failures)
{
	using namespace ShieldRailLayoutPrivate;
	TArray<FShieldRailPiece> Pieces;
	if (Curve.Segments.IsEmpty())
	{
		return Pieces;
	}
	FStretchStyle Style;
	Style.Curve = &Curve;
	Style.Look = EShieldRailLook::Planned;
	Style.MarkedLook = EShieldRailLook::Refused;
	Style.bIsBedMarked = true;
	Style.BodyEnd = Curve.GetLength();
	Style.LastSleeper = Style.BodyEnd;
	for (const FShieldRailFailure& Failure : Failures)
	{
		Style.MarkedParts.Add(FVector2D(Failure.StartDistance, Failure.EndDistance));
	}
	if (Failures.IsEmpty())
	{
		// Nothing to point at, so all of it is refused.
		Style.MarkedParts.Add(FVector2D(0.0, Style.BodyEnd + SmallestPart));
	}
	FShieldRailLayoutOptions Options;
	Options.bHasSmallDetails = false;
	AddStretchPieces(Style, Options, Pieces);
	return Pieces;
}
