// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchSideJoin.h"

namespace FieldTrenchSideJoinPrivate
{
	// Straights lie on one line, and touch, to within this; stretched ones are off by a few millimetres and a
	// client's copy of a trench is told in whole centimetres.
	constexpr float SameLineToleranceCm = 5.0f;
	// The branch port of a plan that is made again lies within this of the one asked for.
	constexpr float SameBranchPortToleranceCm = 5.0f;
	// The shortest filler straight, and the unit all straights are multiples of.
	constexpr float StraightUnitCm = 62.5f;
	// A stretch left beside the junction is filled from this length on; a shorter one moves the junction instead.
	constexpr float MinimumFillCm = 42.0f;
	// A gap this short needs no piece: a client's rounded copy of a trench that closes exactly can have one.
	constexpr float NegligibleGapCm = 2.0f;
	// Junctions this near to each other are equally good. Tight, or a plan made again would move.
	constexpr float SamePlaceToleranceCm = 0.1f;
	// Only the straights around the junction are laid again, not the whole length of a long trench.
	constexpr float MaximumRefillCm = 1250.0f;
	constexpr int32 TeeBranchPort = 2;
	constexpr int32 CrossSecondBranchPort = 3;
	// Nearer than this the two points of a join do not say which way the joining trench goes.
	constexpr float MinimumHeadingCm = 200.0f;
	// A trench that comes in at less than this to the one it joins gets a slanted branch.
	constexpr float MaximumLeaningDegrees = 62.0f;
	// The compact Tee is taken when the full one would have to lie this much further away.
	constexpr float CompactPenaltyCm = 50.0f;
	// The same for a square branch on a trench that comes in slanted.
	constexpr float SquarePenaltyCm = 100.0f;
	// From a branch port to the centreline of the rest of the trench: both sandbag walls just fit. The straights right
	// beside the shortest junction are 222 cm away.
	constexpr float ClearanceCm = 210.0f;
	// A plan that is made again may be this much tighter: a match's guest was shown it on a copy of the trench in whole
	// centimetres.
	constexpr float RoundedCopySlackCm = 2.0f;
	// The first straight behind a slanted branch, which runs on towards the trench it leans to.
	constexpr float LeaningStubCm = 125.0f;
	// A corner can open either of its two outsides in the same place; the one the joining trench comes from is taken. Too
	// little to weigh against a distance.
	constexpr float OtherWayOutPenaltyCm = 0.05f;

	struct FRunPiece
	{
		int32 PieceIndex = INDEX_NONE;
		// Where the piece starts and ends along the run.
		float FromCm = 0.0f;
		float ToCm = 0.0f;
	};

	/** Straights that follow each other on one line, in order. */
	struct FStraightRun
	{
		FVector2D Origin = FVector2D::ZeroVector;
		float Yaw = 0.0f;
		bool bIsBuilt = false;
		TArray<FRunPiece> Pieces;

		FVector2D GetDirection() const
		{
			const float YawRadians = FMath::DegreesToRadians(Yaw);
			return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
		}
	};

	/** Which way the joining trench goes, seen along the run it joins. */
	enum class EBranchLean : uint8
	{
		Square,
		AlongRun,
		AgainstRun
	};

	/** One kind of junction as it lies in a run. */
	struct FJunctionShape
	{
		EFieldTrenchPiece Piece = EFieldTrenchPiece::Tee;
		int32 EntryPort = 0;
		EBranchLean Lean = EBranchLean::Square;
		float LengthCm = 0.0f;
		// From the start of the junction to where its branch meets the run.
		float MiddleCm = 0.0f;
		// Where the branch port lies, along the run from the middle and square to it.
		float BranchAlongCm = 0.0f;
		float BranchOutCm = 0.0f;
		// How much nearer than a junction that suits the joining trench better this one has to be.
		float PenaltyCm = 0.0f;
	};

	/** A junction that fits, and how well it suits; the smallest cost is taken. */
	struct FCandidate
	{
		FFieldTrenchSideJoinPlan Plan;
		float PenaltyCm = 0.0f;
		bool bIsLeaning = false;
	};

	/** Which pieces of a run make room for the junction, and how far into that room it starts. */
	struct FJunctionWindow
	{
		int32 FirstPiece = INDEX_NONE;
		int32 LastPiece = INDEX_NONE;
		float BeforeCm = 0.0f;
		float OffsetFromWantedCm = TNumericLimits<float>::Max();

		int32 GetPieceCount() const { return LastPiece - FirstPiece + 1; }

		bool GetIsBetterThan(const FJunctionWindow& Other) const
		{
			const bool bIsNearer = OffsetFromWantedCm < Other.OffsetFromWantedCm - SamePlaceToleranceCm;
			const bool bIsAsNearWithFewerPieces = GetPieceCount() < Other.GetPieceCount() &&
				OffsetFromWantedCm <= Other.OffsetFromWantedCm + SamePlaceToleranceCm;
			return Other.FirstPiece == INDEX_NONE || bIsNearer || bIsAsNearWithFewerPieces;
		}
	};

