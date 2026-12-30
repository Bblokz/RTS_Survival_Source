// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailLinkGenerator.h"

#include "ShieldRailSpur.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "ShieldRailDetour.h"
#include "ShieldRailJunctions.h"
#include "ShieldRailLoopOutline.h"
#include "ShieldRailPaths.h"
#include "SupplyLine/ShieldRailSupplyRoute.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailLinks, Log, All);

namespace ShieldRailLinkGeneratorPrivate
{
	constexpr double Radius = ShieldRailKit::SmallestRadius;
	// A little more than the track needs, because bends cut corners.
	constexpr double WayClearance = ShieldRailKit::BedHalfWidthAtGround + 30.0;
	constexpr double LongestLink = 12000.0;
	// On a plate the track runs along an edge, this far from it.
	constexpr double LaneFromEdge = 650.0;
	// It stops this far from the other side.
	constexpr double LaneEndGap = 600.0;
	constexpr double ShortestLane = 700.0;
	// Half a rail car and some air, between the lane and the building on the plate.
	constexpr double BuildingClearance = 280.0;
	// For running along an edge where no second plate is or can come.
	constexpr double WrongEdgeCost = 1500.0;
	constexpr double SharpestTurn = 1.75;
	constexpr double SharpTurn = 1.7;
	constexpr double SharpTurnCost = 400.0;
	constexpr double TurnCostPerRadian = Radius * 0.35;
	constexpr double LargestTurnForRoom = 2.8;
	constexpr double JoinSpacing = 900.0;
	constexpr int32 LargestTryCount = 40;
	// A way round small things that is not there takes long to rule out.
	constexpr int32 LargestFailedDetourCount = 5;
	// Looks at one obstacle for one step of the way. Counted and not timed, so that the same map gives the same track.
	constexpr int64 LargestLookCount = 6000000;
	constexpr double SlowSeconds = 0.1;
	constexpr double JoinedEndLength = 60.0;
	constexpr double Unreached = 1.0e18;
	constexpr double SmallObstacleRadius = 900.0;

	/** @brief A way for a link to join a track: at which angle, and what that needs. */
	struct FJoinStyle
	{
		double Degrees = 90.0;
		double RoomTowardsStart = 0.0;
		double RoomTowardsEnd = 0.0;
		// Straight before the join.
		double Tail = 0.0;
		double ExtraCost = 0.0;
	};

	// Square with bends both ways is best; the others fit where there is less room.
	constexpr FJoinStyle JoinStyles[] = {
		{90.0, Radius, Radius, 1750.0, 0.0},
		{90.0, Radius, 0.0, 1750.0, 600.0},
		{90.0, 0.0, Radius, 1750.0, 600.0},
		{60.0, 700.0, 0.0, 1400.0, 200.0},
		{120.0, 0.0, 700.0, 1400.0, 200.0},
		{45.0, 500.0, 0.0, 1050.0, 200.0},
		{135.0, 0.0, 500.0, 1050.0, 200.0}
	};

	/** @brief A straight way out of the island; the first corner is at its end. */
	struct FExit
	{
		FVector2D Start = FVector2D::ZeroVector;
		FVector2D Corner = FVector2D::ZeroVector;
		double Yaw = 0.0;
		// How much of it the first bend may use.
		double Straight = 0.0;
		// The platform side or stretch it leaves from.
		int32 SideId = INDEX_NONE;
		FShieldRailJoin Join;
		double LengthOnPlatform = 0.0;
		double ExtraCost = 0.0;
	};

	/** @brief A straight way into the network; the last corner is at its start. */
	struct FApproach
	{
		FVector2D Corner = FVector2D::ZeroVector;
		FVector2D End = FVector2D::ZeroVector;
		double Yaw = 0.0;
		double Tail = 0.0;
		double ExtraCost = 0.0;
		FShieldRailJoin Join;
	};

	/** @brief An accepted route, as far as other routes have to differ from it. */
	struct FAcceptedRoute
	{
		int32 SideId = INDEX_NONE;
		FVector2D End = FVector2D::ZeroVector;
		TArray<FVector2D> Samples;
	};

	double GetRoomForTurn(const double Turn)
	{
		return Radius * FMath::Tan(FMath::Min(FMath::Abs(Turn), LargestTurnForRoom) * 0.5);
	}

	double GetTurnCost(const double Turn)
	{
		return TurnCostPerRadian * FMath::Abs(Turn) + (FMath::Abs(Turn) > SharpTurn ? SharpTurnCost : 0.0);
	}

	/** Adds one half of a convex hull (monotone chain). */
	void AddHalfHull(const TArray<FVector2D>& Sorted, TArray<FVector2D>& OutHull)
	{
		TArray<FVector2D> Half;
		for (const FVector2D& Point : Sorted)
		{
			while (Half.Num() > 1 &&
				FVector2D::CrossProduct(Half.Last() - Half.Last(1), Point - Half.Last(1)) <= 0.0)
			{
				Half.Pop();
			}
			Half.Add(Point);
		}
		Half.Pop();
		OutHull.Append(Half);
	}

	TArray<FVector2D> GetConvexHull(const TArray<FVector2D>& Points)
	{
		TArray<FVector2D> Sorted = Points;
		Sorted.Sort([](const FVector2D& Left, const FVector2D& Right)
		{
			return Left.X != Right.X ? Left.X < Right.X : Left.Y < Right.Y;
		});
		TArray<FVector2D> Hull;
		if (Sorted.Num() < 3)
		{
			return Hull;
		}
		AddHalfHull(Sorted, Hull);
		Algo::Reverse(Sorted);
		AddHalfHull(Sorted, Hull);
		return Hull;
	}

