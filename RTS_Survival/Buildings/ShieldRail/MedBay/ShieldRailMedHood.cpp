// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedHood.h"

namespace ShieldRailMedHoodPrivate
{
	using namespace ShieldRailMedHood;

	// From the hinge line to the middle of the bow, and from the middle to a hinge.
	constexpr double Radius = 342.0;
	constexpr double HalfWidth = 380.0;
	// The outline is a little fuller than an ellipse.
	constexpr double RadiusPower = 0.8;
	constexpr double WidthPower = 0.95;
	constexpr double RibOutwards = 12.0;
	constexpr double BowOutwards = 14.0;
	constexpr double BowThickness = 12.0;
	// The cloth of a pleat, compared with the arc it spans when the hood is closed.
	constexpr double ClothFactor = 1.02;
	constexpr double DepthFactor = 0.8;
	constexpr double DeepestPleat = 46.0;
	constexpr int32 StepsAcross = 6;
	constexpr int32 StepsAlong = 36;
	constexpr double TextureCentimetres = 260.0;
	// The inside lies a little deeper, so that the two sides never fight.
	constexpr double ClothThickness = 1.0;

	double Clamp01Cos(const double Degrees)
	{
		return FMath::Max(0.0, FMath::Cos(FMath::DegreesToRadians(Degrees)));
	}

	FVector GetPleatPoint(const double From, const double To, const double Across, const double Side)
	{
		const double Hang = GetPleatDepth(To - From) * FMath::Sin(UE_DOUBLE_PI * Across) * FMath::Sqrt(Clamp01Cos(Side));
		return GetPoint(FMath::Lerp(From, To, Across), Side, RibOutwards - Hang);
	}

	/** How far the canvas hangs in at an angle, for the test whether it goes through somebody. */
	double GetOutwards(const double Angle, const double BowAngle, const double Side)
	{
		const double Width = (BowAngle - FirstAngle) / PleatCount;
		const double Across = FMath::Frac(FMath::Max(0.0, Angle - FirstAngle) / Width);
		return RibOutwards - GetPleatDepth(Width) * FMath::Sin(UE_DOUBLE_PI * Across) * FMath::Sqrt(Clamp01Cos(Side));
	}

	struct FShellPlace
	{
		double Angle = 0.0;
		// From the hinge line.
		double Distance = 0.0;
		double Side = 0.0;
		// Beyond a hinge there is no canvas.
		bool bIsBetweenHinges = false;
	};

	FShellPlace GetShellPlace(const FVector& Point)
	{
		FShellPlace Place;
		const double Forward = Point.X - Hinge.X;
		const double Up = Point.Z - Hinge.Z;
		Place.Distance = FMath::Sqrt(FMath::Square(Forward) + FMath::Square(Up));
		Place.Angle = FMath::RadiansToDegrees(FMath::Atan2(Up, -Forward));
		// Below the hinges in front counts on past 180.
		if (Place.Angle < 0.0 && Forward > 0.0)
		{
			Place.Angle += 360.0;
		}
		const double Sine = FMath::Abs(Point.Y) / (HalfWidth + RibOutwards);
		Place.bIsBetweenHinges = Sine < 1.0;
		const double Side = FMath::Asin(FMath::Pow(FMath::Min(1.0, Sine), 1.0 / WidthPower));
		Place.Side = FMath::RadiansToDegrees(Side);
		return Place;
	}

	double GetShellDistance(const double Side, const double Outwards)
	{
		return (Radius + Outwards) * FMath::Pow(Clamp01Cos(Side), RadiusPower);
	}

	/** Points all over a man, or only as far as his feet when Height is small. */
	TArray<FVector> GetBody(const FVector& Foot, const double BodyRadius, const double Height)
	{
		constexpr int32 Rings = 6;
		constexpr int32 Directions = 8;
		TArray<FVector> Points;
		for (int32 Ring = 0; Ring < Rings; ++Ring)
		{
			const FVector Middle = Foot + FVector(0.0, 0.0, Height * Ring / (Rings - 1));
			Points.Add(Middle);
			for (int32 Direction = 0; Direction < Directions; ++Direction)
			{
				const double Turn = 2.0 * UE_DOUBLE_PI * Direction / Directions;
				Points.Add(Middle + FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * BodyRadius);
			}
		}
		return Points;
	}

