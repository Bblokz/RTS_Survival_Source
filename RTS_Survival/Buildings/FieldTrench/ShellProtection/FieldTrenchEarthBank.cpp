// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchEarthBank.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace FieldTrenchEarthBankPrivate
{
	// "bank" in field_trench_kit.json; the Soviet and the Steppe kit share one profile.
	constexpr float GermanCrestHeightCm = 74.4f;
	constexpr float GermanCrestOuterCm = 172.5f;
	constexpr float SovietCrestHeightCm = 95.15f;
	constexpr float SovietCrestOuterCm = 165.5f;
	constexpr float SlopeRunCm = 250.0f;
	// Nearer to the centreline than this are the channel and its walls, which have collision of their own.
	constexpr float InnerCm = 95.05f;
	// The cut material leaves this much open on both sides of another trench's channel (FieldTrenchBankCut).
	constexpr float CutHalfWidthCm = 95.0f;
	constexpr float SamePointCm = 5.0f;
	// The flight is looked at in steps this long; the entry is then narrowed down to well under a centimetre.
	constexpr float StepCm = 10.0f;
	constexpr int32 RefineCount = 5;
	constexpr float NormalSampleCm = 5.0f;

	/** One stretch of flight past one piece, in that piece's space. */
	struct FFlightPastPiece
	{
		const FFieldTrenchPieceRuntime& Piece;
		const FFieldTrenchBankShape& Shape;
		FTransform PieceTransform;
		FVector Start;
		FVector End;

		bool GetIsInEarth(const float Alpha) const
		{
			const FVector WorldPoint = FMath::Lerp(Start, End, Alpha);
			const FVector LocalPoint = PieceTransform.InverseTransformPosition(WorldPoint);
			if (LocalPoint.Z >= Shape.GetCrestHeight())
			{
				return false;
			}
			const TOptional<float> Height = Shape.GetHeightAt(FVector2D(LocalPoint));
			if (not Height.IsSet() || LocalPoint.Z >= Height.GetValue())
			{
				return false;
			}
			return not Piece.ChannelsInBank.ContainsByPredicate([&WorldPoint](const FFieldTrenchSegment& Channel)
			{
				return Channel.GetDistanceTo(FVector2D(WorldPoint)) < CutHalfWidthCm;
			});
		}
	};

	/** @return How far along the stretch it goes from outside into the bank; unset when it does not. */
	TOptional<float> FindEntryAlpha(const FFlightPastPiece& Flight)
	{
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(FVector::Dist(Flight.Start, Flight.End) / StepCm));
		bool bWasInEarth = Flight.GetIsInEarth(0.0f);
		for (int32 Step = 1; Step <= StepCount; ++Step)
		{
			const bool bIsInEarth = Flight.GetIsInEarth(static_cast<float>(Step) / StepCount);
			if (not bIsInEarth || bWasInEarth)
			{
				bWasInEarth = bIsInEarth;
				continue;
			}
			float OutsideAlpha = static_cast<float>(Step - 1) / StepCount;
			float InsideAlpha = static_cast<float>(Step) / StepCount;
			for (int32 Refine = 0; Refine < RefineCount; ++Refine)
			{
				const float MiddleAlpha = (OutsideAlpha + InsideAlpha) * 0.5f;
				(Flight.GetIsInEarth(MiddleAlpha) ? InsideAlpha : OutsideAlpha) = MiddleAlpha;
			}
			return OutsideAlpha;
		}
		return {};
	}

	FVector GetSurfaceNormal(const FFlightPastPiece& Flight, const FVector& WorldPoint)
	{
		const FVector2D Point(Flight.PieceTransform.InverseTransformPosition(WorldPoint));
		const float Here = Flight.Shape.GetHeightAt(Point).Get(0.0f);
		const float Ahead = Flight.Shape.GetHeightAt(Point + FVector2D(NormalSampleCm, 0.0f)).Get(Here);
		const float Aside = Flight.Shape.GetHeightAt(Point + FVector2D(0.0f, NormalSampleCm)).Get(Here);
		const FVector LocalNormal(Here - Ahead, Here - Aside, NormalSampleCm);
		return Flight.PieceTransform.TransformVectorNoScale(LocalNormal).GetSafeNormal();
	}

	bool GetLetsShellThrough(const ARTSFieldTrench& Trench, const int32 ShooterPlayer)
	{
		// Old map trenches are nobody's and stop everybody's shells.
		return Trench.GetOwningPlayer() != INDEX_NONE &&
			not FRTSPlayers::AreHostile(ShooterPlayer, Trench.GetOwningPlayer());
	}

	/**
	 * @brief Looks through the pieces of one trench for an entry before InOutEnd.
	 * @param InOutEnd Moved up to the entry, so later pieces only win when they are hit earlier.
	 */
	bool TryFindEntryInTrench(ARTSFieldTrench& Trench, const FVector& Start, FVector& InOutEnd,
	                          FFieldTrenchBankHit& OutHit)
	{
		bool bIsFound = false;
		for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
		{
			const UStaticMeshComponent* const Component = Piece.Component;
			if (Piece.State == EFieldTrenchPieceState::Planned || not IsValid(Component) ||
				not FMath::LineBoxIntersection(Component->Bounds.GetBox(), Start, InOutEnd, InOutEnd - Start))
			{
				continue;
			}
			const FFieldTrenchBankShape Shape(Piece.Placement.Piece, Trench.GetKit());
			const FFlightPastPiece Flight{Piece, Shape, Component->GetComponentTransform(), Start, InOutEnd};
			const TOptional<float> EntryAlpha = FindEntryAlpha(Flight);
			if (not EntryAlpha.IsSet())
			{
				continue;
			}
			bIsFound = true;
			OutHit.Trench = &Trench;
			OutHit.Location = FMath::Lerp(Start, InOutEnd, EntryAlpha.GetValue());
			OutHit.Normal = GetSurfaceNormal(Flight, OutHit.Location);
			InOutEnd = OutHit.Location;
		}
		return bIsFound;
	}
}

