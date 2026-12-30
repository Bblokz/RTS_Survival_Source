// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDChimneyMotion.h"

bool FPDChimneyPlayed::GetPasses(const FPDChimneyPuff& Puff, const double LoopSeconds) const
{
	if (Puff.Clip != Clip)
	{
		return false;
	}
	const auto Lies = [this](const double Seconds) { return Seconds > From && Seconds <= To; };
	return Lies(Puff.Seconds) || (Clip == EPDChimneyClip::Loop && Lies(Puff.Seconds + LoopSeconds));
}

void FPDChimneyMotion::StartAt(const double Share, const FPDChimneyMotionSettings& Settings)
{
	M_Pose.Row = FMath::Frac(Share) * Settings.LoopRows;
}

bool FPDChimneyMotion::GetIsInSleepClip() const
{
	return M_State != EPDChimneyState::Swaying && M_State != EPDChimneyState::Releasing;
}

EPDChimneyClip FPDChimneyMotion::GetClip() const
{
	if (GetIsInSleepClip())
	{
		return EPDChimneyClip::Sleep;
	}
	return M_State == EPDChimneyState::Releasing ? EPDChimneyClip::Release : EPDChimneyClip::Loop;
}

void FPDChimneyMotion::GoTo(const EPDChimneyState NewState, const int32 FirstRow, const FPDChimneyMotionSettings& Settings)
{
	// The first row of the loop is the first one of the other clips too: from there nothing has to be faded.
	constexpr double SameRows = 0.05;
	const bool bIsAtStart = M_State == EPDChimneyState::Swaying
		&& (M_Pose.Row < SameRows || M_Pose.Row > Settings.LoopRows - SameRows);
	if (not bIsAtStart)
	{
		M_LeavingClip = GetClip();
		M_Pose.LeavingRow = M_Pose.Row;
		M_Fade = 1.0;
	}
	M_Pose.Row = FirstRow;
	M_State = NewState;
}

void FPDChimneyMotion::TakeWish(const FPDChimneyMotionSettings& Settings)
{
	// Two clips can be mixed, not three.
	if (M_Fade > 0.0 || M_State == EPDChimneyState::Dying || M_State == EPDChimneyState::Dead)
	{
		return;
	}
	if (bM_WantsDeath || bM_WantsSleep)
	{
		const EPDChimneyState Wanted = bM_WantsDeath ? EPDChimneyState::Dying : EPDChimneyState::FallingAsleep;
		if (not GetIsInSleepClip())
		{
			GoTo(Wanted, Settings.GetSleepStart(), Settings);
		}
		else if (bM_WantsDeath || M_State == EPDChimneyState::Waking)
		{
			M_State = Wanted;
		}
		return;
	}
	if (M_State == EPDChimneyState::FallingAsleep || M_State == EPDChimneyState::Asleep)
	{
		M_State = EPDChimneyState::Waking;
		return;
	}
	if (bM_WantsRelease && M_State == EPDChimneyState::Swaying)
	{
		bM_WantsRelease = false;
		GoTo(EPDChimneyState::Releasing, Settings.LoopRows, Settings);
	}
}

void FPDChimneyMotion::Advance(const double DeltaTime, const FPDChimneyMotionSettings& Settings)
{
	TakeWish(Settings);
	AdvanceFade(DeltaTime, Settings);
	AdvanceClip(DeltaTime, Settings);
	AdvanceDeath(DeltaTime, Settings);
}

void FPDChimneyMotion::AdvanceFade(const double DeltaTime, const FPDChimneyMotionSettings& Settings)
{
	M_Fade = FMath::Max(M_Fade - DeltaTime / Settings.FadeSeconds, 0.0);
	M_Pose.LeavingShare = static_cast<float>(FMath::SmoothStep(0.0, 1.0, M_Fade));
	if (M_Fade <= 0.0)
	{
		return;
	}
	// The old clip runs on below the new one, or the building would stop for a moment.
	M_Pose.LeavingRow += DeltaTime * Settings.RowsPerSecond;
	if (M_LeavingClip == EPDChimneyClip::Loop)
	{
		M_Pose.LeavingRow = FMath::Fmod(M_Pose.LeavingRow, static_cast<double>(Settings.LoopRows));
		return;
	}
	M_Pose.LeavingRow = FMath::Min(M_Pose.LeavingRow, static_cast<double>(Settings.GetSleepStart() - 1));
}

void FPDChimneyMotion::AdvanceClip(const double DeltaTime, const FPDChimneyMotionSettings& Settings)
{
	const double Rows = DeltaTime * Settings.RowsPerSecond;
	const double SleepStart = Settings.GetSleepStart();
	const double LastRow = Settings.GetLastRow();
	const double ClipStart = M_State == EPDChimneyState::Releasing ? Settings.LoopRows : 0.0;
	M_Played = FPDChimneyPlayed();
	switch (M_State)
	{
	case EPDChimneyState::Swaying:
	case EPDChimneyState::Releasing:
		M_Played.Clip = GetClip();
		M_Played.From = (M_Pose.Row - ClipStart) / Settings.RowsPerSecond;
		M_Pose.Row += Rows;
		M_Played.To = (M_Pose.Row - ClipStart) / Settings.RowsPerSecond;
		break;
	case EPDChimneyState::FallingAsleep:
	case EPDChimneyState::Dying:
		M_Pose.Row = FMath::Min(M_Pose.Row + Rows * (M_State == EPDChimneyState::Dying ? Settings.DeathSpeed : 1.f), LastRow);
		break;
	case EPDChimneyState::Waking:
		M_Pose.Row = FMath::Max(M_Pose.Row - Rows * Settings.WakeSpeed, SleepStart);
		break;
	default:
		break;
	}
	if (M_State == EPDChimneyState::Swaying && M_Pose.Row >= Settings.LoopRows)
	{
		M_Pose.Row = FMath::Fmod(M_Pose.Row, static_cast<double>(Settings.LoopRows));
	}
	// The last row of the release and the first one of the sleep are the first one of the loop.
	const bool bHasReleased = M_State == EPDChimneyState::Releasing && M_Pose.Row >= SleepStart - 1.0;
	const bool bIsAwake = M_State == EPDChimneyState::Waking && M_Pose.Row <= SleepStart;
	if (bHasReleased || bIsAwake)
	{
		M_Pose.Row = bHasReleased ? M_Pose.Row - (SleepStart - 1.0) : 0.0;
		M_State = EPDChimneyState::Swaying;
	}
	if (M_State == EPDChimneyState::FallingAsleep && M_Pose.Row >= LastRow)
	{
		M_State = EPDChimneyState::Asleep;
	}
}

void FPDChimneyMotion::AdvanceDeath(const double DeltaTime, const FPDChimneyMotionSettings& Settings)
{
	if (M_State != EPDChimneyState::Dying)
	{
		return;
	}
	M_DeathSeconds += DeltaTime;
	M_Pose.Wither = static_cast<float>(FMath::SmoothStep(0.0, 1.0, M_DeathSeconds / Settings.WitherSeconds));
	if (M_Pose.Wither >= 1.f && M_Pose.Row >= Settings.GetLastRow())
	{
		M_State = EPDChimneyState::Dead;
	}
}
