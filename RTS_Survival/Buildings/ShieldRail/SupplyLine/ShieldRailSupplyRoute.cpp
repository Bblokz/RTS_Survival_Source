// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSupplyRoute.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailDetour.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPaths.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailSupply, Log, All);

namespace ShieldRailSupplyRoutePrivate
{
	constexpr double CellSize = 500.0;
	constexpr int32 LargestVisitCount = 24000;
	// Between the back of the tunnel and the edge of the map.
	constexpr double EdgeGap = 100.0;
	// The last straight, before the mouth of the tunnel.
	constexpr double StraightBeforeTunnel = 1600.0;
	constexpr double LockedBeforeTunnel = 600.0;
	// Near the plate it may not turn back.
	constexpr double TurnRoom = 2600.0;
	constexpr double ShortestOutside = 2500.0;
	// Beside other track it costs more, so that it goes over it by the shortest way.
	constexpr double TrackReach = 750.0;
	constexpr double CostNearTrack = 6.0;
	// From this slope on the way costs more, and past the other one it does not go.
	constexpr double GentleSlope = 0.06;
	constexpr double SteepestSlope = 0.35;
	constexpr double CostPerSlope = 50.0;
	constexpr double LineSlope = 0.09;
	constexpr double LineStep = 150.0;
	constexpr double SolidClearance = 80.0;

	/** @brief Where the line enters the tunnel, and the direction it has there. */
	struct FMouth
	{
		FVector2D Place = FVector2D::ZeroVector;
		FVector2D Outward = FVector2D(1.0, 0.0);
	};

	/** @brief A square of the search. */
	struct FVisit
	{
		double Cost = UE_DOUBLE_BIG_NUMBER;
		FIntPoint Previous = FIntPoint::ZeroValue;
		bool bIsDone = false;
	};

	struct FOpenSquare
	{
		FIntPoint Square;
		double Guess = 0.0;

		bool operator<(const FOpenSquare& Other) const { return Guess < Other.Guess; }
	};

	/** @brief Finds the way from a plate to the edge of the map over squares, and makes a curve of it. */
	class FRouteFinder
	{
	public:
		FRouteFinder(const FShieldRailRegion& InRegion, const TArray<FShieldRailRegion>& AllRegions,
		             const FShieldRailTerrain& InTerrain, const FShieldRailNetwork& InNetwork);

		/**
		 * @param Lead How far it runs straight on from the plate.
		 * @param SpareRoom On top of the smallest clearance.
		 * @param bTakesAnyEnd Ends as near to the edge as it gets.
		 * @param OutCurve From the inner end of the spur to the end in the tunnel, without heights.
		 */
		bool FindCurve(double Lead, double SpareRoom, bool bTakesAnyEnd, FShieldRailCurve& OutCurve);
		double GetLengthOnPlate() const { return M_LengthOnPlate; }
		/** Level on the plate, at the height of the track it crosses, and along the ground elsewhere. */
		bool SetHeights(FShieldRailCurve& InOutCurve) const;

	private:
		const FShieldRailRegion& Region;
		const FShieldRailTerrain& Terrain;
		const FShieldRailNetwork& Network;
		FBox2D M_Map = FBox2D(ForceInit);
		FVector2D M_InnerEnd;
		FVector2D M_Outward;
		double M_LengthOnPlate = 0.0;
		TArray<FShieldRailObstacle> M_Obstacles;
		FShieldRailClearances M_Strict;
		FShieldRailClearances M_Solid;
		FShieldRailClearances M_Tracks;
		// Of the search that runs.
		FShieldRailClearances M_Wide;
		FVector2D M_Start;
		TMap<FIntPoint, FVisit> M_Visits;

		FVector2D GetPoint(const FIntPoint& Square) const { return M_Start + FVector2D(Square) * CellSize; }
		void AddTracks();
		double GetRoomToEdge(const FVector2D& Point, FVector2D& OutOutward) const;
		bool GetIsLineFree(const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To) const;
		bool GetHasRoomForTunnel(const FMouth& Mouth) const;
		TOptional<FMouth> FindMouth(const FVector2D& Point) const;
		bool GetMayEnter(const FVector2D& Point) const;
		double GetStepCost(const FVector2D& From, const FVector2D& To) const;
		TOptional<FIntPoint> Search(FMouth& OutMouth);
		TOptional<FIntPoint> FindNearestEnd(FMouth& OutMouth) const;
		TArray<FVector2D> GetLine(const FIntPoint& Last) const;
		bool GetCanGoStraight(const FVector2D& From, const FVector2D& To) const;
	};

