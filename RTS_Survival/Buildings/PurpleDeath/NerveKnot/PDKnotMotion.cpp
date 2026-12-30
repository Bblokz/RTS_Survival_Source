// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDKnotMotion.h"

namespace PDKnotMotionPrivate
{
	/** @return The row after some time in one of the two loops, whose last row is the first one again. */
	double RunLoop(const EPDKnotState Loop, const double Row, const double Rows, const FPDKnotMotionSettings& Settings)
	{
		const double Start = Loop == EPDKnotState::Researching ? Settings.ListenRows : 0.0;
		const double Length = (Loop == EPDKnotState::Researching ? Settings.ResearchRows : Settings.ListenRows) - 1.0;
		return Start + FMath::Fmod(Row - Start + Rows, Length);
	}
}

bool FPDKnotAlarm::Feel(const double NewAngle)
{
	const bool bIsNew = not bM_IsActive;
	if (bIsNew)
	{
		M_Angle = NewAngle;
		M_Rise = 0.0;
		M_Fall = 0.0;
		bM_IsActive = true;
	}
	M_WantedAngle = NewAngle;
	M_SinceFelt = 0.0;
	return bIsNew;
}

void FPDKnotAlarm::Advance(const double DeltaTime, const bool bMayHold, const FPDKnotMotionSettings& Settings)
{
	if (not bM_IsActive)
	{
		return;
	}
	// The light runs 27 times along the cords in 20 s (1.35 a second in knot.hlsl), so these can be taken off without a jump.
	constexpr double WholeRuns = 20.0;
	// The last feeler has come to rest: its fall of 1.6 s starts up to 1.3 s after that of the cords.
	constexpr double FallSeconds = 3.0;
	constexpr double FeltAgainSpeed = 2.0;
	M_Rise += DeltaTime;
	if (M_Rise > 2.0 * WholeRuns)
	{
		M_Rise -= WholeRuns;
	}
	M_SinceFelt += DeltaTime;
	const bool bHolds = bMayHold && M_SinceFelt <= Settings.AlarmHoldSeconds;
	M_Fall = bHolds ? FMath::Max(M_Fall - FeltAgainSpeed * DeltaTime, 0.0) : M_Fall + DeltaTime;
	const double Way = FMath::FindDeltaAngleRadians(M_Angle, M_WantedAngle);
	const double MostTurn = FMath::DegreesToRadians(Settings.AlarmTurnDegreesPerSecond) * DeltaTime;
	M_Angle = FMath::UnwindRadians(M_Angle + FMath::Clamp(Way, -MostTurn, MostTurn));
	bM_IsActive = M_Fall < FallSeconds;
}

void FPDKnotMotion::StartAt(const double Share, const FPDKnotMotionSettings& Settings)
{
	M_Pose.Row = FMath::Frac(Share) * (Settings.ListenRows - 1);
}

bool FPDKnotMotion::FeelEnemy(const double Angle)
{
	return GetIsAwake() && not bM_WantsSleep && not bM_WantsDeath && M_Alarm.Feel(Angle);
}

void FPDKnotMotion::GoTo(const EPDKnotState NewState, const int32 FirstRow, const FPDKnotMotionSettings& Settings)
{
	// Falling asleep begins with the first row of listening: from there nothing has to be faded.
	constexpr double SameRows = 0.05;
	const bool bIsAtStart = NewState != EPDKnotState::Researching && M_State == EPDKnotState::Listening
		&& (M_Pose.Row < SameRows || M_Pose.Row > Settings.ListenRows - 1 - SameRows);
	if (not bIsAtStart)
	{
		M_LeavingState = M_State;
		M_Pose.LeavingRow = M_Pose.Row;
		M_Fade = 1.0;
	}
	M_Pose.Row = FirstRow;
	M_State = NewState;
}

