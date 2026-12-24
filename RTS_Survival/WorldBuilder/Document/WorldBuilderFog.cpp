// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFog.h"

#include "WorldBuilderDocument.h"

namespace WorldBuilderFogPrivate
{
	constexpr float FullCircle = 360.f;

	/** Damaged files can hold infinities; those become the usual value. */
	void Limit(float& Value, const float Usual, const float Min, const float Max)
	{
		Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Usual;
	}

	void LimitColor(FLinearColor& Color, const FLinearColor& Usual)
	{
		Limit(Color.R, Usual.R, 0.f, 1.f);
		Limit(Color.G, Usual.G, 0.f, 1.f);
		Limit(Color.B, Usual.B, 0.f, 1.f);
		Color.A = 1.f;
	}

	double LimitSide(const double Side)
	{
		return FMath::Clamp<double>(Side, WorldBuilderFogLimits::MinSizeCm, WorldBuilderFogLimits::MaxSizeCm);
	}

	/** @return The side that is held along one axis, or 0. */
	int32 FindSide(const double Local, const double HalfSize, const double ReachCm)
	{
		if (FMath::Abs(FMath::Abs(Local) - HalfSize) > ReachCm)
		{
			return 0;
		}
		return Local > 0.0 ? 1 : -1;
	}
}

const FWorldBuilderFog* WorldBuilderFogs::Find(const TArray<FWorldBuilderFog>& Squares, const int32 Key)
{
	return Squares.FindByPredicate([Key](const FWorldBuilderFog& Square) { return Square.Key == Key; });
}

FWorldBuilderFogLook WorldBuilderFogs::MakeLook(const EWorldBuilderFogKind Kind)
{
	// Colour, height, density, brightness, glow, gaps, cloud size, drift, wind and soft edge. The haze, the smoke and the
	// green of the radixite have the colours, heights and winds of the Berlin map.
	constexpr float Wind = 78.f;
	switch (Kind)
	{
	case EWorldBuilderFogKind::MorningMist:
		return {FLinearColor(0.42f, 0.45f, 0.48f), 250.f, 0.6f, 1.f, 0.f, 0.45f, 5000.f, 60.f, Wind, 0.8f};
	case EWorldBuilderFogKind::BlackSmoke:
		return {FLinearColor(0.055f, 0.053f, 0.05f), 650.f, 0.7f, 1.f, 0.f, 0.65f, 4200.f, 180.f, Wind, 0.6f};
	case EWorldBuilderFogKind::RadixiteHaze:
		return {FLinearColor(0.2f, 0.62f, 0.15f), 400.f, 0.35f, 1.f, 1.f, 0.35f, 3000.f, 60.f, Wind, 0.9f};
	case EWorldBuilderFogKind::Dust:
		return {FLinearColor(0.34f, 0.25f, 0.16f), 500.f, 0.55f, 1.f, 0.f, 0.6f, 3500.f, 320.f, Wind, 0.7f};
	case EWorldBuilderFogKind::ThickFog:
		return {FLinearColor(0.36f, 0.38f, 0.4f), 900.f, 1.f, 1.f, 0.f, 0.15f, 7000.f, 80.f, Wind, 0.7f};
	default:
		return FWorldBuilderFogLook();
	}
}

void WorldBuilderFogs::KeepInLimits(FWorldBuilderFog& Square)
{
	using namespace WorldBuilderFogPrivate;
	using namespace WorldBuilderFogLimits;
	const FWorldBuilderFog Usual;
	FWorldBuilderFogLook& Look = Square.Look;
	Square.SizeCm.X = FMath::IsFinite(Square.SizeCm.X) ? LimitSide(Square.SizeCm.X) : Usual.SizeCm.X;
	Square.SizeCm.Y = FMath::IsFinite(Square.SizeCm.Y) ? LimitSide(Square.SizeCm.Y) : Usual.SizeCm.Y;
	Limit(Square.Yaw, Usual.Yaw, -FullCircle, FullCircle);
	LimitColor(Look.Color, Usual.Look.Color);
	Limit(Look.HeightCm, Usual.Look.HeightCm, MinHeightCm, MaxHeightCm);
	Limit(Look.Density, Usual.Look.Density, 0.f, 1.f);
	Limit(Look.Brightness, Usual.Look.Brightness, MinBrightness, MaxBrightness);
	Limit(Look.Glow, Usual.Look.Glow, 0.f, 1.f);
	Limit(Look.Gaps, Usual.Look.Gaps, 0.f, 1.f);
	Limit(Look.CloudSizeCm, Usual.Look.CloudSizeCm, MinCloudSizeCm, MaxCloudSizeCm);
	Limit(Look.DriftCm, Usual.Look.DriftCm, 0.f, MaxDriftCm);
	Limit(Look.DriftYaw, Usual.Look.DriftYaw, -FullCircle, FullCircle);
	Limit(Look.SoftEdge, Usual.Look.SoftEdge, 0.f, 1.f);
}