	/** @brief Searches a graph of exits, corners round obstacles and approaches; one instance per request. */
	class FLinkFinder
	{
	public:
		FLinkFinder(
			const FShieldRailNetwork& Network, const FShieldRailLinkRequest& Request, const FShieldRailTerrain& Terrain,
			bool bSearchesRoundSmallObstacles);

		bool GetHasSmallObstacles() const { return not M_SmallObstacles.IsEmpty(); }

		void FindRoutes(int32 RouteCount, TArray<FShieldRailLinkRoute>& OutRoutes);
		FString GetWorkText() const;

	private:
		struct FOpenPoint
		{
			double Cost = 0.0;
			int32 Index = INDEX_NONE;

			bool operator<(const FOpenPoint& Other) const
			{
				return Cost != Other.Cost ? Cost < Other.Cost : Index < Other.Index;
			}
		};

		const FShieldRailNetwork& M_Network;
		const FShieldRailLinkRequest& M_Request;
		const FShieldRailTerrain& M_Terrain;
		const FShieldRailJunctionSolver M_Solver;
		const bool bM_StartsOnPlatform;
		TArray<int32> M_Targets;
		TArray<int32> M_StartTrack;
		// Without the island's own platform.
		TArray<FShieldRailObstacle> M_Obstacles;
		// With it, for everything after the way out.
		TArray<FShieldRailObstacle> M_AllObstacles;
		// Rocks, short walls: the search ignores them, and the way it finds is bent round them.
		TArray<FShieldRailObstacle> M_SmallObstacles;

		TArray<FExit> M_Exits;
		TArray<FApproach> M_Approaches;
		// Exits, then corners round obstacles, then approaches.
		TArray<FVector2D> M_Points;
		int32 M_FirstApproach = 0;
		TArray<double> M_Costs;
		TArray<int32> M_Previous;
		int64 M_LookCount = 0;
		mutable int32 M_FailedDetourCount = 0;
		int32 M_TryCount = 0;

		bool GetIsInReach(const FShieldRailObstacle& Obstacle) const;

		static bool GetIsNearAny(
			const TArray<FShieldRailObstacle>& Obstacles, const FVector2D& From, const FVector2D& To);
		double GetEdgeCost(int32 SideIndex) const;
		void AddPlatformExits();
		/** For a gun with an ammunition car: its only way out is the one with the buffer stop. */
		void AddSpurExits();
		void AddTrackExits();
		void AddOpenEndApproaches();
		void AddTrackApproaches();
		void AddApproachesAt(const FShieldRailStretch& Stretch, double Distance, const FJoinStyle& Style);
		void AddObstacleCorners();
		bool MakeGraph();
		void Search();
		TArray<FOpenPoint> GetFinishes() const;
		void TryStep(int32 From, int32 To, double Yaw, double RoomLeft, TArray<FOpenPoint>& InOutOpen);
		bool GetFinishCost(int32 To, double Yaw, double TurnRoom, double Length, double& OutCost) const;
		TArray<int32> GetChain(int32 LastPoint) const;
		bool GetIsDifferent(
			const TArray<FAcceptedRoute>& Accepted, const FExit& Exit, const FApproach& Approach,
			const TArray<int32>& Chain) const;
		bool LevelOnPlatform(double LengthOnPlatform, FShieldRailCurve& OutCurve) const;
		bool MakeRoute(
			const TArray<int32>& Chain, const FExit& Exit, const FApproach& Approach, FShieldRailLinkRoute& OutRoute) const;
		bool GetHitsTrack(const FShieldRailCurve& Curve) const;
		/** @return Whether the track runs straight out over the place of the ammunition car. */
		static bool GetIsStraightOnPlatform(const FShieldRailCurve& Curve, const FExit& Exit);
		bool GoRoundSmallObstacles(const FExit& Exit, const FApproach& Approach, FShieldRailCurve& InOutCurve) const;
	};

	FLinkFinder::FLinkFinder(
		const FShieldRailNetwork& Network, const FShieldRailLinkRequest& Request, const FShieldRailTerrain& Terrain,
		const bool bSearchesRoundSmallObstacles)
		: M_Network(Network)
		, M_Request(Request)
		, M_Terrain(Terrain)
		, M_Solver(Network)
		, bM_StartsOnPlatform(Request.StartNodeIds.IsEmpty())
		, M_Targets(Request.TargetNodeIds)
		, M_StartTrack(Network.GetNodesReachableFrom(Request.StartNodeIds, EShieldRailCutRule::Ignored))
	{
		for (const FShieldRailObstacle& Area : Terrain.BlockedAreas)
		{
			if (not GetIsInReach(Area))
			{
				continue;
			}
			const bool bIsSmall = not bSearchesRoundSmallObstacles && Area.BoundsRadius < SmallObstacleRadius;
			(bIsSmall ? M_SmallObstacles : M_Obstacles).Add(Area);
		}
		if (M_Targets.IsEmpty())
		{
			for (const FShieldRailNode& Node : Network.GetNodes())
			{
				M_Targets.Add(Node.Id);
			}
		}
		M_Targets.Sort();
		for (const FShieldRailRegion& Region : Request.AllRegions)
		{
			if (Region.Id != Request.Region.Id || not bM_StartsOnPlatform)
			{
				M_Obstacles.Add(Region.GetOutline());
			}
		}
		M_AllObstacles = M_Obstacles;
		if (bM_StartsOnPlatform)
		{
			M_AllObstacles.Add(Request.Region.GetOutline());
		}
	}