	// Entered from its first port a junction branches towards the smaller yaw, from its second towards the larger one.
	FJunctionShape MakeShape(const EFieldTrenchPiece Piece, const EBranchLean Lean, const bool bBranchesToLargerYaw)
	{
		const FFieldTrenchPieceDefinition& Definition = FieldTrenchLayout::GetPieceDefinition(Piece);
		const FVector2D MiddleToBranch = Definition.Ports[TeeBranchPort].Location - Definition.Middle;
		FJunctionShape Shape;
		Shape.Piece = Piece;
		Shape.Lean = Lean;
		Shape.EntryPort = bBranchesToLargerYaw ? 1 : 0;
		Shape.LengthCm = Definition.LengthCm;
		Shape.MiddleCm = bBranchesToLargerYaw ? Definition.LengthCm - Definition.Middle.X : Definition.Middle.X;
		Shape.BranchAlongCm = bBranchesToLargerYaw ? -MiddleToBranch.X : MiddleToBranch.X;
		Shape.BranchOutCm = FMath::Abs(MiddleToBranch.Y);
		return Shape;
	}

	FJunctionShape MakeLeaningShape(const EBranchLean Lean, const bool bBranchesToLargerYaw)
	{
		const bool bLeansToExitPort = (Lean == EBranchLean::AlongRun) != bBranchesToLargerYaw;
		return MakeShape(bLeansToExitPort ? EFieldTrenchPiece::Y_45 : EFieldTrenchPiece::Y_45_Back, Lean,
		                 bBranchesToLargerYaw);
	}

	// The junctions that suit a trench that goes from one point to another.
	TArray<FJunctionShape> GetSuitingShapes(const FStraightRun& Run, const FVector2D& Heading,
	                                        const bool bBranchesToLargerYaw)
	{
		TArray<FJunctionShape> Shapes = {
			MakeShape(EFieldTrenchPiece::Tee, EBranchLean::Square, bBranchesToLargerYaw),
			MakeShape(EFieldTrenchPiece::Tee_Compact, EBranchLean::Square, bBranchesToLargerYaw)
		};
		Shapes[1].PenaltyCm = CompactPenaltyCm;
		const float HeadingCm = Heading.Size();
		const float AlongCm = FVector2D::DotProduct(Run.GetDirection(), Heading);
		const float LeastAlongCm = HeadingCm * FMath::Cos(FMath::DegreesToRadians(MaximumLeaningDegrees));
		if (HeadingCm < MinimumHeadingCm || FMath::Abs(AlongCm) < LeastAlongCm)
		{
			return Shapes;
		}
		for (FJunctionShape& Shape : Shapes)
		{
			Shape.PenaltyCm += SquarePenaltyCm;
		}
		Shapes.Add(MakeLeaningShape(AlongCm > 0.0f ? EBranchLean::AlongRun : EBranchLean::AgainstRun,
		                            bBranchesToLargerYaw));
		return Shapes;
	}

	TArray<FJunctionShape> GetAllShapes(const bool bBranchesToLargerYaw)
	{
		return {
			MakeShape(EFieldTrenchPiece::Tee, EBranchLean::Square, bBranchesToLargerYaw),
			MakeShape(EFieldTrenchPiece::Tee_Compact, EBranchLean::Square, bBranchesToLargerYaw),
			MakeLeaningShape(EBranchLean::AlongRun, bBranchesToLargerYaw),
			MakeLeaningShape(EBranchLean::AgainstRun, bBranchesToLargerYaw)
		};
	}

	bool GetIsReplaceableStraight(const FFieldTrenchSideJoinPiece& Piece)
	{
		const FFieldTrenchPieceDefinition& Definition = FieldTrenchLayout::GetPieceDefinition(Piece.Placement.Piece);
		return Piece.bIsReplaceable && Definition.Ports.Num() == 2 && Definition.Ports[1].Yaw == 0.0f;
	}

	// The piece as a stretch of the run's line; unset when it does not lie on that line.
	TOptional<FRunPiece> GetPieceOnRun(const FStraightRun& Run, const FFieldTrenchPiecePlacement& Placement,
	                                   const int32 PieceIndex)
	{
		const TOptional<FFieldTrenchOpenPort> FirstPort = FieldTrenchLayout::GetPlacedPort(Placement, 0);
		const TOptional<FFieldTrenchOpenPort> SecondPort = FieldTrenchLayout::GetPlacedPort(Placement, 1);
		if (not FirstPort.IsSet() || not SecondPort.IsSet())
		{
			return {};
		}
		const FVector2D Direction = Run.GetDirection();
		const FVector2D ToFirst = FirstPort->Location - Run.Origin;
		const FVector2D ToSecond = SecondPort->Location - Run.Origin;
		if (FMath::Abs(FVector2D::CrossProduct(Direction, ToFirst)) > SameLineToleranceCm ||
			FMath::Abs(FVector2D::CrossProduct(Direction, ToSecond)) > SameLineToleranceCm)
		{
			return {};
		}
		const float FirstAlong = FVector2D::DotProduct(Direction, ToFirst);
		const float SecondAlong = FVector2D::DotProduct(Direction, ToSecond);
		return FRunPiece{PieceIndex, FMath::Min(FirstAlong, SecondAlong), FMath::Max(FirstAlong, SecondAlong)};
	}

