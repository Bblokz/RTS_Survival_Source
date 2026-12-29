// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsSolver.h"

#include "PDLegsMath.h"

namespace PDLegsSolverPrivate
{
	using namespace PDLegsMath;

	constexpr double LongestStep = 0.034;
	constexpr int32 MostSteps = 8;
	// Without an update for longer than this, or moved further than this share of the leg in one update, the claws
	// are set down anew instead of running after the body.
	constexpr double LongestGap = 0.4;
	constexpr double JumpDistance = 0.9;
	constexpr double FastestSpeed = 2500.0;
	constexpr double JumpAngle = UE_DOUBLE_PI / 3.0;

	constexpr double VelocityEase = 24.0;
	constexpr double ClimbEase = 7.0;
	constexpr double AccelerationEase = 12.0;
	// Steps get quicker for the speed the creature is about to have.
	constexpr double SpeedAnticipation = 0.12;
	constexpr double LongestLookAhead = 0.3;

	// Speeds as a share of the leg length per second.
	constexpr double StartSpeed = 0.1;
	constexpr double StopSpeed = 0.035;

	constexpr double GroupSpread = 0.09;
	constexpr double ShortestStanceShare = 0.3;
	constexpr double SmallestStep = 0.03;
	constexpr double YieldSeconds = 0.05;
	constexpr double HomeVariation = 0.025;
	constexpr double FootholdVariation = 0.02;
	constexpr double SwingVariation = 0.06;
	constexpr double HeightVariation = 0.16;
	constexpr double SlowHeight = 0.72;
	constexpr double StretchedReach = 0.955;
	constexpr double FoldedReach = 1.1;
	constexpr double StrayedReach = 1.3;
	constexpr double FootholdReach = 0.94;
	constexpr double NearestToHip = 0.12;

	constexpr double SettleDistance = 0.055;
	constexpr double BracedSettleDistance = 0.03;
	constexpr double SettleHeight = 0.5;
	constexpr double SettleWait = 0.05;
	constexpr double SettlePauseShare = 0.45;
	constexpr double BracedPauseShare = 0.12;
	// Steps into a braced stance are done with a purpose.
	constexpr double BracingHurry = 0.75;

	constexpr double FirstFeelSeconds = 2.0;
	constexpr double ShortestFeelPause = 3.0;
	constexpr double LongestFeelPause = 9.0;
	constexpr double FeelStray = 0.03;
	constexpr double FeelHeight = 0.95;
	constexpr double FeelSwings = 4.4;
	constexpr double FeelWave = 0.07;

	// Shape of a step, as shares of its time: up quickly, across, then straight down.
	constexpr double LiftEnd = 0.36;
	constexpr double StabStart = 0.62;
	constexpr double SinkBeforeStab = 0.3;
	constexpr double CrossStart = 0.07;
	constexpr double CrossEnd = 0.86;
	constexpr double ReachPast = 0.05;
	constexpr double ReachPastStart = 0.55;
	constexpr double StabPower = 2.0;
	constexpr double HeightPerRise = 0.35;
	constexpr double AimEnd = 0.9;
	constexpr double AimEase = 5.0;
	constexpr double AimAgainUntil = 0.5;
	constexpr double AimAgainPause = 0.15;
	constexpr double AimAgainDistance = 0.1;
	constexpr double HurryFactor = 3.0;
	// A claw in the air comes down this much quicker when its neighbour is at the end of its reach.
	constexpr double NeighbourHurry = 1.6;
	constexpr double HoldBodyFrom = 0.25;

	constexpr double BraceEase = 7.0;

}

void FPDCreatureMotion::Restart(const FTransform& Component)
{
	*this = FPDCreatureMotion();
	Location = Component.GetLocation();
	Rotation = Component.GetRotation();
	Scale = FMath::Max(Component.GetScale3D().X, UE_DOUBLE_KINDA_SMALL_NUMBER);
}

void FPDCreatureMotion::Update(const FTransform& Component, const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	const FVector NewLocation = Component.GetLocation();
	const FQuat NewRotation = Component.GetRotation();
	const FVector OldHeading = Rotation.RotateVector(FVector::ForwardVector);
	const FVector NewHeading = NewRotation.RotateVector(FVector::ForwardVector);
	const double Yaw = FMath::Atan2(OldHeading.X * NewHeading.Y - OldHeading.Y * NewHeading.X,
		OldHeading.X * NewHeading.X + OldHeading.Y * NewHeading.Y);
	const double VelocityShare = 1.0 - FMath::Exp(-VelocityEase * Seconds);
	const FVector OldVelocity = Velocity;
	const FVector Travel = NewLocation - Location;
	Velocity += (GetFlat(Travel) / Seconds - GetFlat(Velocity)) * VelocityShare;
	// Units are lifted onto a kerb in one frame. That is no speed the legs have to keep up with.
	Velocity.Z += (Travel.Z / Seconds - Velocity.Z) * (1.0 - FMath::Exp(-ClimbEase * Seconds));
	VerticalStep = Travel.Z - Velocity.Z * Seconds;
	YawRate += (Yaw / Seconds - YawRate) * VelocityShare;
	Acceleration += (GetFlat(Velocity - OldVelocity) / Seconds - Acceleration) * (1.0 - FMath::Exp(-AccelerationEase * Seconds));
	Location = NewLocation;
	Rotation = NewRotation;
}

