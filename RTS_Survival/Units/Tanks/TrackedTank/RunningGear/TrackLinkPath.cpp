// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackLinkPath.h"

namespace TrackLinkPathPrivate
{
	constexpr float ArcStepRadians = UE_PI / 12.f;
	// A wheel this far under the line between its neighbours no longer reaches the upper run.
	constexpr float UpperRunSlack = 2.f;

	struct FCircle
	{
		FVector2f Centre = FVector2f::ZeroVector;
		float Radius = 0.f;
	};

	FCircle GetCircle(
		const FTrackRunningGearLayout& Layout,
		const TConstArrayView<FVector2f> AxleCentres,
		const int32 AxleIndex)
	{
		return {AxleCentres[AxleIndex], Layout.GetTrackRadius(AxleIndex)};
	}

	/** @return Outward direction of the straight piece of track from one circle to the next. */
	FVector2f GetTangentNormal(const FCircle& From, const FCircle& To)
	{
		const FVector2f Delta = To.Centre - From.Centre;
		const float Distance = FMath::Max(Delta.Size(), UE_KINDA_SMALL_NUMBER);
		const FVector2f Along = Delta / Distance;
		const FVector2f Outward(-Along.Y, Along.X);
		const float SinLean = FMath::Clamp((From.Radius - To.Radius) / Distance, -1.f, 1.f);
		return Along * SinLean + Outward * FMath::Sqrt(1.f - SinLean * SinLean);
	}

