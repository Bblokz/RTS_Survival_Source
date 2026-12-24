// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseBuilder.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailJunctions.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailLayout.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPaths.h"

namespace ShieldRailTestHelpers
{
	inline FShieldRailNewTrack MakeNewTrack(
		const FShieldRailJoin& StartJoin = FShieldRailJoin(), const FShieldRailJoin& EndJoin = FShieldRailJoin())
	{
		FShieldRailNewTrack NewTrack;
		NewTrack.bIsBuilt = true;
		NewTrack.StartJoin = StartJoin;
		NewTrack.EndJoin = EndJoin;
		return NewTrack;
	}

	/** @return The id of a built straight track, or none when it was refused. */
	inline int32 AddStraight(
		FShieldRailNetwork& InOutNetwork, const FVector2D& From, const FVector2D& To,
		const FShieldRailJoin& StartJoin = FShieldRailJoin())
	{
		int32 TrackId = INDEX_NONE;
		InOutNetwork.AddTrack(FShieldRailCurve::MakeStraight(From, To), MakeNewTrack(StartJoin), TrackId);
		return TrackId;
	}

	inline FShieldRailRegion MakeRegion(
		const int32 Id, const FVector2D& Centre, const double YawDegrees, const FVector2D& HalfExtent,
		const bool bIsHQ = false)
	{
		FShieldRailRegion Region;
		Region.Id = Id;
		Region.Centre = Centre;
		Region.YawDegrees = YawDegrees;
		Region.HalfExtent = HalfExtent;
		Region.bIsHQ = bIsHQ;
		return Region;
	}

	/** @return An HQ of 32 x 29 metres and a building of 26 x 29 metres beside it. */
	inline TArray<FShieldRailRegion> MakeTwoRegions(const double Offset = 0.0)
	{
		return {
			MakeRegion(1, FVector2D(0.0, 0.0), 0.0, FVector2D(1600.0, 1450.0), true),
			MakeRegion(2, FVector2D(3800.0, Offset), 0.0, FVector2D(1300.0, 1450.0))
		};
	}

	/** @return The two regions and an island east of them. */
	inline TArray<FShieldRailRegion> MakeRegionsWithIsland()
	{
		TArray<FShieldRailRegion> Regions = MakeTwoRegions();
		Regions.Add(MakeRegion(3, FVector2D(9500.0, 500.0), 20.0, FVector2D(1300.0, 1200.0)));
		return Regions;
	}

	inline TArray<uint64> GetSortedKeys(const TArray<FShieldRailPiece>& Pieces)
	{
		TArray<uint64> Keys;
		for (const FShieldRailPiece& Piece : Pieces)
		{
			Keys.Add(Piece.GetKey());
		}
		Keys.Sort();
		return Keys;
	}

	inline TArray<uint64> GetLayoutKeys(const FShieldRailNetwork& Network)
	{
		return GetSortedKeys(ShieldRailLayout::MakeLayout(Network));
	}

	/** @return How far from a point the pieces lie that one layout has and the other does not. */
	inline double GetLargestChangeDistance(
		const TArray<FShieldRailPiece>& Before, const TArray<FShieldRailPiece>& After, const FVector2D& Point)
	{
		const TSet<uint64> KeysAfter(GetSortedKeys(After));
		double Largest = 0.0;
		for (const FShieldRailPiece& Piece : Before)
		{
			if (not KeysAfter.Contains(Piece.GetKey()))
			{
				Largest = FMath::Max(Largest, FVector2D::Distance(FVector2D(Piece.GetLocation()), Point));
			}
		}
		return Largest;
	}

	inline int32 CountPieces(const TArray<FShieldRailPiece>& Pieces, const EShieldRailPieceType Type)
	{
		return Pieces.FilterByPredicate([Type](const FShieldRailPiece& Piece) { return Piece.Type == Type; }).Num();
	}

	inline int32 CountFrogs(const TArray<FShieldRailPiece>& Pieces)
	{
		return Pieces.FilterByPredicate([](const FShieldRailPiece& Piece)
		{
			return Piece.Type >= EShieldRailPieceType::Frog && Piece.Type <= EShieldRailPieceType::Frog_20;
		}).Num();
	}

	inline bool GetIsSleeper(const FShieldRailPiece& Piece)
	{
		return Piece.Type >= EShieldRailPieceType::Sleeper_460_A && Piece.Type <= EShieldRailPieceType::Sleeper_860;
	}

	inline bool GetHasBadJunction(const FShieldRailNetwork& Network)
	{
		const FShieldRailJunctionSolver Solver(Network);
		return Network.GetNodes().ContainsByPredicate([&Solver](const FShieldRailNode& Node)
		{
			const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
			return Junction != nullptr && (Junction->bIsTooTight || not Junction->bIsConnected);
		});
	}

	inline bool GetIsInOnePiece(const FShieldRailNetwork& Network)
	{
		return not Network.GetNodes().IsEmpty() &&
			Network.GetNodesReachableFrom({Network.GetNodes()[0].Id}).Num() == Network.GetNodes().Num();
	}

	inline double GetTrackLength(const FShieldRailNetwork& Network)
	{
		double Length = 0.0;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			Length += Stretch.Curve.GetLength();
		}
		return Length;
	}

	inline double GetSteepestDegrees(const FShieldRailCurve& Curve)
	{
		double Steepest = 0.0;
		for (int32 KnotIndex = 1; KnotIndex < Curve.Knots.Num(); ++KnotIndex)
		{
			const FShieldRailHeightKnot& From = Curve.Knots[KnotIndex - 1];
			const FShieldRailHeightKnot& To = Curve.Knots[KnotIndex];
			Steepest = FMath::Max(Steepest, FMath::RadiansToDegrees(FMath::Atan2(
				                      FMath::Abs(To.Height - From.Height), To.Distance - From.Distance)));
		}
		return Steepest;
	}

	/** @return Whether each segment starts where the one before it ends, in the same direction. */
	inline bool GetIsSmooth(const FShieldRailCurve& Curve)
	{
		for (int32 SegmentIndex = 1; SegmentIndex < Curve.Segments.Num(); ++SegmentIndex)
		{
			const FShieldRailSegment& Previous = Curve.Segments[SegmentIndex - 1];
			const FShieldRailSegment& Segment = Curve.Segments[SegmentIndex];
			const double Turn = ShieldRailMath::WrapAngle(Segment.Yaw - Previous.GetYawAt(Previous.Length));
			if (FVector2D::Distance(Previous.GetPoint(Previous.Length), Segment.Start) > 1.0 || FMath::Abs(Turn) > 0.001)
			{
				return false;
			}
		}
		return true;
	}
}
