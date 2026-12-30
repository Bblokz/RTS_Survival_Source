#include "SquadMovePlanner.h"

namespace SquadMovePlannerPrivate
{
	// How many times a regular slot is pushed back one row to get clear of an already planned position.
	constexpr int32 MaximumSlotPushBacks = 4;

	/** Axes and shared bookkeeping for one BuildPlan call. */
	struct FPlanContext
	{
		FVector Facing = FVector::ForwardVector;
		FVector Right = FVector::RightVector;
		TSet<int64> UsedCoverPointIds;
		TArray<FVector> OccupiedLocations;

		// Soldiers already planned around each thin obstacle; a pole has room for one, whatever side he takes.
		TMap<uint32, int32> PlannedSoldiersPerThinObstacle;
	};

	/** Where one squad stands inside the selected formation shape, relative to the cursor and the facing. */
	struct FSquadSlot
	{
		float LateralOffset = 0.0f;
		float DepthBehindAnchor = 0.0f;
		float YawDegrees = 0.0f;
		int32 RowIndex = 0;
	};

	/** Columns and rows of the block a number of soldiers forms in the open. */
	struct FSquadBlockShape
	{
		int32 Columns = 1;
		int32 Rows = 1;
	};

	/** A wide rectangle with rows as even as possible, so seven men stand 4 + 3 instead of 5 + 2 or in one line. */
	FSquadBlockShape GetSquadBlockShape(const FSquadMovePlannerSettings& Settings, const int32 UnitCount)
	{
		FSquadBlockShape Shape;
		if (UnitCount <= 0)
		{
			return Shape;
		}
		const int32 MaximumColumns = FMath::Max(1, Settings.MaximumRegularUnitsPerRow);
		const int32 WidestColumns = FMath::Clamp(
			FMath::CeilToInt32(FMath::Sqrt(static_cast<float>(UnitCount) * Settings.RegularBlockWidthToDepthRatio)),
			1,
			MaximumColumns);
		Shape.Rows = FMath::DivideAndRoundUp(UnitCount, WidestColumns);
		Shape.Columns = FMath::DivideAndRoundUp(UnitCount, Shape.Rows);
		return Shape;
	}

	TArray<int32> CountUnitsPerSquad(const FSquadMovePlanRequest& Request)
	{
		TArray<int32> UnitCounts;
		UnitCounts.SetNumZeroed(FMath::Max(0, Request.SquadCount));
		for (const FSquadMovePlannerUnit& Unit : Request.Units)
		{
			if (UnitCounts.IsValidIndex(Unit.SquadIndex))
			{
				++UnitCounts[Unit.SquadIndex];
			}
		}
		return UnitCounts;
	}

	/** Centre-to-centre distance of neighbouring squads: the largest squad's block plus the gap between blocks. */
	FVector2D GetSquadSlotSpacing(const FSquadMovePlanRequest& Request)
	{
		const FSquadMovePlannerSettings& Settings = Request.Settings;
		FSquadBlockShape LargestShape;
		for (const int32 UnitCount : CountUnitsPerSquad(Request))
		{
			const FSquadBlockShape Shape = GetSquadBlockShape(Settings, UnitCount);
			LargestShape.Columns = FMath::Max(LargestShape.Columns, Shape.Columns);
			LargestShape.Rows = FMath::Max(LargestShape.Rows, Shape.Rows);
		}
		return FVector2D(
			static_cast<float>(LargestShape.Columns - 1) * Settings.RegularUnitSpacing + Settings.SquadGap,
			static_cast<float>(LargestShape.Rows - 1) * Settings.RegularRowSpacing + Settings.SquadGap);
	}

	int32 GetSquadsInFormationRow(const FSquadMovePlanRequest& Request, const int32 RowIndex)
	{
		const FSquadMovePlannerSettings& Settings = Request.Settings;
		switch (Request.Formation)
		{
		case EFormation::SpearFormation:
			return FMath::Min(RowIndex + 1, FMath::Max(1, Settings.SpearSquadsPerRow));
		case EFormation::ThinSpearFormation:
			return FMath::Min(RowIndex + 1, FMath::Max(1, Settings.ThinSpearSquadsPerRow));
		case EFormation::SemiCircleFormation:
			return FMath::Max(1, Settings.SemiCircleFirstArcSquads) + 2 * RowIndex;
		case EFormation::RectangleFormation:
		default:
			return FMath::Max(1, FMath::CeilToInt32(FMath::Sqrt(static_cast<float>(Request.SquadCount))));
		}
	}

	/** Squads on the wings of a semi circle turn outward and stand a little further back. */
	void ApplySemiCircleFan(const FSquadMovePlannerSettings& Settings, const float LateralIndex, FSquadSlot& InOutSlot)
	{
		constexpr float SagHalfAngleRatio = 0.5f;
		InOutSlot.YawDegrees = FMath::Clamp(
			LateralIndex * Settings.SemiCircleFanDegreesPerSquad,
			-Settings.MaximumSemiCircleFanDegrees,
			Settings.MaximumSemiCircleFanDegrees);
		InOutSlot.DepthBehindAnchor += FMath::Abs(InOutSlot.LateralOffset) * FMath::Tan(
			FMath::DegreesToRadians(FMath::Abs(InOutSlot.YawDegrees)) * SagHalfAngleRatio);
	}

	/**
	 * One slot per squad in the selected shape, front row first and left to right inside a row. The rectangle is
	 * centred on the cursor; the spear and the semi circle have their front row on it, like the mixed formation.
	 */
	TArray<FSquadSlot> BuildSquadSlots(const FSquadMovePlanRequest& Request)
	{
		TArray<FSquadSlot> Slots;
		const FVector2D SlotSpacing = GetSquadSlotSpacing(Request);
		int32 RowIndex = 0;
		while (Slots.Num() < Request.SquadCount)
		{
			const int32 SquadsInRow = FMath::Min(
				GetSquadsInFormationRow(Request, RowIndex),
				Request.SquadCount - Slots.Num());
			for (int32 ColumnIndex = 0; ColumnIndex < SquadsInRow; ++ColumnIndex)
			{
				const float LateralIndex = static_cast<float>(ColumnIndex) - static_cast<float>(SquadsInRow - 1) * 0.5f;
				FSquadSlot& Slot = Slots.AddDefaulted_GetRef();
				Slot.RowIndex = RowIndex;
				Slot.LateralOffset = LateralIndex * SlotSpacing.X;
				Slot.DepthBehindAnchor = static_cast<float>(RowIndex) * SlotSpacing.Y;
				if (Request.Formation == EFormation::SemiCircleFormation)
				{
					ApplySemiCircleFan(Request.Settings, LateralIndex, Slot);
				}
			}
			++RowIndex;
		}
		if (Request.Formation == EFormation::RectangleFormation)
		{
			const float HalfDepth = static_cast<float>(RowIndex - 1) * 0.5f * SlotSpacing.Y;
			for (FSquadSlot& Slot : Slots)
			{
				Slot.DepthBehindAnchor -= HalfDepth;
			}
		}
		return Slots;
	}