	FRouteFinder::FRouteFinder(
		const FShieldRailRegion& InRegion, const TArray<FShieldRailRegion>& AllRegions,
		const FShieldRailTerrain& InTerrain, const FShieldRailNetwork& InNetwork)
		: Region(InRegion)
		, Terrain(InTerrain)
		, Network(InNetwork)
	{
		M_InnerEnd = ShieldRailSpur::GetInnerEnd(Region);
		M_Outward = FVector2D(1.0, 0.0).GetRotated(Region.YawDegrees);
		M_LengthOnPlate = Region.HalfExtent.X - FVector2D::DotProduct(M_InnerEnd - Region.Centre, M_Outward);
		M_Obstacles = Terrain.BlockedAreas;
		if (Terrain.WholeMap.IsValid())
		{
			M_Map = Terrain.WholeMap->PlayArea;
			M_Obstacles.Append(Terrain.WholeMap->BlockedAreas);
		}
		if (not M_Map.bIsValid || not M_Map.IsInside(Region.Centre))
		{
			const FVector2D Half(ShieldRailSupplyRoute::DefaultMapHalfSize);
			M_Map = FBox2D(Region.Centre - Half, Region.Centre + Half);
		}
		for (const FShieldRailRegion& Other : AllRegions)
		{
			M_Obstacles.Add(Other.GetOutline());
		}
		M_Strict.Add(M_Obstacles, ShieldRailDetour::Clearance);
		M_Solid.Add(M_Obstacles, SolidClearance);
		AddTracks();
	}

