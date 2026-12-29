// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsDeath.h"

#include "PDLegsMath.h"

namespace PDLegsDeathPrivate
{
	using namespace PDLegsMath;

	// Legs of this length die at normal speed.
	constexpr double UsualLength = 190.0;
	constexpr double UsualGravity = 980.0;
	// 0.5 is the time that a fall takes; heavy creatures also fight it longer.
	constexpr double Slowness = 0.72;
	constexpr double LongestSubStep = 1.0 / 180.0;
	constexpr double MostSubSteps = 24.0;

	// Which side it falls to: where the hit pushed it, else its own mind, and partly the way it was running.
	constexpr double RunCounts = 0.9;
	constexpr double FastRun = 0.6;
	constexpr double LoadCounts = 1.1;
	constexpr double LoadShare = 0.3;
	constexpr double RunCarriesOn = 0.4;
	constexpr double Tilt = 0.9;
	// It has lost its balance: something keeps turning it over until its weight does, in radians per second squared.
	constexpr double Topple = 3.6;
	constexpr double TopplesUntil = 1.15;

	// Times in shares of the tempo, in seconds for a creature of the usual size.
	constexpr double FirstYield = 0.26;
	constexpr double LastYield = 0.62;
	constexpr double YieldDisorder = 0.08;
	constexpr double ShortestYield = 0.16;
	constexpr double LongestYield = 0.3;
	constexpr double ShortestFold = 0.65;
	constexpr double LongestFold = 1.05;
	constexpr double LetGoStrength = 0.25;
	constexpr double LetGoRoll = 1.0;
	constexpr double StaggerStart = 0.03;
	constexpr double StaggerEnd = 0.25;
	constexpr double StaggerReach = 0.24;
	constexpr double StaggerHeight = 0.12;
	constexpr double LiesAfter = 3.4;
	constexpr double StillAfter = 4.6;
	constexpr double CalmsFrom = 1.9;
	constexpr double SlowsFrom = 2.4;
	constexpr double FirstTwitch = 1.7;
	constexpr double LastTwitch = 3.0;
	constexpr double TwitchChance = 0.4;
	constexpr double TwitchSwing = 0.13;
	constexpr double TwitchKick = 0.055;
	constexpr double SecondKick = 0.3;
	constexpr double SecondKickSize = 0.55;

	// A leg carries its share of the weight and pushes back harder when it is pressed together, up to a limit.
	constexpr double LegStiffness = 420.0;
	constexpr double LegDamping = 16.0;
	constexpr double LegGrip = 9.0;
	constexpr double StrongestLeg = 2.6;
	// The knees buckle: share of the height that the hips lose before the legs give way, most on the side it falls to.
	constexpr double SagBehind = 0.1;
	constexpr double SagInFront = 0.38;
	// Legs bunch up under the body and keep it off the ground by this many times the thickness of its trunk.
	constexpr double LeastBunch = 0.95;
	constexpr double MostBunch = 1.95;
	constexpr double BunchStart = 0.9;
	constexpr double BunchEnd = 1.4;

	constexpr double Bounce = 0.16;
	constexpr double SlowestBounce = 60.0;
	constexpr double Friction = 0.65;
	constexpr int32 ContactRounds = 6;
	constexpr double PushOut = 0.22;
	// How a body slides over a roof: its pull to the side as a share of its weight, and how the vehicle drags it along.
	constexpr double RoofPull = 0.55;
	constexpr double RoofDrag = 1.5;
	// Room for the curled legs between the body and the vehicle, as a share of a ball.
	constexpr double ObstacleRoom = 1.25;
	constexpr double FrictionWhileHanging = 0.06;
	constexpr double LongestHanging = 5.0;
	// Hips this high above the ground, as a share of the legs, are no way to lie.
	constexpr double LiesLow = 0.3;
	constexpr double TipsOver = 2.6;
	constexpr double ObstaclePushOut = 0.08;
	constexpr double AirDrag = 0.25;
	constexpr double RollDrag = 2.6;
	constexpr double LateDrag = 9.0;

	// The curl, in shares of the leg.
	constexpr double CurlInLeast = 0.02;
	constexpr double CurlInMost = 0.2;
	constexpr double CurlDownLeast = 0.34;
	constexpr double CurlDownMost = 0.46;
	constexpr double CurlTwist = 0.35;
	// Nearer than this multiple of its shortest reach a leg would turn its knee into the body.
	constexpr double NearestCurl = 1.5;
	constexpr double LooseAtFirst = 0.35;
	constexpr double TightenSeconds = 1.1;
	constexpr double PartDelay = 0.12;