	/** A cover point that is in reach of one squad, with the distance-like cost used to rank it. */
	struct FCoverCandidate
	{
		int32 CoverPointIndex = INDEX_NONE;
		float Score = 0.0f;
	};

	bool GetIsLocationFree(const FPlanContext& Context, const FVector& Location, const float MinimumSpacing)
	{
		const float MinimumSpacingSquared = FMath::Square(MinimumSpacing);
		for (const FVector& OccupiedLocation : Context.OccupiedLocations)
		{
			if (FVector::DistSquared2D(OccupiedLocation, Location) < MinimumSpacingSquared)
			{
				return false;
			}
		}
		return true;
	}

	ESquadPlannedPositionType GetPlannedTypeForCover(const ERTSCoverType CoverType)
	{
		if (CoverType == ERTSCoverType::Prone)
		{
			return ESquadPlannedPositionType::ProneCover;
		}
		return CoverType == ERTSCoverType::Crouch
			? ESquadPlannedPositionType::CrouchCover
			: ESquadPlannedPositionType::StandingCover;
	}

	float GetCoverSnapRadius(const FSquadMovePlannerSettings& Settings, const int32 SquadUnitCount)
	{
		return FMath::Min(
			Settings.MaximumCoverSnapRadius,
			Settings.CoverSnapBaseRadius + Settings.CoverSnapRadiusPerUnit * static_cast<float>(SquadUnitCount));
	}

	FVector GetSquadCentre(const FSquadMovePlanRequest& Request, const int32 SquadIndex)
	{
		FVector LocationSum = FVector::ZeroVector;
		int32 UnitCount = 0;
		for (const FSquadMovePlannerUnit& Unit : Request.Units)
		{
			if (Unit.SquadIndex == SquadIndex)
			{
				LocationSum += Unit.Location;
				++UnitCount;
			}
		}
		return UnitCount > 0 ? LocationSum / static_cast<float>(UnitCount) : FVector::ZeroVector;
	}

	/**
	 * Decides which squad takes which slot (the result is parallel to Slots): the squads that already stand
	 * furthest forward take the front rows, and inside a row they keep their left-to-right order, so squads do
	 * not cross each other on the way.
	 */
	TArray<int32> AssignSquadsToSlots(
		const FSquadMovePlanRequest& Request,
		const FPlanContext& Context,
		const TArray<FSquadSlot>& Slots)
	{
		TArray<FVector> SquadCentres;
		SquadCentres.Reserve(Request.SquadCount);
		TArray<int32> SquadPerSlot;
		SquadPerSlot.Reserve(Request.SquadCount);
		for (int32 SquadIndex = 0; SquadIndex < Request.SquadCount; ++SquadIndex)
		{
			SquadCentres.Add(GetSquadCentre(Request, SquadIndex));
			SquadPerSlot.Add(SquadIndex);
		}
		SquadPerSlot.Sort([&SquadCentres, &Context](const int32 FirstSquad, const int32 SecondSquad)
		{
			return FVector::DotProduct(SquadCentres[FirstSquad], Context.Facing) >
				FVector::DotProduct(SquadCentres[SecondSquad], Context.Facing);
		});
		int32 RowStart = 0;
		while (RowStart < Slots.Num())
		{
			int32 RowEnd = RowStart;
			while (RowEnd < Slots.Num() && Slots[RowEnd].RowIndex == Slots[RowStart].RowIndex)
			{
				++RowEnd;
			}
			TArrayView<int32> SquadsOfRow(SquadPerSlot.GetData() + RowStart, RowEnd - RowStart);
			SquadsOfRow.Sort([&SquadCentres, &Context](const int32 FirstSquad, const int32 SecondSquad)
			{
				return FVector::DotProduct(SquadCentres[FirstSquad], Context.Right) <
					FVector::DotProduct(SquadCentres[SecondSquad], Context.Right);
			});
			RowStart = RowEnd;
		}
		return SquadPerSlot;
	}

	/**
	 * Ranks the cover in reach of one squad. Distance to the squad's anchor decides; cover facing away from the
	 * squad's facing costs extra, and is dropped entirely once the player picked the facing with the arrow.
	 */
	TArray<FCoverCandidate> GatherCoverCandidates(
		const FSquadMovePlanRequest& Request,
		const FPlanContext& Context,
		const FVector& SquadAnchor,
		const FVector& SquadFacing,
		const int32 SquadUnitCount)
	{
		const FSquadMovePlannerSettings& Settings = Request.Settings;
		const float SnapRadiusSquared = FMath::Square(GetCoverSnapRadius(Settings, SquadUnitCount));
		TArray<FCoverCandidate> Candidates;
		for (int32 CoverPointIndex = 0; CoverPointIndex < Request.CoverPoints.Num(); ++CoverPointIndex)
		{
			const FRTSCoverPoint& CoverPoint = Request.CoverPoints[CoverPointIndex];
			const float DistanceSquared = FVector::DistSquared2D(CoverPoint.Location, SquadAnchor);
			if (DistanceSquared > SnapRadiusSquared || Context.UsedCoverPointIds.Contains(CoverPoint.PointId))
			{
				continue;
			}
			// The normal points from the cover to the soldier, so the soldier looks against it.
			const float FacingAlignment = FVector::DotProduct(
				-CoverPoint.CoverNormal.GetSafeNormal2D(),
				SquadFacing);
			// An emplacement's gun turns all the way round, so its crew's spot serves every facing.
			const bool bIsEmplacementOperatorSlot = CoverPoint.bIsEmplacementOperatorSlot;
			if (Request.bFacingChosenByPlayer && not bIsEmplacementOperatorSlot &&
				FacingAlignment < Settings.MinimumChosenFacingAlignment)
			{
				continue;
			}
			const float FacingPenalty = bIsEmplacementOperatorSlot
				? -Settings.EmplacementOperatorBonus
				: (1.0f - FacingAlignment) * 0.5f * Settings.FacingMisalignmentPenalty;
			FCoverCandidate& Candidate = Candidates.AddDefaulted_GetRef();
			Candidate.CoverPointIndex = CoverPointIndex;
			Candidate.Score = FMath::Sqrt(DistanceSquared)
				+ FacingPenalty
				- (Request.PreviousCoverPointIds.Contains(CoverPoint.PointId) ? Settings.PreviousPlanBonus : 0.0f);
		}
		Candidates.Sort([](const FCoverCandidate& Left, const FCoverCandidate& Right)
		{
			return Left.Score < Right.Score;
		});
		return Candidates;
	}