	/** @return Whether a link from the island can come near an obstacle at all. */
	bool FLinkFinder::GetIsInReach(const FShieldRailObstacle& Obstacle) const
	{
		constexpr double Reach = LongestLink + 3000.0;
		return not bM_StartsOnPlatform ||
			FVector2D::Distance(Obstacle.BoundsCentre, M_Request.Region.Centre) < Reach + Obstacle.BoundsRadius;
	}

	FString FLinkFinder::GetWorkText() const
	{
		return FString::Printf(TEXT("obstacles=%d small=%d points=%d looks=%lld tries=%d failed_detours=%d"),
			M_AllObstacles.Num(), M_SmallObstacles.Num(), M_Points.Num(), M_LookCount, M_TryCount, M_FailedDetourCount);
	}

	bool FLinkFinder::GetIsNearAny(
		const TArray<FShieldRailObstacle>& Obstacles, const FVector2D& From, const FVector2D& To)
	{
		return Obstacles.ContainsByPredicate([&From, &To](const FShieldRailObstacle& Obstacle)
		{
			return Obstacle.GetIsStretchWithin(From, To, WayClearance);
		});
	}

	/** @return What it costs to lay the track along an edge: nothing where a second plate lies, or could lie. */
	double FLinkFinder::GetEdgeCost(const int32 SideIndex) const
	{
		// As deep as the smallest building's plate.
		constexpr double SecondPlateDepth = 1600.0;
		constexpr double LargestHalfWidth = 1000.0;
		constexpr double EdgeGap = 10.0;
		const FShieldRailRegion& Region = M_Request.Region;
		const int32 Axis = SideIndex % 2;
		const double Yaw = FMath::DegreesToRadians(Region.YawDegrees) + SideIndex * UE_DOUBLE_HALF_PI;
		const FVector2D Centre = Region.Centre +
			ShieldRailMath::GetDirection(Yaw) * (Region.HalfExtent[Axis] + EdgeGap + SecondPlateDepth * 0.5);
		const FVector2D HalfRoom(SecondPlateDepth * 0.5, FMath::Min(LargestHalfWidth, Region.HalfExtent[1 - Axis]));
		const FShieldRailObstacle Room = FShieldRailObstacle::MakeBox(Centre, FMath::RadiansToDegrees(Yaw), HalfRoom);
		bool bHasSecondPlate = false;
		for (const FShieldRailRegion& Other : M_Request.AllRegions)
		{
			if (Other.Id == Region.Id || not ShieldRailLoopOutline::GetDoPlatesTouch(Region, Other))
			{
				continue;
			}
			bHasSecondPlate = true;
			// Its middle lies past the edge that they share, however far it is moved along it.
			const FVector2D Offset = Other.Centre - Region.Centre;
			if (FVector2D::DotProduct(Offset, ShieldRailMath::GetDirection(Yaw)) > Region.HalfExtent[Axis] &&
				Room.GetDoesOverlap(Other.GetOutline(), EdgeGap * 2.0))
			{
				return 0.0;
			}
		}
		const bool bIsFree = not bHasSecondPlate && not M_Obstacles.ContainsByPredicate([&Room](const FShieldRailObstacle& Area)
		{
			return Room.GetDoesOverlap(Area, 0.0);
		});
		return bIsFree ? 0.0 : WrongEdgeCost;
	}

	void FLinkFinder::AddSpurExits()
	{
		const FShieldRailRegion& Region = M_Request.Region;
		FExit Exit;
		Exit.Yaw = FMath::DegreesToRadians(Region.YawDegrees + 180.0);
		Exit.SideId = 2;
		Exit.LengthOnPlatform = Region.SpurLength;
		const FVector2D Direction = ShieldRailMath::GetDirection(Exit.Yaw);
		Exit.Start = ShieldRailSpur::GetInnerEnd(Region) + Direction * Region.SpurLength;
		for (const double ExitLength : {350.0, 700.0, 1300.0})
		{
			Exit.Corner = Exit.Start + Direction * ExitLength;
			Exit.Straight = ExitLength;
			M_Exits.Add(Exit);
		}
	}