	// Adds the straight to the end of the run it continues.
	bool TryExtendRun(FStraightRun& InOutRun, const FRunPiece& Candidate)
	{
		if (FMath::Abs(Candidate.FromCm - InOutRun.Pieces.Last().ToCm) <= SameLineToleranceCm)
		{
			InOutRun.Pieces.Add(Candidate);
			return true;
		}
		if (FMath::Abs(Candidate.ToCm - InOutRun.Pieces[0].FromCm) <= SameLineToleranceCm)
		{
			InOutRun.Pieces.Insert(Candidate, 0);
			return true;
		}
		return false;
	}

	// Adds every straight that continues the run as it is now; more may continue it afterwards.
	bool TryGrowRun(const TArray<FFieldTrenchSideJoinPiece>& Pieces, FStraightRun& InOutRun,
	                TArray<bool>& InOutIsCollected)
	{
		bool bHasGrown = false;
		for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
		{
			if (InOutIsCollected[PieceIndex] || Pieces[PieceIndex].bIsBuilt != InOutRun.bIsBuilt ||
				not GetIsReplaceableStraight(Pieces[PieceIndex]))
			{
				continue;
			}
			const TOptional<FRunPiece> Candidate = GetPieceOnRun(InOutRun, Pieces[PieceIndex].Placement, PieceIndex);
			if (Candidate.IsSet() && TryExtendRun(InOutRun, Candidate.GetValue()))
			{
				InOutIsCollected[PieceIndex] = true;
				bHasGrown = true;
			}
		}
		return bHasGrown;
	}

	FStraightRun CollectRun(const TArray<FFieldTrenchSideJoinPiece>& Pieces, const int32 SeedIndex,
	                        TArray<bool>& InOutIsCollected)
	{
		FStraightRun Run;
		Run.Origin = FVector2D(Pieces[SeedIndex].Placement.Location);
		Run.Yaw = Pieces[SeedIndex].Placement.Yaw;
		Run.bIsBuilt = Pieces[SeedIndex].bIsBuilt;
		InOutIsCollected[SeedIndex] = true;
		const TOptional<FRunPiece> Seed = GetPieceOnRun(Run, Pieces[SeedIndex].Placement, SeedIndex);
		if (not Seed.IsSet())
		{
			return Run;
		}
		Run.Pieces.Add(Seed.GetValue());
		while (TryGrowRun(Pieces, Run, InOutIsCollected))
		{
		}
		return Run;
	}

	// How much of the room before the junction to leave, nearest to what is wanted, so that straights can fill both
	// sides; unset when they cannot.
	TOptional<float> GetFillableLengthBefore(const float WantedCm, const float SpareCm)
	{
		if (SpareCm <= NegligibleGapCm)
		{
			return 0.0f;
		}
		if (SpareCm < MinimumFillCm)
		{
			return {};
		}
		float Best = FMath::Abs(WantedCm) <= FMath::Abs(WantedCm - SpareCm) ? 0.0f : SpareCm;
		if (SpareCm >= 2.0f * MinimumFillCm)
		{
			const float Between = FMath::Clamp(WantedCm, MinimumFillCm, SpareCm - MinimumFillCm);
			Best = FMath::Abs(WantedCm - Between) < FMath::Abs(WantedCm - Best) ? Between : Best;
		}
		return Best;
	}

	// Room that is too small or cannot be filled gives no window.
	TOptional<FJunctionWindow> MakeWindow(const FStraightRun& Run, const int32 FirstPiece, const int32 LastPiece,
	                                      const FJunctionShape& Shape, const float WantedMiddleCm)
	{
		const float WindowStart = Run.Pieces[FirstPiece].FromCm;
		const float Spare = Run.Pieces[LastPiece].ToCm - WindowStart - Shape.LengthCm;
		if (Spare < -NegligibleGapCm || Spare > MaximumRefillCm)
		{
			return {};
		}
		const TOptional<float> Before = GetFillableLengthBefore(WantedMiddleCm - Shape.MiddleCm - WindowStart, Spare);
		if (not Before.IsSet())
		{
			return {};
		}
		FJunctionWindow Window{FirstPiece, LastPiece, Before.GetValue()};
		Window.OffsetFromWantedCm = FMath::Abs(WindowStart + Window.BeforeCm + Shape.MiddleCm - WantedMiddleCm);
		return Window;
	}

	// The fewest straights that let the junction lie nearest to where it is wanted.
	FJunctionWindow FindWindow(const FStraightRun& Run, const FJunctionShape& Shape, const float WantedMiddleCm)
	{
		FJunctionWindow Best;
		for (int32 FirstPiece = 0; FirstPiece < Run.Pieces.Num(); ++FirstPiece)
		{
			for (int32 LastPiece = FirstPiece; LastPiece < Run.Pieces.Num(); ++LastPiece)
			{
				const TOptional<FJunctionWindow> Window = MakeWindow(Run, FirstPiece, LastPiece, Shape, WantedMiddleCm);
				Best = Window.IsSet() && Window->GetIsBetterThan(Best) ? Window.GetValue() : Best;
			}
		}
		return Best;
	}