	constexpr double KneeThickness = 0.055;
	constexpr double ClawThickness = 0.01;
	constexpr double ThicknessEase = 0.35;
	constexpr double GroundTurnEase = 1.6;
	constexpr int32 LiftRounds = 3;
	constexpr double Steepest = 0.97;
	constexpr double FastestLift = 16.0;

	constexpr double HeadLoll = 0.3;
	constexpr double LollStart = 0.5;
	constexpr double LollEnd = 1.35;

	double Ease(const double Low, const double High, const double Value)
	{
		return FMath::SmoothStep(Low, High, Value);
	}

	FQuat MakeTurn(const FVector& TurnVector)
	{
		const double Angle = TurnVector.Size();
		return Angle > UE_DOUBLE_SMALL_NUMBER ? FQuat(TurnVector / Angle, Angle) : FQuat::Identity;
	}

	/** @return A kick: up at once, then slowly back. */
	double GetKick(const double Seconds, const double KickSeconds)
	{
		const double Share = Seconds / KickSeconds;
		return Share > 0.0 ? Share * FMath::Exp(1.0 - Share) : 0.0;
	}
}

void FPDLegsDeath::Start(const FPDLegRig& Rig, const FPDDeathStart& Start, const TConstArrayView<FVector> Claws,
	FPDLegsRandom& Random)
{
	using namespace PDLegsDeathPrivate;
	*this = FPDLegsDeath();
	M_Pose = Start.Pose;
	M_Ground = Start.Ground;
	M_Gravity = Start.Gravity;
	M_Tempo = FMath::Pow(Rig.Size * UsualGravity / (UsualLength * Start.Gravity), Slowness);
	M_Hull = Rig.Hull;
	Weigh(Rig.HipCentre);
	M_Hull.Add({Rig.HipCentre, 0.0});
	M_Bunch = M_Hull.Num() - 1;
	M_BunchRadius = Random.GetBetween(LeastBunch, MostBunch) * GetTrunkRadius(Rig);
	// The load is stopped by the ground but does not count as weight.
	M_Hull.Append(Start.Load);

	ChooseSide(Rig, Start, Claws, Random);
	M_Legs.SetNum(Rig.Legs.Num());
	for (int32 Leg = 0; Leg < M_Legs.Num(); ++Leg)
	{
		PrepareLeg(Rig.Legs[Leg], M_Legs[Leg], Claws[Leg], Rig.HipCentre, Random);
	}
	if (not Start.bIsOnVehicle)
	{
		Stagger(Claws, Rig.Size);
	}
	for (int32 Leg = 0; Leg < FMath::Min(M_Legs.Num(), Start.IsLoose.Num()); ++Leg)
	{
		M_Legs[Leg].YieldsAt = Start.IsLoose[Leg] ? -1.0 : M_Legs[Leg].YieldsAt;
	}

	M_Rotation = Start.Pose.Rotation;
	M_Centre = Start.Pose.ToComponent(M_RestCentre);
	M_Velocity = Start.Velocity * RunCarriesOn;
	M_Spin = FVector::CrossProduct(M_Ground.Normal, M_FallDirection) * (Tilt / M_Tempo);
	M_HeadLoll = HeadLoll * (Random.Get01() < 0.5 ? -1.0 : 1.0) * Random.GetBetween(0.4, 1.0);
}

double FPDLegsDeath::GetTrunkRadius(const FPDLegRig& Rig)
{
	double Nearest = MAX_dbl;
	double Radius = 0.0;
	for (const FPDHullBall& Ball : Rig.Hull)
	{
		const double Distance = FVector::DistSquared(Ball.Centre, Rig.HipCentre);
		Radius = Distance < Nearest ? Ball.Radius : Radius;
		Nearest = FMath::Min(Nearest, Distance);
	}
	return Radius;
}

void FPDLegsDeath::Weigh(const FVector& HipCentre)
{
	double Mass = 0.0;
	for (const FPDHullBall& Ball : M_Hull)
	{
		const double BallMass = Ball.Radius * Ball.Radius * Ball.Radius;
		M_RestCentre += Ball.Centre * BallMass;
		Mass += BallMass;
	}
	M_RestCentre /= FMath::Max(Mass, 1.0);
	// Alive it stood in balance on its legs, whatever hangs on it in front or behind.
	M_RestCentre.X = HipCentre.X;
	M_RestCentre.Y = HipCentre.Y;
	FVector Inertia = FVector::ZeroVector;
	for (const FPDHullBall& Ball : M_Hull)
	{
		const double Share = Ball.Radius * Ball.Radius * Ball.Radius / FMath::Max(Mass, 1.0);
		const FVector Arm = Ball.Centre - M_RestCentre;
		const double Own = 0.4 * Ball.Radius * Ball.Radius;
		Inertia += FVector(Own + Arm.Y * Arm.Y + Arm.Z * Arm.Z, Own + Arm.X * Arm.X + Arm.Z * Arm.Z,
			Own + Arm.X * Arm.X + Arm.Y * Arm.Y) * Share;
	}
	M_InverseInertia = FVector(1.0 / FMath::Max(Inertia.X, 1.0), 1.0 / FMath::Max(Inertia.Y, 1.0),
		1.0 / FMath::Max(Inertia.Z, 1.0));
}