	void FLinkFinder::AddPlatformExits()
	{
		if (M_Request.Region.GetHasSpur())
		{
			AddSpurExits();
			return;
		}
		constexpr double ExitLengths[] = {350.0, 700.0, 1300.0};
		const FShieldRailRegion& Region = M_Request.Region;
		double EdgeCosts[4];
		for (int32 EdgeIndex = 0; EdgeIndex < 4; ++EdgeIndex)
		{
			EdgeCosts[EdgeIndex] = GetEdgeCost(EdgeIndex);
		}
		for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
		{
			const int32 Axis = SideIndex % 2;
			FExit Exit;
			Exit.Yaw = FMath::DegreesToRadians(Region.YawDegrees) + SideIndex * UE_DOUBLE_HALF_PI;
			Exit.SideId = SideIndex;
			Exit.LengthOnPlatform = FMath::Max(ShortestLane, Region.HalfExtent[Axis] * 2.0 - LaneEndGap);
			const FVector2D Direction = ShieldRailMath::GetDirection(Exit.Yaw);
			const double LaneOffset = FMath::Max(0.0, Region.HalfExtent[1 - Axis] - LaneFromEdge);
			// The edges to the right and to the left of the way out.
			for (const int32 EdgeStep : {1, 3})
			{
				const int32 EdgeIndex = (SideIndex + EdgeStep) % 4;
				Exit.ExtraCost = EdgeCosts[EdgeIndex];
				Exit.Start = Region.Centre + Direction * Region.HalfExtent[Axis] +
					ShieldRailMath::GetRight(Exit.Yaw) * (EdgeStep == 1 ? LaneOffset : -LaneOffset);
				if (Region.GetHasBuildingFootprint() && Region.GetBuildingOutline().GetIsStretchWithin(
					Exit.Start, Exit.Start - Direction * Exit.LengthOnPlatform, BuildingClearance))
				{
					continue;
				}
				for (const double ExitLength : ExitLengths)
				{
					Exit.Corner = Exit.Start + Direction * ExitLength;
					Exit.Straight = ExitLength;
					M_Exits.Add(Exit);
				}
			}
		}
	}

	void FLinkFinder::AddTrackExits()
	{
		FVector2D Goal = FVector2D::ZeroVector;
		for (const int32 NodeId : M_Targets)
		{
			const FShieldRailNode* Node = M_Network.FindNode(NodeId);
			Goal += Node == nullptr ? FVector2D::ZeroVector : FVector2D(Node->Location);
		}
		Goal /= FMath::Max(1, M_Targets.Num());
		for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
		{
			if (Algo::BinarySearch(M_StartTrack, Stretch.StartNodeId) == INDEX_NONE)
			{
				continue;
			}
			for (const FJoinStyle& Style : JoinStyles)
			{
				FVector2D Range;
				if (not M_Solver.GetJoinRange(Stretch.Id, Style.RoomTowardsStart, Style.RoomTowardsEnd, Range))
				{
					continue;
				}
				double Gap = 0.0;
				const double Distance = FMath::Clamp(Stretch.Curve.GetNearestDistance(Goal, Gap), Range.X, Range.Y);
				FExit Exit;
				Exit.Start = Stretch.Curve.GetPoint(Distance);
				Exit.Straight = Style.Degrees == 90.0 ? Style.Tail - Radius : Style.Tail * 0.5;
				Exit.SideId = Stretch.Id;
				Exit.Join = FShieldRailJoin::MakeTrack(Stretch.TrackId, Stretch.TrackStart + Distance);
				for (const double Side : {1.0, -1.0})
				{
					Exit.Yaw = Stretch.Curve.GetYawAt(Distance) + Side * FMath::DegreesToRadians(Style.Degrees);
					Exit.Corner = Exit.Start + ShieldRailMath::GetDirection(Exit.Yaw) * Style.Tail;
					M_Exits.Add(Exit);
				}
			}
		}
	}

	void FLinkFinder::AddOpenEndApproaches()
	{
		constexpr double Tails[] = {300.0, 900.0};
		for (const int32 NodeId : M_Targets)
		{
			const TArray<FShieldRailStretchEnd>& Ends = M_Solver.GetEnds(NodeId);
			const FShieldRailNode* Node = M_Network.FindNode(NodeId);
			if (Ends.Num() != 1 || Node == nullptr)
			{
				continue;
			}
			FApproach Approach;
			Approach.Yaw = M_Network.GetOutwardYaw(Ends[0]);
			Approach.End = FVector2D(Node->Location);
			Approach.Join = FShieldRailJoin::MakeNode(NodeId);
			for (const double Tail : Tails)
			{
				Approach.Tail = Tail;
				Approach.Corner = Approach.End - ShieldRailMath::GetDirection(Approach.Yaw) * Tail;
				M_Approaches.Add(Approach);
			}
		}
	}

	void FLinkFinder::AddTrackApproaches()
	{
		for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
		{
			if (Algo::BinarySearch(M_Targets, Stretch.StartNodeId) == INDEX_NONE)
			{
				continue;
			}
			double Gap = 0.0;
			const double Nearest = Stretch.Curve.GetNearestDistance(M_Request.Region.Centre, Gap);
			if (Gap > LongestLink)
			{
				continue;
			}
			for (const FJoinStyle& Style : JoinStyles)
			{
				FVector2D Range;
				if (not M_Solver.GetJoinRange(Stretch.Id, Style.RoomTowardsStart, Style.RoomTowardsEnd, Range))
				{
					continue;
				}
				const int32 StepCount = FMath::Max(1, FMath::FloorToInt32((Range.Y - Range.X) / JoinSpacing));
				for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
				{
					const double Alpha = static_cast<double>(StepIndex) / StepCount;
					AddApproachesAt(Stretch, FMath::Lerp(Range.X, Range.Y, Alpha), Style);
				}
				AddApproachesAt(Stretch, FMath::Clamp(Nearest, Range.X, Range.Y), Style);
			}
		}
	}

