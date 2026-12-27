// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CameraTourMath.h"

#include "RTS_Survival/GameUI/CinematicOverlay/CinematicEasing.h"

namespace CameraTourMathPrivate
{
	constexpr float BarsInSeconds = 0.8f;
	constexpr float BarsOutMaxSeconds = 0.8f;
	constexpr float CaptionFadeInDelaySeconds = 0.35f;
	constexpr float CaptionFadeInSeconds = 0.7f;
	constexpr float CaptionFadeOutSeconds = 0.6f;
	// Below this downward slope the camera looks almost level and the ground-point correction would explode.
	constexpr float MinDownwardForwardZ = 0.1f;

	/** The shot's own move from its start to its end, without the blend from the previous view. */
	FCameraTourPose GetMove(const FMissionCameraTourShot& Shot, const float ShotAlpha, const float PlayerArmLength,
	                        const float ShotPawnHeight)
	{
		FCameraTourPose Pose;
		Pose.Focus = FMath::Lerp(Shot.FocusStart, Shot.FocusEnd, ShotAlpha);
		Pose.Yaw = Shot.YawStart + FMath::FindDeltaAngleDegrees(Shot.YawStart, Shot.YawEnd) * ShotAlpha;
		Pose.Pitch = FMath::Lerp(Shot.PitchStart, Shot.PitchEnd, ShotAlpha);
		const float ArmStart = Shot.ArmLengthStart > 0.f ? Shot.ArmLengthStart : PlayerArmLength;
		const float ArmEnd = Shot.ArmLengthEnd > 0.f ? Shot.ArmLengthEnd : PlayerArmLength;
		Pose.ArmLength = FMath::Lerp(ArmStart, ArmEnd, ShotAlpha);
		Pose.PawnHeight = ShotPawnHeight;
		return Pose;
	}

	/** @return A place on the shot's own way, of which a cut shot has only a part. */
	FVector GetFocusAt(const FMissionCameraTourShot& Shot, const float Way)
	{
		// Exactly at the ends for a whole shot.
		const float Alpha = Way <= 0.f ? 0.f : Way >= 1.f ? 1.f : CinematicEasing::EaseInOutSine(Way);
		return FMath::Lerp(Shot.FocusStart, Shot.FocusEnd, Alpha);
	}

	void AddRevealsAlongPath(TArray<FCameraTourReveal>& Reveals, const FVector& From, const FVector& To,
	                         const float Radius)
	{
		// Bubbles one radius apart overlap, so the whole strip the camera passes over is lifted.
		const float PathLength = FVector::Dist2D(From, To);
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt(PathLength / Radius));
		for (int32 Step = 0; Step <= StepCount; ++Step)
		{
			const FCameraTourReveal Reveal = {FMath::Lerp(From, To, static_cast<float>(Step) / StepCount), Radius};
			// A tour can pass a place many times, and each bubble becomes an actor.
			const bool bIsThere = Reveals.ContainsByPredicate([&Reveal](const FCameraTourReveal& Each)
			{
				return Each.Centre == Reveal.Centre && Each.Radius == Reveal.Radius;
			});
			if (not bIsThere)
			{
				Reveals.Add(Reveal);
			}
		}
	}

	/** While it blends into a shot that moves already, the camera cuts the corner, over ground that neither straight line passes. */
	void AddRevealsOfBlend(TArray<FCameraTourReveal>& Reveals, const FMissionCameraTourShot& Shot, const FVector& From)
	{
		constexpr int32 Steps = 32;
		constexpr float MostGapInRadii = 0.5f;
		const float BlendSeconds = FMath::Min(Shot.BlendInSeconds, Shot.Seconds);
		for (int32 Step = 1; Step < Steps; ++Step)
		{
			const float Seconds = BlendSeconds * Step / Steps;
			const FVector Move = GetFocusAt(Shot, FMath::Lerp(Shot.WayStart, Shot.WayEnd, Seconds / Shot.Seconds));
			const float Alpha = CinematicEasing::EaseInOutSine(CinematicEasing::GetPhase(Seconds, 0.f, Shot.BlendInSeconds));
			const FVector Focus = FMath::Lerp(From, Move, Alpha);
			const bool bIsSeen = Reveals.ContainsByPredicate([&Focus](const FCameraTourReveal& Each)
			{
				return FVector::Dist2D(Each.Centre, Focus) <= Each.Radius * MostGapInRadii;
			});
			if (not bIsSeen)
			{
				Reveals.Add({Focus, Shot.RevealRadius});
			}
		}
	}
}

FCameraTourPose FCameraTourMath::BlendPoses(const FCameraTourPose& From, const FCameraTourPose& To, const float Alpha)
{
	FCameraTourPose Pose;
	Pose.Focus = FMath::Lerp(From.Focus, To.Focus, Alpha);
	Pose.Yaw = From.Yaw + FMath::FindDeltaAngleDegrees(From.Yaw, To.Yaw) * Alpha;
	Pose.Pitch = FMath::Lerp(From.Pitch, To.Pitch, Alpha);
	Pose.ArmLength = FMath::Lerp(From.ArmLength, To.ArmLength, Alpha);
	Pose.PawnHeight = FMath::Lerp(From.PawnHeight, To.PawnHeight, Alpha);
	return Pose;
}

FCameraTourPose FCameraTourMath::GetShotPose(const FMissionCameraTourShot& Shot, const FCameraTourPose& BlendFrom,
                                             const float ShotElapsedSeconds, const float PlayerArmLength,
                                             const float ShotPawnHeight)
{
	using namespace CinematicEasing;
	const float TimeShare = FMath::Clamp(ShotElapsedSeconds / Shot.Seconds, 0.f, 1.f);
	const float Way = FMath::Lerp(Shot.WayStart, Shot.WayEnd, TimeShare);
	const FCameraTourPose Move = CameraTourMathPrivate::GetMove(Shot, EaseInOutSine(Way), PlayerArmLength, ShotPawnHeight);
	const float BlendAlpha = EaseInOutSine(GetPhase(ShotElapsedSeconds, 0.f, Shot.BlendInSeconds));
	return BlendPoses(BlendFrom, Move, BlendAlpha);
}