	// Fills a stretch of the run with straights that all get the same, smallest possible, stretch.
	void AppendFill(const FStraightRun& Run, const float FromCm, const float ToCm, const float LongestStraightCm,
	                TArray<FFieldTrenchPiecePlacement>& OutPieces)
	{
		const float LengthCm = ToCm - FromCm;
		if (LengthCm <= NegligibleGapCm)
		{
			return;
		}
		// By the piece's place in the trench, so the same join gives the same pieces.
		const int32 FirstVariantIndex = Run.Pieces[0].PieceIndex + OutPieces.Num() + 1;
		FieldTrenchLayout::AppendStraights({Run.Origin + Run.GetDirection() * FromCm, Run.Yaw}, LengthCm, LongestStraightCm,
		                                   FirstVariantIndex, OutPieces);
	}

	// Unset when the straights have no room for this kind of junction.
	TOptional<FFieldTrenchSideJoinPlan> PlanShapeOnRun(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		const FStraightRun& Run,
		const FJunctionShape& Shape,
		const float WantedMiddleCm)
	{
		const FJunctionWindow Window = FindWindow(Run, Shape, WantedMiddleCm);
		if (Window.FirstPiece == INDEX_NONE)
		{
			return {};
		}
		FFieldTrenchSideJoinPlan Plan;
		float LongestStraightCm = StraightUnitCm;
		for (int32 RunIndex = Window.FirstPiece; RunIndex <= Window.LastPiece; ++RunIndex)
		{
			const int32 PieceIndex = Run.Pieces[RunIndex].PieceIndex;
			Plan.RemovedPieceIndices.Add(PieceIndex);
			// Uneven ground was given short straights; it does not get longer ones now.
			LongestStraightCm = FMath::Max(LongestStraightCm,
				FieldTrenchLayout::GetPieceDefinition(Pieces[PieceIndex].Placement.Piece).LengthCm);
		}
		const FVector2D Direction = Run.GetDirection();
		const float WindowStart = Run.Pieces[Window.FirstPiece].FromCm;
		const float JunctionStart = WindowStart + Window.BeforeCm;
		AppendFill(Run, WindowStart, JunctionStart, LongestStraightCm, Plan.NewPieces);
		const FFieldTrenchOpenPort JunctionEntry{Run.Origin + Direction * JunctionStart, Run.Yaw};
		FFieldTrenchOpenPort UnusedExit;
		Plan.JunctionIndex = Plan.NewPieces.AddDefaulted();
		FieldTrenchLayout::PlacePieceOnPort(Shape.Piece, Shape.EntryPort, JunctionEntry,
		                                    Plan.NewPieces[Plan.JunctionIndex], UnusedExit);
		AppendFill(Run, JunctionStart + Shape.LengthCm, Run.Pieces[Window.LastPiece].ToCm, LongestStraightCm,
		           Plan.NewPieces);
		const TOptional<FFieldTrenchOpenPort> BranchPort = FieldTrenchLayout::GetPlacedPort(
			Plan.NewPieces[Plan.JunctionIndex], TeeBranchPort);
		if (not BranchPort.IsSet())
		{
			return {};
		}
		Plan.BranchPort = BranchPort.GetValue();
		Plan.Centre = Run.Origin + Direction * (JunctionStart + Shape.MiddleCm);
		Plan.OutOfTrench = FVector2D(-Direction.Y, Direction.X) * (Shape.EntryPort == 1 ? 1.0f : -1.0f);
		return Plan;
	}

	bool GetIsOnLargerYawSide(const FStraightRun& Run, const FVector2D& Location)
	{
		return FVector2D::CrossProduct(Run.GetDirection(), Location - Run.Origin) > 0.0f;
	}

	// One plan for each kind of junction that suits the joining trench and fits.
	void AddPlansOnRun(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		const FStraightRun& Run,
		const FVector2D& Location,
		const FVector2D& TowardsLocation,
		TArray<FCandidate>& OutCandidates)
	{
		const float WantedMiddleCm = FVector2D::DotProduct(Run.GetDirection(), Location - Run.Origin);
		for (const FJunctionShape& Shape : GetSuitingShapes(
			     Run, TowardsLocation - Location, GetIsOnLargerYawSide(Run, TowardsLocation)))
		{
			TOptional<FFieldTrenchSideJoinPlan> Plan = PlanShapeOnRun(Pieces, Run, Shape, WantedMiddleCm);
			if (Plan.IsSet())
			{
				OutCandidates.Add({MoveTemp(Plan.GetValue()), Shape.PenaltyCm, Shape.Lean != EBranchLean::Square});
			}
		}
	}