void FPDLegsDeath::ChooseSide(const FPDLegRig& Rig, const FPDDeathStart& Start, const TConstArrayView<FVector> Claws,
	FPDLegsRandom& Random)
{
	using namespace PDLegsDeathPrivate;
	const double Heading = Random.GetBetween(0.0, UE_DOUBLE_TWO_PI);
	const FVector OwnMind(FMath::Cos(Heading), FMath::Sin(Heading), 0.0);
	const FVector Running = GetFlat(Start.Velocity) / (FastRun * Rig.Size);
	const FVector Wanted = Start.Push.IsNearlyZero()
		? OwnMind + Running.GetClampedToMaxSize(1.0) * RunCounts : GetFlat(Start.Push).GetSafeNormal() * 2.0;
	FVector LoadSide = FVector::ZeroVector;
	for (const FPDHullBall& Ball : Start.Load)
	{
		const FVector Side = GetFlat(Start.Pose.Rotation.RotateVector(Ball.Centre - Rig.HipCentre));
		LoadSide = Side.Size() > FMath::Max(LoadShare * Rig.Size, LoadSide.Size()) ? Side : LoadSide;
	}
	LoadSide = LoadSide.GetSafeNormal();
	// It topples over the line between two claws that stand next to each other, so none of its legs is right below it.
	const FVector Middle = Start.Pose.ToComponent(Rig.HipCentre);
	double Best = -MAX_dbl;
	for (int32 Leg = 0; Leg < Claws.Num(); ++Leg)
	{
		const FVector Next = Claws[(Leg + 1) % Claws.Num()];
		const FVector Side = GetFlat((Claws[Leg] + Next) * 0.5 - Middle).GetSafeNormal();
		const double Score = FVector::DotProduct(Side, Wanted) -
			LoadCounts * FMath::Abs(FVector::DotProduct(Side, LoadSide));
		if (Score > Best)
		{
			Best = Score;
			M_FallDirection = Side;
		}
	}
	// Exactly beside its load, so that this lies down flat with it.
	const FVector Beside = M_FallDirection - LoadSide * FVector::DotProduct(M_FallDirection, LoadSide);
	M_FallDirection = Beside.GetSafeNormal();
}

void FPDLegsDeath::PrepareLeg(const FPDLeg& RigLeg, FDeadLeg& Leg, const FVector& Claw, const FVector& HipCentre,
	FPDLegsRandom& Random)
{
	using namespace PDLegsDeathPrivate;
	Leg.Claw = Claw;
	Leg.HipHeight = M_Ground.GetHeight(M_Pose.ToComponent(RigLeg.GetHip()));
	const FVector Outward = GetFlat(M_Pose.ToComponent(RigLeg.GetHip()) - M_Pose.ToComponent(HipCentre)).GetSafeNormal();
	const double Behind = 0.5 - 0.5 * FVector::DotProduct(Outward, M_FallDirection);
	Leg.Sag = Leg.HipHeight * FMath::Lerp(SagInFront, SagBehind, Behind);
	Leg.YieldsAt = M_Tempo * (FMath::Lerp(FirstYield, LastYield, Behind) + YieldDisorder * Random.GetSigned());
	Leg.YieldSeconds = M_Tempo * Random.GetBetween(ShortestYield, LongestYield);
	Leg.FoldSeconds = M_Tempo * Random.GetBetween(ShortestFold, LongestFold);
	Leg.TwitchAt = M_Tempo * Random.GetBetween(FirstTwitch, LastTwitch);
	Leg.TwitchSize = Random.Get01() < TwitchChance ? TwitchSwing * RigLeg.Length * Random.GetBetween(0.6, 1.0) : 0.0;

	const FQuat Twist(FVector::UpVector, CurlTwist * Random.GetSigned());
	const FVector RestOutward = Twist.RotateVector(GetFlat(RigLeg.GetRestTip() - RigLeg.GetHip()).GetSafeNormal());
	const FVector Curl = RestOutward * -Random.GetBetween(CurlInLeast, CurlInMost) -
		FVector(0.0, 0.0, Random.GetBetween(CurlDownLeast, CurlDownMost));
	Leg.Curl = RigLeg.GetHip() + (Curl * RigLeg.Length).GetClampedToSize(NearestCurl * RigLeg.MinReach, RigLeg.Length);
}