	void FLinkFinder::AddApproachesAt(
		const FShieldRailStretch& Stretch, const double Distance, const FJoinStyle& Style)
	{
		// Sides of the track that look away from the island by more than this are left out.
		constexpr double SmallestFacing = -0.2;
		FApproach Approach;
		Approach.End = Stretch.Curve.GetPoint(Distance);
		Approach.Tail = Style.Tail;
		Approach.ExtraCost = Style.ExtraCost;
		Approach.Join = FShieldRailJoin::MakeTrack(Stretch.TrackId, Stretch.TrackStart + Distance);
		const FVector2D ToIsland = M_Request.Region.Centre - Approach.End;
		for (const double Side : {1.0, -1.0})
		{
			const double OutwardYaw = Stretch.Curve.GetYawAt(Distance) + Side * FMath::DegreesToRadians(Style.Degrees);
			const FVector2D Outward = ShieldRailMath::GetDirection(OutwardYaw);
			if (FVector2D::DotProduct(ToIsland, Outward) < SmallestFacing * ToIsland.Size())
			{
				continue;
			}
			Approach.Corner = Approach.End + Outward * Style.Tail;
			Approach.Yaw = OutwardYaw + UE_DOUBLE_PI;
			M_Approaches.Add(Approach);
		}
	}

	/** Adds points to turn at round every corner of every obstacle, on a circle that a bend can follow. */
	void FLinkFinder::AddObstacleCorners()
	{
		constexpr double EighthTurn = UE_DOUBLE_PI / 8.0;
		constexpr double ClearanceMargin = 10.0;
		FShieldRailClearances Clearances;
		Clearances.Add(M_AllObstacles, WayClearance);
		for (const FShieldRailObstacle& Obstacle : M_AllObstacles)
		{
			const TArray<FVector2D> Hull = GetConvexHull(Obstacle.Corners);
			for (int32 CornerIndex = 0; CornerIndex < Hull.Num(); ++CornerIndex)
			{
				const FVector2D& Corner = Hull[CornerIndex];
				const FVector2D Before = (Corner - Hull[(CornerIndex + Hull.Num() - 1) % Hull.Num()]).GetSafeNormal();
				const FVector2D After = (Hull[(CornerIndex + 1) % Hull.Num()] - Corner).GetSafeNormal();
				const FVector2D Outward = (Before - After).GetSafeNormal();
				const FVector2D CircleCentre = Corner - Outward * (Radius - WayClearance - ClearanceMargin);
				for (const int32 Step : {-3, -1, 1, 3})
				{
					const FVector2D Direction = ShieldRailMath::GetDirection(
						ShieldRailMath::GetYaw(Outward) + Step * EighthTurn);
					const FVector2D Point = CircleCentre + Direction * Radius / FMath::Cos(EighthTurn);
					if (Clearances.GetIsFree(Point))
					{
						M_Points.Add(Point);
					}
				}
			}
		}
	}

	bool FLinkFinder::GetFinishCost(
		const int32 To, const double Yaw, const double TurnRoom, const double Length, double& OutCost) const
	{
		const FApproach& Approach = M_Approaches[To - M_FirstApproach];
		const double Turn = ShieldRailMath::WrapAngle(Approach.Yaw - Yaw);
		const double Room = GetRoomForTurn(Turn);
		// A join into a track needs the other half of the straight for its own bends.
		const double TailRoom = Approach.Join.Kind == EShieldRailJoinKind::Track ? Approach.Tail * 0.5 : Approach.Tail;
		if (FMath::Abs(Turn) > SharpestTurn || Room > TailRoom || TurnRoom + Room > Length + 1.0)
		{
			return false;
		}
		OutCost = GetTurnCost(Turn) + Approach.Tail + Approach.ExtraCost;
		return true;
	}

	void FLinkFinder::TryStep(
		const int32 From, const int32 To, const double Yaw, const double RoomLeft, TArray<FOpenPoint>& InOutOpen)
	{
		const FVector2D Step = M_Points[To] - M_Points[From];
		const double Length = Step.Size();
		const double CostSoFar = M_Costs[From] + Length;
		if (Length < 1.0 || CostSoFar >= M_Costs[To] || CostSoFar > LongestLink + WrongEdgeCost)
		{
			return;
		}
		const double StepYaw = ShieldRailMath::GetYaw(Step);
		const double Turn = ShieldRailMath::WrapAngle(StepYaw - Yaw);
		const double TurnRoom = GetRoomForTurn(Turn);
		if (FMath::Abs(Turn) > SharpestTurn || TurnRoom > RoomLeft + 1.0 || TurnRoom > Length + 1.0)
		{
			return;
		}
		double FinishCost = 0.0;
		if (To >= M_FirstApproach && not GetFinishCost(To, StepYaw, TurnRoom, Length, FinishCost))
		{
			return;
		}
		const double Cost = CostSoFar + GetTurnCost(Turn) + FinishCost;
		if (Cost >= M_Costs[To])
		{
			return;
		}
		// The look at the obstacles comes last because it takes the most time.
		M_LookCount += M_AllObstacles.Num();
		if (GetIsNearAny(M_AllObstacles, M_Points[From], M_Points[To]))
		{
			return;
		}
		M_Costs[To] = Cost;
		M_Previous[To] = From;
		InOutOpen.HeapPush({Cost, To});
	}