	/** Adds the piece of the circle the track lies on; the loop runs clockwise. */
	void AddArc(FTrackLoop& Loop, const FCircle& Circle, const FVector2f& NormalIn, const FVector2f& NormalOut)
	{
		const float AngleIn = FMath::Atan2(NormalIn.Y, NormalIn.X);
		const float SinTurn = NormalIn.Y * NormalOut.X - NormalIn.X * NormalOut.Y;
		float Turn = FMath::Atan2(SinTurn, FVector2f::DotProduct(NormalIn, NormalOut));
		// More than half a turn around the sprocket or idler reads as a turn the other way.
		constexpr float LargestCounterTurn = -UE_HALF_PI;
		if (Turn < LargestCounterTurn)
		{
			Turn += UE_TWO_PI;
		}
		if (Turn <= UE_KINDA_SMALL_NUMBER)
		{
			// The ground bends the track away from this wheel: one point of contact.
			Loop.AddPoint(Circle.Centre + (NormalIn + NormalOut).GetSafeNormal() * Circle.Radius);
			return;
		}
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Turn / ArcStepRadians));
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			float SinAngle = 0.f;
			float CosAngle = 0.f;
			FMath::SinCos(&SinAngle, &CosAngle, AngleIn - Turn * Step / Steps);
			Loop.AddPoint(Circle.Centre + FVector2f(CosAngle, SinAngle) * Circle.Radius);
		}
	}

	FVector2f GetTop(const FCircle& Circle) { return Circle.Centre + FVector2f(0.f, Circle.Radius); }

	/** @return How far the top of a circle is above the straight line between the tops of two others. */
	float GetHeightOverLine(const FCircle& Circle, const FCircle& Back, const FCircle& Front)
	{
		const FVector2f BackTop = GetTop(Back);
		const FVector2f FrontTop = GetTop(Front);
		const float Alpha = (Circle.Centre.X - BackTop.X) / FMath::Max(1.f, FrontTop.X - BackTop.X);
		return GetTop(Circle).Y - FMath::Lerp(BackTop.Y, FrontTop.Y, Alpha);
	}

	using FCircleRow = TArray<FCircle, TInlineAllocator<24>>;

	/** @return How deep a run of the given length hangs in its middle. */
	float GetSag(const FTrackRunningGearLayout& Layout, const float Span)
	{
		return Layout.UpperRunSag * FMath::Square(Span / FTrackRunningGearLayout::UpperRunSagSpan);
	}

	/** @return Whether the upper run does not even hang down to this wheel when it is laid from Back to Front. */
	bool GetIsOutOfReach(
		const FTrackRunningGearLayout& Layout,
		const FCircle& Wheel,
		const FCircle& Back,
		const FCircle& Front)
	{
		const float Span = FMath::Max(1.f, Front.Centre.X - Back.Centre.X);
		const float Alpha = (Wheel.Centre.X - Back.Centre.X) / Span;
		const float SagAtWheel = 4.f * Alpha * (1.f - Alpha) * GetSag(Layout, Span);
		return GetHeightOverLine(Wheel, Back, Front) < -FMath::Max(UpperRunSlack, SagAtWheel);
	}

	/** Lays the upper run over one more wheel; wheels that end up too deep between two others let go of it. */
	void AddSupport(const FTrackRunningGearLayout& Layout, FCircleRow& Supports, const FCircle& Support)
	{
		while (Supports.Num() > 1 && GetIsOutOfReach(Layout, Supports.Last(), Supports.Last(1), Support))
		{
			Supports.Pop(EAllowShrinking::No);
		}
		Supports.Add(Support);
	}

	/** @return The rear end, everything that carries the upper run, and the front end; from back to front. */
	FCircleRow FindUpperRunSupports(
		const FTrackRunningGearLayout& Layout,
		const TConstArrayView<FVector2f> AxleCentres,
		const int32 NumLowerRunAxles)
	{
		FCircleRow Candidates;
		bool bHasRollers = false;
		for (int32 AxleIndex = 0; AxleIndex < Layout.GetNumAxles(); ++AxleIndex)
		{
			bHasRollers |= Layout.Axles[AxleIndex].Role == ETrackAxleRole::ReturnRoller;
		}
		for (int32 AxleIndex = 1; AxleIndex < Layout.GetNumAxles(); ++AxleIndex)
		{
			const bool bIsRoller = Layout.Axles[AxleIndex].Role == ETrackAxleRole::ReturnRoller;
			// With rollers the run never comes down to the road wheels.
			if (bHasRollers ? bIsRoller : AxleIndex < NumLowerRunAxles - 1)
			{
				Candidates.Add(GetCircle(Layout, AxleCentres, AxleIndex));
			}
		}
		Candidates.Sort([](const FCircle& Left, const FCircle& Right) { return Left.Centre.X < Right.Centre.X; });

		const FCircle Front = GetCircle(Layout, AxleCentres, 0);
		FCircleRow Supports;
		Supports.Add(GetCircle(Layout, AxleCentres, NumLowerRunAxles - 1));
		for (const FCircle& Wheel : Candidates)
		{
			AddSupport(Layout, Supports, Wheel);
		}
		AddSupport(Layout, Supports, Front);
		return Supports;
	}

	/** @return How deep the upper run may hang between two supports before it lies on a wheel or roller between them. */
	float GetFreeSag(
		const FTrackRunningGearLayout& Layout,
		const TConstArrayView<FVector2f> AxleCentres,
		const FCircle& Back,
		const FCircle& Front)
	{
		float FreeSag = MAX_flt;
		for (int32 AxleIndex = 0; AxleIndex < Layout.GetNumAxles(); ++AxleIndex)
		{
			const FCircle Wheel = GetCircle(Layout, AxleCentres, AxleIndex);
			const float Alpha = (Wheel.Centre.X - Back.Centre.X) / FMath::Max(1.f, Front.Centre.X - Back.Centre.X);
			if (Layout.Axles[AxleIndex].Role == ETrackAxleRole::Steered || Alpha <= 0.f || Alpha >= 1.f)
			{
				continue;
			}
			const float Room = FMath::Max(0.f, -GetHeightOverLine(Wheel, Back, Front));
			FreeSag = FMath::Min(FreeSag, Room / (4.f * Alpha * (1.f - Alpha)));
		}
		return FreeSag;
	}

	/** Lets the piece of the upper run from the last point of the loop to the next wheel hang through. */
	void AddSag(FTrackLoop& Loop, const FTrackRunningGearLayout& Layout, const FVector2f& End, const float FreeSag)
	{
		constexpr float ShortestSaggingSpan = 40.f;
		constexpr float LargestSagScale = 2.f;
		const FVector2f Start = Loop.Points.Last();
		const float Span = FVector2f::Distance(Start, End);
		if (Span < ShortestSaggingSpan)
		{
			return;
		}
		const float Sag = FMath::Min3(FreeSag, GetSag(Layout, Span), LargestSagScale * Layout.UpperRunSag);
		for (const float Alpha : {0.25f, 0.5f, 0.75f})
		{
			Loop.AddPoint(FMath::Lerp(Start, End, Alpha) - FVector2f(0.f, 4.f * Alpha * (1.f - Alpha) * Sag));
		}
	}
}