	/**
	 * A soldier in plain cover right beside a prepared stand, such as the stands behind a vehicle's unfolded shields,
	 * would keep others off that stand: planned positions stay MinimumSlotSpacing apart.
	 */
	bool GetWouldBlockFreePreparedStand(
		const FSquadMovePlanRequest& Request,
		const TArray<FCoverCandidate>& Candidates,
		const FRTSCoverPoint& CoverPoint,
		const FPlanContext& Context)
	{
		if (CoverPoint.bSnapSoldierToSocket)
		{
			return false;
		}
		const float MinimumSpacing = Request.Settings.MinimumSlotSpacing;
		for (const FCoverCandidate& Candidate : Candidates)
		{
			const FRTSCoverPoint& Stand = Request.CoverPoints[Candidate.CoverPointIndex];
			if (Stand.bSnapSoldierToSocket &&
				FVector::DistSquared2D(Stand.Location, CoverPoint.Location) < FMath::Square(MinimumSpacing) &&
				GetIsLocationFree(Context, Stand.Location, MinimumSpacing))
			{
				return true;
			}
		}
		return false;
	}

	/** Takes the best-ranked cover for as many soldiers as possible while keeping planned positions apart. */
	void PickCoverPositions(
		const FSquadMovePlanRequest& Request,
		const TArray<FCoverCandidate>& Candidates,
		const int32 WantedCount,
		FPlanContext& InOutContext,
		TArray<FSquadUnitPlannedPosition>& OutPositions)
	{
		for (const FCoverCandidate& Candidate : Candidates)
		{
			if (OutPositions.Num() >= WantedCount)
			{
				return;
			}
			const FRTSCoverPoint& CoverPoint = Request.CoverPoints[Candidate.CoverPointIndex];
			const bool bThinObstacleIsFull = CoverPoint.ThinObstacleId != 0 &&
				InOutContext.PlannedSoldiersPerThinObstacle.FindRef(CoverPoint.ThinObstacleId) >=
				CoverPoint.ThinObstacleCapacity;
			if (bThinObstacleIsFull ||
				not GetIsLocationFree(InOutContext, CoverPoint.Location, Request.Settings.MinimumSlotSpacing) ||
				GetWouldBlockFreePreparedStand(Request, Candidates, CoverPoint, InOutContext))
			{
				continue;
			}
			FSquadUnitPlannedPosition& Position = OutPositions.AddDefaulted_GetRef();
			Position.Location = CoverPoint.Location;
			Position.Facing = -CoverPoint.CoverNormal.GetSafeNormal2D();
			Position.Type = GetPlannedTypeForCover(CoverPoint.CoverType);
			Position.CoverPoint = CoverPoint;
			InOutContext.UsedCoverPointIds.Add(CoverPoint.PointId);
			InOutContext.OccupiedLocations.Add(CoverPoint.Location);
			if (CoverPoint.ThinObstacleId != 0)
			{
				++InOutContext.PlannedSoldiersPerThinObstacle.FindOrAdd(CoverPoint.ThinObstacleId);
			}
		}
	}

	/**
	 * Where the front row of the soldiers without cover stands: a block centred on the squad's anchor when
	 * nobody found cover, otherwise rows behind the men in cover so they are not left in front of the wall.
	 */
	void GetRegularFormationFrame(
		const FSquadMovePlanRequest& Request,
		const FVector& SquadAnchor,
		const FVector& SquadFacing,
		const int32 RegularCount,
		const TArray<FSquadUnitPlannedPosition>& CoverPositions,
		FVector& OutOrigin,
		FVector& OutForward)
	{
		OutForward = SquadFacing;
		if (CoverPositions.IsEmpty())
		{
			const FSquadBlockShape Shape = GetSquadBlockShape(Request.Settings, RegularCount);
			OutOrigin = SquadAnchor
				+ SquadFacing * (static_cast<float>(Shape.Rows - 1) * 0.5f * Request.Settings.RegularRowSpacing);
			return;
		}
		FVector CoverCentre = FVector::ZeroVector;
		FVector CoverFacingSum = FVector::ZeroVector;
		for (const FSquadUnitPlannedPosition& CoverPosition : CoverPositions)
		{
			CoverCentre += CoverPosition.Location;
			CoverFacingSum += CoverPosition.Facing;
		}
		CoverCentre /= static_cast<float>(CoverPositions.Num());
		const FVector CoverFacing = CoverFacingSum.GetSafeNormal2D();
		if (not CoverFacing.IsNearlyZero())
		{
			OutForward = CoverFacing;
		}
		OutOrigin = CoverCentre - OutForward * Request.Settings.RegularBehindCoverDistance;
	}

	void AddRegularPositions(
		const FSquadMovePlanRequest& Request,
		const FVector& Origin,
		const FVector& Forward,
		const int32 RegularCount,
		FPlanContext& InOutContext,
		TArray<FSquadUnitPlannedPosition>& OutPositions)
	{
		const FSquadMovePlannerSettings& Settings = Request.Settings;
		const FVector RowRight = FVector::CrossProduct(FVector::UpVector, Forward);
		const int32 UnitsPerRow = GetSquadBlockShape(Settings, RegularCount).Columns;
		for (int32 RegularIndex = 0; RegularIndex < RegularCount; ++RegularIndex)
		{
			const int32 RowIndex = RegularIndex / UnitsPerRow;
			const int32 UnitsInThisRow = FMath::Min(UnitsPerRow, RegularCount - RowIndex * UnitsPerRow);
			const float LateralIndex = static_cast<float>(RegularIndex % UnitsPerRow)
				- static_cast<float>(UnitsInThisRow - 1) * 0.5f;
			FVector SlotLocation = Origin
				+ RowRight * (LateralIndex * Settings.RegularUnitSpacing)
				- Forward * (static_cast<float>(RowIndex) * Settings.RegularRowSpacing);
			for (int32 PushBack = 0;
				PushBack < MaximumSlotPushBacks &&
				not GetIsLocationFree(InOutContext, SlotLocation, Settings.MinimumSlotSpacing);
				++PushBack)
			{
				SlotLocation -= Forward * Settings.RegularRowSpacing;
			}
			FSquadUnitPlannedPosition& Position = OutPositions.AddDefaulted_GetRef();
			Position.Location = SlotLocation;
			Position.Facing = Forward;
			Position.Type = ESquadPlannedPositionType::RegularStanding;
			InOutContext.OccupiedLocations.Add(SlotLocation);
		}
	}

	/**
	 * Hands the squad's positions to its soldiers left to right, matching how they stand now, which keeps
	 * their paths from crossing without solving a full assignment problem on every mouse move.
	 */
	void AssignPositionsToSquadUnits(
		const FSquadMovePlanRequest& Request,
		const FPlanContext& Context,
		const TArray<int32>& SquadUnitIndices,
		TArray<FSquadUnitPlannedPosition>& InOutSquadPositions,
		FSquadMovePlan& InOutPlan)
	{
		TArray<int32> UnitsLeftToRight = SquadUnitIndices;
		UnitsLeftToRight.Sort([&Request, &Context](const int32 Left, const int32 Right)
		{
			return FVector::DotProduct(Request.Units[Left].Location, Context.Right) <
				FVector::DotProduct(Request.Units[Right].Location, Context.Right);
		});
		InOutSquadPositions.Sort([&Context](const FSquadUnitPlannedPosition& Left, const FSquadUnitPlannedPosition& Right)
		{
			return FVector::DotProduct(Left.Location, Context.Right) <
				FVector::DotProduct(Right.Location, Context.Right);
		});
		const int32 AssignedCount = FMath::Min(UnitsLeftToRight.Num(), InOutSquadPositions.Num());
		for (int32 AssignmentIndex = 0; AssignmentIndex < AssignedCount; ++AssignmentIndex)
		{
			InOutPlan.UnitPositions[UnitsLeftToRight[AssignmentIndex]] = InOutSquadPositions[AssignmentIndex];
		}
	}

