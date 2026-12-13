#include "SkirmishWallLayout.h"

#include "Misc/Crc.h"

namespace
{
	using SkirmishWallLayout::InnerFaceOffset;
	using SkirmishWallLayout::StraightPitch;

	// All in cm along the walk, measured from the meshes (Tools/SkirmishAI/Walls/solve_wall_joints.py and
	// wall_outline_proto.py, which proves the closure for every cell set).
	// The corner piece's stub: from the inner corner point to its end face on the next run's inner face line.
	constexpr double ConvexOutArm = 1340.2 - StraightPitch;
	// From the last straight's end to the corner point.
	constexpr double ConvexInArm = 951.4 - 3.6;
	// The corner piece's pivot to its inner corner point; its start face lies 3.6 cm past the pivot.
	constexpr double CornerToInnerCorner = 951.4;
	constexpr double CornerStartFace = 3.6;
	// Slots (one per outline edge) start this far before their lattice point.
	constexpr double SlotShift = InnerFaceOffset - ConvexOutArm;
	// The inner corner piece: its long arm reaches the corner point this far after its own slot start, its short arm
	// this far out along the next run.
	constexpr double ConcaveInArm = StraightPitch - ConvexOutArm;
	constexpr double ConcaveOutArm = StraightPitch - ConvexInArm;
	constexpr double ArmsMiddle = (ConvexInArm + ConvexOutArm) * 0.5;
	static_assert(InnerFaceOffset - ArmsMiddle < 0.01 && ArmsMiddle - InnerFaceOffset < 0.01,
		"The inner faces must stand halfway between the corner arms or the outline does not close.");

	constexpr double WallThickness = 260.0;
	// Gate C (BP_RusWallGateC): at this scale its towers span one slot and sink 78 cm into the walls at both ends.
	constexpr float GateScale = 1.25f;
	constexpr float GiantScale = 2.f * GateScale;
	// Gate C's frame about its pivot: the opening's middle along its local X, the towers' middle across (local Y; its
	// outside is -Y), and the frame's half size.
	constexpr double GateCentreAlong = -535.0;
	constexpr double GateDepthCentre = 10.0;
	constexpr double GateHalfAlong = 550.0;
	constexpr double GateHalfAcross = 130.0;

	constexpr int32 DirectionCount = 4;
	// Normalising and growing are given up after this many passes (a guard; a few always do).
	constexpr int32 MaxNormalisePasses = 64;
	constexpr int32 MaxBridges = 16;
	// The outermost run in every direction keeps room for a gate one slot clear of both corners; the base ring's front
	// for the giant gate over two slots.
	constexpr int32 MinOuterRunCells = 3;
	constexpr int32 MinFrontRunCells = 4;
	// Steps of the walk from a point inside the ring to where it leaves it.
	constexpr double ExitStep = 50.0;

	// Share of the plain straights that carry the Soviet banner (the two beside the giant gate always do).
	constexpr int32 FlagStraightPercent = 15;
	// The banner pick hashes the piece's place on this grid, so a straight that stays put through a re-plan keeps its
	// kind and is never sold for a banner swap.
	constexpr double FlagPickCell = 10.0;

	FIntPoint WallLayout_GetStep(const int32 Direction)
	{
		switch (Direction)
		{
		case 0:
			return FIntPoint(1, 0);
		case 1:
			return FIntPoint(0, 1);
		case 2:
			return FIntPoint(-1, 0);
		default:
			return FIntPoint(0, -1);
		}
	}

	/** The outward side of a run is right of its walk (the outline walks counter-clockwise). */
	int32 WallLayout_GetOutwardDirection(const int32 WalkDirection)
	{
		return (WalkDirection + DirectionCount - 1) % DirectionCount;
	}

	FVector2D WallLayout_GetLatticePoint(const FSkirmishWallRing& Ring, const FIntPoint& Point)
	{
		return Ring.Origin + FVector2D(Point.X, Point.Y) * StraightPitch;
	}

	bool WallLayout_GetIsBannerStraight(const FVector2D& PivotWorld)
	{
		const FIntPoint Cell(FMath::RoundToInt32(PivotWorld.X / FlagPickCell), FMath::RoundToInt32(PivotWorld.Y / FlagPickCell));
		const uint32 Hash = FCrc::MemCrc32(&Cell, sizeof(Cell));
		constexpr uint32 Percent = 100;
		return Hash % Percent < static_cast<uint32>(FlagStraightPercent);
	}

	/** One corner of the cells' outline. */
	struct FWallOutlineCorner
	{
		FIntPoint Point = FIntPoint::ZeroValue;
		int32 InDirection = 0;
		int32 OutDirection = 0;
		bool bConvex = true;
	};

	/** One straight run of the outline, corner to corner. */
	struct FWallOutlineRun
	{
		FIntPoint Start = FIntPoint::ZeroValue;
		int32 Direction = 0;
		int32 Length = 0;
		bool bStartConcave = false;
		bool bEndConcave = false;
	};

