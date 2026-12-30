// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDEggClock.h"

float FPDEggClip::GetSeconds() const
{
	// A loop also takes the step from its last row back to its first.
	return (bLoop ? NumRows : NumRows - 1) / PDEggClips::RowsPerSecond;
}

void FPDEggClock::Play(const FPDEggClip& Clip, const float Now, const float Speed, const float StartSeconds)
{
	KeepShape(Now);
	const float SafeSpeed = FMath::Max(Speed, KINDA_SMALL_NUMBER);
	M_StartRow = Clip.StartRow;
	M_NumRows = Clip.NumRows;
	M_RowsPerSecond = PDEggClips::RowsPerSecond * SafeSpeed;
	M_StartTime = Now - StartSeconds / SafeSpeed;
	bM_Loop = Clip.bLoop;
}

void FPDEggClock::Freeze(const float Row, const float Now)
{
	KeepShape(Now);
	M_StartRow = FMath::Clamp(Row, 0.f, PDEggClips::NumRows - 1.f);
	M_NumRows = 1;
	M_RowsPerSecond = 0.f;
	M_StartTime = Now;
	bM_Loop = false;
}

float FPDEggClock::GetRow(const float Now) const
{
	const float Rows = FMath::Max(Now - M_StartTime, 0.f) * M_RowsPerSecond;
	const float LastRow = M_NumRows - 1.f;
	// Between the last and the first row of a loop there is no row to name; the last one is next to it.
	return M_StartRow + FMath::Min(bM_Loop ? FMath::Fmod(Rows, static_cast<float>(M_NumRows)) : Rows, LastRow);
}

FVector4 FPDEggClock::GetClipValues() const
{
	return FVector4(M_StartRow, M_NumRows, M_StartTime, M_RowsPerSecond);
}

FVector4 FPDEggClock::GetBlendValues() const
{
	return FVector4(bM_Loop ? 1.0 : 0.0, M_FromRow, M_BlendStartTime, 0.0);
}

void FPDEggClock::KeepShape(const float Now)
{
	M_FromRow = GetRow(Now);
	M_BlendStartTime = Now;
}