	void PlanSquad(
		const FSquadMovePlanRequest& Request,
		const FVector& SquadAnchor,
		const FVector& SquadFacing,
		const TArray<int32>& SquadUnitIndices,
		FPlanContext& InOutContext,
		FSquadMovePlan& InOutPlan)
	{
		const int32 SquadUnitCount = SquadUnitIndices.Num();
		if (SquadUnitCount == 0)
		{
			return;
		}
		TArray<FSquadUnitPlannedPosition> SquadPositions;
		SquadPositions.Reserve(SquadUnitCount);
		const TArray<FCoverCandidate> Candidates = GatherCoverCandidates(
			Request,
			InOutContext,
			SquadAnchor,
			SquadFacing,
			SquadUnitCount);
		PickCoverPositions(Request, Candidates, SquadUnitCount, InOutContext, SquadPositions);

		const int32 RegularCount = SquadUnitCount - SquadPositions.Num();
		FVector RegularOrigin = FVector::ZeroVector;
		FVector RegularForward = FVector::ForwardVector;
		GetRegularFormationFrame(
			Request,
			SquadAnchor,
			SquadFacing,
			RegularCount,
			SquadPositions,
			RegularOrigin,
			RegularForward);
		AddRegularPositions(Request, RegularOrigin, RegularForward, RegularCount, InOutContext, SquadPositions);
		AssignPositionsToSquadUnits(Request, InOutContext, SquadUnitIndices, SquadPositions, InOutPlan);
	}

	/** One firing step on the trench wall the spread runs along. */
	struct FTrenchChainPoint
	{
		// Points into the request's CoverPoints or TakenTrenchSteps, which outlive the plan being built.
		const FRTSCoverPoint* Step = nullptr;
		bool bIsTaken = false;
		// Distance along the wall from the step nearest the anchor; negative on one side of it, positive on the other.
		float DistanceAlongTrench = 0.0f;
	};

	/** The steps of one trench wall in order along it, and the direction the wall runs at the step nearest the anchor. */
	struct FTrenchChain
	{
		TArray<FTrenchChainPoint> Points;
		FVector StartTangent = FVector::RightVector;
	};

	/** Every trench step near the anchor, the free ones first; taken ones only connect the wall. */
	struct FTrenchSteps
	{
		TArray<const FRTSCoverPoint*> Steps;
		TArray<bool> IsTaken;
	};

	bool GetIsTrenchStep(const FRTSCoverPoint& CoverPoint)
	{
		return CoverPoint.CoverType == ERTSCoverType::TrenchStandUp;
	}

	FTrenchSteps GatherTrenchSteps(const FSquadMovePlanRequest& Request)
	{
		FTrenchSteps TrenchSteps;
		for (const FRTSCoverPoint& CoverPoint : Request.CoverPoints)
		{
			if (GetIsTrenchStep(CoverPoint))
			{
				TrenchSteps.Steps.Add(&CoverPoint);
				TrenchSteps.IsTaken.Add(false);
			}
		}
		for (const FRTSCoverPoint& TakenStep : Request.TakenTrenchSteps)
		{
			TrenchSteps.Steps.Add(&TakenStep);
			TrenchSteps.IsTaken.Add(true);
		}
		return TrenchSteps;
	}

	/** Whether the cursor stands at a trench: the step nearest it, preferring the wall that protects against Facing. */
	int32 FindTrenchSpreadStart(
		const FSquadMovePlanRequest& Request,
		const FTrenchSteps& TrenchSteps,
		const FVector& Facing)
	{
		const FSquadMovePlannerSettings& Settings = Request.Settings;
		constexpr float HalfPenaltyPerMisalignment = 0.5f;
		int32 BestStep = INDEX_NONE;
		float BestScore = TNumericLimits<float>::Max();
		for (int32 StepIndex = 0; StepIndex < TrenchSteps.Steps.Num(); ++StepIndex)
		{
			const FRTSCoverPoint& Step = *TrenchSteps.Steps[StepIndex];
			const float DistanceToAnchor = FVector::Dist2D(Step.Location, Request.Anchor);
			if (DistanceToAnchor > Settings.TrenchSpreadStartRadius)
			{
				continue;
			}
			const float FacingAlignment = FVector::DotProduct(-Step.CoverNormal.GetSafeNormal2D(), Facing);
			const float Score = DistanceToAnchor +
				(1.0f - FacingAlignment) * HalfPenaltyPerMisalignment * Settings.TrenchWallFacingPenalty;
			if (Score < BestScore)
			{
				BestScore = Score;
				BestStep = StepIndex;
			}
		}
		return BestStep;
	}

	bool GetAreTrenchStepsLinked(
		const FSquadMovePlannerSettings& Settings,
		const FRTSCoverPoint& FirstStep,
		const FRTSCoverPoint& SecondStep)
	{
		return FVector::DistSquared2D(FirstStep.Location, SecondStep.Location) <=
			FMath::Square(Settings.TrenchChainLinkDistance) &&
			FVector::DotProduct(FirstStep.CoverNormal.GetSafeNormal2D(), SecondStep.CoverNormal.GetSafeNormal2D()) >=
			Settings.TrenchChainNormalSimilarity;
	}

	/** Bookkeeping of the shortest-path walk along one trench wall. */
	struct FTrenchWalk
	{
		TArray<float> PathDistances;
		// +1 or -1: the side of the start step a step lies on, inherited from the first step taken away from it.
		TArray<float> Sides;
		TArray<bool> IsSettled;
		int32 StartStep = INDEX_NONE;
	};

	/** The open step closest along the wall to the steps settled so far; INDEX_NONE once none can be reached. */
	int32 TakeClosestOpenStep(FTrenchWalk& InOutWalk)
	{
		int32 ClosestStep = INDEX_NONE;
		for (int32 StepIndex = 0; StepIndex < InOutWalk.PathDistances.Num(); ++StepIndex)
		{
			const bool bIsReachedAndOpen = not InOutWalk.IsSettled[StepIndex] &&
				InOutWalk.PathDistances[StepIndex] < TNumericLimits<float>::Max();
			if (bIsReachedAndOpen && (ClosestStep == INDEX_NONE ||
				InOutWalk.PathDistances[StepIndex] < InOutWalk.PathDistances[ClosestStep]))
			{
				ClosestStep = StepIndex;
			}
		}
		if (ClosestStep != INDEX_NONE)
		{
			InOutWalk.IsSettled[ClosestStep] = true;
		}
		return ClosestStep;
	}