	/** Adds the cell's boundary edges, counter-clockwise, to the outline's next-edge map. */
	bool WallLayout_AddCellEdges(const TSet<FIntPoint>& Cells, const FIntPoint& Cell, TMap<FIntPoint, int32>& InOutNext)
	{
		// Per walk direction: the edge's start corner of the cell and the neighbour across it.
		const FIntPoint Starts[DirectionCount] = {Cell, Cell + FIntPoint(1, 0), Cell + FIntPoint(1, 1), Cell + FIntPoint(0, 1)};
		const FIntPoint Across[DirectionCount] = {
			Cell + FIntPoint(0, -1), Cell + FIntPoint(1, 0), Cell + FIntPoint(0, 1), Cell + FIntPoint(-1, 0)
		};
		for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
		{
			if (Cells.Contains(Across[Direction]))
			{
				continue;
			}
			if (InOutNext.Contains(Starts[Direction]))
			{
				// Two cells touch only at this corner: the outline would cross itself.
				return false;
			}
			InOutNext.Add(Starts[Direction], Direction);
		}
		return true;
	}

	/** @return False for no cells, cells touching only at a corner, or a hole (more than one outline). */
	bool WallLayout_WalkOutline(const TSet<FIntPoint>& Cells, TArray<FWallOutlineCorner>& OutCorners)
	{
		OutCorners.Reset();
		TMap<FIntPoint, int32> Next;
		for (const FIntPoint& Cell : Cells)
		{
			if (not WallLayout_AddCellEdges(Cells, Cell, Next))
			{
				return false;
			}
		}
		if (Next.IsEmpty())
		{
			return false;
		}
		FIntPoint Start = Next.CreateConstIterator().Key();
		for (const TPair<FIntPoint, int32>& Edge : Next)
		{
			Start = Edge.Key.X < Start.X || (Edge.Key.X == Start.X && Edge.Key.Y < Start.Y) ? Edge.Key : Start;
		}
		TArray<FIntPoint> Points;
		TArray<int32> Directions;
		FIntPoint Point = Start;
		do
		{
			const int32* Direction = Next.Find(Point);
			if (Direction == nullptr || Points.Num() > Next.Num())
			{
				return false;
			}
			Points.Add(Point);
			Directions.Add(*Direction);
			Point += WallLayout_GetStep(*Direction);
		}
		while (Point != Start);
		if (Points.Num() != Next.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const int32 In = Directions[(Index + Points.Num() - 1) % Points.Num()];
			const int32 Out = Directions[Index];
			if (In != Out)
			{
				OutCorners.Add({Points[Index], In, Out, Out == (In + 1) % DirectionCount});
			}
		}
		return OutCorners.Num() >= DirectionCount;
	}

	TArray<FWallOutlineRun> WallLayout_GetRuns(const TArray<FWallOutlineCorner>& Corners)
	{
		TArray<FWallOutlineRun> Runs;
		for (int32 Index = 0; Index < Corners.Num(); ++Index)
		{
			const FWallOutlineCorner& First = Corners[Index];
			const FWallOutlineCorner& Second = Corners[(Index + 1) % Corners.Num()];
			const FIntPoint Delta = Second.Point - First.Point;
			Runs.Add({First.Point, First.OutDirection, FMath::Abs(Delta.X) + FMath::Abs(Delta.Y), not First.bConvex,
			          not Second.bConvex});
		}
		return Runs;
	}

	/** Fills every row and every column of the cells between their ends, until none has a gap. */
	void WallLayout_FillRowsAndColumns(TSet<FIntPoint>& Cells)
	{
		for (int32 Pass = 0; Pass < MaxNormalisePasses; ++Pass)
		{
			TMap<int32, FIntPoint> Rows;
			TMap<int32, FIntPoint> Columns;
			for (const FIntPoint& Cell : Cells)
			{
				FIntPoint& Row = Rows.FindOrAdd(Cell.Y, FIntPoint(Cell.X, Cell.X));
				Row = FIntPoint(FMath::Min(Row.X, Cell.X), FMath::Max(Row.Y, Cell.X));
				FIntPoint& Column = Columns.FindOrAdd(Cell.X, FIntPoint(Cell.Y, Cell.Y));
				Column = FIntPoint(FMath::Min(Column.X, Cell.Y), FMath::Max(Column.Y, Cell.Y));
			}
			const int32 Before = Cells.Num();
			for (const TPair<int32, FIntPoint>& Row : Rows)
			{
				for (int32 X = Row.Value.X; X <= Row.Value.Y; ++X)
				{
					Cells.Add(FIntPoint(X, Row.Key));
				}
			}
			for (const TPair<int32, FIntPoint>& Column : Columns)
			{
				for (int32 Y = Column.Value.X; Y <= Column.Value.Y; ++Y)
				{
					Cells.Add(FIntPoint(Column.Key, Y));
				}
			}
			if (Cells.Num() == Before)
			{
				return;
			}
		}
	}