FVector FPDCreatureMotion::Predict(const FVector& LocalPoint, const double SecondsAhead) const
{
	using namespace PDLegsSolverPrivate;
	// A creature that brakes gets less far; it does not walk back.
	FVector MeanVelocity = Velocity + GetFlat(Acceleration) * (0.5 * FMath::Min(SecondsAhead, LongestLookAhead));
	if (FVector::DotProduct(MeanVelocity, Velocity) < 0.0)
	{
		MeanVelocity = FVector::ZeroVector;
	}
	const FQuat Turn(FVector::UpVector, YawRate * SecondsAhead);
	const FQuat HalfTurn(FVector::UpVector, 0.5 * YawRate * SecondsAhead);
	return Location + HalfTurn.RotateVector(MeanVelocity) * SecondsAhead +
		Turn.RotateVector(Rotation.RotateVector(LocalPoint * Scale));
}

void FPDLegsSolver::Init(FPDLegRig InRig, const FPDLegsTuning& InTuning, const uint32 Seed)
{
	*this = FPDLegsSolver();
	M_Rig = MoveTemp(InRig);
	M_Tuning = InTuning;
	M_Random = FPDLegsRandom(Seed);
	bM_IsReady = M_Rig.Body != INDEX_NONE;
}

void FPDLegsSolver::SetIsFar(const bool bIsFar)
{
	bM_ComesFromFar |= bM_IsFar && not bIsFar;
	bM_IsFar = bIsFar;
}

bool FPDLegsSolver::GetHasToRestart(const FTransform& Component, const double Seconds) const
{
	using namespace PDLegsSolverPrivate;
	if (GetIsDead() || GetIsGrabbing())
	{
		return false;
	}
	if (not bM_HasStarted || bM_ComesFromFar || Seconds > LongestGap)
	{
		return true;
	}
	const double Furthest = FMath::Max(JumpDistance * GetLegLength(), FastestSpeed * Seconds);
	return FVector::DistSquared(Component.GetLocation(), M_Motion.Location) > FMath::Square(Furthest) ||
		(Component.GetRotation().AngularDistance(M_Motion.Rotation) > JumpAngle);
}

void FPDLegsSolver::Restart(const FTransform& Component)
{
	using namespace PDLegsSolverPrivate;
	M_Motion.Restart(Component);
	if (not bM_HasStarted)
	{
		M_Gait.Init(M_Rig, GetLegLength(), M_Tuning, M_Random);
		M_Fringe.Init(M_Rig, M_Random);
		M_Body.Init(M_Rig, M_Tuning, M_Random, M_Motion.Scale);
		M_NextFeelSeconds = FirstFeelSeconds + M_Random.GetBetween(0.0, LongestFeelPause);
		M_LastFirstGroup = M_Random.Get01() < 0.5 ? 0 : 1;
	}
	bM_HasStarted = true;
	bM_ComesFromFar = false;
	bM_IsMoving = false;
	M_StandingSeconds = 0.0;
	M_Lunge.bIsActive = false;
	M_LandingOffset = FVector::ZeroVector;
	M_LandingTurn = FVector::ZeroVector;
	M_LegPoses.SetNum(M_Rig.Legs.Num());
	M_Feet.SetNum(M_Rig.Legs.Num());
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		FPDFoot& Foot = M_Feet[Leg];
		Foot = FPDFoot();
		Foot.HomeOffset = FVector(M_Random.GetSigned(), M_Random.GetSigned(), 0.0) *
			(HomeVariation * M_Tuning.Variation * M_Rig.Legs[Leg].Length);
		Foot.Position = M_Motion.ToWorld(GetHome(Leg));
		Foot.Target = Foot.Position;
		Foot.Foothold = Foot.Position;
		Foot.bNeedsGround = not bM_IsFar;
	}
	MeasureSpeed();
}

