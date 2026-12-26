// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWire.h"

#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace ShieldRailWirePrivate
{
	enum class EPartKind : uint8
	{
		Platform = 1,
		Stretch = 2
	};

	/** Single precision is a hundredth of a centimetre at a kilometre. */
	void Serialize(FArchive& Archive, double& Value)
	{
		float Short = static_cast<float>(Value);
		Archive << Short;
		if (Archive.IsLoading())
		{
			Value = Short;
			if (not FMath::IsFinite(Short))
			{
				Archive.SetError();
			}
		}
	}

	void Serialize(FArchive& Archive, FVector2D& Value)
	{
		Serialize(Archive, Value.X);
		Serialize(Archive, Value.Y);
	}

	void Serialize(FArchive& Archive, bool& bValue)
	{
		uint8 Byte = bValue ? 1 : 0;
		Archive << Byte;
		bValue = Byte != 0;
	}

	template <typename ItemType>
	void SerializeCount(FArchive& Archive, TArray<ItemType>& Items)
	{
		uint8 Count = static_cast<uint8>(FMath::Min(Items.Num(), static_cast<int32>(MAX_uint8)));
		Archive << Count;
		if (Archive.IsLoading())
		{
			Items.SetNum(Archive.IsError() ? 0 : Count);
		}
	}

	void Serialize(FArchive& Archive, FShieldRailPlatform& Platform)
	{
		FShieldRailRegion& Region = Platform.Region;
		Archive << Region.Id;
		Serialize(Archive, Region.Centre);
		Serialize(Archive, Region.YawDegrees);
		Serialize(Archive, Region.HalfExtent);
		Serialize(Archive, Region.bIsHQ);
		Serialize(Archive, Region.BuildingCentre);
		Serialize(Archive, Region.BuildingHalfExtent);
		Serialize(Archive, Platform.TopHeight);
	}

	void Serialize(FArchive& Archive, FShieldRailTrack& Track)
	{
		Archive << Track.Id;
		Serialize(Archive, Track.Length);
		Serialize(Archive, Track.Phase);
		Archive << Track.Source;
		Serialize(Archive, Track.bIsBuilt);
		SerializeCount(Archive, Track.CutSections);
		for (int32& Section : Track.CutSections)
		{
			uint16 Short = static_cast<uint16>(Section);
			Archive << Short;
			Section = Short;
		}
		SerializeCount(Archive, Track.Ranges);
		for (FShieldRailTrackRange& Range : Track.Ranges)
		{
			Archive << Range.Kind;
			Serialize(Archive, Range.StartDistance);
			Serialize(Archive, Range.EndDistance);
		}
	}

	void Serialize(FArchive& Archive, FShieldRailCurve& Curve)
	{
		SerializeCount(Archive, Curve.Segments);
		for (FShieldRailSegment& Segment : Curve.Segments)
		{
			Serialize(Archive, Segment.Start);
			Serialize(Archive, Segment.Yaw);
			Serialize(Archive, Segment.Length);
			Serialize(Archive, Segment.Curvature);
		}
		SerializeCount(Archive, Curve.Knots);
		for (FShieldRailHeightKnot& Knot : Curve.Knots)
		{
			Serialize(Archive, Knot.Distance);
			Serialize(Archive, Knot.Height);
			Serialize(Archive, Knot.Ground);
		}
	}

	void Serialize(FArchive& Archive, FShieldRailStretch& Stretch, FShieldRailTrack& Track)
	{
		Archive << Stretch.Id;
		Archive << Stretch.StartNodeId;
		Archive << Stretch.EndNodeId;
		Serialize(Archive, Stretch.TrackStart);
		Serialize(Archive, Track);
		Serialize(Archive, Stretch.Curve);
		Stretch.TrackId = Track.Id;
	}

	/** Leaves out the height knots that lie on the line between their neighbours, within a tolerance. */
	void ThinKnots(const double Tolerance, TArray<FShieldRailHeightKnot>& InOutKnots)
	{
		TArray<FShieldRailHeightKnot> Kept;
		int32 LastKept = 0;
		for (int32 Index = 0; Index < InOutKnots.Num(); ++Index)
		{
			const bool bIsEnd = Index == 0 || Index == InOutKnots.Num() - 1;
			bool bIsNeeded = bIsEnd;
			for (int32 Between = LastKept + 1; not bIsNeeded && Between <= Index; ++Between)
			{
				const FShieldRailHeightKnot& From = InOutKnots[LastKept];
				const FShieldRailHeightKnot& To = InOutKnots[Index + 1];
				const FShieldRailHeightKnot& Knot = InOutKnots[Between];
				const double Alpha = (Knot.Distance - From.Distance) / FMath::Max(To.Distance - From.Distance, 1.0);
				bIsNeeded = FMath::Abs(FMath::Lerp(From.Height, To.Height, Alpha) - Knot.Height) > Tolerance ||
					FMath::Abs(FMath::Lerp(From.Ground, To.Ground, Alpha) - Knot.Ground) > Tolerance;
			}
			if (bIsNeeded)
			{
				Kept.Add(InOutKnots[Index]);
				LastKept = Index;
			}
		}
		InOutKnots = MoveTemp(Kept);
	}

	TArray<uint8> WriteStretch(const FShieldRailStretch& Source, FShieldRailTrack Track)
	{
		constexpr double Tolerances[] = {1.0, 3.0, 8.0, 20.0, 60.0, 200.0};
		TArray<uint8> Bytes;
		for (const double Tolerance : Tolerances)
		{
			FShieldRailStretch Stretch = Source;
			ThinKnots(Tolerance, Stretch.Curve.Knots);
			Bytes.Reset();
			FMemoryWriter Writer(Bytes);
			EPartKind Kind = EPartKind::Stretch;
			Writer << Kind;
			Serialize(Writer, Stretch, Track);
			if (Bytes.Num() <= ShieldRailWire::LargestPartSize)
			{
				break;
			}
		}
		return Bytes;
	}

	void AddNode(const int32 Id, const FVector& Location, TArray<FShieldRailNode>& InOutNodes)
	{
		if (not InOutNodes.ContainsByPredicate([Id](const FShieldRailNode& Node) { return Node.Id == Id; }))
		{
			InOutNodes.Add({Id, Location});
		}
	}
}

