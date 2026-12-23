// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchLayout.h"

#include "RTS_Survival/Buildings/FieldTrench/Closing/FieldTrenchClosing.h"

namespace FieldTrenchLayoutPrivate
{
	const TCHAR* const MeshFolder = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/");
	// The Soviet kit's meshes carry the German piece names with this prefix in place of GermanMeshPrefix.
	const TCHAR* const SovietMeshFolder = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/SovFieldTrench/Meshes/");
	const TCHAR* const GermanMeshPrefix = TEXT("SM_FieldTrench_");
	const TCHAR* const SovietMeshPrefix = TEXT("SM_SovFieldTrench_");
	const TCHAR* const SteppeMeshFolder = TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/SteppeFieldTrench/Meshes/");
	const TCHAR* const SteppeMeshPrefix = TEXT("SM_SteppeFieldTrench_");

	// Arc radius of the bends.
	constexpr float BendRadius = 250.0f;
	// From the corner's entry port to the centreline corner, and from there to its exit port.
	constexpr float CornerLegCm = 218.75f;
	// The main run of a Tee or Cross; its branches leave from the middle.
	constexpr float JunctionLengthCm = 437.5f;
	// From the main centreline of a Tee or Cross to the port of a branch.
	constexpr float JunctionBranchLengthCm = 250.0f;
	// The compact Tee and Cross: exactly one straight long, their branch ports at the edge of the bag wall.
	constexpr float CompactJunctionLengthCm = 250.0f;
	constexpr float CompactBranchLengthCm = 190.0f;
	// A Y is as long as a Tee. Its branch leaves the centreline this far from the port it leans away from.
	constexpr float YRootCm = 109.375f;
	constexpr float YBranchDegrees = 45.0f;
	// Not equal: the place of a branch port alone has to tell which Y it belongs to.
	constexpr float YBranchLengthCm = 375.0f;
	constexpr float YBackBranchLengthCm = 390.0f;
	// How far the channel runs on into an end cap.
	constexpr float EndCapChannelCm = 75.0f;
	// The end cap closes the trench over about this much ground behind its port.
	constexpr float EndCapLengthCm = 125.0f;

	// How far ahead along the drag the planner aims; shorter makes the trench chase every wobble of the mouse.
	constexpr float LookAheadCm = 300.0f;
	// Smaller turns are drawn straight, so a hand that is not quite steady still gives a straight trench.
	constexpr float MinimumTurnForBendDegrees = 10.0f;
	// A turn this sharp gets the zigzag corner instead of two bends.
	constexpr float MinimumTurnForCornerDegrees = 75.0f;
	// A long straight is only used when the drag goes on straight for at least that far.
	constexpr float StraightConeDegrees = 7.5f;
	// The last straight may run this far past the end of the drag.
	constexpr float StraightOvershootCm = 30.0f;
	// Bends that do not move the trench on along the drag would circle forever.
	constexpr int32 MaximumBendsWithoutProgress = 4;
	constexpr int32 MaximumPieceCount = 400;

