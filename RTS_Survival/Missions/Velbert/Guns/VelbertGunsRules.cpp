// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGunsRules.h"

FVelbertShellThrow VelbertGunsRules::SolveThrow(const FVector& From, const FVector& To, const double Seconds, const double ApexCm)
{
	// Half of the time up, half of it down: the arc is g * T^2 / 8 high.
	constexpr double ApexFactor = 8.0;
	constexpr double ShortestSeconds = 0.1;
	const double Time = FMath::Max(Seconds, ShortestSeconds);
	FVelbertShellThrow Throw;
	Throw.Gravity = ApexFactor * ApexCm / FMath::Square(Time);
	Throw.Velocity = (To - From) / Time + FVector::UpVector * (0.5 * Throw.Gravity * Time);
	return Throw;
}

FVector VelbertGunsRules::GetPlaceOfShell(const FVector& From, const FVelbertShellThrow& Throw, const double Seconds)
{
	return From + Throw.Velocity * Seconds - FVector::UpVector * (0.5 * Throw.Gravity * FMath::Square(Seconds));
}

FVector2D VelbertGunsRules::GetScatter(const double AngleRoll, const double DistanceRoll, const double SpreadCm)
{
	const double Angle = UE_DOUBLE_TWO_PI * AngleRoll;
	const double Distance = SpreadCm * FMath::Sqrt(FMath::Clamp(DistanceRoll, 0.0, 1.0));
	return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
}

int32 VelbertGunsRules::GetGunOfShell(const int32 Shell, const int32 GunCount)
{
	return GunCount > 0 && Shell >= 0 ? Shell % GunCount : INDEX_NONE;
}

FVector VelbertGunsRules::GetRowOffset(const int32 Index, const int32 Count, const double GapCm, const double Yaw)
{
	const FVector Right = FRotationMatrix(FRotator(0.0, Yaw, 0.0)).GetUnitAxis(EAxis::Y);
	return Right * GapCm * (Index - 0.5 * (Count - 1));
}

double VelbertGunsRules::GetYawTo(const FVector& From, const FVector& To)
{
	return FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X));
}

int32 VelbertGunsRules::PassPoints(const FVector& Place, const TArray<FVector>& Way, const int32 NextPoint, const double RadiusCm,
                                   const TArray<int32>& Mouths, const double MouthRadiusCm)
{
	int32 Next = NextPoint;
	while (Next < Way.Num() - 1 && FVector::Dist2D(Place, Way[Next]) <= (Mouths.Contains(Next) ? MouthRadiusCm : RadiusCm))
	{
		++Next;
	}
	return Next;
}

double VelbertGunsRules::GetOffLane(const FVector& Place, const FVector& Pad, const double LaneCm)
{
	// The clear circle of the pad, where a vehicle may turn.
	constexpr double PadRadiusCm = 500.0;
	// Farther aside it only passes by.
	constexpr double LaneAreaCm = 500.0;
	const double North = Place.X - Pad.X;
	const double Aside = FMath::Abs(Place.Y - Pad.Y);
	const bool bIsInLane = North > PadRadiusCm && North < LaneCm - LaneAreaCm * 0.5 && Aside < LaneAreaCm;
	return bIsInLane ? Aside : -1.0;
}

double VelbertGunsRules::GetStoppedRadius(const double ArriveRadiusCm, const double LaneCm, const bool bHasLane)
{
	// A vehicle that stopped by itself this many arrive radii from its post has found the place taken.
	constexpr double StoppedFactor = 2.0;
	constexpr double LanePart = 0.5;
	const double Free = ArriveRadiusCm * StoppedFactor;
	return bHasLane ? FMath::Min(Free, LaneCm * LanePart) : Free;
}

double VelbertGunsRules::GetRemaining(const FVector& Place, const TArray<FVector>& Way, const int32 NextPoint)
{
	double Remaining = 0.0;
	FVector From = Place;
	for (int32 Point = FMath::Max(0, NextPoint); Point < Way.Num(); ++Point)
	{
		Remaining += FVector::Dist2D(From, Way[Point]);
		From = Way[Point];
	}
	return Remaining;
}

