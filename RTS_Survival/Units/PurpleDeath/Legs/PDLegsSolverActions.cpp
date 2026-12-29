// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsMath.h"
#include "PDLegsSolver.h"

// What the creature does besides walking: lunge, brace, recoil and death.

namespace PDLegsActionsPrivate
{
	using namespace PDLegsMath;

	constexpr double FoldedReach = 1.1;

	constexpr double SettleHeight = 0.5;

	constexpr double LungeRaiseEnd = 0.34;
	constexpr double LungeHoldEnd = 0.64;
	constexpr double ShortestLunge = 0.25;
	constexpr double LungeRaiseHeight = 0.4;
	constexpr double LungeRaiseOut = 0.5;
	constexpr double LungeRaiseSpread = 0.55;
	constexpr double LungeSpread = 0.06;
	constexpr double LungeReach = 0.9;

	constexpr double BraceDone = 0.93;

	// A pod goes up, so it pushes the creature mostly into the ground.
	constexpr double ThrowPushesDown = 1.1;
	constexpr double ThrowTravel = 0.7;

	constexpr double BellyMovesFor = 3.0;
	constexpr double SinkSeconds = 1.6;
	// Thickness of the highest part, as a share of the leg.
	constexpr double SinkMargin = 0.18;
	// The squad unit takes the body away at 95% of its death clip.
	constexpr double SinkEndShare = 0.94;
}

void FPDLegsSolver::PlayLunge(const FVector& WorldTarget, const double Seconds)
{
	if (GetIsDead() || GetIsGrabbing())
	{
		return;
	}
	if (M_Lunge.bIsActive)
	{
		if (M_Lunge.Elapsed < LungeHitFraction * M_Lunge.Seconds)
		{
			M_Lunge.WorldTarget = WorldTarget;
		}
		return;
	}
	M_Lunge = FLunge();
	M_Lunge.bIsActive = true;
	M_Lunge.WorldTarget = WorldTarget;
	M_Lunge.Seconds = FMath::Max(Seconds, PDLegsActionsPrivate::ShortestLunge);
	PickLungeLegs();
}

void FPDLegsSolver::PickLungeLegs()
{
	using namespace PDLegsActionsPrivate;
	const FVector Direction = GetFlat(M_Motion.ToLocal(M_Lunge.WorldTarget) - M_Rig.HipCentre).GetSafeNormal();
	double Best[2] = {-MAX_dbl, -MAX_dbl};
	if (M_Rig.Legs.Num() < 4)
	{
		return;
	}
	for (int32 Leg = 0; Leg < M_Rig.Legs.Num(); ++Leg)
	{
		const double Facing = FVector::DotProduct(
			GetFlat(M_Rig.Legs[Leg].GetRestTip() - M_Rig.HipCentre).GetSafeNormal(), Direction);
		const int32 Rank = Facing > Best[0] ? 0 : (Facing > Best[1] ? 1 : 2);
		if (Rank == 0)
		{
			Best[1] = Best[0];
			M_Lunge.Legs[1] = M_Lunge.Legs[0];
		}
		if (Rank < 2)
		{
			Best[Rank] = Facing;
			M_Lunge.Legs[Rank] = Leg;
		}
	}
}

FVector FPDLegsSolver::GetPlaceInLunge(const int32 Leg, const double Share) const
{
	using namespace PDLegsActionsPrivate;
	const FPDLeg& RigLeg = M_Rig.Legs[Leg];
	const FPDBodyPose& Body = M_Body.GetPose();
	const FVector Target = Body.ToRest(M_Motion.ToLocal(M_Lunge.WorldTarget));
	const FVector Direction = GetFlat(Target - M_Rig.HipCentre).GetSafeNormal();
	const FVector Outward = GetFlat(RigLeg.GetRestTip() - RigLeg.GetHip()).GetSafeNormal();
	const FVector Raised = RigLeg.GetHip() + FVector(0.0, 0.0, LungeRaiseHeight * RigLeg.Length) +
		(Direction * (1.0 - LungeRaiseSpread) + Outward * LungeRaiseSpread) * (LungeRaiseOut * RigLeg.Length);
	const FVector Side = Outward - Direction * FVector::DotProduct(Outward, Direction);
	const FVector ToTarget = Target + Side * (LungeSpread * RigLeg.Length) - RigLeg.GetHip();
	const FVector Hit = RigLeg.GetHip() + ToTarget.GetClampedToSize(
		RigLeg.MinReach * FoldedReach, LungeReach * RigLeg.Length);
	const double Stab = FMath::Square(Get01(LungeRaiseEnd, LungeHitFraction, Share));
	const FVector Reaching = M_Motion.ToWorld(Body.ToComponent(FMath::Lerp(Raised, Hit, Stab)));
	return FMath::Lerp(M_Feet[Leg].LiftedFrom, Reaching, FMath::SmoothStep(0.0, LungeRaiseEnd * 0.85, Share));
}

void FPDLegsSolver::UpdateLunge(const double Seconds)
{
	using namespace PDLegsActionsPrivate;
	if (not M_Lunge.bIsActive)
	{
		return;
	}
	M_Lunge.Elapsed += Seconds;
	const double Share = M_Lunge.Elapsed / M_Lunge.Seconds;
	for (const int32 Leg : M_Lunge.Legs)
	{
		if (Leg == INDEX_NONE)
		{
			continue;
		}
		FPDFoot& Foot = M_Feet[Leg];
		if (Foot.State != EPDFootState::Lunging && Share < LungeHitFraction * 0.5)
		{
			Foot.LiftedFrom = Foot.Position;
			Foot.State = EPDFootState::Lunging;
			Foot.bNeedsGround = false;
		}
		if (Foot.State != EPDFootState::Lunging)
		{
			continue;
		}
		if (Share < LungeHoldEnd)
		{
			Foot.Position = GetPlaceInLunge(Leg, Share);
			continue;
		}
		Lift(Leg, EPDStepStyle::Settle, M_Motion.ToWorld(GetHome(Leg)), M_Gait.GetSettleSeconds(), SettleHeight);
	}
	if (Share >= 1.0)
	{
		M_Lunge.bIsActive = false;
	}
}