FFieldTrenchBankShape::FFieldTrenchBankShape(const EFieldTrenchPiece Piece, const EFieldTrenchKit Kit)
{
	using namespace FieldTrenchEarthBankPrivate;
	const bool bIsGerman = Kit == EFieldTrenchKit::German;
	M_CrestHeightCm = bIsGerman ? GermanCrestHeightCm : SovietCrestHeightCm;
	M_CrestOuterCm = bIsGerman ? GermanCrestOuterCm : SovietCrestOuterCm;
	M_FootCm = M_CrestOuterCm + SlopeRunCm;

	const FFieldTrenchPieceDefinition& Definition = FieldTrenchLayout::GetPieceDefinition(Piece);
	if (Definition.Ports.Num() == 1)
	{
		M_CapPort = Definition.Ports[0];
		return;
	}
	FFieldTrenchPiecePlacement AtOrigin;
	AtOrigin.Piece = Piece;
	TArray<FFieldTrenchSegment> Segments;
	FieldTrenchLayout::AppendCentreline(AtOrigin, Segments);
	for (const FFieldTrenchSegment& Segment : Segments)
	{
		// Straights start at their first port, the arms of all other pieces in the middle.
		M_Arms.Add({Segment, Segment.Start.Equals(Definition.Ports[0].Location, SamePointCm)});
	}
}

TOptional<float> FFieldTrenchBankShape::GetDistanceToCentreline(const FVector2D& LocalPoint) const
{
	if (M_CapPort.IsSet())
	{
		const FVector2D FromPort = LocalPoint - M_CapPort->Location;
		const FVector2D OutOfPort(FRotator(0.0f, M_CapPort->Yaw, 0.0f).Vector());
		return FVector2D::DotProduct(FromPort, OutOfPort) <= 0.0 ? TOptional<float>(FromPort.Size()) : TOptional<float>();
	}
	TOptional<float> Nearest;
	for (const FArm& Arm : M_Arms)
	{
		const FVector2D Along = Arm.Line.End - Arm.Line.Start;
		const double PastStart = FVector2D::DotProduct(LocalPoint - Arm.Line.Start, Along);
		// The bank ends square at a port, where the next piece goes on.
		if (PastStart > Along.SizeSquared() || (Arm.bStartsAtPort && PastStart < 0.0))
		{
			continue;
		}
		const float Distance = Arm.Line.GetDistanceTo(LocalPoint);
		Nearest = Nearest.IsSet() ? FMath::Min(Nearest.GetValue(), Distance) : Distance;
	}
	return Nearest;
}

TOptional<float> FFieldTrenchBankShape::GetHeightAt(const FVector2D& LocalPoint) const
{
	using namespace FieldTrenchEarthBankPrivate;
	const TOptional<float> Distance = GetDistanceToCentreline(LocalPoint);
	if (not Distance.IsSet() || Distance.GetValue() < InnerCm || Distance.GetValue() >= M_FootCm)
	{
		return {};
	}
	const float DownSlope = FMath::Max(0.0f, Distance.GetValue() - M_CrestOuterCm) / SlopeRunCm;
	return M_CrestHeightCm * (1.0f - DownSlope);
}

bool FieldTrenchEarthBank::TryFindShellEntry(
	const UWorld& World,
	const FVector& Start,
	const FVector& End,
	const int32 ShooterPlayer,
	FFieldTrenchBankHit& OutHit)
{
	using namespace FieldTrenchEarthBankPrivate;
	FVector NearestEnd = End;
	bool bIsFound = false;
	for (TActorIterator<ARTSFieldTrench> Trench(&World); Trench; ++Trench)
	{
		if (not GetLetsShellThrough(**Trench, ShooterPlayer))
		{
			bIsFound |= TryFindEntryInTrench(**Trench, Start, NearestEnd, OutHit);
		}
	}
	return bIsFound;
}