void FPDLegsDeath::Stagger(const TConstArrayView<FVector> Claws, const double LegLength)
{
	using namespace PDLegsDeathPrivate;
	int32 Catcher = INDEX_NONE;
	double Furthest = -MAX_dbl;
	for (int32 Leg = 0; Leg < M_Legs.Num(); ++Leg)
	{
		const double Out = FVector::DotProduct(Claws[Leg], M_FallDirection);
		if (Out > Furthest)
		{
			Furthest = Out;
			Catcher = Leg;
		}
	}
	if (Catcher != INDEX_NONE)
	{
		M_Legs[Catcher].Stagger = M_FallDirection * (StaggerReach * LegLength);
	}
}

void FPDLegsDeath::Update(const FPDLegRig& Rig, const TConstArrayView<FVector> Claws, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	if (GetIsStill() || M_Legs.Num() != Claws.Num())
	{
		return;
	}
	// The ground does not hold a creature that sinks into it.
	M_Sink = 0.0;
	const int32 NumSteps = FMath::CeilToInt32(FMath::Clamp(Seconds / LongestSubStep, 1.0, MostSubSteps));
	// What still rolls is not stopped at once: its time runs out.
	const double Slowed = 1.0 - Ease(SlowsFrom * M_Tempo, LiesAfter * M_Tempo, M_Seconds);
	for (int32 StepIndex = 0; StepIndex < NumSteps && not bM_IsLying; ++StepIndex)
	{
		Simulate(Rig, Slowed * Seconds / NumSteps);
	}
	const bool bWaits = (bM_HangsOnVehicle || bM_StandsOnHead) && M_Seconds > CalmsFrom * M_Tempo && M_HungSeconds < LongestHanging;
	M_HungSeconds += bWaits ? Seconds : 0.0;
	M_Seconds += bWaits ? 0.0 : Seconds;
	bM_IsLying = M_Seconds > LiesAfter * M_Tempo;
	UpdatePose();
	for (int32 Leg = 0; Leg < M_Legs.Num(); ++Leg)
	{
		UpdateLeg(Rig.Legs[Leg], M_Legs[Leg], Claws[Leg], Seconds);
	}
}

bool FPDLegsDeath::GetIsStill() const
{
	return M_Seconds > PDLegsDeathPrivate::StillAfter * M_Tempo;
}

double FPDLegsDeath::GetRoll() const
{
	return FMath::Acos(FMath::Clamp(
		FVector::DotProduct(M_Rotation.RotateVector(FVector::UpVector), M_Ground.Normal), -1.0, 1.0));
}

double FPDLegsDeath::GetTop(const FPDLegRig& Rig) const
{
	double Top = 0.0;
	for (const FPDHullBall& Ball : Rig.Hull)
	{
		Top = FMath::Max(Top, M_Ground.GetHeight(M_Pose.ToComponent(Ball.Centre)) + Ball.Radius);
	}
	for (int32 Leg = 0; Leg < M_Legs.Num(); ++Leg)
	{
		FPDLeg::FPose Pose;
		PoseLeg(Rig.Legs[Leg], Leg, Pose);
		for (int32 Joint = 1; Joint <= Rig.Legs[Leg].NumParts; ++Joint)
		{
			Top = FMath::Max(Top, M_Ground.GetHeight(M_Pose.ToComponent(Pose.Joints[Joint])));
		}
	}
	return Top;
}

FVector FPDLegsDeath::GetHeadTurn() const
{
	using namespace PDLegsDeathPrivate;
	return M_Rotation.UnrotateVector(M_Ground.Normal) * (M_HeadLoll * Ease(LollStart, LollEnd, GetRoll()));
}

void FPDLegsDeath::SetSink(const double Sink)
{
	M_Sink = Sink;
	UpdatePose();
}

void FPDLegsDeath::UpdatePose()
{
	M_Pose.Rotation = M_Rotation;
	M_Pose.Offset = M_Centre - M_Rotation.RotateVector(M_RestCentre - M_Pose.Pivot) - M_Pose.Pivot -
		FVector(0.0, 0.0, M_Sink);
}