int32 FTrackRunningGearLayout::GetNumLowerRunAxles() const
{
	int32 NumAxles = 0;
	while (NumAxles < Axles.Num() &&
		(Axles[NumAxles].Role == ETrackAxleRole::Road || Axles[NumAxles].Role == ETrackAxleRole::End))
	{
		++NumAxles;
	}
	return NumAxles;
}

int32 FTrackRunningGearLayout::GetNumGroundAxles() const
{
	int32 NumAxles = GetNumLowerRunAxles();
	while (NumAxles < Axles.Num() && Axles[NumAxles].Role == ETrackAxleRole::Steered)
	{
		++NumAxles;
	}
	return NumAxles;
}

float FTrackRunningGearLayout::GetTrackRadius(const int32 AxleIndex) const
{
	const FTrackAxle& Axle = Axles[AxleIndex];
	return Axle.Role == ETrackAxleRole::Steered ? Axle.Radius : Axle.Radius + GetHalfThickness();
}

float FTrackRunningGearLayout::GetAxleToGround(const int32 AxleIndex) const
{
	const FTrackAxle& Axle = Axles[AxleIndex];
	return Axle.Role == ETrackAxleRole::Steered ? Axle.Radius : Axle.Radius + TrackThickness;
}

bool FTrackRunningGearLayout::GetIsValid() const
{
	if (GetIsWheeled())
	{
		constexpr int32 FewestWheeledAxles = 2;
		if (Axles.Num() < FewestWheeledAxles || TrackThickness != 0.f || GetNumGroundAxles() != Axles.Num() ||
			not FMath::IsFinite(MaxSteerAngle) || MaxSteerAngle < 0.f || MaxSteerAngle > UE_HALF_PI ||
			not FMath::IsFinite(MaxCompression) || MaxCompression < 0.f || not FMath::IsFinite(MaxDroop) || MaxDroop < 0.f)
		{
			return false;
		}
		return not Axles.ContainsByPredicate([](const FTrackAxle& Axle)
		{
			return Axle.Role == ETrackAxleRole::End || not FMath::IsFinite(Axle.Radius) || Axle.Radius <= 0.f;
		});
	}

	constexpr int32 FewestLowerRunAxles = 4;
	const int32 NumLowerRunAxles = GetNumLowerRunAxles();
	if (NumLowerRunAxles < FewestLowerRunAxles || LinksPerSide < 1 ||
		Axles[0].Role != ETrackAxleRole::End || Axles[NumLowerRunAxles - 1].Role != ETrackAxleRole::End)
	{
		return false;
	}
	for (int32 AxleIndex = GetNumGroundAxles(); AxleIndex < Axles.Num(); ++AxleIndex)
	{
		if (Axles[AxleIndex].Role != ETrackAxleRole::ReturnRoller)
		{
			return false;
		}
	}
	return true;
}

FTrackRunningGearLayout FTrackRunningGearLayout::GetScaled(const float Scale) const
{
	// Only the lengths change. MaxSteerAngle is measured in radians.
	FTrackRunningGearLayout Scaled = *this;
	for (FTrackAxle& Axle : Scaled.Axles)
	{
		Axle.Radius *= Scale;
	}
	Scaled.TrackThickness *= Scale;
	Scaled.MaxCompression *= Scale;
	Scaled.MaxDroop *= Scale;
	Scaled.UpperRunSag *= Scale;
	return Scaled;
}

FQuat4f FTrackLinkPose::GetRotation() const
{
	// Rotation around the vehicle's right axis that turns X into the direction; half-angle form, no trigonometry.
	const float CosPitch = Direction.X;
	const float SinPitch = -Direction.Y;
	if (CosPitch >= 0.f)
	{
		const float HalfCos = FMath::Sqrt((1.f + CosPitch) * 0.5f);
		return FQuat4f(0.f, SinPitch / (2.f * HalfCos), 0.f, HalfCos);
	}
	const float HalfSin = FMath::Sqrt((1.f - CosPitch) * 0.5f);
	return FQuat4f(0.f, HalfSin, 0.f, SinPitch / (2.f * HalfSin));
}

void FTrackLoop::Reset()
{
	Points.Reset();
	LengthAtPoint.Reset();
	Length = 0.f;
}