	float GetSideOfStart(const FRTSCoverPoint& StartStep, const FRTSCoverPoint& Step, const FVector& StartTangent)
	{
		return FVector::DotProduct(Step.Location - StartStep.Location, StartTangent) < 0.0f ? -1.0f : 1.0f;
	}

	/** Shortens the path to every open neighbour of Current that can be reached more cheaply through it. */
	void RelaxTrenchNeighbours(
		const FSquadMovePlannerSettings& Settings,
		const FTrenchSteps& TrenchSteps,
		const FVector& StartTangent,
		const int32 Current,
		FTrenchWalk& InOutWalk)
	{
		const FRTSCoverPoint& CurrentStep = *TrenchSteps.Steps[Current];
		const FRTSCoverPoint& StartStep = *TrenchSteps.Steps[InOutWalk.StartStep];
		for (int32 Neighbour = 0; Neighbour < TrenchSteps.Steps.Num(); ++Neighbour)
		{
			const FRTSCoverPoint& NeighbourStep = *TrenchSteps.Steps[Neighbour];
			if (InOutWalk.IsSettled[Neighbour] || not GetAreTrenchStepsLinked(Settings, CurrentStep, NeighbourStep))
			{
				continue;
			}
			const float NeighbourDistance = InOutWalk.PathDistances[Current] +
				FVector::Dist2D(CurrentStep.Location, NeighbourStep.Location);
			if (NeighbourDistance >= InOutWalk.PathDistances[Neighbour])
			{
				continue;
			}
			InOutWalk.PathDistances[Neighbour] = NeighbourDistance;
			InOutWalk.Sides[Neighbour] = Current == InOutWalk.StartStep
				? GetSideOfStart(StartStep, NeighbourStep, StartTangent)
				: InOutWalk.Sides[Current];
		}
	}

	/**
	 * Walks the wall from the start step to every step reachable through neighbours (shortest path, so bends count
	 * their real length), through taken steps as well, and orders the steps along the wall.
	 */
	FTrenchChain BuildTrenchChain(
		const FSquadMovePlannerSettings& Settings,
		const FTrenchSteps& TrenchSteps,
		const int32 StartStep)
	{
		FTrenchChain Chain;
		Chain.StartTangent = FVector::CrossProduct(
			FVector::UpVector,
			TrenchSteps.Steps[StartStep]->CoverNormal.GetSafeNormal2D());
		const int32 StepCount = TrenchSteps.Steps.Num();
		FTrenchWalk Walk;
		Walk.PathDistances.Init(TNumericLimits<float>::Max(), StepCount);
		Walk.Sides.Init(1.0f, StepCount);
		Walk.IsSettled.Init(false, StepCount);
		Walk.StartStep = StartStep;
		Walk.PathDistances[StartStep] = 0.0f;
		for (int32 Current = TakeClosestOpenStep(Walk); Current != INDEX_NONE; Current = TakeClosestOpenStep(Walk))
		{
			FTrenchChainPoint& ChainPoint = Chain.Points.AddDefaulted_GetRef();
			ChainPoint.Step = TrenchSteps.Steps[Current];
			ChainPoint.bIsTaken = TrenchSteps.IsTaken[Current];
			ChainPoint.DistanceAlongTrench = Walk.PathDistances[Current] * Walk.Sides[Current];
			RelaxTrenchNeighbours(Settings, TrenchSteps, Chain.StartTangent, Current, Walk);
		}
		Chain.Points.Sort([](const FTrenchChainPoint& Left, const FTrenchChainPoint& Right)
		{
			return Left.DistanceAlongTrench < Right.DistanceAlongTrench;
		});
		return Chain;
	}

	/** Keeps the free steps, dropping any too close to the previous kept one so no two soldiers overlap. */
	void KeepFreeSpacedTrenchSteps(const FSquadMovePlannerSettings& Settings, FTrenchChain& InOutChain)
	{
		TArray<FTrenchChainPoint> SpacedPoints;
		SpacedPoints.Reserve(InOutChain.Points.Num());
		const float MinimumSpacingSquared = FMath::Square(Settings.MinimumSlotSpacing);
		for (const FTrenchChainPoint& ChainPoint : InOutChain.Points)
		{
			const bool bTooClose = not SpacedPoints.IsEmpty() && FVector::DistSquared2D(
				SpacedPoints.Last().Step->Location, ChainPoint.Step->Location) < MinimumSpacingSquared;
			if (not ChainPoint.bIsTaken && not bTooClose)
			{
				SpacedPoints.Add(ChainPoint);
			}
		}
		InOutChain.Points = MoveTemp(SpacedPoints);
	}

	/** Count chain indices between First and Last whose distances along the trench are as even as the steps allow. */
	TArray<int32> PickEvenlySpacedSteps(
		const TArray<FTrenchChainPoint>& ChainPoints,
		const int32 FirstIndex,
		const int32 LastIndex,
		const int32 Count)
	{
		TArray<int32> PickedIndices;
		PickedIndices.Reserve(Count);
		const float StartDistance = ChainPoints[FirstIndex].DistanceAlongTrench;
		const float EndDistance = ChainPoints[LastIndex].DistanceAlongTrench;
		constexpr float LoneSoldierAlpha = 0.5f;
		int32 EarliestAllowed = FirstIndex;
		for (int32 PickIndex = 0; PickIndex < Count; ++PickIndex)
		{
			const float Alpha = Count > 1
				? static_cast<float>(PickIndex) / static_cast<float>(Count - 1)
				: LoneSoldierAlpha;
			const float TargetDistance = FMath::Lerp(StartDistance, EndDistance, Alpha);
			// Leaves enough steps after this pick for the soldiers still to come.
			const int32 LatestAllowed = LastIndex - (Count - 1 - PickIndex);
			int32 BestIndex = EarliestAllowed;
			for (int32 ChainIndex = EarliestAllowed + 1; ChainIndex <= LatestAllowed; ++ChainIndex)
			{
				if (FMath::Abs(ChainPoints[ChainIndex].DistanceAlongTrench - TargetDistance) >=
					FMath::Abs(ChainPoints[BestIndex].DistanceAlongTrench - TargetDistance))
				{
					break;
				}
				BestIndex = ChainIndex;
			}
			PickedIndices.Add(BestIndex);
			EarliestAllowed = BestIndex + 1;
		}
		return PickedIndices;
	}

	/** Count neighbouring steps around the one nearest the anchor, for a stretch too short to hold everybody. */
	TArray<int32> PickPackedSteps(const TArray<FTrenchChainPoint>& ChainPoints, const int32 Count)
	{
		int32 NearestToAnchor = 0;
		for (int32 ChainIndex = 1; ChainIndex < ChainPoints.Num(); ++ChainIndex)
		{
			if (FMath::Abs(ChainPoints[ChainIndex].DistanceAlongTrench) <
				FMath::Abs(ChainPoints[NearestToAnchor].DistanceAlongTrench))
			{
				NearestToAnchor = ChainIndex;
			}
		}
		const int32 PackedFirst = FMath::Clamp(NearestToAnchor - (Count - 1) / 2, 0, ChainPoints.Num() - Count);
		TArray<int32> PickedIndices;
		for (int32 ChainIndex = PackedFirst; ChainIndex < PackedFirst + Count; ++ChainIndex)
		{
			PickedIndices.Add(ChainIndex);
		}
		return PickedIndices;
	}

