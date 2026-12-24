// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "LocationIntroTypes.h"
#include "RTS_Survival/GameUI/CinematicOverlay/CinematicEasing.h"

/** Camera move of a location intro as pure functions of time; shared by the single-player session and the co-op films. */
struct FLocationIntroCamera
{
	/** @return How far along CameraOffset the camera pawn is, 0..1. */
	static float GetDriftAlpha(const float ElapsedSeconds, const float DurationSeconds)
	{
		return CinematicEasing::EaseInOutSine(CinematicEasing::GetPhase(ElapsedSeconds, 0.f, DurationSeconds));
	}

	/**
	 * @brief Turn of the camera pawn on top of its start rotation.
	 * @param Pan How far it turns and whether it turns back.
	 * @param ElapsedSeconds Seconds since the intro began.
	 * @param DurationSeconds Length of the intro.
	 * @return The rotation to add.
	 */
	static FRotator GetPanOffset(const FLocationIntroPanSettings& Pan, const float ElapsedSeconds,
	                             const float DurationSeconds)
	{
		// The pan always keeps some time to turn out before it turns back.
		constexpr float MaxReturnShareOfDuration = 0.8f;
		using namespace CinematicEasing;
		if (not Pan.bReturnToStartRotation)
		{
			const float PanAmount = EaseInOutSine(GetPhase(ElapsedSeconds, 0.f, DurationSeconds));
			return FRotator(Pan.PitchDegrees * PanAmount, Pan.YawDegrees * PanAmount, 0.f);
		}
		const float ReturnSeconds = FMath::Min(Pan.ReturnSeconds, DurationSeconds * MaxReturnShareOfDuration);
		const float TurnOutSeconds = DurationSeconds - ReturnSeconds;
		const float TurnOut = EaseInOutSine(GetPhase(ElapsedSeconds, 0.f, TurnOutSeconds));
		const float TurnBack = EaseInOutSine(GetPhase(ElapsedSeconds, TurnOutSeconds, ReturnSeconds));
		const float PanAmount = TurnOut * (1.f - TurnBack);
		return FRotator(Pan.PitchDegrees * PanAmount, Pan.YawDegrees * PanAmount, 0.f);
	}
};