	void FRouteFinder::AddTracks()
	{
		constexpr double PieceLength = 500.0;
		TArray<FShieldRailObstacle> Pieces;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			const double Length = Stretch.Curve.GetLength();
			const int32 PieceCount = FMath::Max(1, FMath::CeilToInt32(Length / PieceLength));
			for (int32 Piece = 0; Piece < PieceCount; ++Piece)
			{
				Pieces.Add(FShieldRailObstacle::MakePolygon({
					Stretch.Curve.GetPoint(Length * Piece / PieceCount),
					Stretch.Curve.GetPoint(Length * (Piece + 1) / PieceCount)
				}));
			}
		}
		M_Tracks.Add(Pieces, TrackReach);
	}

	/** @return How far it is to the nearest side of the map; negative outside. */
	double FRouteFinder::GetRoomToEdge(const FVector2D& Point, FVector2D& OutOutward) const
	{
		const double Rooms[] = {M_Map.Max.X - Point.X, Point.X - M_Map.Min.X, M_Map.Max.Y - Point.Y, Point.Y - M_Map.Min.Y};
		const FVector2D Sides[] = {{1.0, 0.0}, {-1.0, 0.0}, {0.0, 1.0}, {0.0, -1.0}};
		int32 Nearest = 0;
		for (int32 Side = 1; Side < UE_ARRAY_COUNT(Rooms); ++Side)
		{
			Nearest = Rooms[Side] < Rooms[Nearest] ? Side : Nearest;
		}
		OutOutward = Sides[Nearest];
		return Rooms[Nearest];
	}

	bool FRouteFinder::GetIsLineFree(
		const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To) const
	{
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / LineStep));
		for (int32 Step = 0; Step <= StepCount; ++Step)
		{
			if (not Clearances.GetIsFree(FMath::Lerp(From, To, static_cast<double>(Step) / StepCount)))
			{
				return false;
			}
		}
		return true;
	}

	bool FRouteFinder::GetHasRoomForTunnel(const FMouth& Mouth) const
	{
		using namespace ShieldRailSupplyRoute;
		const FVector2D Side(-Mouth.Outward.Y, Mouth.Outward.X);
		for (const double Aside : {-1.0, -0.5, 0.0, 0.5, 1.0})
		{
			const FVector2D From = Mouth.Place + Side * (Aside * TunnelHalfWidth);
			const FVector2D To = From + Mouth.Outward * TunnelDepth;
			if (not GetIsLineFree(M_Solid, From, To) || not GetIsLineFree(M_Tracks, From, To))
			{
				return false;
			}
		}
		return true;
	}

	/** @return The mouth straight on to the nearest side of the map; unset when that is too far, or not free. */
	TOptional<FMouth> FRouteFinder::FindMouth(const FVector2D& Point) const
	{
		constexpr double InsideEdge = ShieldRailSupplyRoute::TunnelDepth + EdgeGap;
		FMouth Mouth;
		const double Room = GetRoomToEdge(Point, Mouth.Outward);
		const double Straight = Room - InsideEdge;
		if (Straight > StraightBeforeTunnel + CellSize || Straight < StraightBeforeTunnel - CellSize)
		{
			return {};
		}
		Mouth.Place = Point + Mouth.Outward * Straight;
		const bool bIsFree = GetIsLineFree(M_Strict, Point, Mouth.Place) && GetIsLineFree(M_Tracks, Point, Mouth.Place) &&
			GetHasRoomForTunnel(Mouth);
		return bIsFree ? TOptional<FMouth>(Mouth) : TOptional<FMouth>();
	}

	bool FRouteFinder::GetMayEnter(const FVector2D& Point) const
	{
		FVector2D Outward;
		const FVector2D FromStart = Point - M_Start;
		const bool bTurnsBack = FromStart.Size() < TurnRoom && FVector2D::DotProduct(FromStart, M_Outward) < 0.0;
		return not bTurnsBack && M_Wide.GetIsFree(Point) &&
			GetRoomToEdge(Point, Outward) > ShieldRailSupplyRoute::TunnelDepth + EdgeGap;
	}

	double FRouteFinder::GetStepCost(const FVector2D& From, const FVector2D& To) const
	{
		const double Distance = FVector2D::Distance(From, To);
		const double Slope = FMath::Abs(Terrain.GetGroundHeight(To) - Terrain.GetGroundHeight(From)) / Distance;
		if (Slope > SteepestSlope)
		{
			return -1.0;
		}
		const double TrackFactor = M_Tracks.GetIsFree(To) ? 1.0 : CostNearTrack;
		return Distance * (TrackFactor + FMath::Max(0.0, Slope - GentleSlope) * CostPerSlope);
	}

	/** @return The square from which it runs straight into its tunnel. */
	TOptional<FIntPoint> FRouteFinder::Search(FMouth& OutMouth)
	{
		M_Visits.Reset();
		const auto GetGuess = [this](const FVector2D& Point)
		{
			FVector2D Outward;
			constexpr double GoalRoom =
				ShieldRailSupplyRoute::TunnelDepth + EdgeGap + StraightBeforeTunnel + CellSize;
			return FMath::Max(0.0, GetRoomToEdge(Point, Outward) - GoalRoom);
		};
		TArray<FOpenSquare> Open;
		if (not GetMayEnter(M_Start))
		{
			return {};
		}
		M_Visits.Add(FIntPoint::ZeroValue).Cost = 0.0;
		Open.HeapPush({FIntPoint::ZeroValue, GetGuess(M_Start)});
		int32 VisitCount = 0;
		while (not Open.IsEmpty() && VisitCount < LargestVisitCount)
		{
			FOpenSquare Next;
			Open.HeapPop(Next, EAllowShrinking::No);
			FVisit& Visit = M_Visits[Next.Square];
			if (Visit.bIsDone)
			{
				continue;
			}
			Visit.bIsDone = true;
			++VisitCount;
			const double Cost = Visit.Cost;
			const FVector2D Here = GetPoint(Next.Square);
			if (const TOptional<FMouth> Mouth = FindMouth(Here); Mouth.IsSet())
			{
				OutMouth = Mouth.GetValue();
				return Next.Square;
			}
			for (int32 StepX = -1; StepX <= 1; ++StepX)
			{
				for (int32 StepY = -1; StepY <= 1; ++StepY)
				{
					const FIntPoint Square = Next.Square + FIntPoint(StepX, StepY);
					const FVisit* Known = M_Visits.Find(Square);
					const FVector2D There = GetPoint(Square);
					if (Square == Next.Square || (Known != nullptr && Known->bIsDone) || not GetMayEnter(There))
					{
						continue;
					}
					const double StepCost = GetStepCost(Here, There);
					if (StepCost < 0.0 || (Known != nullptr && Known->Cost <= Cost + StepCost))
					{
						continue;
					}
					FVisit& Better = M_Visits.FindOrAdd(Square);
					Better.Cost = Cost + StepCost;
					Better.Previous = Next.Square;
					Open.HeapPush({Square, Better.Cost + GetGuess(There)});
				}
			}
		}
		return {};
	}

	/** For a base that is shut in: of all squares it can get to, the one nearest to the edge with room for the tunnel. */
	TOptional<FIntPoint> FRouteFinder::FindNearestEnd(FMouth& OutMouth) const
	{
		TOptional<FIntPoint> Best;
		double NearestToEdge = UE_DOUBLE_BIG_NUMBER;
		for (const TPair<FIntPoint, FVisit>& Visit : M_Visits)
		{
			const FVector2D Here = GetPoint(Visit.Key);
			FMouth Mouth;
			const double Room = GetRoomToEdge(Here, Mouth.Outward);
			if (not Visit.Value.bIsDone || Visit.Value.Cost < ShortestOutside || Room >= NearestToEdge)
			{
				continue;
			}
			Mouth.Outward = (Here - GetPoint(Visit.Value.Previous)).GetSafeNormal();
			Mouth.Place = Here + Mouth.Outward * LockedBeforeTunnel;
			if (GetIsLineFree(M_Strict, Here, Mouth.Place) && GetHasRoomForTunnel(Mouth))
			{
				NearestToEdge = Room;
				Best = Visit.Key;
				OutMouth = Mouth;
			}
		}
		return Best;
	}

	bool FRouteFinder::GetCanGoStraight(const FVector2D& From, const FVector2D& To) const
	{
		if (not GetIsLineFree(M_Wide, From, To) || not GetIsLineFree(M_Tracks, From, To))
		{
			return false;
		}
		const double Length = FVector2D::Distance(From, To);
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / CellSize));
		double Last = Terrain.GetGroundHeight(From);
		for (int32 Step = 1; Step <= StepCount; ++Step)
		{
			const double Height = Terrain.GetGroundHeight(FMath::Lerp(From, To, static_cast<double>(Step) / StepCount));
			if (FMath::Abs(Height - Last) > LineSlope * Length / StepCount)
			{
				return false;
			}
			Last = Height;
		}
		return true;
	}

	/** @return The corners of the way to a square, the start first. */
	TArray<FVector2D> FRouteFinder::GetLine(const FIntPoint& Last) const
	{
		TArray<FVector2D> Squares = {GetPoint(Last)};
		for (FIntPoint Square = Last; Square != FIntPoint::ZeroValue;)
		{
			Square = M_Visits[Square].Previous;
			Squares.Insert(GetPoint(Square), 0);
		}
		TArray<FVector2D> Line = {Squares[0]};
		for (int32 Index = 1; Index + 1 < Squares.Num(); ++Index)
		{
			if (not GetCanGoStraight(Line.Last(), Squares[Index + 1]))
			{
				Line.Add(Squares[Index]);
			}
		}
		if (Squares.Num() > 1)
		{
			Line.Add(Squares.Last());
		}
		return Line;
	}

	bool FRouteFinder::FindCurve(
		const double Lead, const double SpareRoom, const bool bTakesAnyEnd, FShieldRailCurve& OutCurve)
	{
		const FVector2D Edge = M_InnerEnd + M_Outward * M_LengthOnPlate;
		M_Start = Edge + M_Outward * Lead;
		M_Wide = FShieldRailClearances();
		M_Wide.Add(M_Obstacles, ShieldRailDetour::Clearance + SpareRoom);
		// The plate itself is not in its own way.
		constexpr double PastEdge = ShieldRailDetour::Clearance + 20.0;
		if (not GetIsLineFree(M_Strict, Edge + M_Outward * PastEdge, M_Start))
		{
			return false;
		}
		FMouth Mouth;
		TOptional<FIntPoint> Last = Search(Mouth);
		if (not Last.IsSet() && bTakesAnyEnd)
		{
			Last = FindNearestEnd(Mouth);
		}
		if (not Last.IsSet())
		{
			return false;
		}
		// Only between the plate and the tunnel: a wide bend would begin under the crane or end in the tunnel.
		const double LengthAtTunnel = ShieldRailSupplyRoute::LengthInTunnel + LockedBeforeTunnel;
		const FVector2D End = Mouth.Place + Mouth.Outward * ShieldRailSupplyRoute::LengthInTunnel;
		const FVector2D BeforeTunnel = End - Mouth.Outward * LengthAtTunnel;
		TArray<FVector2D> Line = {Edge};
		Line.Append(GetLine(Last.GetValue()));
		Line.Add(BeforeTunnel);
		FShieldRailSmoothing Smoothing;
		Smoothing.StartYaw = FMath::Atan2(M_Outward.Y, M_Outward.X);
		Smoothing.StartLead = Lead;
		Smoothing.EndYaw = FMath::Atan2(Mouth.Outward.Y, Mouth.Outward.X);
		TArray<FShieldRailFailure> Failures;
		FShieldRailCurve Between;
		if (not ShieldRailPaths::MakeSmoothCurve(Line, Smoothing, Between, Failures) || not Failures.IsEmpty())
		{
			return false;
		}
		OutCurve = FShieldRailCurve::MakeStraight(M_InnerEnd, Edge);
		OutCurve.Append(Between);
		OutCurve.Append(FShieldRailCurve::MakeStraight(BeforeTunnel, End));
		OutCurve.MergeSplitSegments();
		FShieldRailDetourRules Rules;
		Rules.StartLocked = M_LengthOnPlate + Lead;
		Rules.EndLocked = LengthAtTunnel;
		double FreeLength = 0.0;
		return ShieldRailDetour::GoRound(M_Strict, Rules, OutCurve, FreeLength);
	}

	bool FRouteFinder::SetHeights(FShieldRailCurve& InOutCurve) const
	{
		constexpr double SameSpot = 50.0;
		TArray<TPair<double, double>> Fixed;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			for (const FShieldRailCurveCrossing& Crossing : FShieldRailCurve::GetCrossings(InOutCurve, Stretch.Curve))
			{
				if (Crossing.FirstDistance > M_LengthOnPlate + SameSpot)
				{
					Fixed.Emplace(Crossing.FirstDistance, Stretch.Curve.GetHeight(Crossing.SecondDistance));
				}
			}
		}
		Fixed.Sort([](const TPair<double, double>& Left, const TPair<double, double>& Right) { return Left.Key < Right.Key; });
		const double Length = InOutCurve.GetLength();
		const double Floor = Terrain.GetGroundHeight(M_InnerEnd);
		FShieldRailCurve Whole = InOutCurve.GetPart(0.0, M_LengthOnPlate);
		Whole.Knots = {{0.0, Floor, Floor}, {M_LengthOnPlate, Floor, Floor}};
		double From = M_LengthOnPlate;
		TOptional<double> Height(Floor);
		TArray<FShieldRailFailure> Failures;
		const auto AddPart = [&](const double To, const TOptional<double>& EndHeight)
		{
			FShieldRailCurve Part = InOutCurve.GetPart(From, To);
			ShieldRailPaths::SetHeights(Terrain, Height, EndHeight, Part, Failures);
			Whole.Append(Part);
			From = To;
			Height = EndHeight;
		};
		for (const TPair<double, double>& Spot : Fixed)
		{
			// Two stretches of one track both end at the same crossing.
			if (Spot.Key > From + SameSpot)
			{
				AddPart(Spot.Key, Spot.Value);
			}
		}
		AddPart(Length, TOptional<double>());
		InOutCurve = MoveTemp(Whole);
		InOutCurve.MergeSplitSegments();
		return Failures.IsEmpty();
	}

	bool GetEndsAt(const FShieldRailNetwork& Network, const FShieldRailTrack& Track, const FVector2D& Point)
	{
		const FShieldRailStretch* Last = Network.FindStretchOnTrack(Track.Id, Track.Length);
		return Last != nullptr && FVector2D::Distance(Last->Curve.GetPoint(Last->Curve.GetLength()), Point) <
			ShieldRailRules::SamePointTolerance;
	}

	EShieldRailRefusal AddToNetwork(
		const FRouteFinder& Finder, const FShieldRailCurve& Curve, const FShieldRailJoin& InnerEnd,
		FShieldRailNetwork& InOutNetwork)
	{
		const double Length = Curve.GetLength();
		FShieldRailNewTrack NewTrack;
		NewTrack.Source = EShieldRailTrackSource::Supply;
		NewTrack.EndJoin = InnerEnd;
		int32 TrackId = INDEX_NONE;
		const EShieldRailRefusal Refusal = InOutNetwork.AddTrack(Curve.GetReversed(), NewTrack, TrackId);
		if (Refusal == EShieldRailRefusal::None)
		{
			InOutNetwork.SetTrackRanges(TrackId, {
				FShieldRailTrackRange{EShieldRailRangeKind::Slab, Length - Finder.GetLengthOnPlate(), Length}
			});
		}
		return Refusal;
	}
}