	void FLinkFinder::Search()
	{
		M_Costs.Init(Unreached, M_Points.Num());
		M_Previous.Init(INDEX_NONE, M_Points.Num());
		TArray<bool> bIsDone;
		bIsDone.Init(false, M_Points.Num());
		TArray<FOpenPoint> Open;
		for (int32 ExitIndex = 0; ExitIndex < M_Exits.Num(); ++ExitIndex)
		{
			M_Costs[ExitIndex] = M_Exits[ExitIndex].Straight + M_Exits[ExitIndex].ExtraCost;
			Open.HeapPush({M_Costs[ExitIndex], ExitIndex});
		}
		while (not Open.IsEmpty() && M_LookCount < LargestLookCount)
		{
			FOpenPoint Current;
			Open.HeapPop(Current, EAllowShrinking::No);
			if (bIsDone[Current.Index])
			{
				continue;
			}
			bIsDone[Current.Index] = true;
			if (Current.Index >= M_FirstApproach)
			{
				continue;
			}
			const bool bIsExit = Current.Index < M_Exits.Num();
			const FVector2D Arrival = bIsExit
				                          ? FVector2D::ZeroVector
				                          : M_Points[Current.Index] - M_Points[M_Previous[Current.Index]];
			const double Yaw = bIsExit ? M_Exits[Current.Index].Yaw : ShieldRailMath::GetYaw(Arrival);
			const double RoomLeft = bIsExit ? M_Exits[Current.Index].Straight : Arrival.Size();
			for (int32 To = M_Exits.Num(); To < M_Points.Num(); ++To)
			{
				if (not bIsDone[To])
				{
					TryStep(Current.Index, To, Yaw, RoomLeft, Open);
				}
			}
		}
	}

	TArray<int32> FLinkFinder::GetChain(const int32 LastPoint) const
	{
		TArray<int32> Chain;
		for (int32 Point = LastPoint; Point != INDEX_NONE; Point = M_Previous[Point])
		{
			Chain.Add(Point);
		}
		Algo::Reverse(Chain);
		return Chain;
	}

	/** @return Whether a route leaves, runs or joins clearly elsewhere than every one that was accepted. */
	bool FLinkFinder::GetIsDifferent(
		const TArray<FAcceptedRoute>& Accepted, const FExit& Exit, const FApproach& Approach,
		const TArray<int32>& Chain) const
	{
		constexpr double OtherJoinDistance = 3000.0;
		constexpr double OtherSideJoinDistance = 1500.0;
		constexpr double OtherWayDistance = 2000.0;
		return not Accepted.ContainsByPredicate([&](const FAcceptedRoute& Route)
		{
			const double JoinDistance = FVector2D::Distance(Route.End, Approach.End);
			if (JoinDistance > OtherJoinDistance)
			{
				return false;
			}
			if (Route.SideId == Exit.SideId)
			{
				return true;
			}
			double LargestGap = 0.0;
			for (const int32 Point : Chain)
			{
				double Gap = Unreached;
				for (const FVector2D& Sample : Route.Samples)
				{
					Gap = FMath::Min(Gap, FVector2D::Distance(Sample, M_Points[Point]));
				}
				LargestGap = FMath::Max(LargestGap, Gap);
			}
			return JoinDistance <= OtherSideJoinDistance && LargestGap <= OtherWayDistance;
		});
	}

	bool FLinkFinder::GetHitsTrack(const FShieldRailCurve& Curve) const
	{
		const double Length = Curve.GetLength();
		const double From = bM_StartsOnPlatform ? 0.0 : JoinedEndLength;
		return M_Network.GetStretches().ContainsByPredicate([this, &Curve, From, Length](const FShieldRailStretch& Stretch)
		{
			const FShieldRailTrack* Track = M_Network.FindTrack(Stretch.TrackId);
			if (Track != nullptr && Track->Source == EShieldRailTrackSource::Supply)
			{
				// A supply line cuts the map in two; links may go straight over it.
				return false;
			}
			return FShieldRailCurve::GetCrossings(Curve, Stretch.Curve).ContainsByPredicate(
				[From, Length](const FShieldRailCurveCrossing& Crossing)
				{
					return Crossing.FirstDistance >= From && Crossing.FirstDistance < Length - JoinedEndLength;
				});
		});
	}

	/** @return False when the track cannot get from the platform's height to that of its other end. */
	bool FLinkFinder::LevelOnPlatform(const double LengthOnPlatform, FShieldRailCurve& OutCurve) const
	{
		// The track lies on the platform up to its edge; the difference with the ground outside comes after that.
		constexpr double EdgeWidth = 1.0;
		constexpr double EndTolerance = 1.0;
		const double Slope = FMath::Tan(FMath::DegreesToRadians(ShieldRailKit::SteepestDegrees));
		const double PlatformHeight = M_Terrain.GetGroundHeight(OutCurve.GetPoint(0.0));
		const double EndHeight = OutCurve.GetHeight(OutCurve.GetLength());
		OutCurve.PinHeight(LengthOnPlatform, PlatformHeight, EdgeWidth);
		double LastDistance = 0.0;
		double LastHeight = PlatformHeight;
		for (FShieldRailHeightKnot& Knot : OutCurve.Knots)
		{
			const double Reach = Knot.Distance > LengthOnPlatform ? (Knot.Distance - LastDistance) * Slope : 0.0;
			Knot.Height = FMath::Clamp(Knot.Height, LastHeight - Reach, LastHeight + Reach);
			LastDistance = Knot.Distance;
			LastHeight = Knot.Height;
		}
		return FMath::Abs(LastHeight - EndHeight) < EndTolerance;
	}