void FPDLegsSolver::GetGroundQuestions(TArray<FPDGroundQuestion>& OutQuestions) const
{
	OutQuestions.Reset();
	const double Look = M_Tuning.LookForGround * GetLegLength();
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		const FPDFoot& Foot = M_Feet[Leg];
		if (not Foot.bNeedsGround)
		{
			continue;
		}
		FPDGroundQuestion& Question = OutQuestions.AddDefaulted_GetRef();
		Question.Leg = Leg;
		Question.From = Foot.Foothold + FVector(0.0, 0.0, Look);
		Question.To = Foot.Foothold - FVector(0.0, 0.0, Look);
	}
}

void FPDLegsSolver::AnswerGround(const int32 Leg, const bool bHasGround, const FVector& Ground)
{
	if (not M_Feet.IsValidIndex(Leg))
	{
		return;
	}
	FPDFoot& Foot = M_Feet[Leg];
	Foot.bNeedsGround = false;
	if (bHasGround)
	{
		Foot.Foothold.Z = Ground.Z;
	}
	if (Foot.State == EPDFootState::Planted && M_StandingSeconds == 0.0 && not bM_IsMoving)
	{
		// Just set down by a restart, not drawn yet.
		Foot.Position = Foot.Foothold;
		Foot.Target = Foot.Foothold;
	}
}

void FPDLegsSolver::Update(const FTransform& Component, const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	if (not bM_HasStarted)
	{
		return;
	}
	if (M_StandingSeconds == 0.0 && not bM_IsMoving && not GetIsGrabbing() && M_Motion.Velocity.IsZero())
	{
		// First update after a restart: the body is where the claws want it, without easing into it.
		UpdateBody(0.0, true);
	}
	M_Component = Component;
	if (Seconds > UE_DOUBLE_KINDA_SMALL_NUMBER)
	{
		UpdateGrabbedHull(Seconds);
		ChangeGrabPhase(Component, Seconds);
		const FTransform Place = GetPlaceToFollow(Component);
		const int32 NumSteps = FMath::Clamp(FMath::CeilToInt32(Seconds / LongestStep), 1, MostSteps);
		const FVector FromLocation = M_Motion.Location;
		const FQuat FromRotation = M_Motion.Rotation;
		for (int32 StepIndex = 1; StepIndex <= NumSteps; ++StepIndex)
		{
			const double Share = static_cast<double>(StepIndex) / NumSteps;
			const FTransform Between(FQuat::Slerp(FromRotation, Place.GetRotation(), Share),
				FMath::Lerp(FromLocation, Place.GetLocation(), Share), Place.GetScale3D());
			M_Motion.Update(Between, Seconds / NumSteps);
			Step(Seconds / NumSteps);
		}
	}
	PoseLegs();
}

void FPDLegsSolver::Step(const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	MeasureSpeed();
	if (GetIsDead())
	{
		UpdateDeath(Seconds);
		return;
	}
	if (GetIsGrabbing() && M_Grab.GetPhase() != EPDGrabPhase::Crouch)
	{
		StepGrab(Seconds);
		return;
	}
	for (FPDFoot& Foot : M_Feet)
	{
		Foot.PlantedSeconds = Foot.State == EPDFootState::Planted ? Foot.PlantedSeconds + Seconds : 0.0;
	}
	UpdateWalk(Seconds);
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		if (M_Feet[Leg].State == EPDFootState::Swinging)
		{
			UpdateSwing(Leg, Seconds);
		}
	}
	UpdateLunge(Seconds);
	UpdateThrow(Seconds);
	UpdateBody(Seconds, false);
	if (GetIsGrabbing())
	{
		StepGrab(Seconds);
	}
}

void FPDLegsSolver::MeasureSpeed()
{
	M_Speed = GetFastestFoot();
	M_Timing = M_Gait.GetTiming(GetSpeedSoon());
}

double FPDLegsSolver::GetFastestFoot() const
{
	double Fastest = M_Motion.Velocity.Size2D();
	const FVector LocalVelocity = M_Motion.DirectionToLocal(M_Motion.Velocity);
	for (const FPDLeg& Leg : M_Rig.Legs)
	{
		const FVector Arm = Leg.GetRestTip() * M_Motion.Scale;
		const FVector FootVelocity(LocalVelocity.X - M_Motion.YawRate * Arm.Y, LocalVelocity.Y + M_Motion.YawRate * Arm.X, 0.0);
		Fastest = FMath::Max(Fastest, FootVelocity.Size());
	}
	return Fastest;
}

double FPDLegsSolver::GetSpeedSoon() const
{
	const double SpeedingUp = FVector::DotProduct(
		M_Motion.Acceleration, PDLegsMath::GetFlat(M_Motion.Velocity).GetSafeNormal());
	return M_Speed + FMath::Max(SpeedingUp, 0.0) * PDLegsSolverPrivate::SpeedAnticipation;
}