	/** @return The cells joined to the first one through shared edges. */
	TSet<FIntPoint> WallLayout_GetJoinedCells(const TSet<FIntPoint>& Cells)
	{
		TSet<FIntPoint> Joined;
		if (Cells.IsEmpty())
		{
			return Joined;
		}
		TArray<FIntPoint> Open{*Cells.CreateConstIterator()};
		Joined.Add(Open[0]);
		while (not Open.IsEmpty())
		{
			const FIntPoint Cell = Open.Pop();
			for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
			{
				const FIntPoint Neighbour = Cell + WallLayout_GetStep(Direction);
				if (Cells.Contains(Neighbour) && not Joined.Contains(Neighbour))
				{
					Joined.Add(Neighbour);
					Open.Add(Neighbour);
				}
			}
		}
		return Joined;
	}

	/** Lays an L of cells from the joined group to the nearest cell outside it. */
	void WallLayout_BridgeNearest(TSet<FIntPoint>& Cells, const TSet<FIntPoint>& Joined)
	{
		FIntPoint From = FIntPoint::ZeroValue;
		FIntPoint To = FIntPoint::ZeroValue;
		int32 Best = TNumericLimits<int32>::Max();
		for (const FIntPoint& Inside : Joined)
		{
			for (const FIntPoint& Cell : Cells)
			{
				const int32 Distance = FMath::Abs(Cell.X - Inside.X) + FMath::Abs(Cell.Y - Inside.Y);
				if (not Joined.Contains(Cell) && Distance < Best)
				{
					Best = Distance;
					From = Inside;
					To = Cell;
				}
			}
		}
		for (int32 X = FMath::Min(From.X, To.X); X <= FMath::Max(From.X, To.X); ++X)
		{
			Cells.Add(FIntPoint(X, From.Y));
		}
		for (int32 Y = FMath::Min(From.Y, To.Y); Y <= FMath::Max(From.Y, To.Y); ++Y)
		{
			Cells.Add(FIntPoint(To.X, Y));
		}
	}