	FVector2D RotateByYaw(const FVector2D& Vector, const float YawDegrees)
	{
		float Sine = 0.0f;
		float Cosine = 1.0f;
		FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(YawDegrees));
		return FVector2D(Vector.X * Cosine - Vector.Y * Sine, Vector.X * Sine + Vector.Y * Cosine);
	}

	float GetYawTowards(const FVector2D& From, const FVector2D& To)
	{
		const FVector2D Direction = To - From;
		return FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
	}

	FFieldTrenchPieceDefinition MakeDefinition(
		const EFieldTrenchPiece Piece,
		const TCHAR* MeshName,
		const float LengthCm,
		std::initializer_list<FFieldTrenchPort> Ports)
	{
		FFieldTrenchPieceDefinition Definition;
		Definition.Piece = Piece;
		Definition.MeshName = MeshName;
		Definition.LengthCm = LengthCm;
		for (const FFieldTrenchPort& Port : Ports)
		{
			Definition.Ports.Add(Port);
		}
		return Definition;
	}

	FFieldTrenchPieceDefinition MakeYDefinition(const EFieldTrenchPiece Piece, const TCHAR* MeshName, const float RootCm,
	                                            const float BranchLengthCm, const float BranchYaw)
	{
		const FVector2D Root(RootCm, 0.0f);
		FFieldTrenchPieceDefinition Definition = MakeDefinition(Piece, MeshName, JunctionLengthCm,
			{
				FFieldTrenchPort{FVector2D::ZeroVector, 180.0f}, FFieldTrenchPort{FVector2D(JunctionLengthCm, 0.0f), 0.0f},
				FFieldTrenchPort{Root + RotateByYaw(FVector2D(BranchLengthCm, 0.0f), BranchYaw), BranchYaw}
			});
		Definition.Middle = Root;
		return Definition;
	}

	// The bend's own turn, towards the smaller yaw, after a lead; the branch leaves square to its middle.
	FFieldTrenchPieceDefinition MakeTeeBendDefinition(const EFieldTrenchPiece Piece, const TCHAR* MeshName,
	                                                  const float TurnDegrees)
	{
		constexpr float LeadCm = FieldTrenchLayout::TeeBendLeadCm;
		auto GetArcPoint = [](const float Degrees)
		{
			const float Radians = FMath::DegreesToRadians(Degrees);
			return FVector2D(LeadCm + BendRadius * FMath::Sin(Radians), -BendRadius * (1.0f - FMath::Cos(Radians)));
		};
		const float BranchYaw = 90.0f - TurnDegrees * 0.5f;
		const FVector2D Middle = GetArcPoint(TurnDegrees * 0.5f);
		const FVector2D Exit = GetArcPoint(TurnDegrees) + RotateByYaw(FVector2D(LeadCm, 0.0f), -TurnDegrees);
		FFieldTrenchPieceDefinition Definition = MakeDefinition(Piece, MeshName,
			2.0f * LeadCm + BendRadius * FMath::DegreesToRadians(TurnDegrees),
			{
				FFieldTrenchPort{FVector2D::ZeroVector, 180.0f}, FFieldTrenchPort{Exit, -TurnDegrees},
				FFieldTrenchPort{Middle + RotateByYaw(FVector2D(CompactBranchLengthCm, 0.0f), BranchYaw), BranchYaw}
			});
		Definition.Middle = Middle;
		return Definition;
	}

	FFieldTrenchPieceDefinition WithMiddle(FFieldTrenchPieceDefinition Definition, const FVector2D& Middle)
	{
		Definition.Middle = Middle;
		return Definition;
	}

	// The manifest is in Blender space; a port at Blender (x, y, yaw) is at Unreal (x, -y, -yaw).
	TArray<FFieldTrenchPieceDefinition> BuildKit()
	{
		const FFieldTrenchPort EntryA{FVector2D(0.0f, 0.0f), 180.0f};
		auto StraightExit = [](const float Length) { return FFieldTrenchPort{FVector2D(Length, 0.0f), 0.0f}; };
		auto BendExit = [](const float AngleDegrees)
		{
			const float Radians = FMath::DegreesToRadians(AngleDegrees);
			return FFieldTrenchPort{
				FVector2D(BendRadius * FMath::Sin(Radians), -BendRadius * (1.0f - FMath::Cos(Radians))), -AngleDegrees
			};
		};
		auto BendLength = [](const float AngleDegrees) { return BendRadius * FMath::DegreesToRadians(AngleDegrees); };

		TArray<FFieldTrenchPieceDefinition> Kit;
		Kit.Add(MakeDefinition(EFieldTrenchPiece::None, TEXT(""), 0.0f, {}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_125, TEXT("SM_FieldTrench_Straight_125"), 125.0f, {EntryA, StraightExit(125.0f)}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_250_A, TEXT("SM_FieldTrench_Straight_250_A"), 250.0f, {EntryA, StraightExit(250.0f)}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_250_B, TEXT("SM_FieldTrench_Straight_250_B"), 250.0f, {EntryA, StraightExit(250.0f)}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_250_C, TEXT("SM_FieldTrench_Straight_250_C"), 250.0f, {EntryA, StraightExit(250.0f)}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_500_A, TEXT("SM_FieldTrench_Straight_500_A"), 500.0f, {EntryA, StraightExit(500.0f)}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_500_B, TEXT("SM_FieldTrench_Straight_500_B"), 500.0f, {EntryA, StraightExit(500.0f)}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Bend_15, TEXT("SM_FieldTrench_Bend_15"), BendLength(15.0f), {EntryA, BendExit(15.0f)}));
		Kit.Last().Middle = BendExit(7.5f).Location;
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Bend_30, TEXT("SM_FieldTrench_Bend_30"), BendLength(30.0f), {EntryA, BendExit(30.0f)}));
		Kit.Last().Middle = BendExit(15.0f).Location;
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Bend_45, TEXT("SM_FieldTrench_Bend_45"), BendLength(45.0f), {EntryA, BendExit(45.0f)}));
		Kit.Last().Middle = BendExit(22.5f).Location;
		const float JunctionMiddle = JunctionLengthCm * 0.5f;
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Corner_90, TEXT("SM_FieldTrench_Corner_90"), 2.0f * CornerLegCm,
			{EntryA, FFieldTrenchPort{FVector2D(CornerLegCm, -CornerLegCm), -90.0f}}));
		Kit.Last().Middle = FVector2D(CornerLegCm, 0.0f);
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Tee, TEXT("SM_FieldTrench_Tee"), JunctionLengthCm,
			{
				EntryA, StraightExit(JunctionLengthCm),
				FFieldTrenchPort{FVector2D(JunctionMiddle, -JunctionBranchLengthCm), -90.0f}
			}));
		Kit.Last().Middle = FVector2D(JunctionMiddle, 0.0f);
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Cross, TEXT("SM_FieldTrench_Cross"), JunctionLengthCm,
			{
				EntryA, StraightExit(JunctionLengthCm),
				FFieldTrenchPort{FVector2D(JunctionMiddle, -JunctionBranchLengthCm), -90.0f},
				FFieldTrenchPort{FVector2D(JunctionMiddle, JunctionBranchLengthCm), 90.0f}
			}));
		Kit.Last().Middle = FVector2D(JunctionMiddle, 0.0f);
		Kit.Add(MakeDefinition(EFieldTrenchPiece::End, TEXT("SM_FieldTrench_End"), EndCapLengthCm,
			{FFieldTrenchPort{FVector2D(0.0f, 0.0f), 0.0f}}));
		Kit.Add(MakeDefinition(EFieldTrenchPiece::Straight_62, TEXT("SM_FieldTrench_Straight_62"), 62.5f, {EntryA, StraightExit(62.5f)}));
		const FVector2D CompactMiddle(CompactJunctionLengthCm * 0.5f, 0.0f);
		const FFieldTrenchPort CompactBranch{CompactMiddle - FVector2D(0.0f, CompactBranchLengthCm), -90.0f};
		const FFieldTrenchPort CompactSecondBranch{CompactMiddle + FVector2D(0.0f, CompactBranchLengthCm), 90.0f};
		Kit.Add(WithMiddle(MakeDefinition(EFieldTrenchPiece::Tee_Compact, TEXT("SM_FieldTrench_Tee_Compact"),
			CompactJunctionLengthCm, {EntryA, StraightExit(CompactJunctionLengthCm), CompactBranch}), CompactMiddle));
		Kit.Add(WithMiddle(MakeDefinition(EFieldTrenchPiece::Cross_Compact, TEXT("SM_FieldTrench_Cross_Compact"),
			CompactJunctionLengthCm, {EntryA, StraightExit(CompactJunctionLengthCm), CompactBranch, CompactSecondBranch}),
			CompactMiddle));
		Kit.Add(MakeYDefinition(EFieldTrenchPiece::Y_45, TEXT("SM_FieldTrench_Y_45"), YRootCm, YBranchLengthCm,
			-YBranchDegrees));
		Kit.Add(MakeYDefinition(EFieldTrenchPiece::Y_45_Back, TEXT("SM_FieldTrench_Y_45_Back"), JunctionLengthCm - YRootCm,
			YBackBranchLengthCm, YBranchDegrees - 180.0f));
		Kit.Add(MakeTeeBendDefinition(EFieldTrenchPiece::Tee_Bend_15, TEXT("SM_FieldTrench_Tee_Bend_15"), 15.0f));
		Kit.Add(MakeTeeBendDefinition(EFieldTrenchPiece::Tee_Bend_30, TEXT("SM_FieldTrench_Tee_Bend_30"), 30.0f));
		Kit.Add(MakeTeeBendDefinition(EFieldTrenchPiece::Tee_Bend_45, TEXT("SM_FieldTrench_Tee_Bend_45"), 45.0f));
		const FVector2D TightCorner(FieldTrenchLayout::TightBendLegCm, 0.0f);
		constexpr float TightTurnDegrees = 45.0f;
		Kit.Add(WithMiddle(MakeDefinition(EFieldTrenchPiece::Bend_45_Tight, TEXT("SM_FieldTrench_Bend_45_Tight"),
			2.0f * FieldTrenchLayout::TightBendLegCm,
			{EntryA, FFieldTrenchPort{TightCorner + RotateByYaw(TightCorner, -TightTurnDegrees), -TightTurnDegrees}}),
			TightCorner));
		return Kit;
	}

	const TArray<FFieldTrenchPieceDefinition>& GetKit()
	{
		static const TArray<FFieldTrenchPieceDefinition> Kit = BuildKit();
		return Kit;
	}

	// The variants of a straight are taken in turn by the piece's place in the trench, so planning the same
	// drag again gives the same pieces and the preview does not flicker while the mouse moves.
	EFieldTrenchPiece GetStraightVariant(const float LengthCm, const int32 PieceIndex)
	{
		if (LengthCm >= 500.0f)
		{
			return PieceIndex % 2 == 0 ? EFieldTrenchPiece::Straight_500_A : EFieldTrenchPiece::Straight_500_B;
		}
		if (LengthCm >= 250.0f)
		{
			constexpr EFieldTrenchPiece Variants[] = {
				EFieldTrenchPiece::Straight_250_A, EFieldTrenchPiece::Straight_250_B, EFieldTrenchPiece::Straight_250_C
			};
			return Variants[PieceIndex % 3];
		}
		return EFieldTrenchPiece::Straight_125;
	}

	EFieldTrenchPiece GetBendForTurn(const float AbsoluteTurnDegrees)
	{
		if (AbsoluteTurnDegrees < 22.5f)
		{
			return EFieldTrenchPiece::Bend_15;
		}
		if (AbsoluteTurnDegrees < 37.5f)
		{
			return EFieldTrenchPiece::Bend_30;
		}
		return EFieldTrenchPiece::Bend_45;
	}

	// The point the next piece aims for: the first point of the drag, from where the trench has got to, that
	// lies far enough ahead; the end of the drag when none does.
	FVector2D FindAimPoint(const TArray<FVector2D>& DragPath, const FVector2D& From, int32& InOutProgressIndex)
	{
		while (InOutProgressIndex + 1 < DragPath.Num() &&
			FVector2D::DistSquared(From, DragPath[InOutProgressIndex + 1]) <
			FVector2D::DistSquared(From, DragPath[InOutProgressIndex]))
		{
			++InOutProgressIndex;
		}
		for (int32 PathIndex = InOutProgressIndex; PathIndex < DragPath.Num(); ++PathIndex)
		{
			if (FVector2D::Distance(From, DragPath[PathIndex]) >= LookAheadCm)
			{
				return DragPath[PathIndex];
			}
		}
		return DragPath.Last();
	}
}