void FPDLegsDeath::Simulate(const FPDLegRig& Rig, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	UpdatePose();
	const double Roll = GetRoll();
	M_Hull[M_Bunch].Radius = FMath::Max(M_Hull[M_Bunch].Radius, M_BunchRadius * Ease(BunchStart, BunchEnd, Roll));
	const double Lost = Ease(FirstYield * M_Tempo, LastYield * M_Tempo, M_Seconds) * (1.0 - Ease(0.7 * TopplesUntil, TopplesUntil, Roll));
	M_Spin += FVector::CrossProduct(M_Ground.Normal, M_FallDirection) * (Topple * Lost * Seconds / (M_Tempo * M_Tempo));
	M_Velocity.Z -= M_Gravity * Seconds;
	for (int32 Leg = 0; Leg < M_Legs.Num(); ++Leg)
	{
		PushWithLeg(Rig.Legs[Leg], M_Legs[Leg], Seconds);
	}
	bM_StandsOnHead = not M_Obstacles.IsEmpty() && TipOver(Rig, Seconds);
	const FVector FreeVelocity = M_Velocity;
	HitGround(Seconds);
	const bool bTouches = not (M_Velocity - FreeVelocity).IsNearlyZero();
	const double Late = LateDrag * Ease(CalmsFrom * M_Tempo, LiesAfter * M_Tempo, M_Seconds);
	const double Drag = FMath::Exp(-(AirDrag + (bTouches ? RollDrag + Late : 0.0)) * Seconds / M_Tempo);
	M_Velocity *= Drag;
	M_Spin *= Drag;
	M_Centre += M_Velocity * Seconds;
	M_Rotation = (MakeTurn(M_Spin * Seconds) * M_Rotation).GetNormalized();
}

double FPDLegsDeath::GetStrength(const FDeadLeg& Leg) const
{
	using namespace PDLegsDeathPrivate;
	if (Leg.Folding >= 0.0)
	{
		return 0.0;
	}
	const double Yield = 1.0 - Ease(Leg.YieldsAt, Leg.YieldsAt + Leg.YieldSeconds, M_Seconds);
	const bool bIsStepping = not Leg.Stagger.IsNearlyZero() && M_Seconds < StaggerEnd * M_Tempo;
	return bIsStepping ? 0.0 : Yield;
}

void FPDLegsDeath::PushWithLeg(const FPDLeg& RigLeg, const FDeadLeg& Leg, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	const double Strength = GetStrength(Leg);
	if (Strength <= 0.0)
	{
		return;
	}
	const FVector Hip = M_Pose.ToComponent(RigLeg.GetHip());
	const FVector Arm = Hip - M_Centre;
	const FVector HipVelocity = M_Velocity + FVector::CrossProduct(M_Spin, Arm);
	const double Share = 1.0 / M_Legs.Num();
	const double Weight = M_Gravity * Share;
	const double Stiffness = LegStiffness * Share / (M_Tempo * M_Tempo);
	const double Pressed = Leg.HipHeight - Leg.Sag * Ease(0.0, Leg.YieldsAt, M_Seconds) - M_Ground.GetHeight(Hip);
	const double Push = FMath::Clamp(Weight + Stiffness * Pressed -
		LegDamping * Share / M_Tempo * FVector::DotProduct(HipVelocity, M_Ground.Normal), 0.0, StrongestLeg * Weight);
	const FVector Carried = HipVelocity - (M_Obstacles.IsEmpty() ? FVector::ZeroVector : M_Obstacles[0].Velocity);
	const FVector Sliding = Carried - M_Ground.Normal * FVector::DotProduct(Carried, M_Ground.Normal);
	PushAt(Arm, (M_Ground.Normal * Push - Sliding * (LegGrip * Share / M_Tempo)) * (Strength * Seconds));
}

FVector FPDLegsDeath::GetSpinFrom(const FVector& Torque) const
{
	const FVector Local = M_Rotation.UnrotateVector(Torque);
	return M_Rotation.RotateVector(FVector(
		Local.X * M_InverseInertia.X, Local.Y * M_InverseInertia.Y, Local.Z * M_InverseInertia.Z));
}

void FPDLegsDeath::PushAt(const FVector& Arm, const FVector& Impulse)
{
	M_Velocity += Impulse;
	M_Spin += GetSpinFrom(FVector::CrossProduct(Arm, Impulse));
}

double FPDLegsDeath::GetFeltMass(const FVector& Arm, const FVector& Direction) const
{
	const FVector Spin = GetSpinFrom(FVector::CrossProduct(Arm, Direction));
	return 1.0 / (1.0 + FVector::DotProduct(FVector::CrossProduct(Spin, Arm), Direction));
}

