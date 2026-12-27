// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLamp.h"

namespace WorldBuilderLampPrivate
{
	constexpr float FullCircle = 360.f;

	/** Damaged files can hold infinities; those become the usual value. */
	void Limit(float& Value, const float Usual, const float Min, const float Max)
	{
		Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Usual;
	}
}

const FWorldBuilderLamp* WorldBuilderLamps::Find(const TArray<FWorldBuilderLamp>& Lamps, const int32 Key)
{
	return Lamps.FindByPredicate([Key](const FWorldBuilderLamp& Lamp) { return Lamp.Key == Key; });
}

FWorldBuilderLampLook WorldBuilderLamps::MakeLook(const EWorldBuilderLampKind Kind)
{
	using EShape = EWorldBuilderLampShape;
	using ERhythm = EWorldBuilderLampRhythm;
	// Colour, brightness, reach, height, tilt and cone. The fire and the radixite have the colours of the Berlin map.
	constexpr float Tilt = 45.f;
	constexpr float Cone = 40.f;
	switch (Kind)
	{
	case EWorldBuilderLampKind::Searchlight:
		return {EShape::Spot, ERhythm::Steady, FLinearColor(0.85f, 0.92f, 1.f), 2.f, 4000.f, 900.f, 25.f, 20.f};
	case EWorldBuilderLampKind::CampFire:
		return {EShape::Point, ERhythm::Flicker, FLinearColor(1.f, 0.5f, 0.17f), 1.5f, 1100.f, 150.f, Tilt, Cone};
	case EWorldBuilderLampKind::RadixiteGlow:
		return {EShape::Point, ERhythm::Steady, FLinearColor(0.42f, 1.f, 0.3f), 0.4f, 2400.f, 300.f, Tilt, Cone};
	case EWorldBuilderLampKind::AlarmLamp:
		return {EShape::Point, ERhythm::Pulse, FLinearColor(1.f, 0.06f, 0.03f), 1.2f, 1300.f, 400.f, Tilt, Cone};
	default:
		return FWorldBuilderLampLook();
	}
}

void WorldBuilderLamps::KeepInLimits(FWorldBuilderLamp& Lamp)
{
	using namespace WorldBuilderLampPrivate;
	using namespace WorldBuilderLampLimits;
	const FWorldBuilderLampLook Usual;
	FWorldBuilderLampLook& Look = Lamp.Look;
	Limit(Lamp.Yaw, 0.f, -FullCircle, FullCircle);
	Limit(Look.Color.R, Usual.Color.R, 0.f, 1.f);
	Limit(Look.Color.G, Usual.Color.G, 0.f, 1.f);
	Limit(Look.Color.B, Usual.Color.B, 0.f, 1.f);
	Look.Color.A = 1.f;
	Limit(Look.Brightness, Usual.Brightness, MinBrightness, MaxBrightness);
	Limit(Look.RadiusCm, Usual.RadiusCm, MinRadiusCm, MaxRadiusCm);
	Limit(Look.HeightCm, Usual.HeightCm, MinHeightCm, MaxHeightCm);
	Limit(Look.Tilt, Usual.Tilt, MinTilt, MaxTilt);
	Limit(Look.Cone, Usual.Cone, MinCone, MaxCone);
}

bool WorldBuilderLamps::GetIsSame(const FWorldBuilderLamp& One, const FWorldBuilderLamp& Other, const double ReachCm)
{
	constexpr float SameYaw = 0.1f;
	const bool bHasSameWay = One.Look.Shape != EWorldBuilderLampShape::Spot
		|| FMath::Abs(FMath::FindDeltaAngleDegrees(One.Yaw, Other.Yaw)) < SameYaw;
	return bHasSameWay && One.bIsOffAtStart == Other.bIsOffAtStart && One.Look == Other.Look && FVector2D::Distance(One.Position, Other.Position) <= ReachCm;
}

FVector2D WorldBuilderLamps::GetAim(const FWorldBuilderLamp& Lamp)
{
	const double Tilt = FMath::DegreesToRadians(static_cast<double>(Lamp.Look.Tilt));
	const double Along = FMath::Min(Lamp.Look.HeightCm / FMath::Tan(Tilt), Lamp.Look.RadiusCm * FMath::Cos(Tilt));
	return Lamp.Position + FVector2D(Along, 0.0).GetRotated(Lamp.Yaw);
}

void WorldBuilderLamps::AimAt(FWorldBuilderLamp& Lamp, const FVector2D& Place, const TOptional<double>& DropCm)
{
	// Straight below, a spot has no direction; it keeps the one it had.
	constexpr double LeastCm = 1.0;
	const FVector2D Way = Place - Lamp.Position;
	const double Distance = Way.Size();
	if (Distance > LeastCm)
	{
		Lamp.Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)));
	}
	const double Radius = Lamp.Look.RadiusCm;
	const double Height = DropCm.Get(Lamp.Look.HeightCm);
	// Beyond this the light ends before it meets the ground, and GetAim gives the place below its end.
	const double FarthestOnGround = FMath::Sqrt(FMath::Max(Radius * Radius - Height * Height, 0.0));
	const double Tilt = Distance <= FarthestOnGround ? FMath::Atan2(Height, Distance) : FMath::Acos(FMath::Min(Distance / Radius, 1.0));
	Lamp.Look.Tilt = static_cast<float>(FMath::RadiansToDegrees(Tilt));
	KeepInLimits(Lamp);
}

float WorldBuilderLamps::GetRhythm(const EWorldBuilderLampRhythm Rhythm, const int32 Key, const double Seconds)
{
	// Every light has its own phase, so fires beside each other do not flicker together.
	constexpr double PhaseStep = 7.31;
	const double Time = Seconds + Key * PhaseStep;
	if (Rhythm == EWorldBuilderLampRhythm::Pulse)
	{
		constexpr double PulseSeconds = 1.6;
		constexpr float Least = 0.08f;
		const float Wave = static_cast<float>(0.5 + 0.5 * FMath::Sin(Time * UE_DOUBLE_TWO_PI / PulseSeconds));
		return FMath::Lerp(Least, 1.f, Wave);
	}
	if (Rhythm != EWorldBuilderLampRhythm::Flicker)
	{
		return 1.f;
	}
	constexpr double SlowRate = 2.3;
	constexpr double FastRate = 9.7;
	constexpr float Middle = 0.85f;
	constexpr float SlowShare = 0.22f;
	constexpr float FastShare = 0.13f;
	// Wrapped, because the noise reads a float, which has no small steps left after hours.
	constexpr double WrapSeconds = 1024.0;
	const double Wrapped = FMath::Fmod(Time, WrapSeconds);
	return Middle + SlowShare * FMath::PerlinNoise1D(static_cast<float>(Wrapped * SlowRate))
		+ FastShare * FMath::PerlinNoise1D(static_cast<float>(Wrapped * FastRate));
}