bool FPDLegsSolver::GetIsBraceSettled() const
{
	return bM_IsBraced && M_Brace > PDLegsActionsPrivate::BraceDone;
}

void FPDLegsSolver::PlayRecoil(const double Strength, const FVector& WorldDirection)
{
	const FVector Direction = PDLegsMath::GetFlat(M_Motion.DirectionToLocal(WorldDirection)).GetSafeNormal();
	M_Body.Recoil(Direction.IsZero() ? FVector::BackwardVector : Direction, Strength * M_Tuning.RecoilTravel * M_Rig.Size);
}

void FPDLegsSolver::PlayThrow(const FVector& WorldDirection, const double Seconds)
{
	if (GetIsDead() || GetIsGrabbing())
	{
		return;
	}
	M_ThrowDirection = WorldDirection;
	M_Throw.Start(Seconds);
}

void FPDLegsSolver::UpdateThrow(const double Seconds)
{
	using namespace PDLegsActionsPrivate;
	if (not M_Throw.Update(Seconds))
	{
		return;
	}
	const FVector Forward = GetFlat(M_Motion.DirectionToLocal(M_ThrowDirection)).GetSafeNormal();
	const FVector Push = ((Forward.IsZero() ? FVector::ForwardVector : Forward) * -1.0 -
		FVector(0.0, 0.0, ThrowPushesDown)).GetSafeNormal();
	M_Body.Recoil(Push, ThrowTravel * M_Tuning.RecoilTravel * M_Rig.Size);
}

void FPDLegsSolver::StartDeath(
	const bool bSinksAway, const FVector& WorldPush, const TConstArrayView<FPDHullBall> WorldLoad)
{
	if (GetIsDead() || not bM_HasStarted)
	{
		return;
	}
	StartToppling(WorldPush, WorldLoad);
	M_Throw.Stop();
	M_DeadSeconds = 0.0;
	bM_SinksAway = bSinksAway;
	M_Lunge.bIsActive = false;
	for (FPDFoot& Foot : M_Feet)
	{
		Foot.State = EPDFootState::Dead;
		Foot.bNeedsGround = false;
		Foot.LiftedFrom = Foot.Position;
	}
}

void FPDLegsSolver::StartToppling(const FVector& WorldPush, const TConstArrayView<FPDHullBall> WorldLoad)
{
	using namespace PDLegsActionsPrivate;
	if (M_Rig.Legs.IsEmpty())
	{
		return;
	}
	FPDDeathStart Start;
	if (GetIsGrabbing() && M_Grab.GetPhase() != EPDGrabPhase::Crouch)
	{
		Start = LeaveVehicleDead();
	}
	else
	{
		Start.Pose = M_DrawnBody;
		Start.Ground.Point = M_Body.GetGroundPoint();
		Start.Ground.Normal = M_Body.GetGroundNormal();
		Start.Velocity = M_Motion.DirectionToLocal(GetFlat(M_Motion.Velocity)) / M_Motion.Scale + M_Body.GetSpeed();
	}
	M_Grab.Reset();
	Start.Push = WorldPush.IsNearlyZero() ? Start.Push : M_Motion.DirectionToLocal(WorldPush);
	Start.Gravity /= M_Motion.Scale;
	for (const FPDHullBall& Ball : WorldLoad)
	{
		Start.Load.Add({Start.Pose.ToRest(M_Motion.ToLocal(Ball.Centre)), Ball.Radius / M_Motion.Scale});
	}
	TArray<FVector, TInlineAllocator<8>> Claws;
	for (const FPDFoot& Foot : M_Feet)
	{
		Claws.Add(M_Motion.ToLocal(Foot.Position));
	}
	M_Death.Start(M_Rig, Start, Claws, M_Random);
}

double FPDLegsSolver::GetSink()
{
	using namespace PDLegsActionsPrivate;
	const double SinkEnd = SinkEndShare * M_Tuning.DeathSeconds;
	if (not bM_SinksAway || M_DeadSeconds < SinkEnd - SinkSeconds)
	{
		return 0.0;
	}
	if (M_SinkDepth <= 0.0)
	{
		M_SinkDepth = SinkMargin * M_Rig.Size + (GetTopples() ? M_Death.GetTop(M_Rig) : M_Rig.Size);
	}
	return FMath::Square(Get01(SinkEnd - SinkSeconds, SinkEnd, M_DeadSeconds)) * M_SinkDepth;
}

void FPDLegsSolver::UpdateDeath(const double Seconds)
{
	using namespace PDLegsActionsPrivate;
	M_DeadSeconds += Seconds;
	if (not GetTopples())
	{
		if (M_DeadSeconds < BellyMovesFor || bM_SinksAway)
		{
			UpdateBody(Seconds, false);
		}
		return;
	}
	TArray<FVector, TInlineAllocator<8>> Claws;
	for (const FPDFoot& Foot : M_Feet)
	{
		Claws.Add(M_Motion.ToLocal(Foot.LiftedFrom));
	}
	if (bM_FellOffVehicle)
	{
		UpdateObstacles();
	}
	M_Death.Update(M_Rig, Claws, Seconds);
	M_Death.SetSink(GetSink());
	UpdateFringe(FPDBodyWish(), Seconds);
}