namespace FieldTrenchLeadInPrivate
{
	// The lead-in turns no tighter than the bends, so the planner lays it with bends and never needs a corner.
	constexpr float TurnRadiusCm = FieldTrenchLayoutPrivate::BendRadius;
	// How far past the join radius the lead-in may rejoin the drag, looking for a place it reaches without a loop.
	constexpr float RejoinSearchCm = 1000.0f;
	// The lead-in may turn this much more than the turn from the port's way to the drag's way where it rejoins.
	constexpr float MaximumExtraTurnDegrees = 30.0f;
	// The way the drag goes on from a point is read over this much of it; less follows the jitter of the hand.
	constexpr float DragDirectionSpanCm = 200.0f;
	// The lead-in is handed to the planner as points this far apart, as the placement records the drag.
	constexpr float SampleSpacingCm = 50.0f;
	// The curve is walked in steps this short, so its arcs stay round to well under a centimetre.
	constexpr float WalkStepCm = 5.0f;
	// The end of the drag this close to a turning circle is treated as inside it.
	constexpr float TurnCircleMarginCm = 1.0f;
	// A straight-out lead-in is at least this long, so it has a direction.
	constexpr float MinimumStraightLeadCm = 1.0f;

	// A turn, a straight and a turn; a turn side of +1 turns towards a larger yaw, -1 towards a smaller one.
	struct FLeadInCurve
	{
		float FirstArcRadians = 0.0f;
		int32 FirstTurnSide = 1;
		float StraightCm = 0.0f;
		float SecondArcRadians = 0.0f;
		int32 SecondTurnSide = 1;