	// One plan for each kind of junction whose branch port can lie at the point.
	void AddPlansOnRunAtBranchPort(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		const FStraightRun& Run,
		const FVector2D& BranchPortLocation,
		TArray<FCandidate>& OutCandidates)
	{
		const FVector2D ToBranchPort = BranchPortLocation - Run.Origin;
		const float AlongCm = FVector2D::DotProduct(Run.GetDirection(), ToBranchPort);
		const float OutCm = FMath::Abs(FVector2D::CrossProduct(Run.GetDirection(), ToBranchPort));
		for (const FJunctionShape& Shape : GetAllShapes(GetIsOnLargerYawSide(Run, BranchPortLocation)))
		{
			if (FMath::Abs(OutCm - Shape.BranchOutCm) > SameBranchPortToleranceCm)
			{
				continue;
			}
			TOptional<FFieldTrenchSideJoinPlan> Plan = PlanShapeOnRun(Pieces, Run, Shape, AlongCm - Shape.BranchAlongCm);
			if (Plan.IsSet())
			{
				OutCandidates.Add({MoveTemp(Plan.GetValue()), Shape.PenaltyCm, Shape.Lean != EBranchLean::Square});
			}
		}
	}

	EFieldTrenchPiece GetCrossOfTee(const EFieldTrenchPiece Tee)
	{
		return Tee == EFieldTrenchPiece::Tee ? EFieldTrenchPiece::Cross : EFieldTrenchPiece::Cross_Compact;
	}

	bool GetIsTee(const EFieldTrenchPiece Piece)
	{
		return Piece == EFieldTrenchPiece::Tee || Piece == EFieldTrenchPiece::Tee_Compact;
	}

	// A Tee opens its closed side by becoming a Cross; its three ports stay where they are.
	TOptional<FFieldTrenchSideJoinPlan> PlanOnTee(const FFieldTrenchPiecePlacement& Tee, const int32 PieceIndex,
	                                              const FVector2D& TowardsLocation)
	{
		FFieldTrenchPiecePlacement Cross = Tee;
		Cross.Piece = GetCrossOfTee(Tee.Piece);
		const TOptional<FFieldTrenchOpenPort> NewBranch = FieldTrenchLayout::GetPlacedPort(Cross, CrossSecondBranchPort);
		if (not NewBranch.IsSet())
		{
			return {};
		}
		const FVector2D Centre = FieldTrenchLayout::GetPlacedMiddle(Cross);
		const FVector2D OutOfTrench = (NewBranch->Location - Centre).GetSafeNormal();
		const FVector2D ToJoining = TowardsLocation - Centre;
		if (ToJoining.Size() >= MinimumHeadingCm && FVector2D::DotProduct(ToJoining, OutOfTrench) <= 0.0f)
		{
			// The trench comes from the side that is open already. A click right on the junction can only mean the other.
			return {};
		}
		FFieldTrenchSideJoinPlan Plan;
		Plan.RemovedPieceIndices.Add(PieceIndex);
		Plan.JunctionIndex = Plan.NewPieces.Add(Cross);
		Plan.BranchPort = NewBranch.GetValue();
		Plan.Centre = Centre;
		Plan.OutOfTrench = OutOfTrench;
		return Plan;
	}

	TOptional<EFieldTrenchPiece> GetTeeOfBend(const EFieldTrenchPiece Bend)
	{
		if (Bend == EFieldTrenchPiece::Bend_15)
		{
			return EFieldTrenchPiece::Tee_Bend_15;
		}
		if (Bend == EFieldTrenchPiece::Bend_30)
		{
			return EFieldTrenchPiece::Tee_Bend_30;
		}
		return Bend == EFieldTrenchPiece::Bend_45 ? EFieldTrenchPiece::Tee_Bend_45 : TOptional<EFieldTrenchPiece>();
	}

	// Takes the straight a branch on a bend or corner needs from the straights at one port of it, and fills up what is
	// left of them; false when they are too short or in use.
	bool TryTakeLead(const TArray<FFieldTrenchSideJoinPiece>& Pieces, const int32 BendIndex, const int32 PortIndex,
	                 const float LeadCm, FFieldTrenchSideJoinPlan& InOutPlan)
	{
		const TOptional<FFieldTrenchOpenPort> BendPort = FieldTrenchLayout::GetPlacedPort(
			Pieces[BendIndex].Placement, PortIndex);
		if (not BendPort.IsSet())
		{
			return false;
		}
		FStraightRun Lead;
		Lead.Origin = BendPort->Location;
		Lead.Yaw = BendPort->Yaw;
		Lead.bIsBuilt = Pieces[BendIndex].bIsBuilt;
		// Starts as a stretch of no length at the port, so only straights that follow from there are added.
		Lead.Pieces.Add(FRunPiece{BendIndex});
		TArray<bool> IsCollected;
		IsCollected.Init(false, Pieces.Num());
		while (TryGrowRun(Pieces, Lead, IsCollected))
		{
		}
		float LongestStraightCm = StraightUnitCm;
		// The first is the bend itself.
		for (int32 LeadIndex = 1; LeadIndex < Lead.Pieces.Num(); ++LeadIndex)
		{
			const FRunPiece& Straight = Lead.Pieces[LeadIndex];
			InOutPlan.RemovedPieceIndices.Add(Straight.PieceIndex);
			LongestStraightCm = FMath::Max(LongestStraightCm,
				FieldTrenchLayout::GetPieceDefinition(Pieces[Straight.PieceIndex].Placement.Piece).LengthCm);
			const float SpareCm = Straight.ToCm - LeadCm;
			if (SpareCm >= MinimumFillCm || FMath::Abs(SpareCm) <= NegligibleGapCm)
			{
				AppendFill(Lead, LeadCm, Straight.ToCm, LongestStraightCm, InOutPlan.NewPieces);
				return true;
			}
		}
		return false;
	}