	void WallLayout_FillBoundingRectangle(TSet<FIntPoint>& Cells)
	{
		FIntPoint Min(TNumericLimits<int32>::Max(), TNumericLimits<int32>::Max());
		FIntPoint Max(TNumericLimits<int32>::Lowest(), TNumericLimits<int32>::Lowest());
		for (const FIntPoint& Cell : Cells)
		{
			Min = FIntPoint(FMath::Min(Min.X, Cell.X), FMath::Min(Min.Y, Cell.Y));
			Max = FIntPoint(FMath::Max(Max.X, Cell.X), FMath::Max(Max.Y, Cell.Y));
		}
		for (int32 X = Min.X; X <= Max.X; ++X)
		{
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				Cells.Add(FIntPoint(X, Y));
			}
		}
	}

	/** Joins every group of cells into one (row and column gaps filled), else takes the bounding rectangle. */
	void WallLayout_JoinAndFill(TSet<FIntPoint>& Cells)
	{
		for (int32 Bridge = 0; Bridge <= MaxBridges; ++Bridge)
		{
			WallLayout_FillRowsAndColumns(Cells);
			const TSet<FIntPoint> Joined = WallLayout_GetJoinedCells(Cells);
			if (Joined.Num() == Cells.Num())
			{
				return;
			}
			WallLayout_BridgeNearest(Cells, Joined);
		}
		WallLayout_FillBoundingRectangle(Cells);
	}

	/**
	 * @return Whether the outermost run toward Direction was lengthened by a cell: it holds fewer than MinCells. The
	 * cell goes on the end beside more of the ring, so the fill adds the least.
	 */
	bool WallLayout_WidenOuterRun(TSet<FIntPoint>& Cells, const int32 Direction, const int32 MinCells)
	{
		const FIntPoint Out = WallLayout_GetStep(Direction);
		const FIntPoint Left(-Out.Y, Out.X);
		const auto Dot = [](const FIntPoint& First, const FIntPoint& Second) { return First.X * Second.X + First.Y * Second.Y; };
		int32 Outermost = TNumericLimits<int32>::Lowest();
		for (const FIntPoint& Cell : Cells)
		{
			Outermost = FMath::Max(Outermost, Dot(Cell, Out));
		}
		int32 Low = TNumericLimits<int32>::Max();
		int32 High = TNumericLimits<int32>::Lowest();
		for (const FIntPoint& Cell : Cells)
		{
			if (Dot(Cell, Out) == Outermost)
			{
				Low = FMath::Min(Low, Dot(Cell, Left));
				High = FMath::Max(High, Dot(Cell, Left));
			}
		}
		if (High - Low + 1 >= MinCells)
		{
			return false;
		}
		const FIntPoint BelowLow = Out * (Outermost - 1) + Left * (Low - 1);
		const bool bGrowLow = Cells.Contains(BelowLow);
		Cells.Add(Out * Outermost + Left * (bGrowLow ? Low - 1 : High + 1));
		return true;
	}

	/** Makes the cells one block with no row or column gap and room for the gates on every outer run. */
	void WallLayout_Normalise(FSkirmishWallRing& Ring)
	{
		if (Ring.Cells.IsEmpty())
		{
			return;
		}
		for (int32 Pass = 0; Pass < MaxNormalisePasses; ++Pass)
		{
			WallLayout_JoinAndFill(Ring.Cells);
			bool bWidened = false;
			for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
			{
				const bool bGiantFront = Ring.Style == ESkirmishWallRingStyle::Base && Direction == Ring.FrontSide;
				bWidened |= WallLayout_WidenOuterRun(Ring.Cells, Direction, bGiantFront ? MinFrontRunCells : MinOuterRunCells);
			}
			if (not bWidened)
			{
				break;
			}
		}
		TArray<FWallOutlineCorner> Corners;
		if (not ensureMsgf(WallLayout_WalkOutline(Ring.Cells, Corners), TEXT("Skirmish wall cells do not form one outline")))
		{
			WallLayout_FillBoundingRectangle(Ring.Cells);
		}
	}

	/** @return The cells the boxes, each grown by Margin less the inner face offset, reach into. */
	TArray<FIntPoint> WallLayout_GetNeededCells(const FVector2D& Origin, const FSkirmishWallContain& Contain, const double Margin)
	{
		TArray<FIntPoint> Needed;
		const double Grow = Margin - InnerFaceOffset;
		for (const FBox2D& Box : Contain.Boxes)
		{
			FVector2D Min = Box.Min - FVector2D(Grow, Grow);
			FVector2D Max = Box.Max + FVector2D(Grow, Grow);
			// A margin under the inner face offset can turn a small box inside out: then its middle is enough.
			Min = FVector2D(FMath::Min(Min.X, Box.GetCenter().X), FMath::Min(Min.Y, Box.GetCenter().Y));
			Max = FVector2D(FMath::Max(Max.X, Box.GetCenter().X), FMath::Max(Max.Y, Box.GetCenter().Y));
			const FIntPoint First(FMath::FloorToInt32((Min.X - Origin.X) / StraightPitch), FMath::FloorToInt32((Min.Y - Origin.Y) / StraightPitch));
			const FIntPoint Last(FMath::Max(First.X, FMath::CeilToInt32((Max.X - Origin.X) / StraightPitch) - 1),
			                     FMath::Max(First.Y, FMath::CeilToInt32((Max.Y - Origin.Y) / StraightPitch) - 1));
			for (int32 X = First.X; X <= Last.X; ++X)
			{
				for (int32 Y = First.Y; Y <= Last.Y; ++Y)
				{
					Needed.AddUnique(FIntPoint(X, Y));
				}
			}
		}
		return Needed;
	}

	/** Sets the world start and end of a piece's inner face from its own pose only (as the meshes define them). */
	void WallLayout_SetInnerEnds(FSkirmishWallPiecePlan& Piece)
	{
		const FVector2D Out = Piece.Outward;
		const FVector2D Walk(-Out.Y, Out.X);
		switch (Piece.Kind)
		{
		case ESkirmishWallPiece::Gate:
		case ESkirmishWallPiece::GiantGate:
			{
				const FVector2D Shafts = Piece.Pivot + Walk * (GateCentreAlong * Piece.Scale) - Out * (GateDepthCentre * Piece.Scale);
				const FVector2D Face = Shafts - Out * (WallThickness * 0.5);
				const double Half = StraightPitch * (Piece.Kind == ESkirmishWallPiece::GiantGate ? 1.0 : 0.5);
				Piece.InnerStart = Face - Walk * Half;
				Piece.InnerEnd = Face + Walk * Half;
				return;
			}
		case ESkirmishWallPiece::Corner:
			Piece.InnerStart = Piece.Pivot + Walk * CornerStartFace;
			// The next run walks inward (left of this one): the stub's end face lies on its inner face line.
			Piece.InnerEnd = Piece.Pivot + Walk * CornerToInnerCorner - Out * ConvexOutArm;
			return;
		case ESkirmishWallPiece::InnerCorner:
			Piece.InnerStart = Piece.Pivot - Walk * StraightPitch;
			// The next run walks outward: the short arm's end face lies on its inner face line.
			Piece.InnerEnd = Piece.Pivot - Walk * (StraightPitch - ConcaveInArm) + Out * ConcaveOutArm;
			return;
		default:
			Piece.InnerStart = Piece.Pivot - Walk * SkirmishWallLayout::GetStraightLength(Piece.Kind);
			Piece.InnerEnd = Piece.Pivot;
		}
	}

	/** Writes the pieces of one run of the outline; see SkirmishWallLayout::LayoutRing. */
	struct FWallRunWriter
	{
		const FSkirmishWallRing& Ring;
		const FWallOutlineRun& Run;
		TArray<FSkirmishWallPiecePlan>& Out;

		FVector2D GetWalk() const { return SkirmishWallLayout::GetDirection(Run.Direction); }
		FVector2D GetOutward() const { return SkirmishWallLayout::GetDirection(WallLayout_GetOutwardDirection(Run.Direction)); }

		FVector2D GetInner(const double Along) const
		{
			return WallLayout_GetLatticePoint(Ring, Run.Start) + GetWalk() * Along + GetOutward() * InnerFaceOffset;
		}

		static double GetSlotEnd(const int32 Slot)
		{
			return (Slot + 1) * StraightPitch - SlotShift;
		}

		FIntPoint GetEdgeStart(const int32 Slot) const
		{
			return Run.Start + WallLayout_GetStep(Run.Direction) * Slot;
		}

		/** A gate stands one slot clear of the corners (two after an inward one, whose short arm fills slot 0). */
		bool GetIsGateSlot(const int32 Slot) const
		{
			return Slot >= (Run.bStartConcave ? 2 : 1) && Slot <= Run.Length - 2;
		}

		bool GetHasGate(const int32 Slot, const bool bGiant) const
		{
			const bool bFits = GetIsGateSlot(Slot) && (not bGiant || GetIsGateSlot(Slot + 1));
			return bFits && Ring.Gates.Contains(FSkirmishWallGateSite{GetEdgeStart(Slot), Run.Direction, bGiant});
		}

		FSkirmishWallPiecePlan& Emit(const ESkirmishWallPiece Kind, const int32 Slot) const
		{
			FSkirmishWallPiecePlan& Piece = Out.AddDefaulted_GetRef();
			Piece.Kind = Kind;
			Piece.Outward = GetOutward();
			Piece.Side = WallLayout_GetOutwardDirection(Run.Direction);
			Piece.EdgeStart = GetEdgeStart(FMath::Min(Slot, Run.Length - 1));
			Piece.EdgeDir = Run.Direction;
			Piece.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Piece.Outward.Y, Piece.Outward.X));
			return Piece;
		}

		void EmitWall(const ESkirmishWallPiece Kind, const int32 Slot) const
		{
			FSkirmishWallPiecePlan& Piece = Emit(Kind, Slot);
			Piece.Pivot = GetInner(GetSlotEnd(Slot));
			if (Kind == ESkirmishWallPiece::Straight && WallLayout_GetIsBannerStraight(Piece.Pivot))
			{
				Piece.Kind = ESkirmishWallPiece::FlagStraight;
			}
			WallLayout_SetInnerEnds(Piece);
		}

		void EmitGate(const int32 Slot, const bool bGiant) const
		{
			FSkirmishWallPiecePlan& Piece = Emit(bGiant ? ESkirmishWallPiece::GiantGate : ESkirmishWallPiece::Gate, Slot);
			const int32 Span = bGiant ? 2 : 1;
			const FVector2D Face = GetInner(GetSlotEnd(Slot + Span - 1) - Span * StraightPitch * 0.5);
			const FVector2D Shafts = Face + GetOutward() * (WallThickness * 0.5);
			Piece.Scale = bGiant ? GiantScale : GateScale;
			Piece.Pivot = Shafts - GetWalk() * (GateCentreAlong * Piece.Scale) + GetOutward() * (GateDepthCentre * Piece.Scale);
			Piece.Yaw = FMath::RadiansToDegrees(FMath::Atan2(GetWalk().Y, GetWalk().X));
			WallLayout_SetInnerEnds(Piece);
		}

		void EmitCorner() const
		{
			FSkirmishWallPiecePlan& Piece = Emit(ESkirmishWallPiece::Corner, Run.Length - 1);
			Piece.Pivot = GetInner(Run.Length * StraightPitch + InnerFaceOffset - CornerToInnerCorner);
			WallLayout_SetInnerEnds(Piece);
		}

		void Write() const
		{
			for (int32 Slot = 0; Slot < Run.Length; ++Slot)
			{
				if (Slot == 0 && Run.bStartConcave)
				{
					// The inner corner piece's short arm fills it.
					continue;
				}
				if (Slot == Run.Length - 1 && Run.bEndConcave)
				{
					EmitWall(ESkirmishWallPiece::InnerCorner, Slot);
					continue;
				}
				WriteSlot(Slot);
			}
			if (not Run.bEndConcave)
			{
				EmitCorner();
			}
		}

		void WriteSlot(int32& InOutSlot) const
		{
			if (GetHasGate(InOutSlot, true))
			{
				EmitGate(InOutSlot, true);
				++InOutSlot;
				return;
			}
			if (GetHasGate(InOutSlot, false))
			{
				EmitGate(InOutSlot, false);
				return;
			}
			// The straights on both sides of the giant gate carry the banner.
			const bool bBesideGiant = GetHasGate(InOutSlot + 1, true) || GetHasGate(InOutSlot - 2, true);
			EmitWall(ESkirmishWallPiece::Straight, InOutSlot);
			if (bBesideGiant)
			{
				Out.Last().Kind = ESkirmishWallPiece::FlagStraight;
			}
		}

		void WriteGateCandidates(const bool bGiant) const
		{
			for (int32 Slot = 0; Slot < Run.Length; ++Slot)
			{
				if (GetIsGateSlot(Slot) && (not bGiant || GetIsGateSlot(Slot + 1)))
				{
					EmitGate(Slot, bGiant);
				}
			}
		}
	};

	TArray<FWallOutlineRun> WallLayout_GetRingRuns(const FSkirmishWallRing& Ring)
	{
		TArray<FWallOutlineCorner> Corners;
		if (not WallLayout_WalkOutline(Ring.Cells, Corners))
		{
			return {};
		}
		return WallLayout_GetRuns(Corners);
	}

	void WallLayout_AddBox(const FSkirmishWallPiecePlan& Piece, const FVector2D& LocalCentre, const FVector2D& HalfExtent,
	                       TArray<FSkirmishWallBox>& OutBoxes)
	{
		const FVector2D AxisX = SkirmishWallLayout::GetGridAxisX(Piece.Yaw);
		const FVector2D AxisY(-AxisX.Y, AxisX.X);
		FSkirmishWallBox& Box = OutBoxes.AddDefaulted_GetRef();
		Box.Centre = Piece.Pivot + AxisX * LocalCentre.X + AxisY * LocalCentre.Y;
		Box.AxisX = AxisX;
		Box.HalfExtent = HalfExtent;
	}
}