	/**
	 * The stretch of wall the soldiers spread over: SpreadWidth long and centred on the anchor, slid along when the
	 * trench ends on one side. When it holds fewer steps than soldiers they stand on neighbouring steps instead.
	 */
	TArray<int32> SelectSpreadSteps(const TArray<FTrenchChainPoint>& ChainPoints, const int32 Count, const float SpreadWidth)
	{
		const int32 StepCount = ChainPoints.Num();
		if (StepCount <= Count)
		{
			return PickPackedSteps(ChainPoints, StepCount);
		}
		const float ChainStart = ChainPoints[0].DistanceAlongTrench;
		const float ChainEnd = ChainPoints.Last().DistanceAlongTrench;
		const float WindowWidth = FMath::Min(SpreadWidth, ChainEnd - ChainStart);
		const float WindowStart = FMath::Clamp(-WindowWidth * 0.5f, ChainStart, ChainEnd - WindowWidth);
		const float WindowEnd = WindowStart + WindowWidth;
		int32 FirstIndex = 0;
		while (FirstIndex < StepCount - 1 && ChainPoints[FirstIndex].DistanceAlongTrench < WindowStart)
		{
			++FirstIndex;
		}
		int32 LastIndex = StepCount - 1;
		while (LastIndex > FirstIndex && ChainPoints[LastIndex].DistanceAlongTrench > WindowEnd)
		{
			--LastIndex;
		}
		if (LastIndex - FirstIndex + 1 >= Count)
		{
			return PickEvenlySpacedSteps(ChainPoints, FirstIndex, LastIndex, Count);
		}
		return PickPackedSteps(ChainPoints, Count);
	}

	bool GetIsOperatorStep(const TArray<FTrenchChainPoint>& ChainPoints, const int32 ChainIndex)
	{
		return ChainPoints[ChainIndex].Step->bIsEmplacementOperatorSlot;
	}

	/** The selected step nearest along the chain to ChainIndex that is not itself a gun's crew step. */
	int32 FindReplaceableSelectedSlot(
		const TArray<FTrenchChainPoint>& ChainPoints,
		const TArray<int32>& SelectedIndices,
		const int32 ChainIndex)
	{
		int32 ReplacedSlot = INDEX_NONE;
		for (int32 SelectedSlot = 0; SelectedSlot < SelectedIndices.Num(); ++SelectedSlot)
		{
			const int32 Candidate = SelectedIndices[SelectedSlot];
			const bool bIsCloser = ReplacedSlot == INDEX_NONE ||
				FMath::Abs(Candidate - ChainIndex) < FMath::Abs(SelectedIndices[ReplacedSlot] - ChainIndex);
			if (not GetIsOperatorStep(ChainPoints, Candidate) && bIsCloser)
			{
				ReplacedSlot = SelectedSlot;
			}
		}
		return ReplacedSlot;
	}

	/** A free gun on the chosen stretch is manned first: its crew step replaces the picked step nearest to it. */
	void PreferEmplacementOperatorSteps(const TArray<FTrenchChainPoint>& ChainPoints, TArray<int32>& InOutSelectedIndices)
	{
		if (InOutSelectedIndices.IsEmpty())
		{
			return;
		}
		const int32 SpanFirst = InOutSelectedIndices[0];
		const int32 SpanLast = InOutSelectedIndices.Last();
		for (int32 ChainIndex = SpanFirst; ChainIndex <= SpanLast; ++ChainIndex)
		{
			if (not GetIsOperatorStep(ChainPoints, ChainIndex) || InOutSelectedIndices.Contains(ChainIndex))
			{
				continue;
			}
			const int32 ReplacedSlot = FindReplaceableSelectedSlot(ChainPoints, InOutSelectedIndices, ChainIndex);
			if (ReplacedSlot != INDEX_NONE)
			{
				InOutSelectedIndices[ReplacedSlot] = ChainIndex;
			}
		}
		InOutSelectedIndices.Sort();
	}

	FSquadUnitPlannedPosition MakeTrenchStepPosition(const FRTSCoverPoint& CoverPoint)
	{
		FSquadUnitPlannedPosition Position;
		Position.Location = CoverPoint.Location;
		Position.Facing = -CoverPoint.CoverNormal.GetSafeNormal2D();
		Position.Type = GetPlannedTypeForCover(CoverPoint.CoverType);
		Position.CoverPoint = CoverPoint;
		return Position;
	}

	/** Squads in the order they stand along the trench, so each walks to the stretch in front of it. */
	TArray<int32> GetSquadsInTrenchOrder(const FSquadMovePlanRequest& Request, const FVector& TrenchDirection)
	{
		TArray<int32> SquadOrder;
		TArray<float> SquadPositionsAlongTrench;
		for (int32 SquadIndex = 0; SquadIndex < Request.SquadCount; ++SquadIndex)
		{
			SquadOrder.Add(SquadIndex);
			SquadPositionsAlongTrench.Add(FVector::DotProduct(GetSquadCentre(Request, SquadIndex), TrenchDirection));
		}
		SquadOrder.Sort([&SquadPositionsAlongTrench](const int32 FirstSquad, const int32 SecondSquad)
		{
			return SquadPositionsAlongTrench[FirstSquad] < SquadPositionsAlongTrench[SecondSquad];
		});
		return SquadOrder;
	}

	/**
	 * Gives one squad its steps on the trench and lines up the soldiers left over behind them, then records the
	 * squad's anchor and facing from where its soldiers stand.
	 */
	void PlaceSquadOnTrenchSteps(
		const FSquadMovePlanRequest& Request,
		const TArray<int32>& SquadUnitIndices,
		TArray<FSquadUnitPlannedPosition>&& SquadPositions,
		const int32 SquadIndex,
		FPlanContext& InOutContext,
		FSquadMovePlan& InOutPlan)
	{
		const int32 RegularCount = FMath::Max(0, SquadUnitIndices.Num() - SquadPositions.Num());
		if (RegularCount > 0)
		{
			FVector RegularOrigin = FVector::ZeroVector;
			FVector RegularForward = FVector::ForwardVector;
			GetRegularFormationFrame(
				Request,
				Request.Anchor,
				InOutContext.Facing,
				RegularCount,
				SquadPositions,
				RegularOrigin,
				RegularForward);
			AddRegularPositions(Request, RegularOrigin, RegularForward, RegularCount, InOutContext, SquadPositions);
		}
		FVector LocationSum = FVector::ZeroVector;
		FVector FacingSum = FVector::ZeroVector;
		for (const FSquadUnitPlannedPosition& Position : SquadPositions)
		{
			LocationSum += Position.Location;
			FacingSum += Position.Facing;
		}
		if (not SquadPositions.IsEmpty())
		{
			InOutPlan.SquadAnchors[SquadIndex] = LocationSum / static_cast<float>(SquadPositions.Num());
		}
		const FVector SquadFacing = FacingSum.GetSafeNormal2D();
		InOutPlan.SquadFacings[SquadIndex] = SquadFacing.IsNearlyZero() ? InOutContext.Facing : SquadFacing;
		AssignPositionsToSquadUnits(Request, InOutContext, SquadUnitIndices, SquadPositions, InOutPlan);
	}