	// A bend opens its outside; the straights at both its ends give up a bit for it.
	TOptional<FFieldTrenchSideJoinPlan> PlanOnBend(const TArray<FFieldTrenchSideJoinPiece>& Pieces, const int32 BendIndex,
	                                               const FVector2D& TowardsLocation)
	{
		const FFieldTrenchPiecePlacement& Bend = Pieces[BendIndex].Placement;
		const TOptional<EFieldTrenchPiece> TeeOfBend = GetTeeOfBend(Bend.Piece);
		if (not TeeOfBend.IsSet())
		{
			return {};
		}
		FFieldTrenchPiecePlacement Tee = Bend;
		Tee.Piece = TeeOfBend.GetValue();
		Tee.LengthCm = FieldTrenchLayout::GetPieceDefinition(Tee.Piece).LengthCm;
		const float YawRadians = FMath::DegreesToRadians(Bend.Yaw);
		Tee.Location -= FVector(FMath::Cos(YawRadians), FMath::Sin(YawRadians), 0.0f) * FieldTrenchLayout::TeeBendLeadCm;
		const TOptional<FFieldTrenchOpenPort> BranchPort = FieldTrenchLayout::GetPlacedPort(Tee, TeeBranchPort);
		if (not BranchPort.IsSet())
		{
			return {};
		}
		FFieldTrenchSideJoinPlan Plan;
		Plan.Centre = FieldTrenchLayout::GetPlacedMiddle(Tee);
		Plan.BranchPort = BranchPort.GetValue();
		Plan.OutOfTrench = (Plan.BranchPort.Location - Plan.Centre).GetSafeNormal();
		Plan.RemovedPieceIndices.Add(BendIndex);
		constexpr int32 EntryPort = 0;
		constexpr int32 ExitPort = 1;
		if (FVector2D::DotProduct(TowardsLocation - Plan.Centre, Plan.OutOfTrench) <= 0.0f ||
			not TryTakeLead(Pieces, BendIndex, EntryPort, FieldTrenchLayout::TeeBendLeadCm, Plan))
		{
			return {};
		}
		Plan.JunctionIndex = Plan.NewPieces.Add(Tee);
		return TryTakeLead(Pieces, BendIndex, ExitPort, FieldTrenchLayout::TeeBendLeadCm, Plan)
			? Plan
			: TOptional<FFieldTrenchSideJoinPlan>();
	}