void FSkirmishWallContain::Add(const FBox2D& Box)
{
	if (not Box.bIsValid)
	{
		return;
	}
	Boxes.Add(Box);
	Bounds += Box;
}

void FSkirmishWallContain::Add(const FSkirmishWallContain& Other)
{
	for (const FBox2D& Box : Other.Boxes)
	{
		Add(Box);
	}
}

bool FSkirmishWallPiecePlan::GetIsSamePlacement(const FSkirmishWallPiecePlan& Other) const
{
	constexpr double SamePlaceCm = 2.0;
	constexpr float SameYawDegrees = 0.5f;
	constexpr float SameScale = 0.01f;
	return Kind == Other.Kind && FVector2D::Distance(Pivot, Other.Pivot) < SamePlaceCm
		&& FMath::Abs(FRotator::NormalizeAxis(Yaw - Other.Yaw)) < SameYawDegrees && FMath::Abs(Scale - Other.Scale) < SameScale;
}

const TCHAR* SkirmishWallLayout::GetPieceClassPath(const ESkirmishWallPiece Kind)
{
	switch (Kind)
	{
	case ESkirmishWallPiece::FlagStraight:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_WallFlag_Soviet.Rus_Building_WallFlag_Soviet_C");
	case ESkirmishWallPiece::Corner:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_WallLeftConnection_Soviet.Rus_Building_WallLeftConnection_Soviet_C");
	case ESkirmishWallPiece::InnerCorner:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_WallInnerCorner_Soviet.Rus_Building_WallInnerCorner_Soviet_C");
	case ESkirmishWallPiece::Gate:
	case ESkirmishWallPiece::GiantGate:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/BP_RusWallGateC.BP_RusWallGateC_C");
	case ESkirmishWallPiece::HalfStraight:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_WallHalf_Soviet.Rus_Building_WallHalf_Soviet_C");
	case ESkirmishWallPiece::QuarterStraight:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_WallQuarter_Soviet.Rus_Building_WallQuarter_Soviet_C");
	default:
		return TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_Wall_Soviet.Rus_Building_Wall_Soviet_C");
	}
}

