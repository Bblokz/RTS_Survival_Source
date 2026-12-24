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

	// Where a point of the flight is: a shell only goes into the bank from outside, not out of the channel, whose
	// walls it hits first.
	enum class EPlace : uint8
	{
		Outside,
		Channel,
		Earth
	};

	/** @return How far past the port's plane a point lies; negative inside the piece. */
	double GetPastPort(const FFieldTrenchPort& Port, const FVector2D& LocalPoint)
	{
		return FVector2D::DotProduct(LocalPoint - Port.Location, FVector2D(FRotator(0.0f, Port.Yaw, 0.0f).Vector()));
	}

	/** One stretch of flight past one piece, in that piece's space. */
	struct FFlightPastPiece
	{
		const FFieldTrenchPieceRuntime& Piece;
		const FFieldTrenchBankShape& Shape;
		FTransform PieceTransform;
		FVector Start;
		FVector End;

		EPlace GetPlace(const float Alpha) const
		{
			const FVector WorldPoint = FMath::Lerp(Start, End, Alpha);
			const FVector LocalPoint = PieceTransform.InverseTransformPosition(WorldPoint);
			if (LocalPoint.Z >= Shape.GetCrestHeight())
			{
				return EPlace::Outside;
			}
			const bool bIsInOtherChannel = Piece.ChannelsInBank.ContainsByPredicate(
				[&WorldPoint](const FFieldTrenchSegment& Channel)
				{
					return Channel.GetDistanceTo(FVector2D(WorldPoint)) < CutHalfWidthCm;
				});
			if (bIsInOtherChannel || Shape.GetIsInChannel(FVector2D(LocalPoint)))
			{
				return EPlace::Channel;
			}
			const TOptional<float> Height = Shape.GetHeightAt(FVector2D(LocalPoint));
			return Height.IsSet() && LocalPoint.Z < Height.GetValue() ? EPlace::Earth : EPlace::Outside;
		}
	};

	/** @return How far along the stretch it goes from outside into the bank; unset when it does not. */
	TOptional<float> FindEntryAlpha(const FFlightPastPiece& Flight)
	{
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(FVector::Dist(Flight.Start, Flight.End) / StepCm));
		EPlace PlaceBefore = Flight.GetPlace(0.0f);
		for (int32 Step = 1; Step <= StepCount; ++Step)
		{
			const EPlace Place = Flight.GetPlace(static_cast<float>(Step) / StepCount);
			if (Place != EPlace::Earth || PlaceBefore != EPlace::Outside)
			{
				PlaceBefore = Place;
				continue;
			}
			float OutsideAlpha = static_cast<float>(Step - 1) / StepCount;
			float InsideAlpha = static_cast<float>(Step) / StepCount;
			for (int32 Refine = 0; Refine < RefineCount; ++Refine)
			{
				const float MiddleAlpha = (OutsideAlpha + InsideAlpha) * 0.5f;
				(Flight.GetPlace(MiddleAlpha) == EPlace::Earth ? InsideAlpha : OutsideAlpha) = MiddleAlpha;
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

	/** @return Whether a point lies in the bank of another piece: the bank goes on there, nothing is entered. */
	bool GetIsInBankOfOtherPiece(const ARTSFieldTrench& Trench, const FFieldTrenchPieceRuntime& EnteredPiece,
	                             const FVector& WorldPoint)
	{
		return Trench.GetPieces().ContainsByPredicate([&](const FFieldTrenchPieceRuntime& Piece)
		{
			if (&Piece == &EnteredPiece || Piece.State == EFieldTrenchPieceState::Planned || not IsValid(Piece.Component))
			{
				return false;
			}
			const FFieldTrenchBankShape Shape(Piece.Placement.Piece, Trench.GetKit());
			const FFlightPastPiece Here{Piece, Shape, Piece.Component->GetComponentTransform(), WorldPoint, WorldPoint};
			return Here.GetPlace(0.0f) == EPlace::Earth;
		});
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
			if (not EntryAlpha.IsSet() ||
				GetIsInBankOfOtherPiece(Trench, Piece, FMath::Lerp(Start, InOutEnd, EntryAlpha.GetValue())))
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
		FArm& Arm = M_Arms.AddDefaulted_GetRef();
		Arm.Line = Segment;
		for (const FFieldTrenchPort& Port : Definition.Ports)
		{
			if (Segment.Start.Equals(Port.Location, SamePointCm) || Segment.End.Equals(Port.Location, SamePointCm))
			{
				Arm.Ports.Add(Port);
			}
		}
	}
}

TOptional<float> FFieldTrenchBankShape::GetDistanceToCentreline(const FVector2D& LocalPoint) const
{
	if (M_CapPort.IsSet())
	{
		return FieldTrenchEarthBankPrivate::GetPastPort(*M_CapPort, LocalPoint) <= 0.0
			       ? TOptional<float>(FVector2D::Distance(LocalPoint, M_CapPort->Location))
			       : TOptional<float>();
	}
	TOptional<float> Nearest;
	for (const FArm& Arm : M_Arms)
	{
		const bool bIsPastPort = Arm.Ports.ContainsByPredicate([&LocalPoint](const FFieldTrenchPort& Port)
		{
			return FieldTrenchEarthBankPrivate::GetPastPort(Port, LocalPoint) > 0.0;
		});
		if (bIsPastPort)
		{
			continue;
		}
		const float Distance = Arm.Line.GetDistanceTo(LocalPoint);
		Nearest = Nearest.IsSet() ? FMath::Min(Nearest.GetValue(), Distance) : Distance;
	}
	return Nearest;
}

bool FFieldTrenchBankShape::GetIsInChannel(const FVector2D& LocalPoint) const
{
	const TOptional<float> Distance = GetDistanceToCentreline(LocalPoint);
	return Distance.IsSet() && Distance.GetValue() < FieldTrenchEarthBankPrivate::InnerCm;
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