	/** Turns the triangle so that it is seen from the side its normals point to. */
	void AddTriangle(FShieldRailMedCanvas& Canvas, const int32 A, const int32 B, const int32 C)
	{
		const FVector Seen = FVector::CrossProduct(
			Canvas.Vertices[B] - Canvas.Vertices[C], Canvas.Vertices[A] - Canvas.Vertices[C]);
		const FVector Normal = Canvas.Normals[A] + Canvas.Normals[B] + Canvas.Normals[C];
		const bool bIsRight = Seen.Dot(Normal) >= 0.0;
		Canvas.Triangles.Append({A, bIsRight ? B : C, bIsRight ? C : B});
	}

	void AddSheet(const TArray<FVector>& Points, const int32 Pleat, FShieldRailMedCanvas& Canvas)
	{
		constexpr int32 Rows = StepsAcross + 1;
		constexpr int32 Columns = StepsAlong + 1;
		const auto At = [&Points](const int32 Row, const int32 Column)
		{
			return Points[FMath::Clamp(Row, 0, StepsAcross) * Columns + FMath::Clamp(Column, 0, StepsAlong)];
		};
		const int32 First = Canvas.Vertices.Num();
		for (int32 Face = 0; Face < 2; ++Face)
		{
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				for (int32 Column = 0; Column < Columns; ++Column)
				{
					const FVector Point = At(Row, Column);
					FVector Normal = FVector::CrossProduct(
						At(Row + 1, Column) - At(Row - 1, Column), At(Row, Column + 1) - At(Row, Column - 1)).GetSafeNormal();
					const FVector Out = Point - Hinge;
					Normal = Normal.IsNearlyZero() ? Out.GetSafeNormal() : Normal * (Normal.Dot(Out) < 0.0 ? -1.0 : 1.0);
					Canvas.Vertices.Add(Face == 0 ? Point : Point - Normal * ClothThickness);
					Canvas.Normals.Add(Face == 0 ? Normal : -Normal);
					Canvas.UVs.Add(FVector2D(Point.Y / TextureCentimetres,
					                         Pleat + static_cast<double>(Row) / StepsAcross));
				}
			}
		}
		for (int32 Row = 0; Row < StepsAcross; ++Row)
		{
			for (int32 Column = 0; Column < StepsAlong; ++Column)
			{
				const int32 A = First + Row * Columns + Column;
				constexpr int32 Inside = Rows * Columns;
				for (const int32 Corner : {A, A + Inside})
				{
					AddTriangle(Canvas, Corner, Corner + 1, Corner + Columns);
					AddTriangle(Canvas, Corner + 1, Corner + Columns + 1, Corner + Columns);
				}
			}
		}
	}
}

FVector ShieldRailMedHood::GetPoint(const double Angle, const double Side, const double Outwards)
{
	using namespace ShieldRailMedHoodPrivate;
	const double Sine = FMath::Sin(FMath::DegreesToRadians(Side));
	const double Across = FMath::Sign(Side) * FMath::Pow(FMath::Abs(Sine), WidthPower);
	const double Distance = GetShellDistance(Side, Outwards);
	const double Turn = FMath::DegreesToRadians(Angle);
	return Hinge + FVector(-Distance * FMath::Cos(Turn), (HalfWidth + Outwards) * Across, Distance * FMath::Sin(Turn));
}

double ShieldRailMedHood::GetRibAngle(const int32 Rib, const double BowAngle)
{
	return FMath::Lerp(FirstAngle, BowAngle, static_cast<double>(Rib) / PleatCount);
}

double ShieldRailMedHood::GetPleatDepth(const double Width)
{
	using namespace ShieldRailMedHoodPrivate;
	const double Cloth = ClothFactor * (ClosedAngle - FirstAngle) / PleatCount;
	const double HalfCloth = Radius * FMath::DegreesToRadians(Cloth) * 0.5;
	const double HalfWidthNow = Radius * FMath::DegreesToRadians(Width) * 0.5;
	const double Slack = FMath::Max(0.0, FMath::Square(HalfCloth) - FMath::Square(HalfWidthNow));
	return FMath::Min(DeepestPleat, FMath::Sqrt(Slack) * DepthFactor);
}

void ShieldRailMedHood::MakeCanvas(const double BowAngle, FShieldRailMedCanvas& OutCanvas)
{
	using namespace ShieldRailMedHoodPrivate;
	OutCanvas.Vertices.Reset();
	OutCanvas.Normals.Reset();
	OutCanvas.UVs.Reset();
	OutCanvas.Triangles.Reset();
	TArray<FVector> Points;
	for (int32 Pleat = 0; Pleat < PleatCount; ++Pleat)
	{
		Points.Reset();
		for (int32 Row = 0; Row <= StepsAcross; ++Row)
		{
			for (int32 Column = 0; Column <= StepsAlong; ++Column)
			{
				Points.Add(GetPleatPoint(GetRibAngle(Pleat, BowAngle), GetRibAngle(Pleat + 1, BowAngle),
				                         static_cast<double>(Row) / StepsAcross, 180.0 * Column / StepsAlong - 90.0));
			}
		}
		AddSheet(Points, Pleat, OutCanvas);
	}
}