bool SkirmishWallLayout::GetIsGate(const ESkirmishWallPiece Kind)
{
	return Kind == ESkirmishWallPiece::Gate || Kind == ESkirmishWallPiece::GiantGate;
}

bool SkirmishWallLayout::GetIsStraightPart(const ESkirmishWallPiece Kind)
{
	return Kind == ESkirmishWallPiece::HalfStraight || Kind == ESkirmishWallPiece::QuarterStraight;
}

double SkirmishWallLayout::GetStraightLength(const ESkirmishWallPiece Kind)
{
	constexpr double HalfShare = 0.5;
	constexpr double QuarterShare = 0.25;
	switch (Kind)
	{
	case ESkirmishWallPiece::HalfStraight:
		return StraightPitch * HalfShare;
	case ESkirmishWallPiece::QuarterStraight:
		return StraightPitch * QuarterShare;
	default:
		return StraightPitch;
	}
}

FSkirmishWallPiecePlan SkirmishWallLayout::MakeStraightPart(const FSkirmishWallPiecePlan& Straight, const ESkirmishWallPiece PartKind,
                                                             const int32 Index)
{
	FSkirmishWallPiecePlan Part = Straight;
	Part.Kind = PartKind;
	const double Length = GetStraightLength(PartKind);
	const FVector2D Walk(-Straight.Outward.Y, Straight.Outward.X);
	// The straight's pivot is its slot's front end; part Index ends Index + 1 lengths after the slot's start.
	Part.Pivot = Straight.Pivot - Walk * (StraightPitch - (Index + 1) * Length);
	WallLayout_SetInnerEnds(Part);
	return Part;
}

FVector2D SkirmishWallLayout::GetGridAxisX(const float GridYaw)
{
	const double Radians = FMath::DegreesToRadians(static_cast<double>(GridYaw));
	return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
}