FVector FPDLegsSolver::GetHome(const int32 Leg) const
{
	const FPDLeg& RigLeg = M_Rig.Legs[Leg];
	FVector Home = RigLeg.GetRestTip() + M_Feet[Leg].HomeOffset;
	Home.Z = 0.0;
	if (bM_IsBraced)
	{
		Home += PDLegsMath::GetFlat(RigLeg.GetRestTip() - M_Rig.HipCentre).GetSafeNormal() *
			(M_Tuning.BraceWiden * RigLeg.Length);
	}
	return Home;
}

double FPDLegsSolver::GetDistanceFromHome(const int32 Leg) const
{
	return PDLegsMath::GetFlat(M_Feet[Leg].Position - M_Motion.ToWorld(GetHome(Leg))).Size();
}

void FPDLegsSolver::UpdateWalk(const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	const double Speed = M_Speed;
	const double Threshold = (bM_IsMoving ? StopSpeed : StartSpeed) * GetLegLength();
	if (M_Rig.Legs.IsEmpty())
	{
		bM_IsMoving = Speed > Threshold;
		return;
	}
	if (Speed < Threshold)
	{
		bM_IsMoving = false;
		UpdateStanding(Seconds);
		return;
	}
	if (not bM_IsMoving)
	{
		StartWalking(Speed);
	}
	AdvanceCycle(Speed, M_Timing, Seconds);
	LiftDueLegs(Speed, M_Timing);
}

void FPDLegsSolver::StartWalking(const double Speed)
{
	using namespace PDLegsSolverPrivate;
	bM_IsMoving = true;
	M_StandingSeconds = 0.0;
	M_NextFeelSeconds = FirstFeelSeconds + M_Random.GetBetween(0.0, LongestFeelPause);
	// The leg that has been left behind furthest goes first; from an even stance the groups take turns.
	M_LastFirstGroup = 1 - M_LastFirstGroup;
	int32 First = 0;
	double MostBehind = -MAX_dbl;
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		const FVector HomeSoon = M_Motion.Predict(GetHome(Leg), LongestLookAhead);
		const double Behind = GetFlat(HomeSoon - M_Feet[Leg].Position).Size() +
			(Leg % 2 == M_LastFirstGroup ? SettleDistance * GetLegLength() : 0.0);
		if (Behind > MostBehind)
		{
			MostBehind = Behind;
			First = Leg;
		}
	}
	// Its whole group goes with it; the turns of these legs lie closely around each other.
	const double FirstPhase = M_Gait.GetPhase(First, Speed);
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		const double Later = FMath::Frac(M_Gait.GetPhase(Leg, Speed) - FirstPhase + GroupSpread + 1.0);
		M_Feet[Leg].bIsDue = Later < 2.0 * GroupSpread;
	}
	M_Cycle = FMath::Frac(FirstPhase + GroupSpread);
}

void FPDLegsSolver::AdvanceCycle(const double Speed, const FPDGaitTiming& Timing, const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	const double Advance = Seconds / Timing.CycleSeconds;
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		FPDFoot& Foot = M_Feet[Leg];
		const bool bIsItsTurn = FMath::Frac(M_Gait.GetPhase(Leg, Speed) - M_Cycle + 1.0) < Advance;
		// A claw that has only just come down after an early step sits this turn out.
		Foot.bIsDue |= bIsItsTurn && Foot.State == EPDFootState::Planted &&
			Foot.PlantedSeconds > ShortestStanceShare * Timing.StanceSeconds;
	}
	M_Cycle = FMath::Frac(M_Cycle + Advance);
}

int32 FPDLegsSolver::GetNumInAir() const
{
	int32 NumInAir = 0;
	for (const FPDFoot& Foot : M_Feet)
	{
		NumInAir += Foot.State == EPDFootState::Planted ? 0 : 1;
	}
	return NumInAir;
}

bool FPDLegsSolver::GetCanLift(const int32 Leg) const
{
	const int32 NumLegs = M_Feet.Num();
	return M_Feet[Leg].State == EPDFootState::Planted && GetNumInAir() < M_Gait.GetMostInAir() &&
		M_Feet[(Leg + 1) % NumLegs].State == EPDFootState::Planted &&
		M_Feet[(Leg + NumLegs - 1) % NumLegs].State == EPDFootState::Planted;
}

bool FPDLegsSolver::GetHasToYield(const int32 Leg) const
{
	const int32 NumLegs = M_Feet.Num();
	for (const int32 Neighbour : {(Leg + 1) % NumLegs, (Leg + NumLegs - 1) % NumLegs})
	{
		const FPDFoot& Other = M_Feet[Neighbour];
		if (Other.PlantedSeconds > M_Feet[Leg].PlantedSeconds + PDLegsSolverPrivate::YieldSeconds &&
			(GetIsAtEndOfReach(Neighbour) || Other.bIsDue))
		{
			return true;
		}
	}
	return false;
}