FQuat ShieldRailMedHood::GetRibRotation(const double Angle)
{
	return FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Angle - 90.0));
}

FVector ShieldRailMedHood::GetRopeEnd(const double BowAngle, const int32 Side)
{
	constexpr double RopeSide = 52.0;
	return GetPoint(BowAngle, Side * RopeSide, ShieldRailMedHoodPrivate::BowOutwards);
}

bool ShieldRailMedHood::GetCuts(const double BowAngle, const FVector& Foot, const double Radius, const double Height)
{
	using namespace ShieldRailMedHoodPrivate;
	bool bIsInside = false;
	bool bIsOutside = false;
	for (const FVector& Point : GetBody(Foot, Radius, Height))
	{
		const FShellPlace Place = GetShellPlace(Point);
		if (not Place.bIsBetweenHinges)
		{
			continue;
		}
		const double BowGap = FMath::Abs(Place.Distance - GetShellDistance(Place.Side, BowOutwards));
		const double AlongBow = FMath::Abs(FMath::DegreesToRadians(Place.Angle - BowAngle)) * Place.Distance;
		if (BowGap < BowThickness && AlongBow < BowThickness)
		{
			return true;
		}
		if (Place.Angle < FirstAngle || Place.Angle > BowAngle)
		{
			continue;
		}
		const bool bIsUnder = Place.Distance < GetShellDistance(Place.Side, GetOutwards(Place.Angle, BowAngle, Place.Side));
		bIsInside |= bIsUnder;
		bIsOutside |= not bIsUnder;
	}
	return bIsInside && bIsOutside;
}

bool ShieldRailMedHood::GetIsClear(const FVector& Foot, const double Radius, const double Height)
{
	constexpr double Step = 2.0;
	for (double Angle = OpenAngle; Angle < ClosedAngle; Angle += Step)
	{
		if (GetCuts(Angle, Foot, Radius, Height))
		{
			return false;
		}
	}
	return not GetCuts(ClosedAngle, Foot, Radius, Height);
}

bool ShieldRailMedHood::GetShellCuts(const FVector& Foot, const double Radius, const double Height)
{
	using namespace ShieldRailMedHoodPrivate;
	bool bIsInside = false;
	bool bIsOutside = false;
	for (const FVector& Point : GetBody(Foot, Radius, Height))
	{
		const FShellPlace Place = GetShellPlace(Point);
		if (Point.X > Hinge.X || not Place.bIsBetweenHinges)
		{
			continue;
		}
		// Under the hinges the canvas goes straight down.
		const double Distance = Point.Z < Hinge.Z ? Hinge.X - Point.X : Place.Distance;
		const bool bIsUnder = Distance < GetShellDistance(Place.Side, 0.0);
		bIsInside |= bIsUnder;
		bIsOutside |= not bIsUnder;
	}
	return bIsInside && bIsOutside;
}

void FShieldRailMedHoodDrive::Advance(const double Seconds, const bool bClose, const bool bIsUrgent)
{
	using namespace ShieldRailMedHood;
	constexpr double CalmSpeed = 26.0;
	constexpr double UrgentSpeed = 170.0;
	constexpr double Pickup = 30.0;
	// The last bit goes slowly.
	constexpr double LandingDegrees = 14.0;
	constexpr double LandingShare = 0.25;
	const bool bIsSpringing = bIsUrgent && not bClose;
	const double Target = bClose ? ClosedAngle : OpenAngle;
	const double Left = FMath::Abs(Target - M_Angle);
	const double Landing = FMath::Clamp(Left / LandingDegrees, LandingShare, 1.0);
	const double Wanted = (bIsSpringing ? UrgentSpeed : CalmSpeed) * Landing * (bClose ? 1.0 : -1.0);
	M_Speed = bIsSpringing ? Wanted : FMath::FInterpConstantTo(M_Speed, Wanted, Seconds, Pickup);
	M_Angle = FMath::Clamp(M_Angle + M_Speed * Seconds, OpenAngle, ClosedAngle);
	if (FMath::IsNearlyEqual(M_Angle, Target))
	{
		M_Angle = Target;
		M_Speed = 0.0;
	}
}