void FPDLegsDeath::HitGround(const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	for (int32 Round = 0; Round < ContactRounds; ++Round)
	{
		for (const FPDHullBall& Ball : M_Hull)
		{
			HitGroundWith(Ball, Round == 0 ? Seconds : 0.0);
		}
	}
	bM_HangsOnVehicle = false;
	for (const FPDDeathObstacle& Obstacle : M_Obstacles)
	{
		for (const FPDHullBall& Ball : M_Hull)
		{
			HitObstacle(Obstacle, Ball, Seconds);
		}
	}
	double Deepest = 0.0;
	for (const FPDHullBall& Ball : M_Hull)
	{
		Deepest = FMath::Max(Deepest, Ball.Radius - M_Ground.GetHeight(M_Pose.ToComponent(Ball.Centre)));
	}
	M_Centre += M_Ground.Normal * (PushOut * Deepest);
}

void FPDLegsDeath::HitGroundWith(const FPDHullBall& Ball, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	const FVector Middle = M_Pose.ToComponent(Ball.Centre);
	if (M_Ground.GetHeight(Middle) > Ball.Radius)
	{
		return;
	}
	const FVector Arm = Middle - M_Ground.Normal * Ball.Radius - M_Centre;
	const FVector Velocity = M_Velocity + FVector::CrossProduct(M_Spin, Arm);
	const double Falling = -FVector::DotProduct(Velocity, M_Ground.Normal);
	if (Falling <= 0.0)
	{
		return;
	}
	const double Back = Seconds > 0.0 && Falling > SlowestBounce ? Bounce : 0.0;
	const double Push = Falling * (1.0 + Back) * GetFeltMass(Arm, M_Ground.Normal);
	PushAt(Arm, M_Ground.Normal * Push);
	const FVector Sliding = Velocity + M_Ground.Normal * Falling;
	const double SlidingSpeed = Sliding.Size();
	if (SlidingSpeed > UE_DOUBLE_KINDA_SMALL_NUMBER)
	{
		const FVector Direction = Sliding / SlidingSpeed;
		PushAt(Arm, Direction * -FMath::Min(
			SlidingSpeed * GetFeltMass(Arm, Direction), Push * (bM_HangsOnVehicle ? FrictionWhileHanging : Friction)));
	}
}

bool FPDLegsDeath::TipOver(const FPDLegRig& Rig, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	const FVector Hips = M_Pose.ToComponent(Rig.HipCentre);
	if (GetRoll() < 0.5 * UE_DOUBLE_PI || M_Ground.GetHeight(Hips) < LiesLow * Rig.Size)
	{
		return false;
	}
	const FVector Over = GetFlat(Hips - M_Centre);
	const FVector Direction = Over.Size() > 1.0 ? Over.GetSafeNormal() : M_FallDirection;
	M_Spin += FVector::CrossProduct(M_Ground.Normal, Direction) * (TipsOver * Seconds / M_Tempo);
	return true;
}

void FPDLegsDeath::HitObstacle(const FPDDeathObstacle& Obstacle, const FPDHullBall& Ball, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	const FQuat Turn = Obstacle.Place.GetRotation();
	const double Radius = Ball.Radius * ObstacleRoom;
	const FVector Middle = M_Pose.ToComponent(Ball.Centre);
	const FVector Local = Turn.UnrotateVector(Middle - Obstacle.Place.GetLocation());
	const FVector& Half = Obstacle.HalfSize;
	const FVector Nearest(FMath::Clamp(Local.X, -Half.X, Half.X), FMath::Clamp(Local.Y, -Half.Y, Half.Y),
		FMath::Clamp(Local.Z, -Half.Z, Half.Z));
	const double Distance = FVector::Dist(Local, Nearest);
	if (Ball.Radius <= 0.0 || Distance > Radius)
	{
		return;
	}
	// Away from the nearest point, so it rolls over the edge of a roof; from inside always up.
	const FVector Normal = Distance > UE_DOUBLE_KINDA_SMALL_NUMBER
		? Turn.RotateVector((Local - Nearest) / Distance) : FVector::UpVector;
	M_Centre += Normal * (ObstaclePushOut * (Radius - Distance));
	const FVector Arm = Middle - Normal * Ball.Radius - M_Centre;
	const FVector Velocity = M_Velocity + FVector::CrossProduct(M_Spin, Arm) - Obstacle.Velocity;
	const double Closing = -FVector::DotProduct(Velocity, Normal);
	if (Closing > 0.0)
	{
		PushAt(Arm, Normal * (Closing * GetFeltMass(Arm, Normal)));
	}
	// All parts to the side where most of the weight hangs, or it would stay there across the roof or lean on the flank.
	bM_HangsOnVehicle = true;
	const double Hangs = Turn.UnrotateVector(M_Centre - Obstacle.Place.GetLocation() + M_FallDirection * (0.25 * Half.Y)).Y;
	const FVector Outward = GetFlat(Turn.RotateVector(FVector(0.0, Hangs < 0.0 ? -1.0 : 1.0, 0.0)));
	M_Velocity += (Outward * (RoofPull * M_Gravity) - GetFlat(M_Velocity - Obstacle.Velocity) * RoofDrag) * Seconds;
}

