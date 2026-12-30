// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Rows of the animation textures of the egg, one shape a row (Source/Tools/PurpleDeathBase/egg/build_egg.py). */
struct FPDEggClip
{
	int32 StartRow = 0;
	int32 NumRows = 1;
	bool bLoop = false;

	float GetSeconds() const;
};

namespace PDEggClips
{
	inline constexpr float RowsPerSecond = 20.f;
	inline constexpr int32 NumRows = 220;
	inline constexpr FPDEggClip Regrow{0, 60, false};
	inline constexpr FPDEggClip Idle{60, 80, true};
	inline constexpr FPDEggClip Hatch{140, 58, false};
	inline constexpr FPDEggClip Destroyed{198, 22, false};
}

/**
 * @brief Which shape an egg has at a moment. The material counts on from these values by itself, so they are only sent
 * when something changes. A new clip starts from the shape of that moment, which the material blends away.
 */
struct RTS_SURVIVAL_API FPDEggClock
{
	/** @param Speed 1 = as it was made. @param StartSeconds How far into the clip it begins, in seconds of the clip. */
	void Play(const FPDEggClip& Clip, float Now, float Speed = 1.f, float StartSeconds = 0.f);
	void Freeze(float Row, float Now);

	float GetRow(float Now) const;
	float GetFromRow() const { return M_FromRow; }

	/** @return First row, number of rows, start time, rows a second (0 = stands still on the first row). */
	FVector4 GetClipValues() const;
	/** @return 1 when it loops, the row to blend from, the time at which that blend begins. */
	FVector4 GetBlendValues() const;

private:
	float M_StartRow = 0.f;
	int32 M_NumRows = 1;
	float M_StartTime = 0.f;
	float M_RowsPerSecond = 0.f;
	bool bM_Loop = false;
	float M_FromRow = 0.f;
	float M_BlendStartTime = 0.f;

	void KeepShape(float Now);
};