FVector2D SkirmishWallLayout::GridToWorld(const FVector2D& Grid, const float GridYaw)
{
	const FVector2D AxisX = GetGridAxisX(GridYaw);
	const FVector2D AxisY(-AxisX.Y, AxisX.X);
	return AxisX * Grid.X + AxisY * Grid.Y;
}

FVector2D SkirmishWallLayout::WorldToGrid(const FVector2D& World, const float GridYaw)
{
	const FVector2D AxisX = GetGridAxisX(GridYaw);
	const FVector2D AxisY(-AxisX.Y, AxisX.X);
	return FVector2D(FVector2D::DotProduct(World, AxisX), FVector2D::DotProduct(World, AxisY));
}

FVector2D SkirmishWallLayout::GetDirection(const int32 Direction)
{
	const FIntPoint Step = WallLayout_GetStep(Direction);
	return FVector2D(Step.X, Step.Y);
}

FSkirmishWallRing SkirmishWallLayout::MakeRing(const FSkirmishWallContain& Contain, const FVector2D& FrontDirection,
                                               const double Margin, const ESkirmishWallRingStyle Style)
{
	FSkirmishWallRing Ring;
	Ring.Style = Style;
	Ring.FrontDirection = FrontDirection.IsNearlyZero() ? FVector2D(1., 0.) : FrontDirection.GetSafeNormal();
	double BestDot = -TNumericLimits<double>::Max();
	for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
	{
		const double Dot = FVector2D::DotProduct(GetDirection(Direction), Ring.FrontDirection);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			Ring.FrontSide = Direction;
		}
	}
	if (Contain.IsEmpty())
	{
		return Ring;
	}
	Ring.Centre = Contain.Bounds.GetCenter();
	// The lattice is fixed here for the ring's life: growth then only adds cells, and pieces that stay put are kept.
	Ring.Origin = Ring.Centre - FVector2D(StraightPitch, StraightPitch) * 0.5;
	Ring.Cells.Append(WallLayout_GetNeededCells(Ring.Origin, Contain, Margin));
	WallLayout_Normalise(Ring);
	return Ring;
}

int32 SkirmishWallLayout::GrowRing(FSkirmishWallRing& Ring, const FSkirmishWallContain& Contain, const double Margin)
{
	if (Ring.Cells.IsEmpty())
	{
		return 0;
	}
	return AddCells(Ring, WallLayout_GetNeededCells(Ring.Origin, Contain, Margin));
}

int32 SkirmishWallLayout::AddCells(FSkirmishWallRing& Ring, const TArray<FIntPoint>& NewCells)
{
	const int32 Before = Ring.Cells.Num();
	Ring.Cells.Append(NewCells);
	if (Ring.Cells.Num() == Before)
	{
		return 0;
	}
	WallLayout_Normalise(Ring);
	return Ring.Cells.Num() - Before;
}

FIntPoint SkirmishWallLayout::GetOutsideCell(const FIntPoint& EdgeStart, const int32 EdgeDir)
{
	switch (EdgeDir)
	{
	case 0:
		return EdgeStart + FIntPoint(0, -1);
	case 1:
		return EdgeStart;
	case 2:
		return EdgeStart + FIntPoint(-1, 0);
	default:
		return EdgeStart + FIntPoint(-1, -1);
	}
}

void SkirmishWallLayout::PushSide(FSkirmishWallRing& Ring, const int32 Side, const int32 Steps)
{
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		TArray<FIntPoint> Outside;
		for (const FWallOutlineRun& Run : WallLayout_GetRingRuns(Ring))
		{
			if (WallLayout_GetOutwardDirection(Run.Direction) != Side)
			{
				continue;
			}
			for (int32 Slot = 0; Slot < Run.Length; ++Slot)
			{
				Outside.Add(GetOutsideCell(Run.Start + WallLayout_GetStep(Run.Direction) * Slot, Run.Direction));
			}
		}
		AddCells(Ring, Outside);
	}
}

TArray<FSkirmishWallPiecePlan> SkirmishWallLayout::LayoutRing(const FSkirmishWallRing& Ring)
{
	TArray<FSkirmishWallPiecePlan> Pieces;
	for (const FWallOutlineRun& Run : WallLayout_GetRingRuns(Ring))
	{
		const FWallRunWriter Writer{Ring, Run, Pieces};
		Writer.Write();
	}
	constexpr double ClosureTolerance = 0.1;
	ensureMsgf(Pieces.IsEmpty() || GetWorstJointGap(Pieces) < ClosureTolerance, TEXT("Skirmish wall ring has a %.2f cm gap"),
	           GetWorstJointGap(Pieces));
	return Pieces;
}

TArray<FSkirmishWallPiecePlan> SkirmishWallLayout::GetGateCandidates(const FSkirmishWallRing& Ring, const bool bGiant)
{
	TArray<FSkirmishWallPiecePlan> Candidates;
	for (const FWallOutlineRun& Run : WallLayout_GetRingRuns(Ring))
	{
		const FWallRunWriter Writer{Ring, Run, Candidates};
		Writer.WriteGateCandidates(bGiant);
	}
	return Candidates;
}