	// A right-angled corner opens one of its outsides by becoming a Tee: one leg of the corner runs on through it, and
	// the Tee's branch is the other leg. A corner's legs are exactly half as long as a Tee.
	TOptional<FFieldTrenchSideJoinPlan> PlanOnCorner(const TArray<FFieldTrenchSideJoinPiece>& Pieces,
	                                                 const int32 CornerIndex, const bool bRunsOnFromEntry,
	                                                 const FVector2D& TowardsLocation)
	{
		const FFieldTrenchPiecePlacement& Corner = Pieces[CornerIndex].Placement;
		constexpr int32 EntryPort = 0;
		constexpr int32 ExitPort = 1;
		// The leg that runs on keeps its port; the Tee is turned so that its branch comes on the other leg.
		const int32 KeptPort = bRunsOnFromEntry ? EntryPort : ExitPort;
		const TOptional<FFieldTrenchOpenPort> KeptLeg = FieldTrenchLayout::GetPlacedPort(Corner, KeptPort);
		if (not KeptLeg.IsSet())
		{
			return {};
		}
		FFieldTrenchSideJoinPlan Plan;
		FFieldTrenchPiecePlacement Tee;
		FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::Tee, KeptPort,
		                                    FieldTrenchLayout::GetReversedPort(KeptLeg.GetValue()), Tee, Plan.BranchPort);
		Plan.Centre = FieldTrenchLayout::GetPlacedMiddle(Tee);
		Plan.OutOfTrench = (Plan.BranchPort.Location - Plan.Centre).GetSafeNormal();
		Plan.RemovedPieceIndices.Add(CornerIndex);
		const FFieldTrenchPieceDefinition& TeeDefinition = FieldTrenchLayout::GetPieceDefinition(EFieldTrenchPiece::Tee);
		const float BranchCm = FVector2D::Distance(TeeDefinition.Ports[TeeBranchPort].Location, TeeDefinition.Middle);
		const float LeadCm = BranchCm - TeeDefinition.Middle.X;
		// A click on the corner itself, before the drag says where it goes, opens the outside nearest to it.
		const FVector2D ToJoining = TowardsLocation - Plan.Centre;
		if (ToJoining.Size() >= MinimumHeadingCm && FVector2D::DotProduct(ToJoining, Plan.OutOfTrench) <= 0.0f)
		{
			return {};
		}
		// In order along the trench: the lead is in front of the Tee when the entry leg became its branch.
		if (bRunsOnFromEntry)
		{
			Plan.JunctionIndex = Plan.NewPieces.Add(Tee);
			return TryTakeLead(Pieces, CornerIndex, ExitPort, LeadCm, Plan) ? Plan : TOptional<FFieldTrenchSideJoinPlan>();
		}
		if (not TryTakeLead(Pieces, CornerIndex, EntryPort, LeadCm, Plan))
		{
			return {};
		}
		Plan.JunctionIndex = Plan.NewPieces.Add(Tee);
		return Plan;
	}

	void AddPlansOnCorner(const TArray<FFieldTrenchSideJoinPiece>& Pieces, const int32 CornerIndex,
	                      const FVector2D& TowardsLocation, TArray<FCandidate>& OutCandidates)
	{
		for (const bool bRunsOnFromEntry : {true, false})
		{
			TOptional<FFieldTrenchSideJoinPlan> Plan = PlanOnCorner(Pieces, CornerIndex, bRunsOnFromEntry, TowardsLocation);
			if (not Plan.IsSet())
			{
				continue;
			}
			const float Facing = FVector2D::DotProduct((TowardsLocation - Plan->Centre).GetSafeNormal(), Plan->OutOfTrench);
			OutCandidates.Add({MoveTemp(Plan.GetValue()), (1.0f - Facing) * OtherWayOutPenaltyCm});
		}
	}

	// What a piece that is not a straight can take: a Tee its second branch, a bend or a corner its first.
	void AddPlansOnPiece(const TArray<FFieldTrenchSideJoinPiece>& Pieces, const int32 PieceIndex,
	                     const FVector2D& TowardsLocation, TArray<FCandidate>& OutCandidates)
	{
		const FFieldTrenchPiecePlacement& Placement = Pieces[PieceIndex].Placement;
		if (Placement.Piece == EFieldTrenchPiece::Corner_90)
		{
			AddPlansOnCorner(Pieces, PieceIndex, TowardsLocation, OutCandidates);
			return;
		}
		TOptional<FFieldTrenchSideJoinPlan> Plan = GetIsTee(Placement.Piece)
			? PlanOnTee(Placement, PieceIndex, TowardsLocation)
			: PlanOnBend(Pieces, PieceIndex, TowardsLocation);
		if (Plan.IsSet())
		{
			OutCandidates.Add({MoveTemp(Plan.GetValue())});
		}
	}

	TArray<FFieldTrenchSegment> GetCentrelineOfRest(const TArray<FFieldTrenchSideJoinPiece>& Pieces,
	                                                const FFieldTrenchSideJoinPlan& Plan)
	{
		TArray<FFieldTrenchSegment> Segments;
		for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
		{
			if (not Plan.RemovedPieceIndices.Contains(PieceIndex))
			{
				FieldTrenchLayout::AppendCentreline(Pieces[PieceIndex].Placement, Segments);
			}
		}
		for (int32 PieceIndex = 0; PieceIndex < Plan.NewPieces.Num(); ++PieceIndex)
		{
			if (PieceIndex != Plan.JunctionIndex)
			{
				FieldTrenchLayout::AppendCentreline(Plan.NewPieces[PieceIndex], Segments);
			}
		}
		return Segments;
	}

	// Whether the start of the joining trench stands free of the rest of the trench it joins, such as a corner that
	// turns towards it or the branch next to it.
	bool GetIsBranchClear(const TArray<FFieldTrenchSideJoinPiece>& Pieces, const FCandidate& Candidate,
	                      const float LeastClearanceCm)
	{
		const FVector2D Port = Candidate.Plan.BranchPort.Location;
		const float YawRadians = FMath::DegreesToRadians(Candidate.Plan.BranchPort.Yaw);
		const FVector2D Ahead(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
		TArray<FVector2D, TInlineAllocator<3>> BranchPoints = {Port};
		if (Candidate.bIsLeaning)
		{
			BranchPoints.Append({Port + Ahead * (LeaningStubCm * 0.5f), Port + Ahead * LeaningStubCm});
		}
		for (const FFieldTrenchSegment& Segment : GetCentrelineOfRest(Pieces, Candidate.Plan))
		{
			for (const FVector2D& BranchPoint : BranchPoints)
			{
				if (Segment.GetDistanceTo(BranchPoint) < LeastClearanceCm)
				{
					return false;
				}
			}
		}
		return true;
	}

	// Adds the plans on the runs of straights, given one run at a time.
	using FAddPlansOnRun = TFunctionRef<void(const FStraightRun&, TArray<FCandidate>&)>;

	// Every junction the straights, the bends, the corners and the Tees of the trench can take.
	TArray<FCandidate> GetCandidates(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		const FVector2D& TowardsLocation,
		const FAddPlansOnRun AddRunPlans)
	{
		TArray<FCandidate> Candidates;
		TArray<bool> IsCollected;
		IsCollected.Init(false, Pieces.Num());
		for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
		{
			const FFieldTrenchSideJoinPiece& Piece = Pieces[PieceIndex];
			const int32 FirstOfPiece = Candidates.Num();
			if (GetIsReplaceableStraight(Piece))
			{
				if (not IsCollected[PieceIndex])
				{
					AddRunPlans(CollectRun(Pieces, PieceIndex, IsCollected), Candidates);
				}
			}
			else if (Piece.bIsReplaceable)
			{
				AddPlansOnPiece(Pieces, PieceIndex, TowardsLocation, Candidates);
			}
			for (int32 CandidateIndex = FirstOfPiece; CandidateIndex < Candidates.Num(); ++CandidateIndex)
			{
				for (FFieldTrenchPiecePlacement& NewPiece : Candidates[CandidateIndex].Plan.NewPieces)
				{
					// Only where the ground is looked for; every piece is laid onto it.
					NewPiece.Location.Z = Piece.Placement.Location.Z;
				}
			}
		}
		return Candidates;
	}

	// The clear candidate for which the measured distance and its penalty are smallest; the distance alone is no more
	// than the maximum.
	TOptional<FFieldTrenchSideJoinPlan> GetBest(
		const TArray<FFieldTrenchSideJoinPiece>& Pieces,
		TArray<FCandidate>&& Candidates,
		const float MaximumDistanceCm,
		const float LeastClearanceCm,
		const TFunctionRef<float(const FFieldTrenchSideJoinPlan&)> GetDistanceCm)
	{
		int32 BestIndex = INDEX_NONE;
		float BestCost = TNumericLimits<float>::Max();
		for (int32 CandidateIndex = 0; CandidateIndex < Candidates.Num(); ++CandidateIndex)
		{
			const FCandidate& Candidate = Candidates[CandidateIndex];
			const float Distance = GetDistanceCm(Candidate.Plan);
			const float Cost = Distance + Candidate.PenaltyCm;
			if (Distance <= MaximumDistanceCm && Cost < BestCost && GetIsBranchClear(Pieces, Candidate, LeastClearanceCm))
			{
				BestCost = Cost;
				BestIndex = CandidateIndex;
			}
		}
		if (BestIndex == INDEX_NONE)
		{
			return {};
		}
		return MoveTemp(Candidates[BestIndex].Plan);
	}
}