FVector2D WorldBuilderFogs::GetLocal(const FWorldBuilderFog& Square, const FVector2D& Place)
{
	return (Place - Square.Position).GetRotated(-Square.Yaw);
}

TArray<FVector2D> WorldBuilderFogs::GetCorners(const FWorldBuilderFog& Square)
{
	const FVector2D Half = Square.SizeCm * 0.5;
	TArray<FVector2D> Corners = {Half, FVector2D(Half.X, -Half.Y), -Half, FVector2D(-Half.X, Half.Y)};
	for (FVector2D& Corner : Corners)
	{
		Corner = Square.Position + Corner.GetRotated(Square.Yaw);
	}
	return Corners;
}

const FWorldBuilderFog* WorldBuilderFogs::FindAt(const TArray<FWorldBuilderFog>& Squares, const FVector2D& Place)
{
	const FWorldBuilderFog* Smallest = nullptr;
	for (const FWorldBuilderFog& Square : Squares)
	{
		const FVector2D Local = GetLocal(Square, Place).GetAbs();
		const bool bIsOver = Local.X <= Square.SizeCm.X * 0.5 && Local.Y <= Square.SizeCm.Y * 0.5;
		const bool bIsSmaller = not Smallest || Square.SizeCm.X * Square.SizeCm.Y < Smallest->SizeCm.X * Smallest->SizeCm.Y;
		if (bIsOver && bIsSmaller)
		{
			Smallest = &Square;
		}
	}
	return Smallest;
}

FIntPoint WorldBuilderFogs::FindHandle(const FWorldBuilderFog& Square, const FVector2D& Place, const double ReachCm)
{
	using namespace WorldBuilderFogPrivate;
	const FVector2D Local = GetLocal(Square, Place);
	const FVector2D Half = Square.SizeCm * 0.5;
	const bool bIsNear = FMath::Abs(Local.X) <= Half.X + ReachCm && FMath::Abs(Local.Y) <= Half.Y + ReachCm;
	return bIsNear ? FIntPoint(FindSide(Local.X, Half.X, ReachCm), FindSide(Local.Y, Half.Y, ReachCm)) : FIntPoint::ZeroValue;
}

FWorldBuilderFog WorldBuilderFogs::Resize(const FWorldBuilderFog& Start, const FIntPoint& Handle, const FVector2D& Pull)
{
	const FVector2D Local = Pull.GetRotated(-Start.Yaw);
	FWorldBuilderFog Changed = Start;
	if (Handle.X != 0)
	{
		Changed.SizeCm.X = WorldBuilderFogPrivate::LimitSide(Start.SizeCm.X + Local.X * Handle.X);
	}
	if (Handle.Y != 0)
	{
		Changed.SizeCm.Y = WorldBuilderFogPrivate::LimitSide(Start.SizeCm.Y + Local.Y * Handle.Y);
	}
	// The middle moves half as far as the side that is held.
	const FVector2D Shift = (Changed.SizeCm - Start.SizeCm) * 0.5 * FVector2D(Handle);
	Changed.Position = Start.Position + Shift.GetRotated(Start.Yaw);
	return Changed;
}

bool WorldBuilderFogs::GetIsSame(const FWorldBuilderFog& One, const FWorldBuilderFog& Other, const double ReachCm)
{
	constexpr float SameYaw = 0.1f;
	constexpr float HalfTurn = 180.f;
	constexpr float QuarterTurn = 90.f;
	if (not (One.Look == Other.Look) || One.bIsHiddenAtStart != Other.bIsHiddenAtStart || FVector2D::Distance(One.Position, Other.Position) > ReachCm)
	{
		return false;
	}
	const float Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(One.Yaw, Other.Yaw));
	const bool bIsStraight = FMath::Min(Turn, HalfTurn - Turn) < SameYaw && One.SizeCm.Equals(Other.SizeCm, ReachCm);
	const bool bIsAcross = FMath::Abs(Turn - QuarterTurn) < SameYaw
		&& One.SizeCm.Equals(FVector2D(Other.SizeCm.Y, Other.SizeCm.X), ReachCm);
	return bIsStraight || bIsAcross;
}

float WorldBuilderFogs::GetLightScale(const FWorldBuilderLighting& Lighting)
{
	// As in Berlin, where the haze keeps this much of its brightness under a cloud.
	constexpr float InShade = 0.42f;
	constexpr float Brightest = 1.5f;
	const float Sun = Lighting.bIsCustom ? Lighting.SunBrightness : 1.f;
	return FMath::Clamp(FMath::Lerp(InShade, 1.f, Sun), InShade, Brightest);
}