double SkirmishWallLayout::GetWorstJointGap(const TArray<FSkirmishWallPiecePlan>& Layout)
{
	double Worst = 0.0;
	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FSkirmishWallPiecePlan& Next = Layout[(Index + 1) % Layout.Num()];
		Worst = FMath::Max(Worst, FVector2D::Distance(Layout[Index].InnerEnd, Next.InnerStart));
	}
	return Worst;
}

TArray<FVector2D> SkirmishWallLayout::GetInnerCorners(const FSkirmishWallRing& Ring)
{
	TArray<FVector2D> Points;
	TArray<FWallOutlineCorner> Corners;
	if (not WallLayout_WalkOutline(Ring.Cells, Corners))
	{
		return Points;
	}
	for (const FWallOutlineCorner& Corner : Corners)
	{
		// The two runs' inner face lines cross here, each InnerFaceOffset out of its own run.
		const FVector2D Shift = GetDirection(WallLayout_GetOutwardDirection(Corner.InDirection))
			+ GetDirection(WallLayout_GetOutwardDirection(Corner.OutDirection));
		Points.Add(WallLayout_GetLatticePoint(Ring, Corner.Point) + Shift * InnerFaceOffset);
	}
	return Points;
}

FBox2D SkirmishWallLayout::GetInnerRect(const FSkirmishWallRing& Ring)
{
	FBox2D Rect(ForceInit);
	for (const FVector2D& Point : GetInnerCorners(Ring))
	{
		Rect += Point;
	}
	return Rect;
}

TArray<FSkirmishWallBox> SkirmishWallLayout::GetPieceBoxes(const FSkirmishWallPiecePlan& Piece)
{
	// Local boxes around each mesh's body, from its bounds: walls x out of the base and y along the walk; gate C x along
	// the walk and y into the base.
	TArray<FSkirmishWallBox> Boxes;
	switch (Piece.Kind)
	{
	case ESkirmishWallPiece::Corner:
		WallLayout_AddBox(Piece, FVector2D(130.0, 475.7), FVector2D(130.0, 475.7), Boxes);
		WallLayout_AddBox(Piece, FVector2D(50.5, 1081.7), FVector2D(209.5, 130.3), Boxes);
		break;
	case ESkirmishWallPiece::InnerCorner:
		// The long arm up to the corner point; the short arm lies inside the long arm's depth.
		WallLayout_AddBox(Piece, FVector2D(130.0, -670.1), FVector2D(130.0, 511.06), Boxes);
		break;
	case ESkirmishWallPiece::Gate:
	case ESkirmishWallPiece::GiantGate:
		WallLayout_AddBox(Piece, FVector2D(GateCentreAlong, GateDepthCentre) * Piece.Scale,
		                  FVector2D(GateHalfAlong, GateHalfAcross) * Piece.Scale, Boxes);
		break;
	default:
		{
			const double HalfLength = SkirmishWallLayout::GetStraightLength(Piece.Kind) * 0.5;
			WallLayout_AddBox(Piece, FVector2D(130.0, -HalfLength), FVector2D(130.0, HalfLength), Boxes);
			break;
		}
	}
	return Boxes;
}

bool SkirmishWallLayout::GetIsInside(const FSkirmishWallRing& Ring, const FVector2D& World)
{
	// The inner faces are the cells grown by InnerFaceOffset all round (square corners): inside is within that of a
	// cell. The offset is under one pitch, so only the cell under the point and its neighbours can hold it.
	const FVector2D Lattice = (World - Ring.Origin) / StraightPitch;
	const FIntPoint Under(FMath::FloorToInt32(Lattice.X), FMath::FloorToInt32(Lattice.Y));
	for (int32 X = Under.X - 1; X <= Under.X + 1; ++X)
	{
		for (int32 Y = Under.Y - 1; Y <= Under.Y + 1; ++Y)
		{
			if (not Ring.Cells.Contains(FIntPoint(X, Y)))
			{
				continue;
			}
			const FVector2D Min = WallLayout_GetLatticePoint(Ring, FIntPoint(X, Y)) - FVector2D(InnerFaceOffset, InnerFaceOffset);
			const FVector2D Max = Min + FVector2D(StraightPitch + 2.0 * InnerFaceOffset, StraightPitch + 2.0 * InnerFaceOffset);
			if (World.X > Min.X && World.Y > Min.Y && World.X < Max.X && World.Y < Max.Y)
			{
				return true;
			}
		}
	}
	return false;
}

FVector2D SkirmishWallLayout::FindExitPoint(const FSkirmishWallRing& Ring, const FVector2D& From, const FVector2D& To)
{
	const double Length = FVector2D::Distance(From, To);
	const FVector2D Step = Length > KINDA_SMALL_NUMBER ? (To - From) / Length : FVector2D::ZeroVector;
	for (double Along = 0.0; Along < Length; Along += ExitStep)
	{
		const FVector2D Point = From + Step * Along;
		if (not GetIsInside(Ring, Point))
		{
			return Point;
		}
	}
	return To;
}
