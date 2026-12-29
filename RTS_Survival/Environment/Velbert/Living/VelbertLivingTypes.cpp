// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertLivingTypes.h"

#include "Components/PrimitiveComponent.h"

namespace VelbertLivingMotionConstants
{
	// Far enough in the past that a run-out or a fade is over.
	constexpr double LongAgoSeconds = 60.0;
	// The shader reads a stop time of 0 as "runs".
	constexpr double SmallestStopTime = 0.001;
}

void FVelbertLivingMotion::Start(UPrimitiveComponent& Mesh, const float PhaseSeconds, const double Now)
{
	M_PhaseSeconds = PhaseSeconds;
	M_StopTime = 0.0;
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::Phase, M_PhaseSeconds);
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::Stop, 0.f);
	SetGlow(Mesh, M_Glow, Now, true);
}

void FVelbertLivingMotion::SetRuns(UPrimitiveComponent& Mesh, const bool bRuns, const double Now, const bool bInstant)
{
	const bool bIsRunning = M_StopTime == 0.0;
	if (bRuns == bIsRunning)
	{
		return;
	}
	if (bRuns)
	{
		// Goes on from the pose in which it stood.
		const double LoopSeconds = VelbertLivingClock::LoopSeconds;
		const double NewPhase = FMath::Fmod(GetMotionTime(Now) + M_PhaseSeconds - Now, LoopSeconds);
		M_PhaseSeconds = static_cast<float>(NewPhase < 0.0 ? NewPhase + LoopSeconds : NewPhase);
		M_StopTime = 0.0;
	}
	else
	{
		// An instant stop holds the pose of this moment; a played one runs out.
		if (bInstant)
		{
			M_PhaseSeconds += static_cast<float>(VelbertLivingMotionConstants::LongAgoSeconds
				- VelbertLivingClock::RunOutSeconds);
		}
		M_StopTime = FMath::Max(bInstant ? Now - VelbertLivingMotionConstants::LongAgoSeconds : Now,
		                        VelbertLivingMotionConstants::SmallestStopTime);
	}
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::Phase, M_PhaseSeconds);
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::Stop, static_cast<float>(M_StopTime));
}

void FVelbertLivingMotion::SetGlow(UPrimitiveComponent& Mesh, const float Glow, const double Now, const bool bInstant)
{
	const double FadeStart = bInstant ? Now - VelbertLivingMotionConstants::LongAgoSeconds : Now;
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::GlowFrom, M_Glow);
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::GlowTo, Glow);
	Mesh.SetCustomPrimitiveDataFloat(VelbertLivingSlots::GlowTime, static_cast<float>(FadeStart));
	M_Glow = Glow;
}

double FVelbertLivingMotion::GetMotionTime(const double Now) const
{
	if (M_StopTime == 0.0 || Now <= M_StopTime)
	{
		return Now;
	}
	const double RunOut = VelbertLivingClock::RunOutSeconds;
	return M_StopTime + RunOut * (1.0 - FMath::Exp(-(Now - M_StopTime) / RunOut));
}

float FVelbertLivingMotion::GetLoopSecond(const double Now) const
{
	return static_cast<float>(FMath::Fmod(GetMotionTime(Now) + M_PhaseSeconds,
	                                      static_cast<double>(VelbertLivingClock::LoopSeconds)));
}