TOptional<FFieldTrenchSideJoinPlan> FieldTrenchSideJoin::PlanNear(
	const TArray<FFieldTrenchSideJoinPiece>& Pieces,
	const FVector2D& Location,
	const FVector2D& TowardsLocation,
	const float MaximumDistanceCm)
{
	using namespace FieldTrenchSideJoinPrivate;
	TArray<FCandidate> Candidates = GetCandidates(Pieces, TowardsLocation,
		[&Pieces, &Location, &TowardsLocation](const FStraightRun& Run, TArray<FCandidate>& OutCandidates)
		{
			AddPlansOnRun(Pieces, Run, Location, TowardsLocation, OutCandidates);
		});
	return GetBest(Pieces, MoveTemp(Candidates), MaximumDistanceCm, ClearanceCm,
	               [&Location](const FFieldTrenchSideJoinPlan& Plan)
	               {
		               return FVector2D::Distance(Plan.Centre, Location);
	               });
}

void FieldTrenchSideJoin::ApplyPlan(const FFieldTrenchSideJoinPlan& Plan, TArray<FFieldTrenchSideJoinPiece>& InOutPieces)
{
	TArray<int32> RemovedIndices = Plan.RemovedPieceIndices;
	// From the back, so the indices still to remove stay valid.
	RemovedIndices.Sort(TGreater<int32>());
	if (RemovedIndices.IsEmpty() || not InOutPieces.IsValidIndex(RemovedIndices[0]))
	{
		return;
	}
	const bool bIsBuilt = InOutPieces[RemovedIndices[0]].bIsBuilt;
	for (const int32 RemovedIndex : RemovedIndices)
	{
		InOutPieces.RemoveAt(RemovedIndex);
	}
	int32 InsertIndex = RemovedIndices.Last();
	for (const FFieldTrenchPiecePlacement& Placement : Plan.NewPieces)
	{
		constexpr bool bIsReplaceable = true;
		InOutPieces.Insert({Placement, bIsReplaceable, bIsBuilt}, InsertIndex);
		++InsertIndex;
	}
}

TOptional<FFieldTrenchSideJoinPlan> FieldTrenchSideJoin::PlanAtBranchPort(
	const TArray<FFieldTrenchSideJoinPiece>& Pieces,
	const FVector2D& BranchPortLocation)
{
	using namespace FieldTrenchSideJoinPrivate;
	TArray<FCandidate> Candidates = GetCandidates(Pieces, BranchPortLocation,
		[&Pieces, &BranchPortLocation](const FStraightRun& Run, TArray<FCandidate>& OutCandidates)
		{
			AddPlansOnRunAtBranchPort(Pieces, Run, BranchPortLocation, OutCandidates);
		});
	return GetBest(Pieces, MoveTemp(Candidates), SameBranchPortToleranceCm, ClearanceCm - RoundedCopySlackCm,
	               [&BranchPortLocation](const FFieldTrenchSideJoinPlan& Plan)
	               {
		               return FVector2D::Distance(Plan.BranchPort.Location, BranchPortLocation);
	               });
}
