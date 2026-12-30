// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlateMesh.h"

#include "ShieldRailCurve.h"
#include "ShieldRailExit.h"
#include "ShieldRailNetwork.h"

namespace ShieldRailPlateMeshPrivate
{
	constexpr int32 StraightSideCount = 4;
	constexpr int32 SideCount = 8;
	constexpr double SamePlace = 1.0;
	// As deep as the sill where track comes in.
	constexpr double SkirtDepth = 110.0;
	// The kerb's stripes run down its outside this far under the top, to about the ground.
	constexpr double StripeDepth = 12.0;
	// The sizes of the textures, see _AssetSource/ShieldRail/paint_plates.py.
	constexpr double TopTextureSize = 2400.0;
	constexpr double CastFieldSize = 300.0;
	constexpr double KerbTextureSize = 1000.0;
	constexpr int32 KerbStripCount = 16;
	constexpr double SideTextureSize = 200.0;

	/** One side of a platform or one cut corner, in the platform's own axes. Along it goes from +X to +Y round the platform. */
	struct FSide
	{
		FVector2D Outwards = FVector2D::ZeroVector;
		FVector2D Direction = FVector2D::ZeroVector;
		FVector2D Middle = FVector2D::ZeroVector;
		// From the middle; shorter at a corner that is cut.
		FVector2D Range = FVector2D::ZeroVector;

		double GetAlong(const FVector2D& Point) const { return FVector2D::DotProduct(Point - Middle, Direction); }
		double GetOutside(const FVector2D& Point) const { return FVector2D::DotProduct(Point - Middle, Outwards); }

		FVector GetPoint(const double Along, const double Inwards, const double Height) const
		{
			return FVector(Middle + Direction * Along - Outwards * Inwards, Height);
		}
	};

	/** The straight side before a corner has the corner's number, and the one after it follows. */
	int32 GetNextStraight(const int32 Index) { return (Index + 1) % StraightSideCount; }
	int32 GetLastStraight(const int32 Index) { return (Index + StraightSideCount - 1) % StraightSideCount; }

	FSide MakeStraightSide(const FShieldRailRegion& Region, const int32 SideIndex)
	{
		const int32 Axis = SideIndex % 2;
		FSide Side;
		Side.Outwards[Axis] = SideIndex < 2 ? 1.0 : -1.0;
		Side.Direction = FVector2D(-Side.Outwards.Y, Side.Outwards.X);
		Side.Middle = Side.Outwards * Region.HalfExtent[Axis];
		Side.Range = FVector2D(-1.0, 1.0) * Region.HalfExtent[1 - Axis];
		return Side;
	}

	using FCornerFlags = TStaticArray<bool, StraightSideCount>;

	/** @return The side as it is with these corners cut; without any length for a corner that is not. */
	FSide MakeSide(const FShieldRailRegion& Region, const FCornerFlags& bIsCornerCut, const int32 SideIndex)
	{
		using ShieldRailPlateMesh::CornerCut;
		if (SideIndex < StraightSideCount)
		{
			FSide Side = MakeStraightSide(Region, SideIndex);
			Side.Range.X += bIsCornerCut[GetLastStraight(SideIndex)] ? CornerCut : 0.0;
			Side.Range.Y -= bIsCornerCut[SideIndex] ? CornerCut : 0.0;
			return Side;
		}
		const int32 CornerIndex = SideIndex - StraightSideCount;
		const FVector2D Signs =
			MakeStraightSide(Region, CornerIndex).Outwards + MakeStraightSide(Region, GetNextStraight(CornerIndex)).Outwards;
		FSide Side;
		Side.Outwards = Signs * UE_DOUBLE_INV_SQRT_2;
		Side.Direction = FVector2D(-Side.Outwards.Y, Side.Outwards.X);
		Side.Middle = Signs * Region.HalfExtent;
		if (bIsCornerCut[CornerIndex])
		{
			Side.Middle -= Signs * CornerCut * 0.5;
			Side.Range = FVector2D(-1.0, 1.0) * CornerCut * UE_DOUBLE_INV_SQRT_2;
		}
		return Side;
	}

	FVector2D GetLocal(const FShieldRailRegion& Region, const FVector2D& Point)
	{
		return (Point - Region.Centre).GetRotated(-Region.YawDegrees);
	}