TArray<FShieldRailWirePart> ShieldRailWire::Write(const FShieldRailBaseState& State)
{
	using namespace ShieldRailWirePrivate;
	TArray<FShieldRailWirePart> Parts;
	for (FShieldRailPlatform Platform : State.GetPlatforms())
	{
		FShieldRailWirePart& Part = Parts.AddDefaulted_GetRef();
		Part.Key = -Platform.Region.Id - 1;
		FMemoryWriter Writer(Part.Bytes);
		EPartKind Kind = EPartKind::Platform;
		Writer << Kind;
		Serialize(Writer, Platform);
	}
	for (const FShieldRailStretch& Stretch : State.GetNetwork().GetStretches())
	{
		const FShieldRailTrack* Track = State.GetNetwork().FindTrack(Stretch.TrackId);
		// Planned track is for its owner alone.
		if (Track == nullptr || not Track->bIsBuilt)
		{
			continue;
		}
		FShieldRailWirePart& Part = Parts.AddDefaulted_GetRef();
		Part.Key = Stretch.Id;
		Part.Bytes = WriteStretch(Stretch, *Track);
	}
	return Parts;
}

void ShieldRailWire::Read(
	const TArray<TArray<uint8>>& Parts, TArray<FShieldRailPlatform>& OutPlatforms, FShieldRailNetwork& OutNetwork)
{
	using namespace ShieldRailWirePrivate;
	TArray<FShieldRailNode> Nodes;
	TArray<FShieldRailStretch> Stretches;
	TArray<FShieldRailTrack> Tracks;
	for (const TArray<uint8>& Bytes : Parts)
	{
		FMemoryReader Reader(Bytes);
		EPartKind Kind = EPartKind::Platform;
		Reader << Kind;
		if (Kind == EPartKind::Platform)
		{
			FShieldRailPlatform Platform;
			Serialize(Reader, Platform);
			if (not Reader.IsError())
			{
				OutPlatforms.Add(Platform);
			}
			continue;
		}
		FShieldRailStretch Stretch;
		FShieldRailTrack Track;
		Serialize(Reader, Stretch, Track);
		if (Reader.IsError() || Stretch.Curve.Segments.IsEmpty() || Track.Length <= 0.0)
		{
			continue;
		}
		AddNode(Stretch.StartNodeId, Stretch.Curve.GetLocation(0.0), Nodes);
		AddNode(Stretch.EndNodeId, Stretch.Curve.GetLocation(Stretch.Curve.GetLength()), Nodes);
		// The parts of one track arrive one after the other; any of them tells what the track is.
		Tracks.RemoveAll([&Track](const FShieldRailTrack& Known) { return Known.Id == Track.Id; });
		Tracks.Add(Track);
		Stretches.Add(MoveTemp(Stretch));
	}
	OutPlatforms.Sort([](const FShieldRailPlatform& Left, const FShieldRailPlatform& Right)
	{
		return Left.Region.Id < Right.Region.Id;
	});
	OutNetwork.Restore(MoveTemp(Nodes), MoveTemp(Stretches), MoveTemp(Tracks));
}