bool FPDLegsSolver::GetIsAtEndOfReach(const int32 Leg) const
{
	using namespace PDLegsSolverPrivate;
	if (M_Feet[Leg].State != EPDFootState::Planted)
	{
		return false;
	}
	const FPDLeg& RigLeg = M_Rig.Legs[Leg];
	const FVector Foot = M_Body.GetPose().ToRest(M_Motion.ToLocal(M_Feet[Leg].Position));
	const double Reach = FVector::Dist(Foot, RigLeg.GetHip());
	return Reach > StretchedReach * RigLeg.Length || Reach < FoldedReach * RigLeg.MinReach ||
		GetDistanceFromHome(Leg) > StrayedReach * M_Gait.GetLongestHalfStride();
}

void FPDLegsSolver::LiftDueLegs(const double Speed, const FPDGaitTiming& Timing)
{
	using namespace PDLegsSolverPrivate;
	if (GetNumInAir() >= M_Gait.GetMostInAir())
	{
		return;
	}
	const double Run = FMath::Clamp(Speed / M_Gait.GetRunSpeed(), 0.0, 1.0);
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		FPDFoot& Foot = M_Feet[Leg];
		const bool bWantsToStep = Foot.State == EPDFootState::Planted && (Foot.bIsDue || GetIsAtEndOfReach(Leg));
		if (not bWantsToStep || not GetCanLift(Leg) || GetHasToYield(Leg))
		{
			continue;
		}
		const double SwingSeconds = Timing.SwingSeconds * (1.0 + SwingVariation * M_Tuning.Variation * M_Random.GetSigned());
		const FVector Foothold = ChooseFoothold(Leg, Timing, SwingSeconds);
		if (GetFlat(Foothold - Foot.Position).Size() < SmallestStep * GetLegLength())
		{
			// It keeps its turn until the step is worth it.
			continue;
		}
		Lift(Leg, EPDStepStyle::Walk, Foothold, SwingSeconds, FMath::Lerp(SlowHeight, 1.0, Run));
	}
}

void FPDLegsSolver::UpdateStanding(const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	M_StandingSeconds += Seconds;
	M_SettlePause -= Seconds;
	for (FPDFoot& Foot : M_Feet)
	{
		Foot.bIsDue = false;
	}
	if (M_StandingSeconds < SettleWait || M_Lunge.bIsActive)
	{
		return;
	}
	SettleClaws();
	FeelAround();
}

void FPDLegsSolver::SettleClaws()
{
	using namespace PDLegsSolverPrivate;
	if (M_SettlePause > 0.0)
	{
		return;
	}
	int32 Worst = INDEX_NONE;
	double WorstDistance = (bM_IsBraced ? BracedSettleDistance : SettleDistance) * GetLegLength();
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		const double Distance = GetDistanceFromHome(Leg);
		if (Distance > WorstDistance && GetCanLift(Leg))
		{
			Worst = Leg;
			WorstDistance = Distance;
		}
	}
	if (Worst == INDEX_NONE)
	{
		return;
	}
	const double SwingSeconds = M_Gait.GetSettleSeconds() * M_Random.GetBetween(0.85, 1.15) *
		(bM_IsBraced ? BracingHurry : 1.0);
	Lift(Worst, EPDStepStyle::Settle, M_Motion.ToWorld(GetHome(Worst)), SwingSeconds, SettleHeight);
	M_SettlePause = SwingSeconds * (bM_IsBraced ? BracedPauseShare : SettlePauseShare * M_Random.GetBetween(0.7, 1.4));
}

void FPDLegsSolver::FeelAround()
{
	using namespace PDLegsSolverPrivate;
	if (bM_IsFar || bM_IsBraced || M_Tuning.IdleLife <= 0.f || M_StandingSeconds < M_NextFeelSeconds)
	{
		return;
	}
	const int32 Leg = FMath::Min(static_cast<int32>(M_Random.Get01() * M_Feet.Num()), M_Feet.Num() - 1);
	const bool bAllStand = not M_Feet.ContainsByPredicate([](const FPDFoot& Foot)
	{
		return Foot.State != EPDFootState::Planted;
	});
	if (not bAllStand || not GetCanLift(Leg))
	{
		return;
	}
	const FVector Stray = FVector(M_Random.GetSigned(), M_Random.GetSigned(), 0.0) * (FeelStray * GetLegLength());
	M_Feet[Leg].SideWave = FeelWave * GetLegLength() * (M_Random.Get01() < 0.5 ? -1.0 : 1.0);
	Lift(Leg, EPDStepStyle::Feel, M_Motion.ToWorld(GetHome(Leg)) + Stray,
		M_Gait.GetSettleSeconds() * FeelSwings * M_Random.GetBetween(0.8, 1.3), FeelHeight);
	M_NextFeelSeconds = M_StandingSeconds + M_Random.GetBetween(ShortestFeelPause, LongestFeelPause) / M_Tuning.IdleLife;
}