const FShieldRailTrack* ShieldRailSupplyRoute::Find(const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	if (not Region.bHasSupplyLine)
	{
		return nullptr;
	}
	const FVector2D InnerEnd = ShieldRailSpur::GetInnerEnd(Region);
	return Network.GetTracks().FindByPredicate([&Network, &InnerEnd](const FShieldRailTrack& Track)
	{
		return Track.Source == EShieldRailTrackSource::Supply &&
			ShieldRailSupplyRoutePrivate::GetEndsAt(Network, Track, InnerEnd);
	});
}

FShieldRailJoin ShieldRailSupplyRoute::FindOpenEnd(const FShieldRailNetwork& Network, const FVector2D& Point)
{
	for (const FShieldRailNode& Node : Network.GetNodes())
	{
		if (FVector2D::Distance(FVector2D(Node.Location), Point) < ShieldRailRules::SamePointTolerance &&
			Network.GetEndsAtNode(Node.Id).Num() == 1)
		{
			return FShieldRailJoin::MakeNode(Node.Id);
		}
	}
	return FShieldRailJoin();
}

void ShieldRailSupplyRoute::RemoveLoose(const TArray<FShieldRailRegion>& Regions, FShieldRailNetwork& InOutNetwork)
{
	TArray<int32> Kept;
	for (const FShieldRailRegion& Region : Regions)
	{
		if (const FShieldRailTrack* Track = Find(InOutNetwork, Region))
		{
			Kept.Add(Track->Id);
		}
	}
	for (const FShieldRailTrack& Track : TArray<FShieldRailTrack>(InOutNetwork.GetTracks()))
	{
		if (Track.Source == EShieldRailTrackSource::Supply && not Kept.Contains(Track.Id))
		{
			InOutNetwork.RemoveTrack(Track.Id);
		}
	}
}