	/** Middle of the trench steps and the way their soldiers look, averaged; OutCentre is left alone without steps. */
	void GetStepsCentreAndFacing(
		const TArray<FSquadUnitPlannedPosition>& StepPositions,
		const FVector& FallbackFacing,
		FVector& OutCentre,
		FVector& OutFacing)
	{
		OutFacing = FallbackFacing;
		if (StepPositions.IsEmpty())
		{
			// Every step was taken: OutCentre keeps the caller's fallback.
			return;
		}
		FVector LocationSum = FVector::ZeroVector;
		FVector FacingSum = FVector::ZeroVector;
		for (const FSquadUnitPlannedPosition& StepPosition : StepPositions)
		{
			LocationSum += StepPosition.Location;
			FacingSum += StepPosition.Facing;
		}
		OutCentre = LocationSum / static_cast<float>(StepPositions.Num());
		if (not FacingSum.GetSafeNormal2D().IsNearlyZero())
		{
			OutFacing = FacingSum.GetSafeNormal2D();
		}
	}

	/**
	 * Squads the trench had no step left for stand in the picked formation shape behind it, its front row just
	 * behind the trench, the same way the regular plan places squads around the cursor.
	 */
	void PlanSquadsBehindTrench(
		const FSquadMovePlanRequest& Request,
		const TArray<TArray<int32>>& UnitIndicesPerSquad,
		const TArray<int32>& SquadsWithoutSteps,
		const TArray<FSquadUnitPlannedPosition>& StepPositions,
		FPlanContext& InOutContext,
		FSquadMovePlan& InOutPlan)
	{
		if (SquadsWithoutSteps.IsEmpty())
		{
			return;
		}
		FSquadMovePlanRequest BehindRequest = Request;
		BehindRequest.SquadCount = SquadsWithoutSteps.Num();
		BehindRequest.Units.Reset();
		for (int32 BehindIndex = 0; BehindIndex < SquadsWithoutSteps.Num(); ++BehindIndex)
		{
			for (const int32 UnitIndex : UnitIndicesPerSquad[SquadsWithoutSteps[BehindIndex]])
			{
				FSquadMovePlannerUnit& Unit = BehindRequest.Units.Add_GetRef(Request.Units[UnitIndex]);
				Unit.SquadIndex = BehindIndex;
			}
		}
		const TArray<FSquadSlot> Slots = BuildSquadSlots(BehindRequest);
		float FrontRowDepth = TNumericLimits<float>::Max();
		for (const FSquadSlot& Slot : Slots)
		{
			FrontRowDepth = FMath::Min(FrontRowDepth, Slot.DepthBehindAnchor);
		}
		FVector StepsCentre = Request.Anchor;
		FVector Forward = InOutContext.Facing;
		GetStepsCentreAndFacing(StepPositions, InOutContext.Facing, StepsCentre, Forward);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		// The front row's squad centres stand half a squad block plus the usual distance behind the trench.
		const float FrontRowDistance = Request.Settings.RegularBehindCoverDistance +
			GetSquadSlotSpacing(BehindRequest).Y * 0.5f;
		const FVector FormationAnchor = StepsCentre - Forward * (FrontRowDistance - FrontRowDepth);
		for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
		{
			const int32 SquadIndex = SquadsWithoutSteps[SlotIndex];
			const FVector SquadAnchor = FormationAnchor + Right * Slots[SlotIndex].LateralOffset -
				Forward * Slots[SlotIndex].DepthBehindAnchor;
			const FVector SquadFacing = Forward.RotateAngleAxis(Slots[SlotIndex].YawDegrees, FVector::UpVector);
			InOutPlan.SquadAnchors[SquadIndex] = SquadAnchor;
			InOutPlan.SquadFacings[SquadIndex] = SquadFacing;
			PlanSquad(Request, SquadAnchor, SquadFacing, UnitIndicesPerSquad[SquadIndex], InOutContext, InOutPlan);
		}
	}

	/**
	 * Fills the selected steps squad by squad in the squads' order along the trench, so each squad holds one
	 * stretch and paths do not cross. Squads left without a step are planned behind the trench.
	 */
	void AssignTrenchStepsToSquads(
		const FSquadMovePlanRequest& Request,
		const TArray<TArray<int32>>& UnitIndicesPerSquad,
		const TArray<FSquadUnitPlannedPosition>& StepPositions,
		FPlanContext& InOutContext,
		FSquadMovePlan& InOutPlan)
	{
		for (const FSquadUnitPlannedPosition& StepPosition : StepPositions)
		{
			InOutContext.UsedCoverPointIds.Add(StepPosition.CoverPoint.PointId);
			InOutContext.OccupiedLocations.Add(StepPosition.Location);
		}
		TArray<int32> SquadsWithoutSteps;
		int32 NextStep = 0;
		for (const int32 SquadIndex : GetSquadsInTrenchOrder(Request, InOutContext.Right))
		{
			const TArray<int32>& SquadUnitIndices = UnitIndicesPerSquad[SquadIndex];
			if (NextStep >= StepPositions.Num() && not SquadUnitIndices.IsEmpty())
			{
				SquadsWithoutSteps.Add(SquadIndex);
				continue;
			}
			TArray<FSquadUnitPlannedPosition> SquadPositions;
			for (; NextStep < StepPositions.Num() && SquadPositions.Num() < SquadUnitIndices.Num(); ++NextStep)
			{
				SquadPositions.Add(StepPositions[NextStep]);
			}
			PlaceSquadOnTrenchSteps(Request, SquadUnitIndices, MoveTemp(SquadPositions), SquadIndex, InOutContext, InOutPlan);
		}
		PlanSquadsBehindTrench(Request, UnitIndicesPerSquad, SquadsWithoutSteps, StepPositions, InOutContext, InOutPlan);
	}