void FPDLegsSolver::Lift(const int32 Leg, const EPDStepStyle Style, const FVector& Foothold, const double Seconds,
	const double HeightShare)
{
	using namespace PDLegsSolverPrivate;
	FPDFoot& Foot = M_Feet[Leg];
	Foot.State = EPDFootState::Swinging;
	Foot.Style = Style;
	Foot.bIsDue = false;
	Foot.LastAimed = 0.0;
	Foot.LiftedFrom = Foot.Position;
	Foot.Progress = 0.0;
	Foot.SwingSeconds = Seconds;
	Foot.Height = M_Tuning.StepHeight * GetLegLength() * HeightShare *
		(1.0 + HeightVariation * M_Tuning.Variation * M_Random.GetSigned());
	SetFoothold(Foot, Foothold);
	Foot.Target = Foot.Foothold;
	Foot.Stray = FVector(M_Random.GetSigned(), M_Random.GetSigned(), 0.0) *
		(FootholdVariation * M_Tuning.Variation * GetLegLength());
}

FVector FPDLegsSolver::ChooseFoothold(const int32 Leg, const FPDGaitTiming& Timing, const double SecondsToLanding) const
{
	using namespace PDLegsSolverPrivate;
	// Ahead by half of the time that the claw will stand, so that it is in its natural place halfway through.
	const FVector Middle = M_Motion.Predict(GetHome(Leg), SecondsToLanding + 0.5 * Timing.StanceSeconds);
	return KeepWithinReach(Leg, Middle + M_Feet[Leg].Stray, SecondsToLanding);
}

FVector FPDLegsSolver::KeepWithinReach(const int32 Leg, const FVector& Foothold, const double SecondsToLanding) const
{
	using namespace PDLegsSolverPrivate;
	const FPDLeg& RigLeg = M_Rig.Legs[Leg];
	const FVector Home = M_Motion.Predict(GetHome(Leg), SecondsToLanding);
	const double HalfStride = M_Gait.GetLongestHalfStride();
	const FVector Ahead = GetFlat(Foothold - Home).GetClampedToMaxSize(HalfStride);
	const FVector Hip = M_Motion.Predict(RigLeg.GetHip(), SecondsToLanding);
	FVector FromHip = GetFlat(Home + Ahead - Hip);
	const double Longest = FMath::Sqrt(FMath::Max(FMath::Square(FootholdReach * RigLeg.Length) -
		FMath::Square(RigLeg.GetHip().Z), FMath::Square(NearestToHip * RigLeg.Length))) * M_Motion.Scale;
	FromHip = FromHip.GetClampedToSize(NearestToHip * GetLegLength(), Longest);
	return FVector(Hip.X + FromHip.X, Hip.Y + FromHip.Y, Home.Z);
}

void FPDLegsSolver::SetFoothold(FPDFoot& Foot, const FVector& Foothold)
{
	Foot.Foothold = Foothold;
	Foot.bNeedsGround = not bM_IsFar;
}

void FPDLegsSolver::AimAgain(const int32 Leg)
{
	using namespace PDLegsSolverPrivate;
	FPDFoot& Foot = M_Feet[Leg];
	if (Foot.Progress < Foot.LastAimed + AimAgainPause || Foot.Progress > AimAgainUntil ||
		Foot.Style == EPDStepStyle::Feel)
	{
		return;
	}
	const double SecondsLeft = (1.0 - Foot.Progress) * Foot.SwingSeconds;
	const double HalfStance = bM_IsMoving ? 0.5 * M_Timing.StanceSeconds : 0.0;
	const FVector Better = KeepWithinReach(Leg, M_Motion.Predict(GetHome(Leg), SecondsLeft + HalfStance), SecondsLeft);
	if (GetFlat(Better - Foot.Foothold).Size() < AimAgainDistance * GetLegLength())
	{
		return;
	}
	Foot.LastAimed = Foot.Progress;
	const double KnownGround = Foot.Foothold.Z;
	SetFoothold(Foot, FVector(Better.X, Better.Y, KnownGround));
}