void FTrackLoop::AddPoint(const FVector2f& Point)
{
	if (not Points.IsEmpty())
	{
		Length += FVector2f::Distance(Points.Last(), Point);
	}
	Points.Add(Point);
	LengthAtPoint.Add(Length);
}

void FTrackLoop::Close()
{
	if (Points.Num() > 1)
	{
		const FVector2f FirstPoint = Points[0];
		AddPoint(FirstPoint);
	}
}

void RTSTrackLinkPath::BuildLoop(
	const FTrackRunningGearLayout& Layout,
	const TConstArrayView<FVector2f> AxleCentres,
	FTrackLoop& OutLoop)
{
	using namespace TrackLinkPathPrivate;
	OutLoop.Reset();
	const int32 NumLowerRunAxles = Layout.GetNumLowerRunAxles();
	if (AxleCentres.Num() != Layout.GetNumAxles() || NumLowerRunAxles < 2)
	{
		return;
	}
	const FCircle Front = GetCircle(Layout, AxleCentres, 0);
	const FCircleRow Supports = FindUpperRunSupports(Layout, AxleCentres, NumLowerRunAxles);
	const FVector2f NormalToFront = GetTangentNormal(Supports.Last(1), Front);

	FVector2f NormalIn = NormalToFront;
	FCircle Circle = Front;
	const auto GoAroundTo = [&](const FCircle& NextCircle)
	{
		const FVector2f NormalOut = GetTangentNormal(Circle, NextCircle);
		AddArc(OutLoop, Circle, NormalIn, NormalOut);
		NormalIn = NormalOut;
		Circle = NextCircle;
	};
	for (int32 AxleIndex = 1; AxleIndex < NumLowerRunAxles; ++AxleIndex)
	{
		GoAroundTo(GetCircle(Layout, AxleCentres, AxleIndex));
	}
	for (int32 SupportIndex = 1; SupportIndex < Supports.Num(); ++SupportIndex)
	{
		GoAroundTo(Supports[SupportIndex]);
		// The run lands on the next wheel where the straight piece between them does.
		AddSag(OutLoop, Layout, Circle.Centre + NormalIn * Circle.Radius,
			GetFreeSag(Layout, AxleCentres, Supports[SupportIndex - 1], Supports[SupportIndex]));
	}
	OutLoop.Close();
}

void RTSTrackLinkPath::PlaceLinks(
	const FTrackLoop& Loop,
	const double TravelledDistance,
	const TArrayView<FTrackLinkPose> OutPoses)
{
	const int32 NumLinks = OutPoses.Num();
	const int32 LastPoint = Loop.Points.Num() - 1;
	if (NumLinks == 0 || LastPoint < 1 || Loop.Length <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const float Pitch = Loop.Length / NumLinks;
	double StartDistance = FMath::Fmod(TravelledDistance, static_cast<double>(Loop.Length));
	StartDistance += StartDistance < 0.0 ? Loop.Length : 0.0;

	int32 Segment = 0;
	float Distance = static_cast<float>(StartDistance);
	while (Segment < LastPoint - 1 && Loop.LengthAtPoint[Segment + 1] < Distance)
	{
		++Segment;
	}
	const auto GetNextJoint = [&]()
	{
		if (Distance >= Loop.Length)
		{
			Distance -= Loop.Length;
			Segment = 0;
		}
		while (Segment < LastPoint - 1 && Loop.LengthAtPoint[Segment + 1] < Distance)
		{
			++Segment;
		}
		const float SegmentLength = Loop.LengthAtPoint[Segment + 1] - Loop.LengthAtPoint[Segment];
		const float Alpha = SegmentLength > UE_KINDA_SMALL_NUMBER
			? FMath::Clamp((Distance - Loop.LengthAtPoint[Segment]) / SegmentLength, 0.f, 1.f)
			: 0.f;
		return FMath::Lerp(Loop.Points[Segment], Loop.Points[Segment + 1], Alpha);
	};

	FVector2f Joint = GetNextJoint();
	for (FTrackLinkPose& Pose : OutPoses)
	{
		Distance += Pitch;
		const FVector2f NextJoint = GetNextJoint();
		Pose.Middle = (Joint + NextJoint) * 0.5f;
		const FVector2f Span = NextJoint - Joint;
		Pose.Direction = Span.IsNearlyZero() ? FVector2f(1.f, 0.f) : Span.GetSafeNormal();
		Joint = NextJoint;
	}
}