		float GetTotalTurnRadians() const { return FirstArcRadians + SecondArcRadians; }
		float GetLengthCm() const { return GetTotalTurnRadians() * TurnRadiusCm + StraightCm; }
	};

	FVector2D GetHeading(const float YawRadians)
	{
		return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	}

	float GetAngleOf(const FVector2D& Vector)
	{
		return FMath::Atan2(Vector.Y, Vector.X);
	}

	// A turn this short of a full circle is a rounding error of no turn at all, not a loop.
	constexpr float FullCircleToleranceRadians = 1.0e-3f;

	// How far a turn to one side goes from one heading to another, in [0, 2 pi).
	float GetArcRadians(const float FromYaw, const float ToYaw, const int32 TurnSide)
	{
		const float Arc = TurnSide > 0 ? ToYaw - FromYaw : FromYaw - ToYaw;
		const float WrappedArc = FMath::Fmod(FMath::Fmod(Arc, UE_TWO_PI) + UE_TWO_PI, UE_TWO_PI);
		return WrappedArc > UE_TWO_PI - FullCircleToleranceRadians ? 0.0f : WrappedArc;
	}

	FVector2D GetTurnCentre(const FVector2D& Location, const float YawRadians, const int32 TurnSide)
	{
		return Location + FVector2D(-FMath::Sin(YawRadians), FMath::Cos(YawRadians)) * (TurnSide * TurnRadiusCm);
	}

	// The turn-straight-turn from one heading at one point to another at another, turning to the given sides;
	// unset when the turning circles overlap and no straight can cross from one side to the other.
	TOptional<FLeadInCurve> GetCurveWithTurnSides(
		const FVector2D& Start,
		const float StartYaw,
		const FVector2D& End,
		const float EndYaw,
		const int32 FirstTurnSide,
		const int32 SecondTurnSide)
	{
		const FVector2D BetweenCentres = GetTurnCentre(End, EndYaw, SecondTurnSide) -
			GetTurnCentre(Start, StartYaw, FirstTurnSide);
		const float CentreDistance = BetweenCentres.Size();
		float StraightYaw = GetAngleOf(BetweenCentres);
		float StraightCm = CentreDistance;
		if (FirstTurnSide != SecondTurnSide)
		{
			// The straight crosses between the circles, touching each on its far side.
			const float CrossingCm = 2.0f * TurnRadiusCm;
			if (CentreDistance < CrossingCm)
			{
				return {};
			}
			StraightCm = FMath::Sqrt(FMath::Square(CentreDistance) - FMath::Square(CrossingCm));
			StraightYaw += FirstTurnSide * FMath::Atan2(CrossingCm, StraightCm);
		}
		FLeadInCurve Curve;
		Curve.FirstTurnSide = FirstTurnSide;
		Curve.FirstArcRadians = GetArcRadians(StartYaw, StraightYaw, FirstTurnSide);
		Curve.StraightCm = StraightCm;
		Curve.SecondTurnSide = SecondTurnSide;
		Curve.SecondArcRadians = GetArcRadians(StraightYaw, EndYaw, SecondTurnSide);
		return Curve;
	}

