// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSpineMotion.h"

namespace PurpleDeathSpineMotion
{
	constexpr float ScytheNoticeCm = 2200.f;
	constexpr float QuillNoticeCm = 4200.f;
	constexpr float ScytheMostTurn = 60.f;
	constexpr float QuillMostTurn = 45.f;
	// Degrees per second for every degree it looks beside its aim, and how fast that speed may change.
	constexpr float TurnGain = 2.f;
	constexpr float TurnGainPerSecond = 150.f;
	// It does not follow every step: its own swaying would be lost.
	constexpr float CloseEnoughDegrees = 6.f;
	constexpr float LongestStep = 0.25f;
	constexpr float ShortestTurn = 0.2f;

	constexpr float FlinchApart = 1.f;
	constexpr float FlinchRise = 0.07f;
	constexpr float FlinchFall = 0.4f;
	constexpr float FlinchStrength = 0.8f;
	// Before an attack and after one the flinch gives way within this time.
	constexpr float FlinchGivesWay = 0.12f;
}

float FPurpleDeathSpineMotion::GetNoticeCm(const FPurpleDeathSpine& Spine)
{
	using namespace PurpleDeathSpineMotion;
	if (not Spine.GetStands())
	{
		return 0.f;
	}
	return Spine.Kind == EPurpleDeathSpineKind::Scythe ? ScytheNoticeCm * Spine.GetSize() : QuillNoticeCm;
}

void FPurpleDeathSpineMotion::Tick(const FPurpleDeathSpine& Spine, const float Time, const TOptional<FVector>& Near)
{
	using namespace PurpleDeathSpineMotion;
	const float Seconds = bM_IsKnown ? FMath::Clamp(Time - M_LastTime, 0.f, LongestStep) : 0.f;
	M_LastTime = Time;
	if (not bM_IsKnown)
	{
		bM_IsKnown = true;
		M_Yaw = Spine.GetYaw(Time);
		// Seen first in the middle of an attack: it turns as if it had been there from the start.
		M_TurnedFor = Spine.AttackTime;
		M_TurnFrom = Spine.RestYaw;
		M_TurnStart = Spine.AttackTime;
	}
	if (not Spine.GetStands() || Time >= Spine.DeathTime)
	{
		return;
	}
	const float SinceAttack = Time - Spine.AttackTime;
	if (SinceAttack >= 0.f && SinceAttack < PurpleDeathSpineTimes::AttackEnd)
	{
		TurnToVictim(Spine, Time);
		return;
	}
	if (Spine.GetRestedSeconds(Time) >= 0.f)
	{
		LookAt(Spine, Seconds, Near);
	}
}

void FPurpleDeathSpineMotion::TurnToVictim(const FPurpleDeathSpine& Spine, const float Time)
{
	if (M_TurnedFor != Spine.AttackTime)
	{
		M_TurnedFor = Spine.AttackTime;
		M_TurnFrom = M_Yaw;
		M_TurnStart = Time;
	}
	const float Length = FMath::Max(Spine.AttackTime + PurpleDeathSpineTimes::Turn - M_TurnStart, PurpleDeathSpineMotion::ShortestTurn);
	const float Turned = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Time - M_TurnStart) / Length, 0.f, 1.f));
	M_Yaw = M_TurnFrom + FMath::FindDeltaAngleDegrees(M_TurnFrom, Spine.AttackYaw) * Turned;
	M_DegreesPerSecond = 0.f;
}

void FPurpleDeathSpineMotion::LookAt(const FPurpleDeathSpine& Spine, const float Seconds, const TOptional<FVector>& Near)
{
	using namespace PurpleDeathSpineMotion;
	float Wanted = Spine.GetIdleTurnPerSecond();
	if (Near.IsSet())
	{
		const float Beside = FMath::FindDeltaAngleDegrees(M_Yaw, float((Near.GetValue() - Spine.Location).Rotation().Yaw));
		const float Most = Spine.Kind == EPurpleDeathSpineKind::Scythe ? ScytheMostTurn : QuillMostTurn;
		Wanted = FMath::Abs(Beside) < CloseEnoughDegrees ? 0.f : FMath::Clamp(Beside * TurnGain, -Most, Most);
	}
	M_DegreesPerSecond = FMath::FInterpConstantTo(M_DegreesPerSecond, Wanted, Seconds, TurnGainPerSecond);
	M_Yaw = FRotator::NormalizeAxis(M_Yaw + M_DegreesPerSecond * Seconds);
}

void FPurpleDeathSpineMotion::NoteHurt(const float Time)
{
	if (Time >= M_HurtTime + PurpleDeathSpineMotion::FlinchApart)
	{
		M_HurtTime = Time;
	}
}

float FPurpleDeathSpineMotion::GetHurt(const FPurpleDeathSpine& Spine, const float Time) const
{
	using namespace PurpleDeathSpineMotion;
	const float Since = Time - M_HurtTime;
	const float Rested = Spine.GetRestedSeconds(Time);
	const bool bIsResting = Rested >= 0.f && Spine.GetStands() && not Spine.GetIsDying();
	if (Since <= 0.f || Since >= FlinchRise + FlinchFall || not bIsResting)
	{
		return 0.f;
	}
	const float Rise = FMath::SmoothStep(0.f, FlinchRise, Since);
	const float Fall = 1.f - FMath::SmoothStep(FlinchRise, FlinchRise + FlinchFall, Since);
	const float AfterAttack = FMath::Clamp(Rested / FlinchGivesWay, 0.f, 1.f);
	const float BeforeAttack = Spine.AttackTime > Time ? FMath::Clamp((Spine.AttackTime - Time) / FlinchGivesWay, 0.f, 1.f) : 1.f;
	return Rise * Fall * AfterAttack * BeforeAttack * FlinchStrength;
}

FPurpleDeathSpinePose FPurpleDeathSpineMotion::GetPose(const FPurpleDeathSpine& Spine, const float Time) const
{
	FPurpleDeathSpinePose Pose = FPurpleDeathSpineSet::GetPose(Spine, Time);
	const float Hurt = GetHurt(Spine, Time);
	if (Hurt > 0.f && Pose.Blend <= 0.f)
	{
		Pose.OtherFrame = PurpleDeathSpineFrames::Hurt;
		Pose.Blend = Hurt;
	}
	return Pose;
}