FCameraTourPose FCameraTourMath::GetTourPose(const TConstArrayView<FMissionCameraTourShot> Shots,
                                             const float ReturnSeconds, const FCameraTourPose& PlayerPose,
                                             const float ShotPawnHeight, const float ElapsedSeconds)
{
	FCameraTourPose BlendFrom = PlayerPose;
	float ShotStart = 0.f;
	for (const FMissionCameraTourShot& Shot : Shots)
	{
		const float ShotElapsed = FMath::Min(ElapsedSeconds - ShotStart, Shot.Seconds);
		const FCameraTourPose Pose = GetShotPose(Shot, BlendFrom, ShotElapsed, PlayerPose.ArmLength, ShotPawnHeight);
		if (ElapsedSeconds < ShotStart + Shot.Seconds)
		{
			return Pose;
		}
		// The next shot leaves from where this one ended.
		BlendFrom = Pose;
		ShotStart += Shot.Seconds;
	}
	using namespace CinematicEasing;
	return BlendPoses(BlendFrom, PlayerPose, EaseInOutSine(GetPhase(ElapsedSeconds, ShotStart, ReturnSeconds)));
}

FVector FCameraTourMath::GetPawnLocation(const FCameraTourPose& Pose, const FRotator& ArmRelativeRotation)
{
	const FRotator PawnRotation(Pose.Pitch, Pose.Yaw, 0.f);
	// The camera hangs on the spring arm behind the pawn and looks through it. The pawn sits at the pose's height, so
	// to put a ground point at another height in the middle of the screen the pawn slides along the view direction.
	const FVector Forward = (PawnRotation.Quaternion() * ArmRelativeRotation.Quaternion()).GetForwardVector();
	FVector PawnLocation(Pose.Focus.X, Pose.Focus.Y, Pose.PawnHeight);
	if (Forward.Z < -CameraTourMathPrivate::MinDownwardForwardZ)
	{
		const float HeightAbovePawn = Pose.Focus.Z - Pose.PawnHeight;
		PawnLocation.X -= Forward.X * HeightAbovePawn / Forward.Z;
		PawnLocation.Y -= Forward.Y * HeightAbovePawn / Forward.Z;
	}
	return PawnLocation;
}

float FCameraTourMath::GetBarsShown(const float ElapsedSeconds, const float TotalSeconds, const float ReturnSeconds)
{
	using namespace CameraTourMathPrivate;
	using namespace CinematicEasing;
	const float BarsOutSeconds = FMath::Min(BarsOutMaxSeconds, ReturnSeconds);
	const float BarsIn = EaseOutCubic(GetPhase(ElapsedSeconds, 0.f, BarsInSeconds));
	const float BarsOut = EaseInOutSine(GetPhase(ElapsedSeconds, TotalSeconds - BarsOutSeconds, BarsOutSeconds));
	return BarsIn * (1.f - BarsOut);
}

float FCameraTourMath::GetCaptionShown(const float ShotElapsedSeconds, const float ShotSeconds)
{
	using namespace CameraTourMathPrivate;
	using namespace CinematicEasing;
	// In a short shot both fades are shorter, or the caption would never be readable.
	const float ShownSeconds = FMath::Max(ShotSeconds - CaptionFadeInDelaySeconds, 0.f);
	const float Share = FMath::Min(1.f, ShownSeconds / (CaptionFadeInSeconds + CaptionFadeOutSeconds));
	const float FadeOutSeconds = CaptionFadeOutSeconds * Share;
	const float FadeIn = EaseInOutSine(GetPhase(ShotElapsedSeconds, CaptionFadeInDelaySeconds, CaptionFadeInSeconds * Share));
	const float FadeOut = EaseInOutSine(GetPhase(ShotElapsedSeconds, ShotSeconds - FadeOutSeconds, FadeOutSeconds));
	return FadeIn * (1.f - FadeOut);
}

TArray<FCameraTourReveal> FCameraTourMath::GetReveals(const TConstArrayView<FMissionCameraTourShot> Shots)
{
	TArray<FCameraTourReveal> Reveals;
	for (int32 ShotIndex = 0; ShotIndex < Shots.Num(); ++ShotIndex)
	{
		const FMissionCameraTourShot& Shot = Shots[ShotIndex];
		if (Shot.RevealRadius <= 0.f)
		{
			continue;
		}
		const FVector Start = CameraTourMathPrivate::GetFocusAt(Shot, Shot.WayStart);
		const FVector End = CameraTourMathPrivate::GetFocusAt(Shot, Shot.WayEnd);
		// The blend in from the previous shot crosses ground too; a hard cut does not.
		if (ShotIndex > 0 && Shot.BlendInSeconds > 0.f)
		{
			const FMissionCameraTourShot& Previous = Shots[ShotIndex - 1];
			const FVector From = CameraTourMathPrivate::GetFocusAt(Previous, Previous.WayEnd);
			CameraTourMathPrivate::AddRevealsAlongPath(Reveals, From, Start, Shot.RevealRadius);
			CameraTourMathPrivate::AddRevealsAlongPath(Reveals, Start, End, Shot.RevealRadius);
			CameraTourMathPrivate::AddRevealsOfBlend(Reveals, Shot, From);
			continue;
		}
		CameraTourMathPrivate::AddRevealsAlongPath(Reveals, Start, End, Shot.RevealRadius);
	}
	return Reveals;
}