	// The shortest turn-straight-turn between the two headings; turning the same way twice always exists.
	FLeadInCurve GetShortestCurveToHeading(
		const FVector2D& Start,
		const float StartYaw,
		const FVector2D& End,
		const float EndYaw)
	{
		constexpr int32 TurnSidePairs[][2] = {{1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
		FLeadInCurve Shortest;
		float ShortestLength = TNumericLimits<float>::Max();
		for (const int32 (&TurnSides)[2] : TurnSidePairs)
		{
			const TOptional<FLeadInCurve> Curve = GetCurveWithTurnSides(
				Start, StartYaw, End, EndYaw, TurnSides[0], TurnSides[1]);
			if (Curve.IsSet() && Curve->GetLengthCm() < ShortestLength)
			{
				ShortestLength = Curve->GetLengthCm();
				Shortest = Curve.GetValue();
			}
		}
		return Shortest;
	}

	// A turn towards the end point and a straight onto it, ending in whatever direction that gives; unset when the
	// point lies inside the turn, where only a loop would reach it.
	TOptional<FLeadInCurve> GetCurveToPoint(const FVector2D& Start, const float StartYaw, const FVector2D& End)
	{
		const FVector2D ToEnd = End - Start;
		const int32 TurnSide = FVector2D::CrossProduct(GetHeading(StartYaw), ToEnd) >= 0.0f ? 1 : -1;
		const FVector2D CentreToEnd = End - GetTurnCentre(Start, StartYaw, TurnSide);
		const float CentreDistance = CentreToEnd.Size();
		if (CentreDistance < TurnRadiusCm + TurnCircleMarginCm)
		{
			return {};
		}
		const float StraightCm = FMath::Sqrt(FMath::Square(CentreDistance) - FMath::Square(TurnRadiusCm));
		const float StraightYaw = GetAngleOf(CentreToEnd) + TurnSide * FMath::Atan2(TurnRadiusCm, StraightCm);
		FLeadInCurve Curve;
		Curve.FirstTurnSide = TurnSide;
		Curve.FirstArcRadians = GetArcRadians(StartYaw, StraightYaw, TurnSide);
		Curve.StraightCm = StraightCm;
		return Curve;
	}

	// The way the drag goes on from a point; unset near its end, where the drag has no way to go yet.
	TOptional<FVector2D> GetDragDirectionAfter(const TArray<FVector2D>& Path, const int32 Index)
	{
		for (int32 LaterIndex = Index + 1; LaterIndex < Path.Num(); ++LaterIndex)
		{
			const FVector2D Along = Path[LaterIndex] - Path[Index];
			if (Along.Size() >= DragDirectionSpanCm)
			{
				return Along.GetSafeNormal();
			}
		}
		return {};
	}

	// The first point after the start that is at least the radius from the location; the last point when none is.
	int32 GetFirstIndexBeyond(const TArray<FVector2D>& Path, const FVector2D& Location, const float RadiusCm)
	{
		for (int32 PathIndex = 1; PathIndex < Path.Num(); ++PathIndex)
		{
			if (FVector2D::Distance(Path[PathIndex], Location) >= RadiusCm)
			{
				return PathIndex;
			}
		}
		return Path.Num() - 1;
	}

	// Near the end of the drag the trench only has to reach its last point; the fallback when it cannot.
	TOptional<FLeadInCurve> GetCurveToDragEndOr(
		const FFieldTrenchOpenPort& Port,
		const TArray<FVector2D>& Path,
		const TOptional<FLeadInCurve>& Fallback,
		int32& InOutRejoinIndex)
	{
		const TOptional<FLeadInCurve> ToEnd = GetCurveToPoint(
			Port.Location, FMath::DegreesToRadians(Port.Yaw), Path.Last());
		if (not ToEnd.IsSet())
		{
			return Fallback;
		}
		InOutRejoinIndex = Path.Num() - 1;
		return ToEnd;
	}

	/**
	 * Walks along the drag from the join radius for the first point the lead-in reaches without turning more than
	 * it must; the least-turning one seen when none is good enough.
	 * @return Unset when the drag ends inside the turn out of the port.
	 */
	TOptional<FLeadInCurve> FindLeadInCurve(
		const FFieldTrenchOpenPort& Port,
		const float JoinRadiusCm,
		const TArray<FVector2D>& Path,
		int32& OutRejoinIndex)
	{
		const float PortYaw = FMath::DegreesToRadians(Port.Yaw);
		const int32 FirstIndex = GetFirstIndexBeyond(Path, Port.Location, JoinRadiusCm);
		const float MaximumExtraTurn = FMath::DegreesToRadians(MaximumExtraTurnDegrees);
		TOptional<FLeadInCurve> Best;
		float BestExtraTurn = TNumericLimits<float>::Max();
		for (int32 PathIndex = FirstIndex; PathIndex < Path.Num(); ++PathIndex)
		{
			if (PathIndex > FirstIndex &&
				FVector2D::Distance(Path[PathIndex], Port.Location) > JoinRadiusCm + RejoinSearchCm)
			{
				break;
			}
			const TOptional<FVector2D> DragDirection = GetDragDirectionAfter(Path, PathIndex);
			if (not DragDirection.IsSet())
			{
				return GetCurveToDragEndOr(Port, Path, Best, OutRejoinIndex);
			}
			const float DragYaw = GetAngleOf(DragDirection.GetValue());
			const FLeadInCurve Curve = GetShortestCurveToHeading(Port.Location, PortYaw, Path[PathIndex], DragYaw);
			const float ExtraTurn = Curve.GetTotalTurnRadians() -
				FMath::Abs(FMath::FindDeltaAngleRadians(PortYaw, DragYaw));
			if (ExtraTurn < BestExtraTurn)
			{
				BestExtraTurn = ExtraTurn;
				Best = Curve;
				OutRejoinIndex = PathIndex;
			}
			if (ExtraTurn <= MaximumExtraTurn)
			{
				break;
			}
		}
		return Best;
	}

	void WalkCurvePart(
		const float LengthCm,
		const int32 TurnSide,
		FVector2D& InOutLocation,
		float& InOutYaw,
		float& InOutSinceSampleCm,
		TArray<FVector2D>& OutSamples)
	{
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt(LengthCm / WalkStepCm));
		const float StepCm = LengthCm / StepCount;
		const float YawPerStep = TurnSide * StepCm / TurnRadiusCm;
		for (int32 Step = 0; Step < StepCount; ++Step)
		{
			InOutLocation += GetHeading(InOutYaw + YawPerStep * 0.5f) * StepCm;
			InOutYaw += YawPerStep;
			InOutSinceSampleCm += StepCm;
			if (InOutSinceSampleCm >= SampleSpacingCm)
			{
				OutSamples.Add(InOutLocation);
				InOutSinceSampleCm = 0.0f;
			}
		}
	}

	// Points along the curve, the start first; the end itself is not among them.
	TArray<FVector2D> SampleCurve(const FVector2D& Start, const float StartYaw, const FLeadInCurve& Curve)
	{
		constexpr int32 NoTurn = 0;
		TArray<FVector2D> Samples = {Start};
		FVector2D Location = Start;
		float Yaw = StartYaw;
		float SinceSampleCm = 0.0f;
		WalkCurvePart(Curve.FirstArcRadians * TurnRadiusCm, Curve.FirstTurnSide, Location, Yaw, SinceSampleCm, Samples);
		WalkCurvePart(Curve.StraightCm, NoTurn, Location, Yaw, SinceSampleCm, Samples);
		WalkCurvePart(Curve.SecondArcRadians * TurnRadiusCm, Curve.SecondTurnSide, Location, Yaw, SinceSampleCm,
		              Samples);
		return Samples;
	}
}

const FFieldTrenchPieceDefinition& FieldTrenchLayout::GetPieceDefinition(const EFieldTrenchPiece Piece)
{
	const TArray<FFieldTrenchPieceDefinition>& Kit = FieldTrenchLayoutPrivate::GetKit();
	const int32 PieceIndex = static_cast<int32>(Piece);
	return Kit.IsValidIndex(PieceIndex) ? Kit[PieceIndex] : Kit[0];
}

FSoftObjectPath FieldTrenchLayout::GetPieceMeshPath(const EFieldTrenchPiece Piece, const EFieldTrenchKit Kit)
{
	using namespace FieldTrenchLayoutPrivate;
	FString MeshName = GetPieceDefinition(Piece).MeshName;
	if (MeshName.IsEmpty())
	{
		return FSoftObjectPath();
	}
	if (Kit == EFieldTrenchKit::Soviet || Kit == EFieldTrenchKit::Steppe)
	{
		const bool bSoviet = Kit == EFieldTrenchKit::Soviet;
		MeshName = FString(bSoviet ? SovietMeshPrefix : SteppeMeshPrefix) +
			MeshName.RightChop(FCString::Strlen(GermanMeshPrefix));
		return FSoftObjectPath(
			FString(bSoviet ? SovietMeshFolder : SteppeMeshFolder) + MeshName + TEXT(".") + MeshName);
	}
	return FSoftObjectPath(FString(MeshFolder) + MeshName + TEXT(".") + MeshName);
}

FSoftObjectPath FieldTrenchLayout::GetPieceRampMeshPath(const EFieldTrenchPiece Piece, const EFieldTrenchKit Kit)
{
	const FSoftObjectPath MeshPath = GetPieceMeshPath(Piece, Kit);
	if (MeshPath.IsNull())
	{
		return FSoftObjectPath();
	}
	const FString RampName = MeshPath.GetAssetName() + TEXT("_Ramp");
	return FSoftObjectPath(MeshPath.GetLongPackageName() + TEXT("_Ramp.") + RampName);
}

void FieldTrenchLayout::PlacePieceOnPort(
	const EFieldTrenchPiece Piece,
	const int32 EntryPortIndex,
	const FFieldTrenchOpenPort& OpenPort,
	FFieldTrenchPiecePlacement& OutPlacement,
	FFieldTrenchOpenPort& OutExitPort)
{
	using namespace FieldTrenchLayoutPrivate;
	const FFieldTrenchPieceDefinition& Definition = GetPieceDefinition(Piece);
	OutExitPort = OpenPort;
	if (not Definition.Ports.IsValidIndex(EntryPortIndex))
	{
		return;
	}
	const FFieldTrenchPort& EntryPort = Definition.Ports[EntryPortIndex];
	// The entry port points back at the open port: their yaws are opposite.
	const float PieceYaw = FRotator::NormalizeAxis(OpenPort.Yaw + 180.0f - EntryPort.Yaw);
	const FVector2D PieceLocation = OpenPort.Location - RotateByYaw(EntryPort.Location, PieceYaw);
	OutPlacement.Piece = Piece;
	OutPlacement.Location = FVector(PieceLocation, 0.0f);
	OutPlacement.Yaw = PieceYaw;
	OutPlacement.LengthCm = Definition.LengthCm;
	if (Definition.Ports.Num() < 2)
	{
		return;
	}
	// Two-port pieces leave through the other port; branches are not planned along a drag.
	const FFieldTrenchPort& ExitPort = Definition.Ports[EntryPortIndex == 0 ? 1 : 0];
	OutExitPort.Location = PieceLocation + RotateByYaw(ExitPort.Location, PieceYaw);
	OutExitPort.Yaw = FRotator::NormalizeAxis(PieceYaw + ExitPort.Yaw);
}

TArray<FFieldTrenchPiecePlacement> FieldTrenchLayout::PlanAlongPath(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const float MaximumStraightLengthCm)
{
	FFieldTrenchPlanOptions Options;
	Options.MaximumStraightLengthCm = MaximumStraightLengthCm;
	return PlanAlongPath(DragPath, MaximumLengthCm, Options);
}

FFieldTrenchOpenPort FieldTrenchLayout::GetReversedPort(const FFieldTrenchOpenPort& Port)
{
	FFieldTrenchOpenPort Reversed = Port;
	Reversed.Yaw = FRotator::NormalizeAxis(Port.Yaw + 180.0f);
	return Reversed;
}

TArray<FFieldTrenchPiecePlacement> FieldTrenchLayout::PlanAlongPath(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const FFieldTrenchPlanOptions& Options)
{
	FFieldTrenchOpenPort UnusedOpenEnd;
	return PlanAlongPath(DragPath, MaximumLengthCm, Options, UnusedOpenEnd);
}

TOptional<FFieldTrenchOpenPort> FieldTrenchLayout::GetPlacedPort(
	const FFieldTrenchPiecePlacement& Placement,
	const int32 PortIndex)
{
	const FFieldTrenchPieceDefinition& Definition = GetPieceDefinition(Placement.Piece);
	if (not Definition.Ports.IsValidIndex(PortIndex))
	{
		return {};
	}
	const FFieldTrenchPort& Port = Definition.Ports[PortIndex];
	FFieldTrenchOpenPort PlacedPort;
	const FVector2D LocalLocation(Port.Location.X * Placement.LengthScale, Port.Location.Y);
	PlacedPort.Location = FVector2D(Placement.Location) +
		FieldTrenchLayoutPrivate::RotateByYaw(LocalLocation, Placement.Yaw);
	PlacedPort.Yaw = FRotator::NormalizeAxis(Placement.Yaw + Port.Yaw);
	return PlacedPort;
}

TArray<FFieldTrenchPiecePlacement> FieldTrenchLayout::PlanAlongPath(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const FFieldTrenchPlanOptions& Options,
	FFieldTrenchOpenPort& OutOpenEnd)
{
	using namespace FieldTrenchLayoutPrivate;
	OutOpenEnd = Options.StartPort.IsSet()
		? Options.StartPort.GetValue()
		: FFieldTrenchOpenPort{DragPath.IsEmpty() ? FVector2D::ZeroVector : DragPath[0], 0.0f};
	if (Options.StartPort.IsSet() && Options.EndPort.IsSet())
	{
		OutOpenEnd = GetReversedPort(Options.EndPort.GetValue());
		return FieldTrenchClosing::PlanBetweenPorts(DragPath, MaximumLengthCm, Options);
	}
	const float MaximumStraightLengthCm = Options.MaximumStraightLengthCm;
	TArray<FFieldTrenchPiecePlacement> Pieces;
	const float ShortestStraight = GetPieceDefinition(EFieldTrenchPiece::Straight_125).LengthCm;
	if (DragPath.Num() < 2 || FVector2D::Distance(DragPath[0], DragPath.Last()) < ShortestStraight)
	{
		return Pieces;
	}
	const FVector2D& PathEnd = DragPath.Last();
	int32 ProgressIndex = 0;
	FFieldTrenchOpenPort OpenPort;
	FFieldTrenchOpenPort UnusedExit;
	float TotalLength = 0.0f;
	if (Options.StartPort.IsSet())
	{
		// Joined to what is already there: the trench leaves the way the port points and turns to the drag.
		OpenPort = Options.StartPort.GetValue();
	}
	else
	{
		OpenPort.Location = DragPath[0];
		OpenPort.Yaw = GetYawTowards(OpenPort.Location, FindAimPoint(DragPath, OpenPort.Location, ProgressIndex));
		// The start cap's port faces along the trench, so it joins an open port that faces back from the start.
		PlacePieceOnPort(EFieldTrenchPiece::End, 0, GetReversedPort(OpenPort), Pieces.AddDefaulted_GetRef(),
		                 UnusedExit);
		TotalLength = Pieces.Last().LengthCm;
	}
	const int32 PieceCountBeforeTrench = Pieces.Num();

	int32 BendsWithoutProgress = 0;
	int32 ProgressIndexAtLastPiece = ProgressIndex;
	while (Pieces.Num() < MaximumPieceCount)
	{
		const float DistanceToEnd = FVector2D::Distance(OpenPort.Location, PathEnd);
		if (DistanceToEnd + StraightOvershootCm < ShortestStraight)
		{
			break;
		}
		const FVector2D AimPoint = FindAimPoint(DragPath, OpenPort.Location, ProgressIndex);
		const float Turn = FRotator::NormalizeAxis(GetYawTowards(OpenPort.Location, AimPoint) - OpenPort.Yaw);
		const float AbsoluteTurn = FMath::Abs(Turn);
		EFieldTrenchPiece NextPiece = EFieldTrenchPiece::None;
		int32 EntryPortIndex = 0;
		if (AbsoluteTurn >= MinimumTurnForBendDegrees)
		{
			NextPiece = AbsoluteTurn >= MinimumTurnForCornerDegrees
				? EFieldTrenchPiece::Corner_90
				: GetBendForTurn(AbsoluteTurn);
			// Entered from its first port a bend turns to a smaller yaw; from its second port to a larger one.
			EntryPortIndex = Turn < 0.0f ? 0 : 1;
			BendsWithoutProgress = ProgressIndex > ProgressIndexAtLastPiece ? 0 : BendsWithoutProgress + 1;
			if (BendsWithoutProgress > MaximumBendsWithoutProgress)
			{
				break;
			}
		}
		else
		{
			const float TurnToEnd = FMath::Abs(FRotator::NormalizeAxis(
				GetYawTowards(OpenPort.Location, PathEnd) - OpenPort.Yaw));
			// Straight on to the end of the drag allows the long pieces; otherwise only up to the aim point.
			const float StraightRoom = (TurnToEnd < StraightConeDegrees
				? DistanceToEnd
				: FVector2D::Distance(OpenPort.Location, AimPoint)) + StraightOvershootCm;
			const float StraightLength = FMath::Min(
				MaximumStraightLengthCm,
				StraightRoom >= 500.0f ? 500.0f : StraightRoom >= 250.0f ? 250.0f : 125.0f);
			NextPiece = GetStraightVariant(StraightLength, Pieces.Num());
			BendsWithoutProgress = 0;
		}
		const FFieldTrenchPieceDefinition& Definition = GetPieceDefinition(NextPiece);
		// The end cap always has to fit.
		const float EndCapLength = Options.bAddEndCap ? GetPieceDefinition(EFieldTrenchPiece::End).LengthCm : 0.0f;
		if (TotalLength + Definition.LengthCm + EndCapLength > MaximumLengthCm)
		{
			if (Definition.LengthCm <= ShortestStraight ||
				TotalLength + ShortestStraight + EndCapLength > MaximumLengthCm)
			{
				break;
			}
			NextPiece = EFieldTrenchPiece::Straight_125;
		}
		FFieldTrenchPiecePlacement& Placement = Pieces.AddDefaulted_GetRef();
		PlacePieceOnPort(NextPiece, EntryPortIndex, OpenPort, Placement, OpenPort);
		TotalLength += Placement.LengthCm;
		ProgressIndexAtLastPiece = ProgressIndex;
	}
	if (Pieces.Num() == PieceCountBeforeTrench)
	{
		Pieces.Reset();
		return Pieces;
	}
	OutOpenEnd = OpenPort;
	if (Options.bAddEndCap)
	{
		PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
	}
	return Pieces;
}

void FieldTrenchLayout::LeadPathOutOfPort(
	const FFieldTrenchOpenPort& Port,
	const float JoinRadiusCm,
	TArray<FVector2D>& InOutPath)
{
	using namespace FieldTrenchLeadInPrivate;
	if (InOutPath.Num() < 2)
	{
		return;
	}
	int32 RejoinIndex = INDEX_NONE;
	const TOptional<FLeadInCurve> Curve = FindLeadInCurve(Port, JoinRadiusCm, InOutPath, RejoinIndex);
	const float PortYaw = FMath::DegreesToRadians(Port.Yaw);
	if (not Curve.IsSet() || not InOutPath.IsValidIndex(RejoinIndex))
	{
		// The drag ends inside the turn the trench would need to reach it: straight out of the port, as far.
		const float LengthCm = FMath::Max(FVector2D::Distance(InOutPath.Last(), Port.Location), MinimumStraightLeadCm);
		InOutPath = {Port.Location, Port.Location + GetHeading(PortYaw) * LengthCm};
		return;
	}
	TArray<FVector2D> LeadPath = SampleCurve(Port.Location, PortYaw, Curve.GetValue());
	const FVector2D Rejoin = InOutPath[RejoinIndex];
	// A sample on top of the rejoin point would double it, and a doubled point stalls the planner.
	while (LeadPath.Num() > 1 && FVector2D::Distance(LeadPath.Last(), Rejoin) < SampleSpacingCm * 0.5f)
	{
		LeadPath.Pop();
	}
	for (int32 PathIndex = RejoinIndex; PathIndex < InOutPath.Num(); ++PathIndex)
	{
		LeadPath.Add(InOutPath[PathIndex]);
	}
	InOutPath = MoveTemp(LeadPath);
}

float FFieldTrenchSegment::GetDistanceTo(const FVector2D& Point) const
{
	return FVector2D::Distance(Point, FMath::ClosestPointOnSegment2D(Point, Start, End));
}

FVector2D FieldTrenchLayout::GetPlacedMiddle(const FFieldTrenchPiecePlacement& Placement)
{
	const FVector2D Middle = GetPieceDefinition(Placement.Piece).Middle;
	return FVector2D(Placement.Location) + FieldTrenchLayoutPrivate::RotateByYaw(
		FVector2D(Middle.X * Placement.LengthScale, Middle.Y), Placement.Yaw);
}

void FieldTrenchLayout::AppendCentreline(
	const FFieldTrenchPiecePlacement& Placement,
	TArray<FFieldTrenchSegment>& OutSegments)
{
	const FFieldTrenchPieceDefinition& Definition = GetPieceDefinition(Placement.Piece);
	const int32 PortCount = Definition.Ports.Num();
	if (PortCount == 0)
	{
		return;
	}
	if (PortCount == 1)
	{
		const FFieldTrenchOpenPort Port = GetPlacedPort(Placement, 0).GetValue();
		const FVector2D IntoCap = -FieldTrenchLayoutPrivate::RotateByYaw(FVector2D(1.0f, 0.0f), Port.Yaw);
		OutSegments.Add({Port.Location, Port.Location + IntoCap * FieldTrenchLayoutPrivate::EndCapChannelCm});
		return;
	}
	const bool bIsStraight = PortCount == 2 && Definition.Ports[1].Yaw == 0.0f;
	if (bIsStraight)
	{
		OutSegments.Add({GetPlacedPort(Placement, 0)->Location, GetPlacedPort(Placement, 1)->Location});
		return;
	}
	const FVector2D Middle = GetPlacedMiddle(Placement);
	for (int32 PortIndex = 0; PortIndex < PortCount; ++PortIndex)
	{
		OutSegments.Add({Middle, GetPlacedPort(Placement, PortIndex)->Location});
	}
}

EFieldTrenchPiece FieldTrenchLayout::GetStraightOfLength(const float NominalLengthCm, const int32 VariantIndex)
{
	const float ShortestVariantLength = GetPieceDefinition(EFieldTrenchPiece::Straight_125).LengthCm;
	return NominalLengthCm < ShortestVariantLength
		? EFieldTrenchPiece::Straight_62
		: FieldTrenchLayoutPrivate::GetStraightVariant(NominalLengthCm, VariantIndex);
}

void FieldTrenchLayout::AppendStraights(
	const FFieldTrenchOpenPort& From,
	const float LengthCm,
	const float LongestStraightCm,
	const int32 FirstVariantIndex,
	TArray<FFieldTrenchPiecePlacement>& OutPieces)
{
	// The shortest straight, and the unit all straights are multiples of.
	constexpr float StraightUnitCm = 62.5f;
	const float WantedUnits = LengthCm / StraightUnitCm;
	const int32 FewerUnits = FMath::Max(1, FMath::FloorToInt32(WantedUnits));
	const bool bStretches = WantedUnits / FewerUnits <= (FewerUnits + 1) / WantedUnits;
	int32 UnitsLeft = bStretches ? FewerUnits : FewerUnits + 1;
	const float Scale = LengthCm / (UnitsLeft * StraightUnitCm);
	const float YawRadians = FMath::DegreesToRadians(From.Yaw);
	const FVector2D Direction(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	int32 VariantIndex = FirstVariantIndex;
	float AtCm = 0.0f;
	while (UnitsLeft > 0)
	{
		float NominalCm = StraightUnitCm;
		while (NominalCm * 2.0f <= LongestStraightCm && NominalCm * 2.0f <= UnitsLeft * StraightUnitCm)
		{
			NominalCm *= 2.0f;
		}
		FFieldTrenchPiecePlacement& Placement = OutPieces.AddDefaulted_GetRef();
		Placement.Piece = GetStraightOfLength(NominalCm, VariantIndex);
		Placement.Location = FVector(From.Location + Direction * AtCm, 0.0f);
		Placement.Yaw = From.Yaw;
		Placement.LengthScale = Scale;
		Placement.LengthCm = NominalCm * Scale;
		AtCm += Placement.LengthCm;
		++VariantIndex;
		UnitsLeft -= FMath::RoundToInt32(NominalCm / StraightUnitCm);
	}
}

float FieldTrenchLayout::GetTotalLengthCm(const TArray<FFieldTrenchPiecePlacement>& Pieces)
{
	float TotalLength = 0.0f;
	for (const FFieldTrenchPiecePlacement& Placement : Pieces)
	{
		TotalLength += Placement.LengthCm;
	}
	return TotalLength;
}