void FPDLegsDeath::UpdateLeg(const FPDLeg& RigLeg, FDeadLeg& Leg, const FVector& Claw, const double Seconds)
{
	using namespace PDLegsDeathPrivate;
	if (Leg.Folding < 0.0)
	{
		const double Step = Ease(StaggerStart * M_Tempo, StaggerEnd * M_Tempo, M_Seconds);
		Leg.Claw = Claw + Leg.Stagger * Step +
			M_Ground.Normal * (Leg.Stagger.Size() * StaggerHeight / StaggerReach * FMath::Sin(UE_DOUBLE_PI * Step));
		const bool bIsTooFar = (M_Pose.ToComponent(RigLeg.GetHip()) - Leg.Claw).Size() > RigLeg.Length;
		const bool bGaveWay = M_Seconds > Leg.YieldsAt && GetStrength(Leg) < LetGoStrength;
		if (bIsTooFar || bGaveWay || GetRoll() > LetGoRoll)
		{
			Leg.Folding = 0.0;
			RigLeg.Solve(M_Pose.ToRest(Leg.Claw), Leg.LetGoPose);
			RigLeg.Solve(GetCurledTip(RigLeg, Leg), Leg.CurledPose);
		}
		return;
	}
	Leg.Folding += Seconds;
	LiftOffGround(RigLeg, Leg, Seconds);
}

FVector FPDLegsDeath::GetCurledTip(const FPDLeg& RigLeg, const FDeadLeg& Leg) const
{
	using namespace PDLegsDeathPrivate;
	const double Loose = 1.0 + LooseAtFirst * FMath::Exp(-Leg.Folding / (TightenSeconds * M_Tempo));
	const double SinceTwitch = M_Seconds - Leg.TwitchAt;
	const double Twitch = Leg.TwitchSize * (GetKick(SinceTwitch, TwitchKick * M_Tempo) +
		SecondKickSize * GetKick(SinceTwitch - SecondKick * M_Tempo, TwitchKick * M_Tempo));
	const FVector FromHip = Leg.Curl - RigLeg.GetHip();
	const FVector Outward = GetFlat(RigLeg.GetRestTip() - RigLeg.GetHip()).GetSafeNormal();
	return RigLeg.GetHip() + FromHip * Loose + (Outward + FromHip.GetSafeNormal()) * Twitch;
}

void FPDLegsDeath::Curl(const FPDLeg& RigLeg, const FDeadLeg& Leg, FPDLeg::FPose& OutPose) const
{
	using namespace PDLegsDeathPrivate;
	RigLeg.Solve(GetCurledTip(RigLeg, Leg), OutPose);
	// Every part turns on its own from where it was, the outer ones a little later, so nothing stretches or turns over.
	for (int32 Part = 0; Part < RigLeg.NumParts; ++Part)
	{
		const double Late = PartDelay * Part * Leg.FoldSeconds;
		const double Fold = Ease(Late, Late + Leg.FoldSeconds, Leg.Folding);
		// The way there stays the same while the curl itself still tightens and twitches.
		const FQuat Later = OutPose.Rotations[Part] * Leg.CurledPose.Rotations[Part].Inverse();
		OutPose.Rotations[Part] = Later *
			FQuat::Slerp(Leg.LetGoPose.Rotations[Part], Leg.CurledPose.Rotations[Part], Fold);
		const FVector RestPart = RigLeg.RestJoints[Part + 1] - RigLeg.RestJoints[Part];
		OutPose.Joints[Part + 1] = OutPose.Joints[Part] +
			OutPose.Rotations[Part].RotateVector(RigLeg.RestRotations[Part].UnrotateVector(RestPart));
	}
	const int32 Last = RigLeg.NumParts - 1;
	OutPose.Rotations[Last + 1] = OutPose.Rotations[Last] *
		(RigLeg.RestRotations[Last].Inverse() * RigLeg.RestRotations[Last + 1]);
}