FVector VelbertGunsRules::GetPlaceOnWay(const TArray<FVector>& Way, const double Share, int32& OutNextPoint)
{
	OutNextPoint = 0;
	if (Way.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	double Left = FMath::Clamp(Share, 0.0, 1.0) * GetRemaining(Way[0], Way, 0);
	for (int32 Point = 1; Point < Way.Num(); ++Point)
	{
		const double Length = FVector::Dist2D(Way[Point - 1], Way[Point]);
		OutNextPoint = Point;
		if (Left < Length)
		{
			return FMath::Lerp(Way[Point - 1], Way[Point], Left / Length);
		}
		Left -= Length;
	}
	return Way.Last();
}

FVector2D VelbertGunsRules::GetPointAlong(const TArray<FVector2D>& Line, const double AlongCm)
{
	if (Line.Num() < 2)
	{
		return Line.IsEmpty() ? FVector2D::ZeroVector : Line[0];
	}
	double Left = AlongCm;
	for (int32 Point = 1; Point < Line.Num(); ++Point)
	{
		const double Length = FVector2D::Distance(Line[Point - 1], Line[Point]);
		const bool bIsLast = Point == Line.Num() - 1;
		if (Left <= Length || bIsLast)
		{
			return Line[Point - 1] + (Line[Point] - Line[Point - 1]).GetSafeNormal() * Left;
		}
		Left -= Length;
	}
	return Line.Last();
}

FVelbertPlanePose VelbertGunsRules::GetPlanePose(const TArray<FVector2D>& Line, const double AlongCm, const double BendCm,
                                                 const double MostRoll)
{
	// A bend this sharp gets the full lean.
	constexpr double FullLeanDegrees = 45.0;
	const FVector2D Before = GetPointAlong(Line, AlongCm - BendCm);
	const FVector2D Now = GetPointAlong(Line, AlongCm);
	const FVector2D After = GetPointAlong(Line, AlongCm + BendCm);
	const FVector2D In = Now - Before;
	const FVector2D Out = After - Now;
	const auto GetYaw = [](const FVector2D& Way) { return FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)); };

	FVelbertPlanePose Pose;
	// The middle of a curve through all three.
	Pose.Place = (Before + Now * 2.0 + After) * 0.25;
	Pose.Yaw = GetYaw(After - Before);
	const double Turn = FMath::FindDeltaAngleDegrees(GetYaw(In), GetYaw(Out));
	Pose.Roll = FMath::Clamp(Turn / FullLeanDegrees, -1.0, 1.0) * MostRoll;
	return Pose;
}

TArray<double> VelbertGunsRules::Smooth(const TArray<double>& Heights, const int32 Reach)
{
	TArray<double> Smoothed;
	Smoothed.Reserve(Heights.Num());
	for (int32 Index = 0; Index < Heights.Num(); ++Index)
	{
		const int32 First = FMath::Max(0, Index - Reach);
		const int32 Last = FMath::Min(Heights.Num() - 1, Index + Reach);
		double Sum = 0.0;
		for (int32 Near = First; Near <= Last; ++Near)
		{
			Sum += Heights[Near];
		}
		Smoothed.Add(Sum / (Last - First + 1));
	}
	return Smoothed;
}

double VelbertGunsRules::GetHeightAt(const TArray<double>& Heights, const double StepCm, const double AlongCm)
{
	if (Heights.IsEmpty() || StepCm <= 0.0)
	{
		return 0.0;
	}
	const double Entry = FMath::Clamp(AlongCm / StepCm, 0.0, static_cast<double>(Heights.Num() - 1));
	const int32 Low = FMath::FloorToInt32(Entry);
	const int32 High = FMath::Min(Low + 1, Heights.Num() - 1);
	return FMath::Lerp(Heights[Low], Heights[High], Entry - Low);
}

FVelbertSlope VelbertGunsRules::FitSlope(const FVector& Middle, const TArray<FVector>& Rim)
{
	FVelbertSlope Slope;
	const int32 Half = Rim.Num() / 2;
	const int32 Quarter = Half / 2;
	FVector Sum = FVector::ZeroVector;
	for (int32 Index = 0; Quarter > 0 && Index < Half; ++Index)
	{
		// Two lines across the circle, a quarter turn apart.
		const FVector Across = Rim[Index + Half] - Rim[Index];
		const FVector Aside = Rim[(Index + Quarter + Half) % Rim.Num()] - Rim[(Index + Quarter) % Rim.Num()];
		const FVector Normal = FVector::CrossProduct(Across, Aside).GetSafeNormal();
		Sum += Normal.Z < 0.0 ? -Normal : Normal;
	}
	Slope.Normal = Sum.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	for (const FVector& Point : Rim)
	{
		const FVector Offset = Point - Middle;
		const double PlaneZ = -(Slope.Normal.X * Offset.X + Slope.Normal.Y * Offset.Y) / Slope.Normal.Z;
		Slope.HighestBump = FMath::Max(Slope.HighestBump, Offset.Z - PlaneZ);
	}
	return Slope;
}

void FVelbertPlaneTrack::Correct(const double RealAlongCm, const double SpeedCms)
{
	// More than any step of the rules is off, less than a jump of the clock.
	constexpr double JumpSeconds = 2.0;
	M_Error = RealAlongCm - AlongCm;
	if (FMath::Abs(M_Error) > SpeedCms * JumpSeconds)
	{
		AlongCm = RealAlongCm;
		M_Error = 0.0;
	}
}

void FVelbertPlaneTrack::Fly(const double Seconds, const double SpeedCms)
{
	constexpr double CatchUpPerSecond = 1.0;
	const double Correction = M_Error * FMath::Min(1.0, Seconds * CatchUpPerSecond);
	AlongCm += SpeedCms * Seconds + Correction;
	M_Error -= Correction;
}