	void AddGapBesidePlate(
		const FShieldRailRegion& Region, const FShieldRailRegion& Other, const FSide& Side, TArray<FVector2D>& InOutGaps)
	{
		double Nearest = TNumericLimits<double>::Max();
		FVector2D Along(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
		for (const FVector2D& Corner : Other.GetOutline().Corners)
		{
			const FVector2D Local = GetLocal(Region, Corner);
			Nearest = FMath::Min(Nearest, Side.GetOutside(Local));
			Along.X = FMath::Min(Along.X, Side.GetAlong(Local));
			Along.Y = FMath::Max(Along.Y, Side.GetAlong(Local));
		}
		constexpr double LargestTurn = 0.5;
		const double Turn = FMath::Abs(FMath::Fmod(Other.YawDegrees - Region.YawDegrees, 90.0));
		if (FMath::Min(Turn, 90.0 - Turn) <= LargestTurn && FMath::IsNearlyZero(Nearest, SamePlace))
		{
			InOutGaps.Add(Along);
		}
	}

	/** Adds a gap for every place where track crosses the platform's edge, to the side where it does. */
	void AddGapsForTrack(
		const FShieldRailRegion& Region, const FShieldRailNetwork& Network,
		TArray<FVector2D> (&InOutGaps)[StraightSideCount])
	{
		constexpr double Step = 100.0;
		constexpr double ShallowestSine = 0.5;
		const double Reach = Region.HalfExtent.Size() + Step;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
			const bool bIsExit = Track != nullptr && (
				Track->Source == EShieldRailTrackSource::Exit || Track->Source == EShieldRailTrackSource::Spur ||
				Track->Source == EShieldRailTrackSource::Supply);
			const double HalfWidth = bIsExit ? ShieldRailExit::KerbGapHalfWidth : ShieldRailPlateMesh::EntryHalfWidth;
			const double Length = Stretch.Curve.GetLength();
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / Step));
			FVector2D Last = GetLocal(Region, Stretch.Curve.GetPoint(0.0));
			for (int32 StepIndex = 1; StepIndex <= StepCount; ++StepIndex)
			{
				const FVector2D From = Last;
				const FVector2D To = GetLocal(Region, Stretch.Curve.GetPoint(Length * StepIndex / StepCount));
				Last = To;
				if (To.SizeSquared() > FMath::Square(Reach))
				{
					continue;
				}
				for (int32 SideIndex = 0; SideIndex < StraightSideCount; ++SideIndex)
				{
					const FSide Side = MakeStraightSide(Region, SideIndex);
					const double FromOutside = Side.GetOutside(From);
					const double ToOutside = Side.GetOutside(To);
					if ((FromOutside > 0.0) == (ToOutside > 0.0))
					{
						continue;
					}
					const double Along = Side.GetAlong(FMath::Lerp(From, To, FromOutside / (FromOutside - ToOutside)));
					if (FMath::Abs(Along) > Side.Range.Y)
					{
						continue;
					}
					const double Sine =
						FMath::Abs(ToOutside - FromOutside) / FMath::Max(FVector2D::Distance(From, To), SamePlace);
					const double HalfGap = HalfWidth / FMath::Max(Sine, ShallowestSine);
					InOutGaps[SideIndex].Add(FVector2D(Along - HalfGap, Along + HalfGap));
				}
			}
		}
	}

	/** @return Whether there is room for a cut corner: no plate and no track within its length, on either side. */
	bool GetCanCutCorner(
		const FShieldRailRegion& Region, const TArray<FVector2D> (&Gaps)[StraightSideCount], const int32 CornerIndex)
	{
		using ShieldRailPlateMesh::CornerCut;
		if (Region.HalfExtent.GetMin() < CornerCut * 2.0)
		{
			return false;
		}
		const auto GetIsFree = [&Region, &Gaps](const int32 SideIndex, const bool bAtEnd)
		{
			const double Half = MakeStraightSide(Region, SideIndex).Range.Y;
			const FVector2D Corner = bAtEnd ? FVector2D(Half - CornerCut, Half) : FVector2D(-Half, CornerCut - Half);
			return not Gaps[SideIndex].ContainsByPredicate([&Corner](const FVector2D& Gap)
			{
				return Gap.X < Corner.Y - SamePlace && Gap.Y > Corner.X + SamePlace;
			});
		};
		return GetIsFree(CornerIndex, true) && GetIsFree(GetNextStraight(CornerIndex), false);
	}

	/** Gives a surface four corners; seen from the normal they go round clockwise, as the engine wants them. */
	void AddQuad(
		const TStaticArray<FVector, 4>& Corners, const TStaticArray<FVector2D, 4>& UVs, const FVector& Normal,
		const FVector& Tangent, FShieldRailPlateSection& InOutSection)
	{
		const int32 First = InOutSection.Vertices.Num();
		for (int32 CornerIndex = 0; CornerIndex < Corners.Num(); ++CornerIndex)
		{
			InOutSection.Vertices.Add(Corners[CornerIndex]);
			InOutSection.UVs.Add(UVs[CornerIndex]);
			InOutSection.Normals.Add(Normal);
			InOutSection.Tangents.Add(Tangent);
		}
		// A triangle faces away from the cross product of its edges.
		const FVector Cross = FVector::CrossProduct(Corners[1] - Corners[0], Corners[2] - Corners[0]);
		const bool bIsFacing = FVector::DotProduct(Cross, Normal) < 0.0;
		InOutSection.Triangles.Append(bIsFacing
			? TArray<int32>{First, First + 1, First + 2, First, First + 2, First + 3}
			: TArray<int32>{First, First + 2, First + 1, First, First + 3, First + 2});
	}

	/** A line along a side: a distance inwards, a height, and from where to where. */
	struct FLine
	{
		double Inwards = 0.0;
		double Height = 0.0;
		FVector2D Range = FVector2D::ZeroVector;
		// Across the texture.
		double V = 0.0;
	};

	/** Adds the surface between two lines. Its texture runs so that U, V and the normal keep the handedness of normal maps. */
	void AddStrip(
		const FSide& Side, const FLine& From, const FLine& To, const FVector& Normal, const double TextureSize,
		FShieldRailPlateSection& InOutSection)
	{
		AddQuad(
			{
				Side.GetPoint(From.Range.X, From.Inwards, From.Height), Side.GetPoint(From.Range.Y, From.Inwards, From.Height),
				Side.GetPoint(To.Range.Y, To.Inwards, To.Height), Side.GetPoint(To.Range.X, To.Inwards, To.Height)
			},
			{
				FVector2D(From.Range.X, From.V) / TextureSize, FVector2D(From.Range.Y, From.V) / TextureSize,
				FVector2D(To.Range.Y, To.V) / TextureSize, FVector2D(To.Range.X, To.V) / TextureSize
			},
			Normal, FVector(Side.Direction, 0.0), InOutSection);
	}

	/**
	 * @return How much shorter the inside of a kerb is at one end, where it runs on into the kerb of the next side; none
	 * when it ends there by itself.
	 */
	TOptional<double> GetMitre(
		const FShieldRailRegion& Region, const FShieldRailPlateShape& Shape, const FShieldRailPlateKerb& Kerb,
		const bool bAtEnd)
	{
		const bool bIsStraight = Kerb.Side < StraightSideCount;
		const FSide Side = MakeSide(Region, Shape.bIsCornerCut, Kerb.Side);
		if (not FMath::IsNearlyEqual(bAtEnd ? Kerb.Range.Y : Kerb.Range.X, bAtEnd ? Side.Range.Y : Side.Range.X, SamePlace))
		{
			return {};
		}
		const int32 CornerIndex = not bIsStraight
			? Kerb.Side - StraightSideCount
			: bAtEnd ? Kerb.Side : GetLastStraight(Kerb.Side);
		const bool bIsCut = Shape.bIsCornerCut[CornerIndex];
		const int32 NextIndex = bIsStraight && bIsCut
			? CornerIndex + StraightSideCount
			: bAtEnd ? GetNextStraight(CornerIndex) : CornerIndex;
		const FVector2D NextRange = MakeSide(Region, Shape.bIsCornerCut, NextIndex).Range;
		const bool bRunsOn = Shape.Kerbs.ContainsByPredicate([NextIndex, NextRange, bAtEnd](const FShieldRailPlateKerb& Next)
		{
			return Next.Side == NextIndex && (bAtEnd
				? FMath::IsNearlyEqual(Next.Range.X, NextRange.X, SamePlace)
				: FMath::IsNearlyEqual(Next.Range.Y, NextRange.Y, SamePlace));
		});
		if (not bRunsOn)
		{
			return {};
		}
		const double Turn = bIsCut ? UE_DOUBLE_PI * 0.25 : UE_DOUBLE_HALF_PI;
		return ShieldRailPlateMesh::KerbWidth * FMath::Tan(Turn * 0.5);
	}

	void AddKerbEnd(const FSide& Side, const double Along, const bool bAtEnd, FShieldRailPlateSection& InOutSection)
	{
		using namespace ShieldRailPlateMesh;
		AddQuad(
			{
				Side.GetPoint(Along, 0.0, 0.0), Side.GetPoint(Along, KerbWidth, 0.0),
				Side.GetPoint(Along, KerbWidth, KerbHeight), Side.GetPoint(Along, 0.0, KerbHeight)
			},
			{
				FVector2D::ZeroVector, FVector2D(KerbWidth / SideTextureSize, 0.0),
				FVector2D(KerbWidth, KerbHeight) / SideTextureSize, FVector2D(0.0, KerbHeight / SideTextureSize)
			},
			FVector(Side.Direction * (bAtEnd ? 1.0 : -1.0), 0.0), FVector(-Side.Outwards, 0.0), InOutSection);
	}

	void AddKerb(
		const FShieldRailRegion& Region, const FShieldRailPlateShape& Shape, const int32 KerbIndex,
		FShieldRailPlateSection& InOutKerb, FShieldRailPlateSection& InOutEnds)
	{
		using namespace ShieldRailPlateMesh;
		const FShieldRailPlateKerb& Kerb = Shape.Kerbs[KerbIndex];
		const FSide Side = MakeSide(Region, Shape.bIsCornerCut, Kerb.Side);
		const TOptional<double> StartMitre = GetMitre(Region, Shape, Kerb, false);
		const TOptional<double> EndMitre = GetMitre(Region, Shape, Kerb, true);
		const FVector2D InnerRange = Kerb.Range + FVector2D(StartMitre.Get(0.0), -EndMitre.Get(0.0));
		// Every kerb takes a strip with other wear.
		const int32 StripIndex = (Region.Id * 5 + KerbIndex * 3) % KerbStripCount;
		const double StripV = KerbTextureSize / KerbStripCount * StripIndex;
		const double OuterV = StripV + StripeDepth + KerbHeight;
		const double InnerV = OuterV + KerbWidth;
		const FLine Bottom{0.0, -StripeDepth, Kerb.Range, StripV};
		const FLine OuterEdge{0.0, KerbHeight, Kerb.Range, OuterV};
		const FLine InnerEdge{KerbWidth, KerbHeight, InnerRange, InnerV};
		const FLine Foot{KerbWidth, 0.0, InnerRange, InnerV + KerbHeight};
		AddStrip(Side, Bottom, OuterEdge, FVector(Side.Outwards, 0.0), KerbTextureSize, InOutKerb);
		AddStrip(Side, OuterEdge, InnerEdge, FVector::UpVector, KerbTextureSize, InOutKerb);
		AddStrip(Side, InnerEdge, Foot, FVector(-Side.Outwards, 0.0), KerbTextureSize, InOutKerb);
		if (not StartMitre.IsSet())
		{
			AddKerbEnd(Side, Kerb.Range.X, false, InOutEnds);
		}
		if (not EndMitre.IsSet())
		{
			AddKerbEnd(Side, Kerb.Range.Y, true, InOutEnds);
		}
	}

	/** Adds the plain concrete below: under the stripes, and up to the top where there is no kerb. */
	void AddSkirt(
		const FShieldRailRegion& Region, const FShieldRailPlateShape& Shape, FShieldRailPlateSection& InOutSection)
	{
		for (int32 SideIndex = 0; SideIndex < SideCount; ++SideIndex)
		{
			const FSide Side = MakeSide(Region, Shape.bIsCornerCut, SideIndex);
			const auto AddPart = [&Side, &InOutSection](const double From, const double To, const double Top)
			{
				if (To - From > KINDA_SMALL_NUMBER)
				{
					const FVector2D Range(From, To);
					AddStrip(Side, FLine{0.0, -SkirtDepth, Range, -SkirtDepth}, FLine{0.0, Top, Range, Top},
					         FVector(Side.Outwards, 0.0), SideTextureSize, InOutSection);
				}
			};
			double Covered = Side.Range.X;
			for (const FShieldRailPlateKerb& Kerb : Shape.Kerbs)
			{
				if (Kerb.Side == SideIndex)
				{
					AddPart(Covered, Kerb.Range.X, 0.0);
					AddPart(Kerb.Range.X, Kerb.Range.Y, -StripeDepth);
					Covered = Kerb.Range.Y;
				}
			}
			AddPart(Covered, Side.Range.Y, 0.0);
		}
	}

	void AddTop(
		const FShieldRailRegion& Region, const FShieldRailPlateShape& Shape, FShieldRailPlateSection& InOutSection)
	{
		// Every platform starts at another cast field, so that they do not all look the same.
		const FVector2D Shift = FVector2D(Region.Id * 3 % 8, Region.Id * 5 % 8) * CastFieldSize;
		// The first point is the middle, and the others go round it.
		TArray<FVector2D> Points = {FVector2D::ZeroVector};
		for (int32 SideIndex = 0; SideIndex < StraightSideCount; ++SideIndex)
		{
			const FSide Side = MakeSide(Region, Shape.bIsCornerCut, SideIndex);
			Points.Add(Side.Middle + Side.Direction * Side.Range.X);
			Points.Add(Side.Middle + Side.Direction * Side.Range.Y);
		}
		for (int32 PointIndex = 0; PointIndex < Points.Num(); ++PointIndex)
		{
			InOutSection.Vertices.Add(FVector(Points[PointIndex], 0.0));
			InOutSection.UVs.Add((Points[PointIndex] + Shift) / TopTextureSize);
			InOutSection.Normals.Add(FVector::UpVector);
			InOutSection.Tangents.Add(FVector::ForwardVector);
			const int32 NextIndex = PointIndex + 1 < Points.Num() ? PointIndex + 1 : 1;
			// A corner that is not cut has the same point twice.
			if (PointIndex > 0 && FVector2D::Distance(Points[PointIndex], Points[NextIndex]) > SamePlace)
			{
				InOutSection.Triangles.Append({0, NextIndex, PointIndex});
			}
		}
	}
}