double FPDLegsSolver::GetSwingRate(const int32 Leg) const
{
	using namespace PDLegsSolverPrivate;
	const FPDFoot& Foot = M_Feet[Leg];
	const double Rate = 1.0 / Foot.SwingSeconds;
	if (not bM_IsMoving)
	{
		return Rate;
	}
	if (Foot.Style == EPDStepStyle::Feel)
	{
		// The creature walks off while the leg still feels around.
		return Rate * HurryFactor;
	}
	const int32 NumLegs = M_Feet.Num();
	const bool bNeighbourWaits = GetIsAtEndOfReach((Leg + 1) % NumLegs) || GetIsAtEndOfReach((Leg + NumLegs - 1) % NumLegs);
	// A step begun slowly gets quicker when the creature does.
	return FMath::Max(Rate, (1.0 - SwingVariation) / M_Timing.SwingSeconds) *
		(bNeighbourWaits ? NeighbourHurry : 1.0);
}

void FPDLegsSolver::UpdateSwing(const int32 Leg, const double Seconds)
{
	using namespace PDLegsSolverPrivate;
	FPDFoot& Foot = M_Feet[Leg];
	Foot.Progress += Seconds * GetSwingRate(Leg);
	AimAgain(Leg);
	const double AimLeft = FMath::Max(AimEnd - Foot.Progress, UE_DOUBLE_KINDA_SMALL_NUMBER);
	Foot.Target += (Foot.Foothold - Foot.Target) * (1.0 - FMath::Exp(-AimEase * Seconds / (AimLeft * Foot.SwingSeconds)));
	if (Foot.Progress < 1.0)
	{
		Foot.Position = GetPlaceInSwing(Foot);
		return;
	}
	Foot.State = EPDFootState::Planted;
	Foot.Position = Foot.Foothold;
	Foot.Target = Foot.Foothold;
	Foot.bNeedsGround = false;
	M_Body.Land((Foot.Style == EPDStepStyle::Walk ? 1.0 : SettleHeight) / FMath::Max(M_Gait.GetMostInAir(), 1));
}

FVector FPDLegsSolver::GetPlaceInSwing(const FPDFoot& Foot) const
{
	using namespace PDLegsSolverPrivate;
	const double Progress = Foot.Progress;
	const bool bFeels = Foot.Style == EPDStepStyle::Feel;
	const double Across = bFeels ? FMath::SmoothStep(0.08, 0.35, Progress) : FMath::SmoothStep(CrossStart, CrossEnd, Progress);
	const FVector Way = Foot.Target - Foot.LiftedFrom;
	// Up to a kerb before going across, down from one only at the end.
	const double Rise = Way.Z > 0.0 ? FMath::SmoothStep(0.0, 0.42, Progress) : FMath::SmoothStep(0.5, 1.0, Progress);
	const double StabBegin = bFeels ? 0.88 : StabStart;
	const double LiftLeft = 1.0 - Get01(0.0, bFeels ? 0.16 : LiftEnd, Progress);
	const double Stab = Get01(StabBegin, 1.0, Progress);
	// Highest early on; then it already sinks a little on its way to the ground.
	const double Sinking = bFeels ? 0.0 : SinkBeforeStab * FMath::Square(Get01(LiftEnd, 1.0, Progress));
	double Height = (1.0 - LiftLeft * LiftLeft * LiftLeft) * (1.0 - FMath::Pow(Stab, StabPower)) * (1.0 - Sinking);
	FVector Place = Foot.LiftedFrom + GetFlat(Way) * Across;
	if (bFeels)
	{
		// Taps the ground halfway and waves to both sides around it.
		Height *= 1.0 - 0.9 * FMath::Exp(-FMath::Square((Progress - 0.56) / 0.055));
		const FVector Side = FVector(-Way.Y, Way.X, 0.0).GetSafeNormal();
		const double Wave = FMath::Sin(UE_DOUBLE_TWO_PI * 2.0 * Get01(0.16, 0.88, Progress)) * FMath::Sin(UE_DOUBLE_PI * Progress);
		Place += Side * (Foot.SideWave * Wave);
	}
	else
	{
		Place += GetFlat(Way) * (ReachPast * FMath::Sin(UE_DOUBLE_PI * Get01(ReachPastStart, 1.0, Progress)));
	}
	Place.Z = Foot.LiftedFrom.Z + Way.Z * Rise + Height * (Foot.Height + HeightPerRise * FMath::Abs(Way.Z));
	return Place;
}

