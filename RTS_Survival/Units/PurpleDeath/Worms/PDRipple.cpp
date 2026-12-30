// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRipple.h"

namespace PDRippleStatics
{
	constexpr float RiseSeconds = 0.25f;
	constexpr float StaySeconds = 1.1f;
	constexpr float SinkSeconds = 1.8f;
	// It never stands so still that it cannot be seen: the soil over its head heaves.
	constexpr float HeaveDepth = 0.18f;
	constexpr float HeavesPerSecond = 0.7f;
	// Further than this it was put somewhere else, and there is no row in between.
	constexpr float LongestStep = 1200.f;

	constexpr float LeastSize = 0.8f;
	constexpr float MostSize = 1.15f;
	constexpr float SideStep = 14.f;
}

float FPDRipple::GetHeight(const float Age)
{
	using namespace PDRippleStatics;
	const float Risen = FMath::SmoothStep(0.f, RiseSeconds, Age);
	return Risen * (1.f - FMath::SmoothStep(StaySeconds, StaySeconds + SinkSeconds, Age));
}

void FPDRipple::AddMound(const FVector& Place, const float Yaw)
{
	using namespace PDRippleStatics;
	// The same on every machine and never twice alike beside each other.
	const float Chance = FMath::Frac(++M_NumMade * UE_GOLDEN_RATIO);
	const FVector Side = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
	FMound Mound;
	Mound.Place = Place + Side * (M_NumMade % 2 ? SideStep : -SideStep) * Chance;
	Mound.Yaw = Yaw + 360.f * Chance;
	Mound.Size = FMath::Lerp(LeastSize, MostSize, Chance);
	if (M_Mounds.Num() >= MaxMounds)
	{
		M_Mounds.RemoveAt(0, 1, EAllowShrinking::No);
	}
	M_Mounds.Add(Mound);
}

void FPDRipple::AddUpTo(const FVector& Head)
{
	if (M_Mounds.IsEmpty())
	{
		AddMound(Head, 0.f);
		return;
	}
	const FVector Last = M_Mounds.Last().Place;
	const FVector Way = Head - Last;
	const float Distance = Way.Size2D();
	if (Distance > PDRippleStatics::LongestStep)
	{
		AddMound(Head, 0.f);
		return;
	}
	const int32 NumNew = FMath::FloorToInt32(Distance / Spacing);
	for (int32 Index = 1; Index <= NumNew; ++Index)
	{
		AddMound(Last + Way * (Index * Spacing / Distance), Way.Rotation().Yaw);
	}
}

void FPDRipple::Update(const FVector& Head, const bool bPushes, const float Seconds)
{
	using namespace PDRippleStatics;
	M_Seconds += Seconds;
	if (bPushes)
	{
		AddUpTo(Head);
	}
	for (int32 Index = 0; Index < M_Mounds.Num(); ++Index)
	{
		FMound& Mound = M_Mounds[Index];
		const bool bIsOverHead = bPushes && Index == M_Mounds.Num() - 1;
		// The soil over it stays up for as long as it is there.
		Mound.Age = bIsOverHead ? FMath::Min(Mound.Age + Seconds, StaySeconds) : Mound.Age + Seconds;
		const float Heave = bIsOverHead ? HeaveDepth * (0.5f + 0.5f * FMath::Sin(UE_TWO_PI * HeavesPerSecond * M_Seconds)) : 0.f;
		Mound.Height = GetHeight(Mound.Age) * (1.f - Heave);
	}
	M_Mounds.RemoveAll([](const FMound& Mound) { return Mound.Age > StaySeconds + SinkSeconds; });
}