	/**
	 * While the arrow is dragged from a trench, spreads the selection along that trench's wall instead of placing
	 * the formation shape: the longer the arrow, the longer the stretch of trench the soldiers cover.
	 * @return False when no drag is active or the anchor is not at a trench; the plan is then left untouched.
	 */
	bool TryBuildTrenchSpreadPlan(
		const FSquadMovePlanRequest& Request,
		const TArray<TArray<int32>>& UnitIndicesPerSquad,
		FPlanContext& InOutContext,
		FSquadMovePlan& InOutPlan)
	{
		if (Request.TrenchSpreadDragLength <= 0.0f)
		{
			return false;
		}
		const FTrenchSteps TrenchSteps = GatherTrenchSteps(Request);
		const int32 StartStep = FindTrenchSpreadStart(Request, TrenchSteps, InOutContext.Facing);
		if (StartStep == INDEX_NONE)
		{
			return false;
		}
		FTrenchChain Chain = BuildTrenchChain(Request.Settings, TrenchSteps, StartStep);
		KeepFreeSpacedTrenchSteps(Request.Settings, Chain);
		const float SpreadWidth = Request.TrenchSpreadDragLength * Request.Settings.DragLengthToTrenchSpreadWidth;
		TArray<int32> SelectedIndices = SelectSpreadSteps(Chain.Points, Request.Units.Num(), SpreadWidth);
		PreferEmplacementOperatorSteps(Chain.Points, SelectedIndices);

		TArray<FSquadUnitPlannedPosition> StepPositions;
		for (const int32 ChainIndex : SelectedIndices)
		{
			StepPositions.Add(MakeTrenchStepPosition(*Chain.Points[ChainIndex].Step));
		}
		// Squads and soldiers are handed steps in the order the steps run along the trench.
		const FVector SpreadDirection = StepPositions.Num() > 1
			? (StepPositions.Last().Location - StepPositions[0].Location).GetSafeNormal2D()
			: Chain.StartTangent;
		InOutContext.Right = SpreadDirection.IsNearlyZero() ? Chain.StartTangent : SpreadDirection;
		AssignTrenchStepsToSquads(Request, UnitIndicesPerSquad, StepPositions, InOutContext, InOutPlan);
		InOutPlan.bIsTrenchSpread = true;
		return true;
	}
}

bool FSquadMovePlanner::GetIsAnchorAtTrench(const FSquadMovePlanRequest& Request)
{
	using namespace SquadMovePlannerPrivate;
	const FTrenchSteps TrenchSteps = GatherTrenchSteps(Request);
	return FindTrenchSpreadStart(Request, TrenchSteps, Request.Facing.GetSafeNormal2D()) != INDEX_NONE;
}

FVector FSquadMovePlanner::ChoosePlaceOnFloor(
	const TArray<FVector>& FreePlaces, const FVector& Wanted, const double FloorHeight)
{
	constexpr double LevelCm = 25.0;
	const auto GetIsLevel = [FloorHeight](const FVector& Place) { return FMath::Abs(Place.Z - FloorHeight) <= LevelCm; };
	const FVector* Best = nullptr;
	for (const FVector& Place : FreePlaces)
	{
		const bool bIsBetterGround = Best != nullptr && GetIsLevel(Place) && not GetIsLevel(*Best);
		const bool bIsWorseGround = Best != nullptr && not GetIsLevel(Place) && GetIsLevel(*Best);
		const bool bIsNearer = Best == nullptr || FVector::DistSquared2D(Place, Wanted) < FVector::DistSquared2D(*Best, Wanted);
		if (bIsBetterGround || (bIsNearer && not bIsWorseGround))
		{
			Best = &Place;
		}
	}
	return Best != nullptr ? *Best : Wanted;
}

float FSquadMovePlanner::GetCoverQueryRadius(const FSquadMovePlanRequest& Request)
{
	float FurthestSlotDistanceSquared = 0.0f;
	for (const SquadMovePlannerPrivate::FSquadSlot& Slot : SquadMovePlannerPrivate::BuildSquadSlots(Request))
	{
		FurthestSlotDistanceSquared = FMath::Max(
			FurthestSlotDistanceSquared,
			FMath::Square(Slot.LateralOffset) + FMath::Square(Slot.DepthBehindAnchor));
	}
	const float FormationRadius = FMath::Sqrt(FurthestSlotDistanceSquared) + Request.Settings.MaximumCoverSnapRadius;
	if (Request.TrenchSpreadDragLength <= 0.0f)
	{
		return FormationRadius;
	}
	// The spread may slide its whole width to one side of the anchor where the trench ends on the other.
	const FSquadMovePlannerSettings& Settings = Request.Settings;
	const float SpreadReach = FMath::Max(
		Request.TrenchSpreadDragLength * Settings.DragLengthToTrenchSpreadWidth,
		static_cast<float>(Request.Units.Num()) * Settings.TrenchSpreadLengthPerSoldier);
	return FMath::Max(
		FormationRadius,
		FMath::Min(SpreadReach + Settings.TrenchSpreadStartRadius, Settings.MaximumTrenchSpreadQueryRadius));
}

void FSquadMovePlanner::BuildPlan(const FSquadMovePlanRequest& Request, FSquadMovePlan& OutPlan)
{
	using namespace SquadMovePlannerPrivate;
	OutPlan.Reset();
	OutPlan.UnitPositions.SetNum(Request.Units.Num());
	OutPlan.SquadAnchors.Init(Request.Anchor, FMath::Max(0, Request.SquadCount));
	OutPlan.SquadFacings.Init(Request.Facing.GetSafeNormal2D(), FMath::Max(0, Request.SquadCount));
	if (Request.Units.IsEmpty() || Request.SquadCount <= 0)
	{
		return;
	}

	FPlanContext Context;
	Context.Facing = Request.Facing.GetSafeNormal2D();
	if (Context.Facing.IsNearlyZero())
	{
		Context.Facing = FVector::ForwardVector;
	}
	Context.Right = FVector::CrossProduct(FVector::UpVector, Context.Facing);

	TArray<TArray<int32>> UnitIndicesPerSquad;
	UnitIndicesPerSquad.SetNum(Request.SquadCount);
	for (int32 UnitIndex = 0; UnitIndex < Request.Units.Num(); ++UnitIndex)
	{
		const int32 SquadIndex = Request.Units[UnitIndex].SquadIndex;
		if (UnitIndicesPerSquad.IsValidIndex(SquadIndex))
		{
			UnitIndicesPerSquad[SquadIndex].Add(UnitIndex);
		}
	}
	if (TryBuildTrenchSpreadPlan(Request, UnitIndicesPerSquad, Context, OutPlan))
	{
		return;
	}

	const TArray<FSquadSlot> Slots = BuildSquadSlots(Request);
	const TArray<int32> SquadPerSlot = AssignSquadsToSlots(Request, Context, Slots);
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		const FSquadSlot& Slot = Slots[SlotIndex];
		const int32 SquadIndex = SquadPerSlot[SlotIndex];
		const FVector SquadAnchor = Request.Anchor
			+ Context.Right * Slot.LateralOffset
			- Context.Facing * Slot.DepthBehindAnchor;
		const FVector SquadFacing = Context.Facing.RotateAngleAxis(Slot.YawDegrees, FVector::UpVector);
		OutPlan.SquadAnchors[SquadIndex] = SquadAnchor;
		OutPlan.SquadFacings[SquadIndex] = SquadFacing;
		PlanSquad(Request, SquadAnchor, SquadFacing, UnitIndicesPerSquad[SquadIndex], Context, OutPlan);
	}
}
