// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailLayoutParts.h"

namespace ShieldRailLayoutPartsPrivate
{
	// Half the sill at a platform's edge and half a sleeper.
	constexpr double SillRoom = 80.0;

	/** @return The length of the tangents with which a spline piece follows an arc: 4 * radius * tan(angle / 4). */
	double GetTangentLength(const double Length, const double Curvature)
	{
		constexpr double SmallestAngle = 1.0e-6;
		const double QuarterTurn = FMath::Abs(Length * Curvature) * 0.25;
		return QuarterTurn < SmallestAngle ? Length : Length * FMath::Tan(QuarterTurn) / QuarterTurn;
	}

	/** @return Whether a part climbs evenly from end to end, so that an unbent piece joins its neighbours. */
	bool GetIsEven(const FShieldRailCurve& Curve, const double From, const double To)
	{
		constexpr double SlopeTolerance = 0.002;
		constexpr double HeightTolerance = 0.5;
		const double StartHeight = Curve.GetHeight(From);
		const double EndHeight = Curve.GetHeight(To);
		const double Slope = (EndHeight - StartHeight) / FMath::Max(To - From, 1.0);
		const double Sag = Curve.GetHeight((From + To) * 0.5) - (StartHeight + EndHeight) * 0.5;
		return FMath::Abs(Sag) < HeightTolerance &&
			FMath::Abs(ShieldRailLayoutParts::GetSlope(Curve, From) - Slope) < SlopeTolerance &&
			FMath::Abs(ShieldRailLayoutParts::GetSlope(Curve, To) - Slope) < SlopeTolerance;
	}
}

TArray<ShieldRailLayoutParts::FSleeperSpot> ShieldRailLayoutParts::GetSleeperSpots(
	const double PieceStart, const double From, const double To)
{
	constexpr double StartTolerance = 1.0e-6;
	constexpr double EndTolerance = 1.0e-4;
	TArray<FSleeperSpot> Spots;
	int32 GridIndex = FMath::CeilToInt32((From + PieceStart) / ShieldRailKit::SleeperSpacing - StartTolerance);
	for (;; ++GridIndex)
	{
		const double Distance = GridIndex * ShieldRailKit::SleeperSpacing - PieceStart;
		if (Distance >= To - EndTolerance)
		{
			return Spots;
		}
		Spots.Add({Distance, GridIndex});
	}
}

bool ShieldRailLayoutParts::GetIsInAny(const TArray<FVector2D>& Parts, const double Distance)
{
	constexpr double Tolerance = 1.0e-6;
	return Parts.ContainsByPredicate([Distance](const FVector2D& Part)
	{
		return Distance >= Part.X - Tolerance && Distance < Part.Y - Tolerance;
	});
}

bool ShieldRailLayoutParts::GetIsOnRange(
	const TArray<FShieldRailTrackRange>& Ranges, const EShieldRailRangeKind Kind, const double Distance)
{
	return Ranges.ContainsByPredicate([Kind, Distance](const FShieldRailTrackRange& Range)
	{
		return Range.Kind == Kind && Distance >= Range.StartDistance && Distance < Range.EndDistance;
	});
}

bool ShieldRailLayoutParts::GetHasRoomForSleeper(const TArray<FShieldRailTrackRange>& Ranges, const double Distance)
{
	return not Ranges.ContainsByPredicate([Distance](const FShieldRailTrackRange& Range)
	{
		if (Range.Kind == EShieldRailRangeKind::Paved)
		{
			return Distance >= Range.StartDistance && Distance < Range.EndDistance;
		}
		return Range.Kind == EShieldRailRangeKind::Slab &&
			FMath::Min(FMath::Abs(Distance - Range.StartDistance), FMath::Abs(Distance - Range.EndDistance)) <
			ShieldRailLayoutPartsPrivate::SillRoom;
	});
}

double ShieldRailLayoutParts::GetSlope(const FShieldRailCurve& Curve, const double Distance)
{
	const FVector Direction = Curve.GetDirection3D(Distance);
	return Direction.Z / Direction.Size2D();
}