	bool FLinkFinder::GoRoundSmallObstacles(
		const FExit& Exit, const FApproach& Approach, FShieldRailCurve& InOutCurve) const
	{
		FShieldRailClearances Small;
		Small.Add(M_SmallObstacles, ShieldRailKit::BedHalfWidthAtGround);
		if (Small.GetBlockedParts(InOutCurve).IsEmpty())
		{
			return true;
		}
		constexpr double PastPlatform = ShieldRailDetour::Clearance + 100.0;
		constexpr double JointLock = 100.0;
		FShieldRailDetourRules Rules;
		Rules.StartLocked = bM_StartsOnPlatform ? Exit.LengthOnPlatform + PastPlatform : ShieldRailDetour::JunctionLock;
		Rules.EndLocked =
			Approach.Join.Kind == EShieldRailJoinKind::Track ? ShieldRailDetour::JunctionLock : JointLock;
		const double Length = InOutCurve.GetLength();
		// What stands on a locked end cannot be avoided; another exit or join may be free.
		const bool bIsEndBlocked = Small.GetBlockedParts(InOutCurve).ContainsByPredicate(
			[&Rules, Length](const FVector2D& Part)
			{
				return Part.X < Rules.StartLocked || Part.Y > Length - Rules.EndLocked;
			});
		if (bIsEndBlocked)
		{
			return false;
		}
		FShieldRailClearances Clearances;
		Clearances.Add(M_AllObstacles, ShieldRailDetour::Clearance);
		Clearances.Add(M_SmallObstacles, ShieldRailDetour::Clearance);
		Clearances.AddTrack(M_Network, InOutCurve);
		double FreeLength = 0.0;
		const bool bIsRound =
			ShieldRailDetour::GoRound(Clearances, Rules, InOutCurve, FreeLength) && not GetHitsTrack(InOutCurve);
		M_FailedDetourCount += bIsRound ? 0 : 1;
		return bIsRound;
	}

	bool FLinkFinder::GetIsStraightOnPlatform(const FShieldRailCurve& Curve, const FExit& Exit)
	{
		constexpr double LargestDeviation = 5.0;
		constexpr double Step = 100.0;
		const FVector2D Direction = ShieldRailMath::GetDirection(Exit.Yaw);
		const FVector2D InnerEnd = Exit.Start - Direction * Exit.LengthOnPlatform;
		for (double Along = 0.0; Along <= Exit.LengthOnPlatform; Along += Step)
		{
			if (FVector2D::Distance(Curve.GetPoint(Along), InnerEnd + Direction * Along) > LargestDeviation)
			{
				return false;
			}
		}
		return true;
	}

	bool FLinkFinder::MakeRoute(
		const TArray<int32>& Chain, const FExit& Exit, const FApproach& Approach, FShieldRailLinkRoute& OutRoute) const
	{
		const bool bIsSpur = bM_StartsOnPlatform && M_Request.Region.GetHasSpur();
		TArray<FVector2D> Line;
		Line.Add(Exit.Start - ShieldRailMath::GetDirection(Exit.Yaw) * Exit.LengthOnPlatform);
		for (const int32 Point : Chain)
		{
			Line.Add(M_Points[Point]);
		}
		Line.Add(Approach.End);
		FShieldRailSmoothing Smoothing;
		Smoothing.PreferredRadius = Radius;
		Smoothing.LineTolerance = 0.0;
		if (bIsSpur)
		{
			// Without this a tight bend later on takes away the corner before the plate.
			Smoothing.StartYaw = Exit.Yaw;
			Smoothing.StartLead = Exit.LengthOnPlatform + Exit.Straight;
		}
		TArray<FShieldRailFailure> Failures;
		if (not ShieldRailPaths::MakeSmoothCurve(Line, Smoothing, OutRoute.Curve, Failures) || not Failures.IsEmpty() ||
			GetHitsTrack(OutRoute.Curve) || not GoRoundSmallObstacles(Exit, Approach, OutRoute.Curve))
		{
			return false;
		}
		if (bIsSpur && not GetIsStraightOnPlatform(OutRoute.Curve, Exit))
		{
			return false;
		}
		ShieldRailPaths::FindBlockedParts(OutRoute.Curve, M_Obstacles, ShieldRailKit::BedHalfWidthAtGround, Failures);
		ShieldRailPaths::FindBlockedParts(
			OutRoute.Curve, M_SmallObstacles, ShieldRailKit::BedHalfWidthAtGround, Failures);
		const TOptional<double> StartHeight = bM_StartsOnPlatform
			                                      ? TOptional<double>()
			                                      : TOptional<double>(M_Network.GetJoinHeight(Exit.Join, 0.0));
		const TOptional<double> EndHeight(M_Network.GetJoinHeight(Approach.Join, 0.0));
		ShieldRailPaths::SetHeights(M_Terrain, StartHeight, EndHeight, OutRoute.Curve, Failures);
		if (not Failures.IsEmpty())
		{
			return false;
		}
		if (bM_StartsOnPlatform && not LevelOnPlatform(Exit.LengthOnPlatform, OutRoute.Curve))
		{
			return false;
		}
		FShieldRailNewTrack NewTrack;
		NewTrack.Source = EShieldRailTrackSource::Link;
		// A supply line may wait there for its link already.
		NewTrack.StartJoin = bIsSpur && not Exit.Join.GetIsJoined()
			                     ? ShieldRailSupplyRoute::FindOpenEnd(M_Network, OutRoute.Curve.GetPoint(0.0))
			                     : Exit.Join;
		NewTrack.EndJoin = Approach.Join;
		OutRoute.Join = Approach.Join;
		OutRoute.LengthOnPlatform = Exit.LengthOnPlatform;
		OutRoute.Network = M_Network;
		if (OutRoute.Network.AddTrack(OutRoute.Curve, NewTrack, OutRoute.TrackId) != EShieldRailRefusal::None)
		{
			return false;
		}
		if (not ShieldRailPaths::GetDoJunctionBendsFit(OutRoute.Network, OutRoute.TrackId, M_SmallObstacles))
		{
			return false;
		}
		if (bM_StartsOnPlatform)
		{
			OutRoute.Network.SetTrackRanges(
				OutRoute.TrackId, {FShieldRailTrackRange{EShieldRailRangeKind::Slab, 0.0, Exit.LengthOnPlatform}});
		}
		return true;
	}