void FPDLegsSolver::UpdateBody(const double Seconds, const bool bSnap)
{
	using namespace PDLegsSolverPrivate;
	TArray<FPDBodySupport, TInlineAllocator<8>> Supports;
	double WellPlanted = 1.0;
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		const FPDFoot& Foot = M_Feet[Leg];
		FPDBodySupport& Support = Supports.AddDefaulted_GetRef();
		const bool bCarries = Foot.State == EPDFootState::Planted;
		Support.Home = GetHome(Leg);
		Support.bCarries = bCarries;
		const double HoldInAir = Foot.State == EPDFootState::Swinging ? FMath::SmoothStep(HoldBodyFrom, 1.0, Foot.Progress) : 0.0;
		Support.Hold = bCarries ? 1.0 : HoldInAir;
		Support.Claw = M_Motion.ToLocal(Foot.Position);
		// A leg in the air already tells the body about the ground it will land on.
		Support.Foothold = Foot.State == EPDFootState::Swinging ? M_Motion.ToLocal(Foot.Target) :
			(Foot.State == EPDFootState::Lunging ? Support.Home : Support.Claw);
		Support.HeldAt = Foot.State == EPDFootState::Swinging ? Support.Foothold : Support.Claw;
		const bool bStandsWide = bM_IsBraced && bCarries && GetDistanceFromHome(Leg) < 2.0 * BracedSettleDistance * GetLegLength();
		WellPlanted -= bStandsWide ? 0.0 : 1.0 / M_Feet.Num();
	}
	const double WantedBrace = bM_IsBraced && not bM_IsMoving ? FMath::Max(WellPlanted, 0.0) : 0.0;
	M_Brace += (WantedBrace - M_Brace) * (1.0 - FMath::Exp(-BraceEase * Seconds));

	FPDBodyWish Wish;
	Wish.Acceleration = M_Motion.DirectionToLocal(GetFlat(M_Motion.Acceleration));
	Wish.Velocity = M_Motion.DirectionToLocal(GetFlat(M_Motion.Velocity));
	Wish.YawRate = M_Motion.YawRate;
	Wish.Run = FMath::Clamp(M_Speed / M_Gait.GetRunSpeed(), 0.0, 1.0);
	Wish.StandingSeconds = M_StandingSeconds;
	Wish.Brace = M_Brace;
	Wish.Load = M_CarriedWeight;
	Wish.Press = M_Throw.GetPress();
	Wish.bIsStill = not bM_IsMoving;
	Wish.bHasLife = not bM_IsFar;
	Wish.DeadSeconds = M_DeadSeconds;
	Wish.bHasLegs = not M_Rig.Legs.IsEmpty();
	if (M_Lunge.bIsActive)
	{
		Wish.LungeShare = FMath::Min(M_Lunge.Elapsed / M_Lunge.Seconds, 1.0);
		Wish.LungeDirection = GetFlat(M_Motion.ToLocal(M_Lunge.WorldTarget) - M_Rig.HipCentre).GetSafeNormal();
	}
	Wish.Sink = GetSink();
	Wish.VerticalStep = M_Motion.VerticalStep / M_Motion.Scale;
	M_Body.Update(M_Rig, M_Tuning, Supports, Wish, bSnap ? 0.0 : Seconds);
	DrawBody(Seconds);

	UpdateFringe(Wish, Seconds);
}

void FPDLegsSolver::UpdateFringe(const FPDBodyWish& Wish, const double Seconds)
{
	FPDFringeWish FringeWish;
	FringeWish.Velocity = Wish.Velocity / M_Motion.Scale;
	FringeWish.Acceleration = Wish.Acceleration;
	FringeWish.YawRate = Wish.YawRate;
	FringeWish.LungeShare = Wish.LungeShare;
	FringeWish.Squeeze = M_Throw.GetSqueeze();
	FringeWish.TailUp = 0.5 * (Wish.Brace + FMath::Max(Wish.Press, 0.0));
	FringeWish.bIsDead = GetIsDead();
	FringeWish.DeadHead = GetTopples() ? M_Death.GetHeadTurn() : FVector::ZeroVector;
	FringeWish.Body = GetBodyPose();
	M_Fringe.Update(M_Rig, M_Tuning, FringeWish, Seconds);
}

void FPDLegsSolver::PoseLegs()
{
	const FPDBodyPose& Body = GetBodyPose();
	for (int32 Leg = 0; Leg < M_Rig.Legs.Num(); ++Leg)
	{
		if (GetTopples())
		{
			M_Death.PoseLeg(M_Rig.Legs[Leg], Leg, M_LegPoses[Leg]);
			M_Feet[Leg].Position = GetDrawnJoint(Leg, M_Rig.Legs[Leg].NumParts);
			continue;
		}
		M_Rig.Legs[Leg].Solve(Body.ToRest(M_Motion.ToLocal(M_Feet[Leg].Position)), M_LegPoses[Leg]);
	}
}

FVector FPDLegsSolver::GetDrawnJoint(const int32 Leg, const int32 Joint) const
{
	return M_Motion.ToWorld(GetBodyPose().ToComponent(M_LegPoses[Leg].Joints[Joint]));
}
