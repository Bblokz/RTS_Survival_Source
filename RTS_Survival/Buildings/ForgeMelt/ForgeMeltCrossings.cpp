// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltCrossings.h"

#include "Containers/StaticArray.h"
#include "ForgeMeltRoute.h"

namespace ForgeMeltCrossingsPrivate
{
	constexpr double CellSize = 200.0;
	// The search counts in whole units, so that a step straight on and a diagonal one are 5 and 7 of them.
	constexpr int32 StraightCost = 5;
	constexpr int32 DiagonalCost = 7;
	constexpr double CostUnit = CellSize / StraightCost;
	constexpr int32 LongestWay = static_cast<int32>(ForgeMeltRules::LargestDetour / CostUnit);
	constexpr int32 AnyWay = MAX_int32 / 2;

	// Half the length of a heavy tank's side; its centre stays this far from everything.
	constexpr double VehicleRadius = 200.0;
	// Ground this far round the new channels is looked at; what lies behind it counts as closed.
	constexpr double WindowMargin = ForgeMeltRules::LargestDetour;
	constexpr int64 LargestCellCount = 250000;

	constexpr double SampleStep = 100.0;
	constexpr double StationStep = 200.0;
	// Vehicles are looked for this far beside a channel: at the feet of a lid.
	constexpr double SideOffset = ForgeMeltKit::LidFootHalfWidth;
	// Openings in a channel up to this length are too fine for the cells, so they get a link across.
	constexpr double SmallestOpening = 600.0;
	constexpr double LargestLinkedOpening = 1600.0;

	constexpr double LidHalfReach = ForgeMeltKit::LidLength * 0.5 + ForgeMeltKit::LidEndLength;
	// The gate stands in the first piece of the channel.
	constexpr double LidStartClearance = ForgeMeltKit::PoolRadius + 120.0 + LidHalfReach;
	constexpr double LidEndClearance = ForgeMeltKit::PoolRadius + LidHalfReach;
	constexpr double LargestStepAtLidFoot = 100.0;
	constexpr double LargestRoadShift = 400.0;
	constexpr double RoadServedDistance = 600.0;

	// From the first spot that needs a lid to the lid, as far on as still helps that spot: this keeps the lids few. It is counted
	// from there and not from the end of the line, so that a lid stays where it is while the line grows.
	constexpr double LidAhead = 2000.0;
	constexpr double LargestLidShift = 2200.0;
	// Gaps in the terrain up to this width get their lid in the middle. Wider ones may have got one before the line closed them.
	constexpr double LargestCentredGap = 2600.0;
	constexpr double LookAhead = 800.0;

	// Closing off less ground than this many cells is no loss.
	constexpr int32 SmallestPocketCells = 25;
	constexpr double SkipAfterLongWay = 1000.0;
	constexpr double SkipAfterClosedWay = 3000.0;
	// Bounds on the work for one preview.
	constexpr int32 LargestTryCount = 6;
	constexpr int32 LargestFloodCount = 12;

	enum ECellFlag : uint8
	{
		BlockedBefore = 1 << 0,
		BlockedNow = 1 << 1,
		GroundKnown = 1 << 2,
		GroundOpen = 1 << 3,
		HasLink = 1 << 4
	};

	double GetBarrierHalfWidth(const FForgeMeltChannel& Channel)
	{
		return Channel.Kind == EForgeMeltChannelKind::Stair ? ForgeMeltKit::StairHalfWidth : ForgeMeltKit::FoundationHalfWidth;
	}

	FVector2D GetPointBeside(const FForgeMeltCurve& Curve, const double Distance, const double ToRight)
	{
		return Curve.GetPoint(Distance) + ForgeMeltMath::GetRight(Curve.GetYawAt(Distance)) * ToRight;
	}