EShieldRailRefusal ShieldRailSupplyRoute::Lay(
	const FShieldRailRegion& Region, const TArray<FShieldRailRegion>& AllRegions, const FShieldRailTerrain& Terrain,
	FShieldRailNetwork& InOutNetwork)
{
	using namespace ShieldRailSupplyRoutePrivate;
	if (Find(InOutNetwork, Region) != nullptr)
	{
		return EShieldRailRefusal::None;
	}
	const FShieldRailJoin InnerEnd = FindOpenEnd(InOutNetwork, ShieldRailSpur::GetInnerEnd(Region));
	if (not InnerEnd.GetIsJoined())
	{
		return EShieldRailRefusal::NoSupplyLine;
	}
	const double StartTime = FPlatformTime::Seconds();
	FRouteFinder Finder(Region, AllRegions, Terrain, InOutNetwork);
	EShieldRailRefusal Last = EShieldRailRefusal::NoSupplyLine;
	for (const bool bTakesAnyEnd : {false, true})
	{
		for (const double SpareRoom : {300.0, 120.0, 30.0})
		{
			for (const double Lead : {1500.0, 1100.0})
			{
				FShieldRailCurve Curve;
				if (not Finder.FindCurve(Lead, SpareRoom, bTakesAnyEnd, Curve) || not Finder.SetHeights(Curve))
				{
					continue;
				}
				Last = AddToNetwork(Finder, Curve, InnerEnd, InOutNetwork);
				if (Last == EShieldRailRefusal::None)
				{
					UE_LOG(LogShieldRailSupply, Verbose, TEXT("SHIELD_RAIL_SUPPLY_LINE region=%d metres=%.0f edge=%d ms=%.1f"),
					       Region.Id, Curve.GetLength() / 100.0, bTakesAnyEnd ? 0 : 1,
					       (FPlatformTime::Seconds() - StartTime) * 1000.0);
					return EShieldRailRefusal::None;
				}
			}
		}
	}
	UE_LOG(LogShieldRailSupply, Verbose, TEXT("SHIELD_RAIL_NO_SUPPLY_LINE region=%d reason=%s ms=%.1f"), Region.Id,
	       *StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Last)),
	       (FPlatformTime::Seconds() - StartTime) * 1000.0);
	return EShieldRailRefusal::NoSupplyLine;
}