void FPDLegsDeath::LiftOffGround(const FPDLeg& RigLeg, FDeadLeg& Leg, const double Seconds) const
{
	using namespace PDLegsDeathPrivate;
	const FQuat Before = Leg.GroundTurn;
	FQuat& Turn = Leg.GroundTurn;
	Turn = FQuat::Slerp(Turn, FQuat::Identity, 1.0 - FMath::Exp(-GroundTurnEase * Seconds / M_Tempo));
	FPDLeg::FPose Pose;
	Curl(RigLeg, Leg, Pose);
	const double HipHeight = M_Ground.GetHeight(M_Pose.ToComponent(RigLeg.GetHip()));
	const double Thick = FMath::Min(Leg.Folding / (ThicknessEase * M_Tempo), 1.0) * RigLeg.Length;
	const auto GetArm = [this, &Turn, &Pose](const int32 Joint)
	{
		return Turn.RotateVector(M_Rotation.RotateVector(Pose.Joints[Joint] - Pose.Joints[0]));
	};
	for (int32 Round = 0; Round < LiftRounds; ++Round)
	{
		Turn = GetSwingUp(GetArm(1), KneeThickness * Thick - HipHeight) * Turn;
		for (int32 Joint = 2; Joint <= RigLeg.NumParts; ++Joint)
		{
			const double Radius = Joint == RigLeg.NumParts ? ClawThickness : KneeThickness;
			Turn = GetRollUp(GetArm(1).GetSafeNormal(), GetArm(Joint), Radius * Thick - HipHeight) * Turn;
		}
	}
	const double Moved = Turn.AngularDistance(Before);
	const double Most = FastestLift * Seconds / M_Tempo;
	Turn = (Moved > Most ? FQuat::Slerp(Before, Turn, Most / Moved) : Turn).GetNormalized();
}

FQuat FPDLegsDeath::GetSwingUp(const FVector& Arm, const double LeastHeight) const
{
	using namespace PDLegsDeathPrivate;
	const double Wanted = FMath::Clamp(LeastHeight / FMath::Max(Arm.Size(), 1.0), -Steepest, Steepest);
	const double Now = FVector::DotProduct(Arm.GetSafeNormal(), M_Ground.Normal);
	const FVector Axis = FVector::CrossProduct(Arm, M_Ground.Normal).GetSafeNormal();
	return Now < Wanted && not Axis.IsNearlyZero()
		? FQuat(Axis, FMath::Asin(Wanted) - FMath::Asin(FMath::Max(Now, -1.0))) : FQuat::Identity;
}

FQuat FPDLegsDeath::GetRollUp(const FVector& Axis, const FVector& Arm, const double LeastHeight) const
{
	const double Along = FVector::DotProduct(Arm, Axis);
	const FVector Aside = Arm - Axis * Along;
	const double Middle = Along * FVector::DotProduct(Axis, M_Ground.Normal);
	// Height above the hip while it turns about the axis: Middle + Swing * cos(Angle - Top).
	const double Up = FVector::DotProduct(Aside, M_Ground.Normal);
	const double Across = FVector::DotProduct(FVector::CrossProduct(Axis, Aside), M_Ground.Normal);
	const double Swing = FMath::Sqrt(Up * Up + Across * Across);
	if (Middle + Up >= LeastHeight || Swing < 1.0)
	{
		return FQuat::Identity;
	}
	const double Top = FMath::Atan2(Across, Up);
	const double Beside = FMath::Acos(FMath::Clamp((LeastHeight - Middle) / Swing, -1.0, 1.0));
	return FQuat(Axis, Top > 0.0 ? Top - Beside : Top + Beside);
}

void FPDLegsDeath::PoseLeg(const FPDLeg& RigLeg, const int32 Leg, FPDLeg::FPose& OutPose) const
{
	if (M_Legs[Leg].Folding < 0.0)
	{
		RigLeg.Solve(M_Pose.ToRest(M_Legs[Leg].Claw), OutPose);
		return;
	}
	Curl(RigLeg, M_Legs[Leg], OutPose);
	// The turn is about the axes of the component; the pose is in the space of the resting body.
	const FQuat Turn = M_Rotation.Inverse() * M_Legs[Leg].GroundTurn * M_Rotation;
	for (int32 Joint = 0; Joint <= RigLeg.NumParts; ++Joint)
	{
		OutPose.Joints[Joint] = RigLeg.GetHip() + Turn.RotateVector(OutPose.Joints[Joint] - RigLeg.GetHip());
		OutPose.Rotations[Joint] = Turn * OutPose.Rotations[Joint];
	}
}
