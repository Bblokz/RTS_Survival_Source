// Copyright (c) Bas Blokzijl. All rights reserved.

// The Ho 229's 30 mm rounds: the MG 42 stream's feathered glows at about five times the width, in white and red heat.
#include "BulletStreamComponent.h"

#include "Engine/World.h"

namespace BulletStreamCannon
{
	const FLinearColor WhiteHeat(1.f, .93f, .74f);
	const FLinearColor OrangeHeat(1.f, .36f, .06f);
	const FLinearColor RedGlow(1.f, .07f, .012f);
	constexpr float FlashSeconds = .06f;
	// The shell itself, then the streak it burns behind it (half widths and lengths in cm).
	constexpr float SlugLength = 190.f;
	constexpr float SlugWidth = 12.f;
	constexpr float StreakLength = 430.f;
	constexpr float StreakWidth = 24.f;
	constexpr float WakeLength = 760.f;
	constexpr float WakeWidth = 42.f;
	constexpr float NoseRadius = 17.f;
	// The glow around the shell is drawn out along its flight and softened in two layers: a round ball at the tip
	// reads as a slow fireball.
	constexpr float HaloLength = 105.f;
	constexpr float HaloWidth = 50.f;
	constexpr float HaloBehindNose = 45.f;
	constexpr float CoronaRadius = 33.f;
	constexpr int32 EmberCount = 4;
	constexpr int32 SparkCount = 6;
}

void UBulletStreamComponent::EmitCannonRound(const FVector& Start, const FVector& End, const bool bContact,
                                             const double LaunchedAt, const float FlightSeconds)
{
	if (M_Pulses.Num() >= GetMaxPulses())
	{
		M_Pulses.RemoveAt(0, 1, EAllowShrinking::No);
	}
	FBulletStreamPulse Pulse{Start, End, LaunchedAt, bContact, M_ShellIndex++};
	Pulse.Flight = FMath::Max(FlightSeconds, UE_KINDA_SMALL_NUMBER);
	Pulse.LocalMuzzle = GetComponentTransform().InverseTransformPosition(Start);
	M_Pulses.Add(Pulse);
	SetComponentTickEnabled(true);
}

void UBulletStreamComponent::DrawCannonRound(const FBulletStreamPulse& Pulse, const float Age,
                                             const FRotationMatrix& Camera)
{
	using namespace BulletStreamCannon;
	const FVector Path = Pulse.End - Pulse.Start;
	const float Distance = Path.Size();
	const FVector Direction = Path.GetSafeNormal();
	const FVector Across = FVector::CrossProduct(Camera.GetUnitAxis(EAxis::X), Direction).GetSafeNormal();
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	if (Age < FlashSeconds)
	{
		const float Heat = FMath::Square(1.f - Age / FlashSeconds);
		const FVector Muzzle = GetComponentTransform().TransformPosition(Pulse.LocalMuzzle);
		constexpr float FlashRadius = 120.f;
		constexpr float JetLength = 95.f;
		constexpr float JetWidth = 30.f;
		Glow(Muzzle, Right * FlashRadius, Up * FlashRadius, OrangeHeat.CopyWithNewOpacity(.34f * Heat));
		Glow(Muzzle + Direction * JetLength, Direction * JetLength, Across * JetWidth,
		     WhiteHeat.CopyWithNewOpacity(.95f * Heat), -.35f);
	}
	if (Age >= Pulse.Flight)
	{
		if (Pulse.bContact)
		{
			DrawCannonBurst(Pulse, FMath::Min((Age - Pulse.Flight) / CannonBurstSeconds, 1.f), Camera);
		}
		return;
	}

	const float Travelled = Distance * Age / Pulse.Flight;
	const FVector Head = Pulse.Start + Direction * Travelled;
	const auto Streak = [&](const float Length, const float Width, const FLinearColor& Tint, const float Opacity)
	{
		constexpr float TipBias = .72f;
		const FVector Axis = Direction * (.5f * FMath::Min(Travelled, Length));
		Glow(Head - Axis, Axis, Across * Width, Tint.CopyWithNewOpacity(Opacity), TipBias);
	};
	Streak(WakeLength, WakeWidth, RedGlow, .24f);
	Streak(StreakLength, StreakWidth, OrangeHeat, .62f);
	Streak(SlugLength, SlugWidth, WhiteHeat, 1.f);
	Glow(Head - Direction * HaloBehindNose, Direction * HaloLength, Across * HaloWidth, RedGlow.CopyWithNewOpacity(.2f));
	Glow(Head, Right * CoronaRadius, Up * CoronaRadius, OrangeHeat.CopyWithNewOpacity(.34f));
	Glow(Head, Right * NoseRadius, Up * NoseRadius, WhiteHeat.CopyWithNewOpacity(1.f));
	// Embers shed by the tracer: each keeps its place on the path and sinks out of the streak. A private seed, so
	// drawing never changes combat rolls.
	FRandomStream Embers(static_cast<int32>(Pulse.ShellIndex));
	for (int32 Index = 0; Index < EmberCount; ++Index)
	{
		const float Behind = Embers.FRandRange(.35f, 1.f) * WakeLength;
		const FVector Drift = Across * Embers.FRandRange(-1.f, 1.f) * StreakWidth - FVector::UpVector * Behind * .03f;
		if (Behind >= Travelled)
		{
			continue;
		}
		const float Radius = Embers.FRandRange(3.5f, 7.f);
		Glow(Head - Direction * Behind + Drift, Direction * Radius * 3.f, Across * Radius,
		     OrangeHeat.CopyWithNewOpacity(1.f - .6f * Behind / WakeLength));
	}
}

void UBulletStreamComponent::DrawCannonBurst(const FBulletStreamPulse& Pulse, const float Progress,
                                             const FRotationMatrix& Camera)
{
	using namespace BulletStreamCannon;
	const FVector Right = Camera.GetUnitAxis(EAxis::Y);
	const FVector Up = Camera.GetUnitAxis(EAxis::Z);
	const float Heat = FMath::Square(1.f - Progress);
	const FVector Center = Pulse.End + FVector::UpVector * (22.f + 55.f * Progress);
	const float Fireball = 105.f + 95.f * Progress;
	const float Core = 72.f - 34.f * Progress;
	Glow(Center, Right * Fireball, Up * Fireball, RedGlow.CopyWithNewOpacity(.6f * Heat));
	Glow(Center, Right * Fireball * .62f, Up * Fireball * .62f, OrangeHeat.CopyWithNewOpacity(.85f * Heat));
	Glow(Center, Right * Core, Up * Core, WhiteHeat.CopyWithNewOpacity(Heat));
	FRandomStream Sparks(static_cast<int32>(Pulse.ShellIndex));
	for (int32 Index = 0; Index < SparkCount; ++Index)
	{
		const FVector Flight = (Up + Right * Sparks.FRandRange(-1.7f, 1.7f)).GetSafeNormal();
		const FVector Offset = Flight * Sparks.FRandRange(120.f, 310.f);
		const FVector Side = FVector::CrossProduct(Camera.GetUnitAxis(EAxis::X), Flight);
		Glow(Center + Offset * Progress, Offset * .15f, Side * 4.f, OrangeHeat.CopyWithNewOpacity(Heat));
	}
}