EShieldRailPieceType ShieldRailLayoutParts::GetWornSleeper(const int32 GridIndex)
{
	constexpr uint32 Scramble = 2654435761u;
	constexpr EShieldRailPieceType Versions[] = {
		EShieldRailPieceType::Sleeper_460_A, EShieldRailPieceType::Sleeper_460_B, EShieldRailPieceType::Sleeper_460_C
	};
	return Versions[((static_cast<uint32>(GridIndex) * Scramble) >> 13) % 3];
}

FShieldRailPiece ShieldRailLayoutParts::MakeDetail(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const FVector& Location, const double Yaw,
	const double Slope)
{
	FShieldRailPiece Piece;
	Piece.Type = Type;
	Piece.Look = Look;
	Piece.Transform = FTransform(
		FRotator(FMath::RadiansToDegrees(FMath::Atan(Slope)), FMath::RadiansToDegrees(Yaw), 0.0), Location);
	return Piece;
}

FShieldRailPiece ShieldRailLayoutParts::MakeDetailOnTrack(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const FShieldRailCurve& Curve, const double Distance,
	const bool bFacesBack, const double HeightOffset)
{
	const double Slope = GetSlope(Curve, Distance);
	return MakeDetail(
		Type, Look, Curve.GetLocation(Distance) + FVector(0.0, 0.0, HeightOffset),
		Curve.GetYawAt(Distance) + (bFacesBack ? UE_DOUBLE_PI : 0.0), bFacesBack ? -Slope : Slope);
}

void ShieldRailLayoutParts::AddTiePlates(
	const FVector& SleeperLocation, const double Yaw, const double Slope, TArray<FShieldRailPiece>& OutPieces)
{
	const FVector Aside(ShieldRailMath::GetRight(Yaw) * ShieldRailKit::HalfGauge, 0.0);
	OutPieces.Add(MakeDetail(EShieldRailPieceType::TiePlate, EShieldRailLook::Built, SleeperLocation - Aside, Yaw, Slope));
	OutPieces.Add(MakeDetail(EShieldRailPieceType::TiePlate, EShieldRailLook::Built, SleeperLocation + Aside, Yaw, Slope));
}

FShieldRailPiece ShieldRailLayoutParts::MakeBentPiece(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const FShieldRailCurve& Curve, const double From,
	const double To, const double HeightOffset)
{
	const double TangentLength = ShieldRailLayoutPartsPrivate::GetTangentLength(
		To - From, Curve.GetCurvatureAt((From + To) * 0.5));
	FShieldRailPiece Piece;
	Piece.Type = Type;
	Piece.Look = Look;
	Piece.bIsBent = true;
	Piece.Start = Curve.GetLocation(From) + FVector(0.0, 0.0, HeightOffset);
	Piece.End = Curve.GetLocation(To) + FVector(0.0, 0.0, HeightOffset);
	Piece.StartTangent = FVector(ShieldRailMath::GetDirection(Curve.GetYawAt(From)), GetSlope(Curve, From)) * TangentLength;
	Piece.EndTangent = FVector(ShieldRailMath::GetDirection(Curve.GetYawAt(To)), GetSlope(Curve, To)) * TangentLength;
	return Piece;
}

FShieldRailPiece ShieldRailLayoutParts::MakeTrackPiece(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const FShieldRailCurve& Curve, const FVector2D& Range,
	const bool bIsBend, const double HeightOffset)
{
	if (bIsBend || not ShieldRailLayoutPartsPrivate::GetIsEven(Curve, Range.X, Range.Y))
	{
		return MakeBentPiece(Type, Look, Curve, Range.X, Range.Y, HeightOffset);
	}
	const FVector Start = Curve.GetLocation(Range.X) + FVector(0.0, 0.0, HeightOffset);
	const FVector End = Curve.GetLocation(Range.Y) + FVector(0.0, 0.0, HeightOffset);
	FShieldRailPiece Piece;
	Piece.Type = Type;
	Piece.Look = Look;
	Piece.Transform = FTransform(
		(End - Start).Rotation(), Start, FVector(FVector::Distance(Start, End) / ShieldRailKit::PieceLength, 1.0, 1.0));
	return Piece;
}