FShieldRailPlateShape ShieldRailPlateMesh::MakeShape(
	const FShieldRailRegion& Region, const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Network)
{
	using namespace ShieldRailPlateMeshPrivate;
	TArray<FVector2D> Gaps[StraightSideCount];
	AddGapsForTrack(Region, Network, Gaps);
	for (int32 SideIndex = 0; SideIndex < StraightSideCount; ++SideIndex)
	{
		for (const FShieldRailRegion& Other : Regions)
		{
			if (Other.Id != Region.Id)
			{
				AddGapBesidePlate(Region, Other, MakeStraightSide(Region, SideIndex), Gaps[SideIndex]);
			}
		}
		Gaps[SideIndex].Sort([](const FVector2D& First, const FVector2D& Second) { return First.X < Second.X; });
	}
	FShieldRailPlateShape Shape;
	for (int32 CornerIndex = 0; CornerIndex < StraightSideCount; ++CornerIndex)
	{
		Shape.bIsCornerCut[CornerIndex] = GetCanCutCorner(Region, Gaps, CornerIndex);
	}
	for (int32 SideIndex = 0; SideIndex < SideCount; ++SideIndex)
	{
		const FSide Side = MakeSide(Region, Shape.bIsCornerCut, SideIndex);
		TArray<FVector2D> SideGaps = SideIndex < StraightSideCount ? Gaps[SideIndex] : TArray<FVector2D>();
		// Closes the row, so that the kerb after the last gap is added as well.
		SideGaps.Add(FVector2D(Side.Range.Y, Side.Range.Y));
		double Start = Side.Range.X;
		for (const FVector2D& Gap : SideGaps)
		{
			const double End = FMath::Min(Gap.X, Side.Range.Y);
			// A shorter piece is no more than a loose block in the corner.
			if (End - Start > KerbWidth * 2.0)
			{
				Shape.Kerbs.Add(FShieldRailPlateKerb{SideIndex, FVector2D(Start, End)});
			}
			Start = FMath::Max(Start, Gap.Y);
		}
	}
	return Shape;
}

TStaticArray<FShieldRailPlateSection, static_cast<int32>(EShieldRailPlateSurface::Count)> ShieldRailPlateMesh::MakeMesh(
	const FShieldRailRegion& Region, const FShieldRailPlateShape& Shape)
{
	using namespace ShieldRailPlateMeshPrivate;
	TStaticArray<FShieldRailPlateSection, static_cast<int32>(EShieldRailPlateSurface::Count)> Sections;
	FShieldRailPlateSection& SideSection = Sections[static_cast<int32>(EShieldRailPlateSurface::Side)];
	AddTop(Region, Shape, Sections[static_cast<int32>(EShieldRailPlateSurface::Top)]);
	AddSkirt(Region, Shape, SideSection);
	for (int32 KerbIndex = 0; KerbIndex < Shape.Kerbs.Num(); ++KerbIndex)
	{
		AddKerb(Region, Shape, KerbIndex, Sections[static_cast<int32>(EShieldRailPlateSurface::Kerb)], SideSection);
	}
	return Sections;
}