void FPDKnotMotion::TakeWish(const FPDKnotMotionSettings& Settings)
{
	// Two clips can be mixed, not three.
	if (M_Fade > 0.0 || M_State == EPDKnotState::Dying || M_State == EPDKnotState::Dead)
	{
		return;
	}
	if (bM_WantsDeath || bM_WantsSleep)
	{
		const EPDKnotState Wanted = bM_WantsDeath ? EPDKnotState::Dying : EPDKnotState::FallingAsleep;
		if (GetIsAwake())
		{
			GoTo(Wanted, Settings.GetSleepStart(), Settings);
		}
		else if (bM_WantsDeath || M_State == EPDKnotState::Waking)
		{
			M_State = Wanted;
		}
		return;
	}
	if (M_State == EPDKnotState::FallingAsleep || M_State == EPDKnotState::Asleep)
	{
		M_State = EPDKnotState::Waking;
		return;
	}
	if (GetIsAwake() && bM_WantsResearch != (M_State == EPDKnotState::Researching))
	{
		GoTo(bM_WantsResearch ? EPDKnotState::Researching : EPDKnotState::Listening, bM_WantsResearch ? Settings.ListenRows : 0, Settings);
	}
}

void FPDKnotMotion::Advance(const double DeltaTime, const FPDKnotMotionSettings& Settings)
{
	TakeWish(Settings);
	AdvanceFade(DeltaTime, Settings);
	AdvanceClip(DeltaTime, Settings);
	AdvanceDeath(DeltaTime, Settings);
	M_Alarm.Advance(DeltaTime, GetIsAwake() && not bM_WantsSleep && not bM_WantsDeath, Settings);
}

void FPDKnotMotion::AdvanceFade(const double DeltaTime, const FPDKnotMotionSettings& Settings)
{
	// A death waits for a fade that has begun, so that fade hurries.
	constexpr double DeathHurry = 4.0;
	const double Speed = bM_WantsDeath && M_State != EPDKnotState::Dying ? DeathHurry : 1.0;
	M_Fade = FMath::Max(M_Fade - Speed * DeltaTime / Settings.FadeSeconds, 0.0);
	M_Pose.LeavingShare = static_cast<float>(FMath::SmoothStep(0.0, 1.0, M_Fade));
	if (M_Fade > 0.0)
	{
		// The old clip runs on below the new one, or the building would stop for a moment.
		M_Pose.LeavingRow = PDKnotMotionPrivate::RunLoop(M_LeavingState, M_Pose.LeavingRow, DeltaTime * Settings.RowsPerSecond, Settings);
	}
}

void FPDKnotMotion::AdvanceClip(const double DeltaTime, const FPDKnotMotionSettings& Settings)
{
	const double Rows = DeltaTime * Settings.RowsPerSecond;
	const double SleepStart = Settings.GetSleepStart();
	const double LastRow = Settings.GetLastRow();
	switch (M_State)
	{
	case EPDKnotState::Listening:
	case EPDKnotState::Researching:
		M_Pose.Row = PDKnotMotionPrivate::RunLoop(M_State, M_Pose.Row, Rows, Settings);
		break;
	case EPDKnotState::FallingAsleep:
	case EPDKnotState::Dying:
		M_Pose.Row = FMath::Min(M_Pose.Row + Rows * (M_State == EPDKnotState::Dying ? Settings.DeathSpeed : 1.f), LastRow);
		break;
	case EPDKnotState::Waking:
		M_Pose.Row = FMath::Max(M_Pose.Row - Rows * Settings.WakeSpeed, SleepStart);
		break;
	default:
		break;
	}
	if (M_State == EPDKnotState::FallingAsleep && M_Pose.Row >= LastRow)
	{
		M_State = EPDKnotState::Asleep;
	}
	if (M_State == EPDKnotState::Waking && M_Pose.Row <= SleepStart)
	{
		M_Pose.Row = 0.0;
		M_State = EPDKnotState::Listening;
	}
}

void FPDKnotMotion::AdvanceDeath(const double DeltaTime, const FPDKnotMotionSettings& Settings)
{
	if (M_State != EPDKnotState::Dying)
	{
		return;
	}
	M_DeathSeconds += DeltaTime;
	M_Pose.Wither = static_cast<float>(FMath::SmoothStep(0.0, 1.0, M_DeathSeconds / Settings.WitherSeconds));
	if (M_Pose.Wither >= 1.f && M_Pose.Row >= Settings.GetLastRow())
	{
		M_State = EPDKnotState::Dead;
	}
}