	bool FLinkFinder::MakeGraph()
	{
		if (bM_StartsOnPlatform)
		{
			AddPlatformExits();
		}
		else
		{
			AddTrackExits();
		}
		AddOpenEndApproaches();
		AddTrackApproaches();
		M_Exits.RemoveAll([this](const FExit& Exit) { return GetIsNearAny(M_Obstacles, Exit.Start, Exit.Corner); });
		M_Approaches.RemoveAll([this](const FApproach& Approach)
		{
			return GetIsNearAny(M_AllObstacles, Approach.Corner, Approach.End);
		});
		if (M_Exits.IsEmpty() || M_Approaches.IsEmpty())
		{
			return false;
		}
		for (const FExit& Exit : M_Exits)
		{
			M_Points.Add(Exit.Corner);
		}
		AddObstacleCorners();
		M_FirstApproach = M_Points.Num();
		for (const FApproach& Approach : M_Approaches)
		{
			M_Points.Add(Approach.Corner);
		}
		return true;
	}

	/** @return The approaches that were reached, cheapest first. */
	TArray<FLinkFinder::FOpenPoint> FLinkFinder::GetFinishes() const
	{
		TArray<FOpenPoint> Finishes;
		for (int32 Point = M_FirstApproach; Point < M_Points.Num(); ++Point)
		{
			if (M_Costs[Point] < Unreached)
			{
				Finishes.Add({M_Costs[Point], Point});
			}
		}
		Finishes.Sort();
		return Finishes;
	}

	void FLinkFinder::FindRoutes(const int32 RouteCount, TArray<FShieldRailLinkRoute>& OutRoutes)
	{
		constexpr int32 SampleCount = 20;
		if (not MakeGraph())
		{
			return;
		}
		Search();
		TArray<FAcceptedRoute> Accepted;
		for (const FOpenPoint& Finish : GetFinishes())
		{
			if (OutRoutes.Num() >= RouteCount || M_TryCount >= LargestTryCount ||
				M_FailedDetourCount >= LargestFailedDetourCount)
			{
				return;
			}
			const TArray<int32> Chain = GetChain(Finish.Index);
			const FExit& Exit = M_Exits[Chain[0]];
			const FApproach& Approach = M_Approaches[Finish.Index - M_FirstApproach];
			if (not GetIsDifferent(Accepted, Exit, Approach, Chain))
			{
				continue;
			}
			++M_TryCount;
			FShieldRailLinkRoute Route;
			if (not MakeRoute(Chain, Exit, Approach, Route))
			{
				continue;
			}
			FAcceptedRoute Known;
			Known.SideId = Exit.SideId;
			Known.End = Approach.End;
			for (int32 SampleIndex = 0; SampleIndex <= SampleCount; ++SampleIndex)
			{
				Known.Samples.Add(Route.Curve.GetPoint(Route.Curve.GetLength() * SampleIndex / SampleCount));
			}
			Accepted.Add(MoveTemp(Known));
			Route.Cost = Finish.Cost;
			OutRoutes.Add(MoveTemp(Route));
		}
	}
}

EShieldRailRefusal ShieldRailLinkGenerator::FindRoutes(
	const FShieldRailNetwork& Network, const FShieldRailLinkRequest& Request, const FShieldRailTerrain& Terrain,
	const int32 RouteCount, TArray<FShieldRailLinkRoute>& OutRoutes)
{
	OutRoutes.Reset();
	const int32 WantedCount = FMath::Clamp(RouteCount, 1, LargestRouteCount);
	const double StartSeconds = FPlatformTime::Seconds();
	ShieldRailLinkGeneratorPrivate::FLinkFinder Finder(Network, Request, Terrain, false);
	Finder.FindRoutes(WantedCount, OutRoutes);
	FString Work = Finder.GetWorkText();
	const double FirstSeconds = FPlatformTime::Seconds() - StartSeconds;
	if (OutRoutes.IsEmpty() && Finder.GetHasSmallObstacles())
	{
		// Slower, but it finds the gap in a long row of small things.
		ShieldRailLinkGeneratorPrivate::FLinkFinder Thorough(Network, Request, Terrain, true);
		Thorough.FindRoutes(WantedCount, OutRoutes);
		Work += TEXT(" | ") + Thorough.GetWorkText();
	}
	const double Seconds = FPlatformTime::Seconds() - StartSeconds;
	if (Seconds > ShieldRailLinkGeneratorPrivate::SlowSeconds)
	{
		UE_LOG(LogShieldRailLinks, Log, TEXT("SHIELD_RAIL_SLOW_LINK routes=%d first_ms=%.0f ms=%.0f %s"),
		       OutRoutes.Num(), FirstSeconds * 1000.0, Seconds * 1000.0, *Work);
	}
	return OutRoutes.IsEmpty() ? EShieldRailRefusal::NoRoute : EShieldRailRefusal::None;
}