	/** Adds the stretches where the channel is so high that vehicles pass below. */
	void AddUnderpasses(const FForgeMeltChannel& Channel, TArray<FVector2D>& OutOpenings)
	{
		const double Length = Channel.GetLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / SampleStep));
		bool bWasHigh = false;
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			const double Distance = Length * StepIndex / StepCount;
			const double Gap =
				ForgeMeltRoute::GetBed(Channel.Knots, Distance) - ForgeMeltRoute::GetGround(Channel.Knots, Distance);
			const bool bIsHigh = Gap >= ForgeMeltRules::UnderpassBedHeight;
			if (bIsHigh && not bWasHigh)
			{
				OutOpenings.Add(FVector2D(Distance, Distance));
			}
			if (bIsHigh)
			{
				OutOpenings.Last().Y = Distance;
			}
			bWasHigh = bIsHigh;
		}
	}

	/** @return From and to of every part of a flow channel that can be crossed, sorted by their start; they may overlap. */
	TArray<FVector2D> GetOpenings(const FForgeMeltChannel& Channel)
	{
		TArray<FVector2D> Openings;
		AddUnderpasses(Channel, Openings);
		for (const double Centre : Channel.LidCentres)
		{
			Openings.Add(FVector2D(
				Centre - ForgeMeltKit::LidLength * 0.5, Centre + ForgeMeltKit::LidLength * 0.5));
		}
		for (const int32 BrokenPart : Channel.BrokenParts)
		{
			Openings.Add(Channel.GetPartRange(BrokenPart));
		}
		Openings.Sort([](const FVector2D& Left, const FVector2D& Right)
		{
			return Left.X < Right.X;
		});
		return Openings;
	}

	void AddChannelBarriers(const FForgeMeltChannel& Channel, TArray<FForgeMeltBarrier>& OutBarriers)
	{
		constexpr double SmallestBarrier = 1.0;
		const double Length = Channel.GetLength();
		if (Channel.Kind == EForgeMeltChannelKind::Stair)
		{
			OutBarriers.Add({Channel.Id, 0.0, Length});
			return;
		}
		double ClosedFrom = 0.0;
		for (const FVector2D& Opening : GetOpenings(Channel))
		{
			if (Opening.X - ClosedFrom > SmallestBarrier)
			{
				OutBarriers.Add({Channel.Id, ClosedFrom, FMath::Min(Opening.X, Length)});
			}
			ClosedFrom = FMath::Max(ClosedFrom, Opening.Y);
		}
		if (Length - ClosedFrom > SmallestBarrier)
		{
			OutBarriers.Add({Channel.Id, ClosedFrom, Length});
		}
	}

	/** @brief The result of a search for a way. */
	struct FWay
	{
		int32 Cost = INDEX_NONE;
		int32 ReachedCount = 0;

		bool GetIsFound() const { return Cost != INDEX_NONE; }
	};

	/**
	 * @brief The ground round the new channels in cells that lie fixed in the world, so that they do not shift under a line that grows.
	 * The terrain is only asked about cells that a search comes to, and once at most.
	 */
	class FCrossingGrid
	{
	public:
		FCrossingGrid(const FForgeMeltTerrain& Terrain, const FBox2D& Window)
			: M_Terrain(Terrain)
			, M_Min(FMath::FloorToInt32(Window.Min.X / CellSize), FMath::FloorToInt32(Window.Min.Y / CellSize))
			, M_Size(FIntPoint(FMath::FloorToInt32(Window.Max.X / CellSize), FMath::FloorToInt32(Window.Max.Y / CellSize)) -
				M_Min + FIntPoint(1, 1))
		{
		}

		/** @return False when the window is too large to search. */
		bool TryAllocate()
		{
			const int64 CellCount = static_cast<int64>(M_Size.X) * M_Size.Y;
			if (CellCount > LargestCellCount)
			{
				return false;
			}
			M_Flags.SetNumZeroed(static_cast<int32>(CellCount));
			M_Costs.SetNumZeroed(static_cast<int32>(CellCount));
			M_Searches.SetNumZeroed(static_cast<int32>(CellCount));
			for (const FForgeMeltObstacle& Area : M_Terrain.BlockedAreas)
			{
				BlockArea(Area);
			}
			return true;
		}

		/** @return None outside the window. */
		int32 FindCell(const FVector2D& Point) const
		{
			const FIntPoint Local(FMath::FloorToInt32(Point.X / CellSize) - M_Min.X, FMath::FloorToInt32(Point.Y / CellSize) - M_Min.Y);
			const bool bIsInside = Local.X >= 0 && Local.Y >= 0 && Local.X < M_Size.X && Local.Y < M_Size.Y;
			return bIsInside ? Local.Y * M_Size.X + Local.X : INDEX_NONE;
		}

		void BlockDisc(const FVector2D& Centre, const double Radius, const uint8 Flags)
		{
			ForEachCellNear(Centre, Radius, [this, &Centre, Radius, Flags](const int32 Cell, const FVector2D& CellCentre)
			{
				if (FVector2D::DistSquared(CellCentre, Centre) < FMath::Square(Radius))
				{
					M_Flags[Cell] |= Flags;
				}
			});
		}

		bool GetIsOpen(const int32 Cell, const ECellFlag BlockFlag)
		{
			if (Cell == INDEX_NONE)
			{
				return false;
			}
			uint8& Flags = M_Flags[Cell];
			if ((Flags & BlockFlag) != 0)
			{
				return false;
			}
			if ((Flags & GroundKnown) == 0)
			{
				const bool bIsGroundOpen = M_Terrain.GetIsOpen(GetCellCentre(Cell));
				Flags |= static_cast<uint8>(bIsGroundOpen ? GroundKnown | GroundOpen : GroundKnown);
			}
			return (Flags & GroundOpen) != 0;
		}

		/** @return Whether a vehicle could drive straight from one point to another before the new channels. */
		bool GetWasStraightWayOpen(const FVector2D& From, const FVector2D& To)
		{
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / (CellSize * 0.5)));
			for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
			{
				const FVector2D Point = FMath::Lerp(From, To, static_cast<double>(StepIndex) / StepCount);
				if (not GetIsOpen(FindCell(Point), BlockedBefore))
				{
					return false;
				}
			}
			return true;
		}

		/** Joins two cells across a channel. */
		void AddLink(const int32 First, const int32 Second)
		{
			if (First == INDEX_NONE || Second == INDEX_NONE)
			{
				return;
			}
			M_Links.Add(FIntPoint(First, Second));
			M_Flags[First] |= HasLink;
			M_Flags[Second] |= HasLink;
		}

		void RemoveLastLink()
		{
			// The flags may stay: they only say that it is worth looking at the links.
			M_Links.Pop();
		}

		/**
		 * @brief Finds the shortest way now.
		 * @param To None to reach everything.
		 * @param LargestCost The search does not go where the whole way would be longer.
		 * @param LargestCount The search ends when it has reached this many cells.
		 */
		FWay FindWay(const int32 From, const int32 To, const int32 LargestCost, const int32 LargestCount = MAX_int32)
		{
			FWay Way;
			StartSearch(To, LargestCost);
			Reach(From, 0);
			for (int32 Cost = 0; M_WaitingCount > 0; ++Cost)
			{
				// Every step costs less than there are buckets, so a bucket does not change while it is worked through.
				TArray<int32>& Bucket = M_Buckets[Cost % BucketCount];
				for (const int32 Cell : Bucket)
				{
					--M_WaitingCount;
					if (M_Costs[Cell] != Cost)
					{
						continue;
					}
					++Way.ReachedCount;
					if (Cell == To || Way.ReachedCount >= LargestCount)
					{
						Way.Cost = Cell == To ? Cost : INDEX_NONE;
						return Way;
					}
					ReachNeighbours(Cell, Cost);
				}
				Bucket.Reset();
			}
			return Way;
		}

		/** @return Whether the last search came to a cell. */
		bool GetWasReached(const int32 Cell) const { return Cell != INDEX_NONE && M_Searches[Cell] == M_SearchIndex; }

	private:
		static constexpr int32 BucketCount = 128;

		const FForgeMeltTerrain& M_Terrain;
		FIntPoint M_Min;
		FIntPoint M_Size;
		TArray<uint8> M_Flags;
		TArray<FIntPoint> M_Links;

		// The search: cells by their cost, and per cell its cost, valid when the search is the last one.
		TStaticArray<TArray<int32>, BucketCount> M_Buckets;
		TArray<int32> M_Costs;
		TArray<int32> M_Searches;
		int32 M_SearchIndex = 0;
		int32 M_WaitingCount = 0;
		int32 M_Target = INDEX_NONE;
		int32 M_LargestCost = 0;

		FIntPoint GetLocal(const int32 Cell) const { return FIntPoint(Cell % M_Size.X, Cell / M_Size.X); }

		FVector2D GetCellCentre(const int32 Cell) const
		{
			return (FVector2D(GetLocal(Cell) + M_Min) + FVector2D(0.5, 0.5)) * CellSize;
		}

		void ForEachCellNear(
			const FVector2D& Centre, const double Reach, TFunctionRef<void(int32 Cell, const FVector2D& CellCentre)> Visit) const
		{
			const int32 FromX = FMath::Max(0, FMath::FloorToInt32((Centre.X - Reach) / CellSize) - M_Min.X);
			const int32 FromY = FMath::Max(0, FMath::FloorToInt32((Centre.Y - Reach) / CellSize) - M_Min.Y);
			const int32 ToX = FMath::Min(M_Size.X - 1, FMath::FloorToInt32((Centre.X + Reach) / CellSize) - M_Min.X);
			const int32 ToY = FMath::Min(M_Size.Y - 1, FMath::FloorToInt32((Centre.Y + Reach) / CellSize) - M_Min.Y);
			for (int32 Y = FromY; Y <= ToY; ++Y)
			{
				for (int32 X = FromX; X <= ToX; ++X)
				{
					const int32 Cell = Y * M_Size.X + X;
					Visit(Cell, GetCellCentre(Cell));
				}
			}
		}

		void BlockArea(const FForgeMeltObstacle& Area)
		{
			ForEachCellNear(Area.BoundsCentre, Area.BoundsRadius + VehicleRadius, [this, &Area](
				const int32 Cell, const FVector2D& CellCentre)
			{
				if ((M_Flags[Cell] & GroundKnown) == 0 && Area.GetIsWithin(CellCentre, VehicleRadius))
				{
					M_Flags[Cell] |= GroundKnown;
				}
			});
		}

		void StartSearch(const int32 Target, const int32 LargestCost)
		{
			for (TArray<int32>& Bucket : M_Buckets)
			{
				Bucket.Reset();
			}
			++M_SearchIndex;
			M_WaitingCount = 0;
			M_Target = Target;
			M_LargestCost = LargestCost;
		}

		/** @return The cost between two cells when nothing is in the way. */
		int32 GetStraightCost(const int32 First, const int32 Second) const
		{
			const FIntPoint Offset = GetLocal(First) - GetLocal(Second);
			const int32 Longer = FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y));
			const int32 Shorter = FMath::Min(FMath::Abs(Offset.X), FMath::Abs(Offset.Y));
			return Longer * StraightCost + Shorter * (DiagonalCost - StraightCost);
		}

		void Reach(const int32 Cell, const int32 Cost)
		{
			if (not GetIsOpen(Cell, BlockedNow) || (GetWasReached(Cell) && M_Costs[Cell] <= Cost))
			{
				return;
			}
			if (M_Target != INDEX_NONE && Cost + GetStraightCost(Cell, M_Target) > M_LargestCost)
			{
				return;
			}
			M_Searches[Cell] = M_SearchIndex;
			M_Costs[Cell] = Cost;
			M_Buckets[Cost % BucketCount].Add(Cell);
			++M_WaitingCount;
		}

		void ReachNeighbours(const int32 Cell, const int32 Cost)
		{
			const FIntPoint Local = GetLocal(Cell);
			const int32 West = Local.X > 0 ? Cell - 1 : INDEX_NONE;
			const int32 East = Local.X < M_Size.X - 1 ? Cell + 1 : INDEX_NONE;
			const int32 South = Local.Y > 0 ? Cell - M_Size.X : INDEX_NONE;
			const int32 North = Local.Y < M_Size.Y - 1 ? Cell + M_Size.X : INDEX_NONE;
			for (const int32 Next : {West, East, South, North})
			{
				Reach(Next, Cost + StraightCost);
			}
			for (const int32 Row : {South, North})
			{
				ReachDiagonal(Row, West, Row - 1, Cost);
				ReachDiagonal(Row, East, Row + 1, Cost);
			}
			if ((M_Flags[Cell] & HasLink) != 0)
			{
				ReachAlongLinks(Cell, Cost);
			}
		}

		void ReachDiagonal(const int32 Row, const int32 Column, const int32 Next, const int32 Cost)
		{
			const bool bIsInside = Row != INDEX_NONE && Column != INDEX_NONE;
			if (bIsInside && (GetIsOpen(Row, BlockedNow) || GetIsOpen(Column, BlockedNow)))
			{
				Reach(Next, Cost + DiagonalCost);
			}
		}

		void ReachAlongLinks(const int32 Cell, const int32 Cost)
		{
			for (const FIntPoint& Link : M_Links)
			{
				if (Link.X != Cell && Link.Y != Cell)
				{
					continue;
				}
				const int32 Other = Link.X == Cell ? Link.Y : Link.X;
				Reach(Other, Cost + FMath::Clamp(GetStraightCost(Cell, Other), 1, BucketCount - 1));
			}
		}
	};

	/** @brief A place on the new channels where vehicles may have crossed before. */
	struct FStation
	{
		int32 ChannelIndex = INDEX_NONE;
		double Distance = 0.0;
		// Distance along all new channels together.
		double LineDistance = 0.0;
		int32 LeftCell = INDEX_NONE;
		int32 RightCell = INDEX_NONE;
		bool bWasOpen = false;
		// The middle of the gap in the terrain it lies in, when that is narrow.
		TOptional<double> GapCentre;
	};

	/** @brief A place for a lid. */
	struct FLidSpot
	{
		int32 ChannelIndex = INDEX_NONE;
		double Distance = 0.0;
		int32 LeftCell = INDEX_NONE;
		int32 RightCell = INDEX_NONE;
	};

	/** @brief A new channel, and what is decided about it. */
	struct FNewChannel
	{
		// Belongs to the network, which does not change until the lids are handed over.
		const FForgeMeltChannel* Channel = nullptr;
		double LineStart = 0.0;
		TArray<double> Lids;
		TArray<FForgeMeltBarrier> Barriers;

		double GetLineEnd() const { return LineStart + Channel->GetLength(); }
	};

	/** @brief Chooses the lids of the new channels: first at roads, then where vehicles lose their way. */
	class FLidPlanner
	{
	public:
		FLidPlanner(
			const FForgeMeltNetwork& Before, const TArray<int32>& NewChannelIds, const FForgeMeltTerrain& Terrain,
			const FForgeMeltNetwork& Network)
			: M_Terrain(Terrain)
			, M_NewChannels(CollectNewChannels(NewChannelIds, Network))
			, M_Grid(Terrain, GetWindow())
		{
			bM_HasGrid = not M_NewChannels.IsEmpty() && M_Grid.TryAllocate();
			if (bM_HasGrid)
			{
				BlockNetwork(Before, BlockedBefore);
				BlockNetwork(Network, BlockedNow);
			}
		}

		FForgeMeltCrossingResult Plan()
		{
			if (not bM_HasGrid)
			{
				return M_Result;
			}
			AddRoadLids();
			MakeStations();
			FindGaps();
			ServeStations();
			for (const FNewChannel& NewChannel : M_NewChannels)
			{
				M_Result.LidCount += NewChannel.Lids.Num();
			}
			return M_Result;
		}

		/** Ends the use of the network it was made with. */
		void HandOverLids(FForgeMeltNetwork& OutNetwork) const
		{
			TArray<int32> ChannelIds;
			for (const FNewChannel& NewChannel : M_NewChannels)
			{
				ChannelIds.Add(NewChannel.Channel->Id);
			}
			for (int32 ChannelIndex = 0; ChannelIndex < ChannelIds.Num(); ++ChannelIndex)
			{
				OutNetwork.SetLids(ChannelIds[ChannelIndex], M_NewChannels[ChannelIndex].Lids);
			}
		}

	private:
		const FForgeMeltTerrain& M_Terrain;
		TArray<FNewChannel> M_NewChannels;
		FCrossingGrid M_Grid;
		bool bM_HasGrid = false;
		TArray<FStation> M_Stations;
		FForgeMeltCrossingResult M_Result;
		double M_SkipUntil = 0.0;
		int32 M_FloodCount = 0;

		static TArray<FNewChannel> CollectNewChannels(const TArray<int32>& NewChannelIds, const FForgeMeltNetwork& Network)
		{
			TArray<FNewChannel> NewChannels;
			double LineStart = 0.0;
			for (const int32 ChannelId : NewChannelIds)
			{
				const FForgeMeltChannel* Channel = Network.FindChannel(ChannelId);
				if (Channel == nullptr)
				{
					continue;
				}
				FNewChannel& NewChannel = NewChannels.AddDefaulted_GetRef();
				NewChannel.Channel = Channel;
				NewChannel.LineStart = LineStart;
				AddChannelBarriers(*Channel, NewChannel.Barriers);
				LineStart = NewChannel.GetLineEnd();
			}
			return NewChannels;
		}

		FBox2D GetWindow() const
		{
			FBox2D Window(ForceInit);
			for (const FNewChannel& NewChannel : M_NewChannels)
			{
				const double Length = NewChannel.Channel->GetLength();
				const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / ForgeMeltKit::PieceLength));
				for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
				{
					Window += NewChannel.Channel->Curve.GetPoint(Length * StepIndex / StepCount);
				}
			}
			return Window.bIsValid ? Window.ExpandBy(WindowMargin) : FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
		}

		void BlockNetwork(const FForgeMeltNetwork& Network, const ECellFlag Flag)
		{
			for (const FForgeMeltBarrier& Barrier : ForgeMeltCrossings::GetBarriers(Network))
			{
				const FForgeMeltChannel* Channel = Network.FindChannel(Barrier.ChannelId);
				if (Channel != nullptr)
				{
					BlockBarrier(*Channel, Barrier, Flag);
				}
			}
			for (const FForgeMeltNode& Node : Network.GetNodes())
			{
				const bool bIsHigh = Node.Location.Z - Node.Ground >= ForgeMeltRules::UnderpassBedHeight;
				if (Node.Kind == EForgeMeltNodeKind::Pool && not bIsHigh)
				{
					M_Grid.BlockDisc(FVector2D(Node.Location), ForgeMeltKit::PoolRadius + VehicleRadius, Flag);
				}
			}
			if (Flag != BlockedNow)
			{
				return;
			}
			for (const FForgeMeltChannel& Channel : Network.GetChannels())
			{
				LinkOpenings(Channel);
			}
		}

		void BlockBarrier(const FForgeMeltChannel& Channel, const FForgeMeltBarrier& Barrier, const ECellFlag Flag)
		{
			const double HalfWidth = GetBarrierHalfWidth(Channel);
			// The discs reach over the ends by as much as a vehicle keeps clear of them, and no further.
			const double Inset = FMath::Min(HalfWidth, (Barrier.EndDistance - Barrier.StartDistance) * 0.5);
			const double From = Barrier.StartDistance + Inset;
			const double To = Barrier.EndDistance - Inset;
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32((To - From) / SampleStep));
			for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
			{
				const double Distance = FMath::Lerp(From, To, static_cast<double>(StepIndex) / StepCount);
				M_Grid.BlockDisc(Channel.Curve.GetPoint(Distance), HalfWidth + VehicleRadius, Flag);
			}
		}

		void LinkOpenings(const FForgeMeltChannel& Channel)
		{
			if (Channel.Kind == EForgeMeltChannelKind::Stair)
			{
				return;
			}
			for (const FVector2D& Opening : GetOpenings(Channel))
			{
				const double From = FMath::Max(Opening.X, ForgeMeltKit::PoolRadius);
				const double To = FMath::Min(Opening.Y, Channel.GetLength() - ForgeMeltKit::PoolRadius);
				if (To - From >= SmallestOpening && To - From <= LargestLinkedOpening)
				{
					const double Middle = (From + To) * 0.5;
					M_Grid.AddLink(M_Grid.FindCell(GetPointBeside(Channel.Curve, Middle, -SideOffset)),
					               M_Grid.FindCell(GetPointBeside(Channel.Curve, Middle, SideOffset)));
				}
			}
		}

		// ---- Places for lids

		bool GetIsLevelEnough(const FForgeMeltChannel& Channel, const double Distance) const
		{
			for (double Offset = -LidHalfReach; Offset <= LidHalfReach; Offset += SampleStep)
			{
				const double Bed = ForgeMeltRoute::GetBed(Channel.Knots, Distance + Offset);
				if (Bed - ForgeMeltRoute::GetGround(Channel.Knots, Distance + Offset) > ForgeMeltRules::LargestLidGap)
				{
					return false;
				}
			}
			const double Bed = ForgeMeltRoute::GetBed(Channel.Knots, Distance);
			for (const double ToRight : {-SideOffset, SideOffset})
			{
				const double Ground = M_Terrain.GetGroundHeight(GetPointBeside(Channel.Curve, Distance, ToRight));
				if (FMath::Abs(Ground - Bed) > LargestStepAtLidFoot)
				{
					return false;
				}
			}
			return true;
		}

		/** @return Whether a lid fits at a distance along a new channel, with open ground at both feet. */
		bool FindLidSpot(const int32 ChannelIndex, const double Distance, FLidSpot& OutSpot)
		{
			const FNewChannel& NewChannel = M_NewChannels[ChannelIndex];
			const FForgeMeltChannel& Channel = *NewChannel.Channel;
			const bool bHasRoom = Channel.Kind == EForgeMeltChannelKind::Flow && Distance >= LidStartClearance &&
				Distance <= Channel.GetLength() - LidEndClearance;
			const bool bIsBesideLid = NewChannel.Lids.ContainsByPredicate([Distance](const double Centre)
			{
				return FMath::Abs(Centre - Distance) < 2.0 * LidHalfReach;
			});
			if (not bHasRoom || bIsBesideLid)
			{
				return false;
			}
			OutSpot = {ChannelIndex, Distance, M_Grid.FindCell(GetPointBeside(Channel.Curve, Distance, -SideOffset)),
			           M_Grid.FindCell(GetPointBeside(Channel.Curve, Distance, SideOffset))};
			return M_Grid.GetIsOpen(OutSpot.LeftCell, BlockedNow) && M_Grid.GetIsOpen(OutSpot.RightCell, BlockedNow) &&
				GetIsLevelEnough(Channel, Distance);
		}

		/** Finds the spot on the fixed marks of its channel that is nearest to a place on the line. */
		bool FindMarkedLidSpot(const double LineDistance, FLidSpot& OutSpot)
		{
			for (int32 ChannelIndex = 0; ChannelIndex < M_NewChannels.Num(); ++ChannelIndex)
			{
				const FNewChannel& NewChannel = M_NewChannels[ChannelIndex];
				if (LineDistance >= NewChannel.LineStart && LineDistance <= NewChannel.GetLineEnd())
				{
					const double Mark = FMath::RoundToDouble((LineDistance - NewChannel.LineStart) / StationStep) * StationStep;
					return FindLidSpot(ChannelIndex, Mark, OutSpot);
				}
			}
			return false;
		}

		void AddLid(const FLidSpot& Spot)
		{
			M_NewChannels[Spot.ChannelIndex].Lids.Add(Spot.Distance);
			M_Grid.AddLink(Spot.LeftCell, Spot.RightCell);
		}

		// ---- Roads

		void AddRoadLids()
		{
			for (int32 ChannelIndex = 0; ChannelIndex < M_NewChannels.Num(); ++ChannelIndex)
			{
				if (M_NewChannels[ChannelIndex].Channel->Kind != EForgeMeltChannelKind::Flow)
				{
					continue;
				}
				TArray<double> Crossings = FindRoadCrossings(M_NewChannels[ChannelIndex].Channel->Curve);
				Crossings.Sort();
				for (const double Crossing : Crossings)
				{
					AddRoadLid(ChannelIndex, Crossing);
				}
			}
		}

		TArray<double> FindRoadCrossings(const FForgeMeltCurve& Curve) const
		{
			TArray<double> Crossings;
			const double Length = Curve.GetLength();
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / StationStep));
			TArray<FVector2D> Points;
			for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
			{
				Points.Add(Curve.GetPoint(Length * StepIndex / StepCount));
			}
			const FBox2D Bounds(Points);
			for (const FForgeMeltRoad& Road : M_Terrain.Roads)
			{
				for (int32 PointIndex = 1; PointIndex < Road.Points.Num(); ++PointIndex)
				{
					const FBox2D Stretch(TArray<FVector2D>{Road.Points[PointIndex - 1], Road.Points[PointIndex]});
					if (Stretch.Intersect(Bounds))
					{
						AddCrossings(Points, Length / StepCount, Road.Points[PointIndex - 1], Road.Points[PointIndex], Crossings);
					}
				}
			}
			return Crossings;
		}

		static void AddCrossings(
			const TArray<FVector2D>& Points, const double PointSpacing, const FVector2D& RoadStart, const FVector2D& RoadEnd,
			TArray<double>& OutCrossings)
		{
			const FVector2D Along = RoadEnd - RoadStart;
			for (int32 PointIndex = 1; PointIndex < Points.Num(); ++PointIndex)
			{
				if (not ForgeMeltMath::GetDoStretchesCross(Points[PointIndex - 1], Points[PointIndex], RoadStart, RoadEnd))
				{
					continue;
				}
				const double Before = FMath::Abs(FVector2D::CrossProduct(Along, Points[PointIndex - 1] - RoadStart));
				const double After = FMath::Abs(FVector2D::CrossProduct(Along, Points[PointIndex] - RoadStart));
				const double Fraction = Before + After > 0.0 ? Before / (Before + After) : 0.5;
				OutCrossings.Add((PointIndex - 1 + Fraction) * PointSpacing);
			}
		}

		/** @return Whether vehicles pass there anyway, by a lid or below the channel. */
		bool GetIsServed(const FNewChannel& NewChannel, const double Distance) const
		{
			const bool bHasLid = NewChannel.Lids.ContainsByPredicate([Distance](const double Centre)
			{
				return FMath::Abs(Centre - Distance) < RoadServedDistance;
			});
			return bHasLid || not GetIsBarrier(NewChannel, Distance);
		}

		static bool GetIsBarrier(const FNewChannel& NewChannel, const double Distance)
		{
			return NewChannel.Barriers.ContainsByPredicate([Distance](const FForgeMeltBarrier& Barrier)
			{
				return Distance >= Barrier.StartDistance && Distance <= Barrier.EndDistance;
			});
		}

		void AddRoadLid(const int32 ChannelIndex, const double Crossing)
		{
			if (GetIsServed(M_NewChannels[ChannelIndex], Crossing))
			{
				return;
			}
			for (double Shift = 0.0; Shift <= LargestRoadShift; Shift += SampleStep)
			{
				FLidSpot Spot;
				if (FindLidSpot(ChannelIndex, Crossing - Shift, Spot) || FindLidSpot(ChannelIndex, Crossing + Shift, Spot))
				{
					AddLid(Spot);
					return;
				}
			}
		}

		// ---- Ground that is cut off

		void MakeStations()
		{
			for (int32 ChannelIndex = 0; ChannelIndex < M_NewChannels.Num(); ++ChannelIndex)
			{
				const FNewChannel& NewChannel = M_NewChannels[ChannelIndex];
				const FForgeMeltCurve& Curve = NewChannel.Channel->Curve;
				for (double Distance = 0.0; Distance <= NewChannel.Channel->GetLength(); Distance += StationStep)
				{
					FStation Station;
					Station.ChannelIndex = ChannelIndex;
					Station.Distance = Distance;
					Station.LineDistance = NewChannel.LineStart + Distance;
					const FVector2D Left = GetPointBeside(Curve, Distance, -SideOffset);
					const FVector2D Right = GetPointBeside(Curve, Distance, SideOffset);
					Station.LeftCell = M_Grid.FindCell(Left);
					Station.RightCell = M_Grid.FindCell(Right);
					Station.bWasOpen = M_Grid.GetWasStraightWayOpen(Left, Right);
					M_Stations.Add(Station);
				}
			}
		}

		/** @return Where the ground closes just past the end of the line; unset when it stays open. */
		TOptional<double> FindClosedGroundAhead()
		{
			const FForgeMeltCurve& Curve = M_NewChannels.Last().Channel->Curve;
			const double Length = Curve.GetLength();
			const FVector2D End = Curve.GetPoint(Length);
			const FVector2D Forward = ForgeMeltMath::GetDirection(Curve.GetYawAt(Length));
			const FVector2D Side = ForgeMeltMath::GetRight(Curve.GetYawAt(Length)) * SideOffset;
			for (double Ahead = StationStep; Ahead <= LookAhead; Ahead += StationStep)
			{
				const FVector2D Point = End + Forward * Ahead;
				if (not M_Grid.GetWasStraightWayOpen(Point - Side, Point + Side))
				{
					return M_NewChannels.Last().GetLineEnd() + Ahead;
				}
			}
			return TOptional<double>();
		}

		/** Finds the narrow gaps in the terrain that the line runs across. */
		void FindGaps()
		{
			int32 FirstIndex = 0;
			while (FirstIndex < M_Stations.Num())
			{
				if (not M_Stations[FirstIndex].bWasOpen)
				{
					++FirstIndex;
					continue;
				}
				int32 EndIndex = FirstIndex;
				while (M_Stations.IsValidIndex(EndIndex) && M_Stations[EndIndex].bWasOpen)
				{
					++EndIndex;
				}
				const TOptional<double> GapEnd = M_Stations.IsValidIndex(EndIndex)
					                                 ? TOptional<double>(M_Stations[EndIndex].LineDistance)
					                                 : FindClosedGroundAhead();
				MarkGap(FirstIndex, EndIndex, GapEnd);
				FirstIndex = EndIndex;
			}
		}

		void MarkGap(const int32 FirstIndex, const int32 EndIndex, const TOptional<double>& GapEnd)
		{
			const double GapStart = FMath::Max(0.0, M_Stations[FirstIndex].LineDistance - StationStep);
			if (not GapEnd.IsSet() || GapEnd.GetValue() - GapStart > LargestCentredGap)
			{
				return;
			}
			for (int32 StationIndex = FirstIndex; StationIndex < EndIndex; ++StationIndex)
			{
				M_Stations[StationIndex].GapCentre = (GapStart + GapEnd.GetValue()) * 0.5;
			}
		}

		void ServeStations()
		{
			for (int32 StationIndex = 0; StationIndex < M_Stations.Num(); ++StationIndex)
			{
				// Every second one is enough, but each gap is looked at.
				const bool bIsFirstOfGap = StationIndex == 0 || not M_Stations[StationIndex - 1].bWasOpen;
				if (StationIndex % 2 == 0 || bIsFirstOfGap)
				{
					ServeStation(M_Stations[StationIndex]);
				}
			}
		}

		void ServeStation(const FStation& Station)
		{
			const bool bCanLoseWay = Station.bWasOpen && Station.LineDistance >= M_SkipUntil &&
				GetIsBarrier(M_NewChannels[Station.ChannelIndex], Station.Distance) &&
				M_Grid.GetIsOpen(Station.LeftCell, BlockedNow) && M_Grid.GetIsOpen(Station.RightCell, BlockedNow);
			if (not bCanLoseWay || M_Grid.FindWay(Station.LeftCell, Station.RightCell, LongestWay).GetIsFound() ||
				GetIsPocket(Station.LeftCell) || GetIsPocket(Station.RightCell))
			{
				return;
			}
			const double Wanted = Station.GapCentre.Get(Station.LineDistance + LidAhead);
			// While the line is too short for that place, the way is only a little too long: a lid now would have to move later.
			const bool bIsLongEnough = Wanted <= M_NewChannels.Last().GetLineEnd() - LidEndClearance;
			if ((bIsLongEnough && TryServeNear(Station, Wanted)) || M_FloodCount >= LargestFloodCount)
			{
				return;
			}
			++M_FloodCount;
			if (M_Grid.FindWay(Station.LeftCell, Station.RightCell, AnyWay).GetIsFound())
			{
				M_SkipUntil = Station.LineDistance + SkipAfterLongWay;
				return;
			}
			if (TryOpenClosedWay(Station, Wanted))
			{
				return;
			}
			M_SkipUntil = Station.LineDistance + SkipAfterClosedWay;
			ReportClosedWay(Station);
		}

		bool GetIsPocket(const int32 Cell)
		{
			return M_Grid.FindWay(Cell, INDEX_NONE, AnyWay, SmallestPocketCells).ReachedCount < SmallestPocketCells;
		}

		void ReportClosedWay(const FStation& Station)
		{
			if (M_Result.bClosesLastWay)
			{
				return;
			}
			M_Result.bClosesLastWay = true;
			M_Result.ClosedWayLocation = M_NewChannels[Station.ChannelIndex].Channel->Curve.GetPoint(Station.Distance);
		}

		/** Puts a lid near a place on the line when that makes the way at a station short enough. */
		bool TryServeNear(const FStation& Station, const double Wanted)
		{
			int32 TryCount = 0;
			for (double Shift = 0.0; Shift <= LargestLidShift && TryCount < LargestTryCount; Shift += StationStep)
			{
				if (TryServeAt(Station, Wanted - Shift, TryCount) || (Shift > 0.0 && TryServeAt(Station, Wanted + Shift, TryCount)))
				{
					return true;
				}
			}
			return false;
		}

		bool TryServeAt(const FStation& Station, const double LineDistance, int32& InOutTryCount)
		{
			FLidSpot Spot;
			if (not FindMarkedLidSpot(LineDistance, Spot))
			{
				return false;
			}
			++InOutTryCount;
			M_Grid.AddLink(Spot.LeftCell, Spot.RightCell);
			const bool bHelps = M_Grid.FindWay(Station.LeftCell, Station.RightCell, LongestWay).GetIsFound();
			M_Grid.RemoveLastLink();
			if (bHelps)
			{
				AddLid(Spot);
			}
			return bHelps;
		}

		/** Puts a lid on the best place, however far, that joins the two sides again. */
		bool TryOpenClosedWay(const FStation& Station, const double Wanted)
		{
			TArray<FLidSpot> Spots;
			for (double LineDistance = 0.0; LineDistance <= M_NewChannels.Last().GetLineEnd(); LineDistance += StationStep)
			{
				FLidSpot Spot;
				if (FindMarkedLidSpot(LineDistance, Spot))
				{
					Spots.Add(Spot);
				}
			}
			if (Spots.IsEmpty())
			{
				return false;
			}
			const TArray<FIntPoint> FromLeft = GetReachedSides(Station.LeftCell, Spots);
			const TArray<FIntPoint> FromRight = GetReachedSides(Station.RightCell, Spots);
			int32 BestIndex = INDEX_NONE;
			double BestShift = 0.0;
			for (int32 SpotIndex = 0; SpotIndex < Spots.Num(); ++SpotIndex)
			{
				const bool bJoins = (FromLeft[SpotIndex].X != 0 && FromRight[SpotIndex].Y != 0) ||
					(FromLeft[SpotIndex].Y != 0 && FromRight[SpotIndex].X != 0);
				const FLidSpot& Spot = Spots[SpotIndex];
				const double Shift = FMath::Abs(M_NewChannels[Spot.ChannelIndex].LineStart + Spot.Distance - Wanted);
				if (bJoins && (BestIndex == INDEX_NONE || Shift < BestShift))
				{
					BestIndex = SpotIndex;
					BestShift = Shift;
				}
			}
			if (BestIndex == INDEX_NONE)
			{
				return false;
			}
			AddLid(Spots[BestIndex]);
			return true;
		}

		/** @return Per spot whether its left (X) and right (Y) foot can be reached from a cell. */
		TArray<FIntPoint> GetReachedSides(const int32 Cell, const TArray<FLidSpot>& Spots)
		{
			++M_FloodCount;
			M_Grid.FindWay(Cell, INDEX_NONE, AnyWay);
			TArray<FIntPoint> Sides;
			for (const FLidSpot& Spot : Spots)
			{
				Sides.Add(FIntPoint(
					M_Grid.GetWasReached(Spot.LeftCell) ? 1 : 0, M_Grid.GetWasReached(Spot.RightCell) ? 1 : 0));
			}
			return Sides;
		}
	};
}

FForgeMeltCrossingResult ForgeMeltCrossings::AddLids(
	const FForgeMeltNetwork& Before, const TArray<int32>& NewChannelIds, const FForgeMeltTerrain& Terrain,
	FForgeMeltNetwork& InOutNetwork)
{
	ForgeMeltCrossingsPrivate::FLidPlanner Planner(Before, NewChannelIds, Terrain, InOutNetwork);
	const FForgeMeltCrossingResult Result = Planner.Plan();
	Planner.HandOverLids(InOutNetwork);
	return Result;
}

TArray<FForgeMeltBarrier> ForgeMeltCrossings::GetBarriers(const FForgeMeltNetwork& Network)
{
	TArray<FForgeMeltBarrier> Barriers;
	for (const FForgeMeltChannel& Channel : Network.GetChannels())
	{
		ForgeMeltCrossingsPrivate::AddChannelBarriers(Channel, Barriers);
	}
	return Barriers;
}
