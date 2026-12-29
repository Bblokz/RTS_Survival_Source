// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsGrab.h"

#include "PDLegRig.h"
#include "PDLegsMath.h"
#include "PDLegsMotion.h"

namespace PDLegsGrabPrivate
{
	using namespace PDLegsMath;

	// A creature with legs of this length grabs at normal speed; bigger ones are slower.
	constexpr double UsualSize = 460.0;

	constexpr double CrouchSeconds = 0.52;
	constexpr double LeaveSeconds = 0.5;
	// Share of the crouch in which it sinks, waits, and then stretches.
	constexpr double SinkEnd = 0.44;
	constexpr double PushStart = 0.48;
	constexpr double CrouchDepth = 0.17;
	constexpr double CrouchBack = 0.06;
	constexpr double CrouchLean = 14.0;
	constexpr double PushRise = 0.1;
	constexpr double PushForward = 0.13;
	constexpr double PushLean = 20.0;

	constexpr double ShortestFlight = 0.6;
	constexpr double LongestFlight = 1.2;
	constexpr double FlightBase = 0.5;
	constexpr double FlightSpeed = 1500.0;
	constexpr double ArcBase = 50.0;
	constexpr double ArcPerDistance = 0.16;
	// Head first off the ground, then the claws come forward, and level again on the roof.
	constexpr double ClawsFirstLean = -24.0;
	constexpr double LeanBackEnd = 0.6;
	constexpr double LevelStart = 0.66;

	constexpr double LastPush = 0.1;
	constexpr double LongestReach = 0.965;
	constexpr double TipFrequency = 3.1;
	constexpr double TipDamping = 0.8;
	constexpr double ReachTime = 0.3;
	constexpr double LeaveReachTime = 0.42;
	constexpr double EarliestTouch = -0.05;
	constexpr double LatestTouch = 0.11;
	constexpr double ApproachEnd = 0.68;
	constexpr double CloseStart = 0.52;

	// A leg keeps this far above the vehicle until its claw closes.
	constexpr double FlyingRoom = 16.0;
	// A claw that still pushes leaves early when its leg would drag through the vehicle.
	constexpr double DragsThrough = 40.0;
	constexpr double LiftSteps = 6.0;
	constexpr double LiftLookAhead = 0.09;
	constexpr double KeepClearFrequency = 6.5;

	constexpr double PlaceFrequency = 2.3;
	constexpr double PlaceDamping = 0.4;
	constexpr double TurnFrequency = 1.9;
	constexpr double TurnDamping = 0.42;
	constexpr double StingFrequency = 4.6;
	constexpr double StingDamping = 0.72;
	constexpr double FastestLanding = 260.0;
	constexpr double LandingSlide = 0.3;
	constexpr double StingShare = 0.75;
	constexpr double DeepestSting = 1.12;

	// The slow work of the sting, as shares of one stroke.
	constexpr double ShortestStroke = 2.4;
	constexpr double LongestStroke = 3.3;
	constexpr double PullEnd = 0.36;
	constexpr double ThrustEnd = 0.45;
	constexpr double PulseEnd = 0.82;
	constexpr double RestDepth = 0.5;
	constexpr double PulledDepth = 0.06;
	constexpr double PulseDepth = 0.2;
	constexpr double NumPulses = 3.0;
	constexpr double GnawDegrees = 4.5;

	constexpr double AccelerationOfHalfSway = 500.0;
	constexpr double LargestSway = 0.07;
	constexpr double LargestLean = 0.24;

	constexpr double ShortestGrip = 2.5;
	constexpr double LongestGrip = 6.5;
	constexpr double GripSeconds = 0.6;
	constexpr double FirstStingShare = 0.8;

	// Thickness of the gun and the leg together, with some air between them.
	constexpr double GunClearance = 36.0;
	constexpr double TurretRoom = 8.0;
	constexpr double GunLookAhead = 0.35;
	constexpr double GunSpeedEase = 14.0;
	constexpr double OverGun = 62.0;
	constexpr double LiftOut = 26.0;
	constexpr double ClearFor = 0.1;
	constexpr double WaitsFor = 0.5;
	constexpr double LiftFrequency = 3.4;
	constexpr double LiftDamping = 0.9;
	// Two legs do not come nearer to each other than this, in shares of a full turn.
	constexpr double LeastBetweenLegs = 0.075;

	FQuat MakeTurn(const FVector& TurnVector)
	{
		const double Angle = TurnVector.Size();
		return Angle > UE_DOUBLE_SMALL_NUMBER ? FQuat(TurnVector / Angle, Angle) : FQuat::Identity;
	}

	/** @return Turn that leans the head towards the direction. */
	FQuat MakeLean(const FVector& Direction, const double Degrees)
	{
		return MakeTurn(FVector::CrossProduct(FVector::UpVector, Direction) * FMath::DegreesToRadians(Degrees));
	}

	/** @return Shortest distance between two lines with ends. */
	double GetDistanceBetween(const FVector& FromA, const FVector& ToA, const FVector& FromB, const FVector& ToB)
	{
		const FVector AlongA = ToA - FromA;
		const FVector AlongB = ToB - FromB;
		const FVector Between = FromA - FromB;
		const double LengthA = FMath::Max(FVector::DotProduct(AlongA, AlongA), UE_DOUBLE_SMALL_NUMBER);
		const double LengthB = FMath::Max(FVector::DotProduct(AlongB, AlongB), UE_DOUBLE_SMALL_NUMBER);
		const double Both = FVector::DotProduct(AlongA, AlongB);
		const double OnA = FVector::DotProduct(AlongA, Between);
		const double OnB = FVector::DotProduct(AlongB, Between);
		const double Area = LengthA * LengthB - Both * Both;
		double ShareA = Area > UE_DOUBLE_KINDA_SMALL_NUMBER ? FMath::Clamp((Both * OnB - OnA * LengthB) / Area, 0.0, 1.0) : 0.0;
		const double ShareB = FMath::Clamp((Both * ShareA + OnB) / LengthB, 0.0, 1.0);
		ShareA = FMath::Clamp((Both * ShareB - OnA) / LengthA, 0.0, 1.0);
		return FVector::Dist(FromA + AlongA * ShareA, FromB + AlongB * ShareB);
	}
}

void FPDLegsGrab::Start(
	const FPDLegRig& Rig, FPDGrabPlan InPlan, const FPDGrabTarget& InTarget, FPDLegsRandom& Random)
{
	using namespace PDLegsGrabPrivate;
	*this = FPDLegsGrab();
	M_Plan = MoveTemp(InPlan);
	M_Target = InTarget;
	M_Random = FPDLegsRandom(static_cast<uint32>(Random.Get01() * 1000000.0));
	M_Size = Rig.Size;
	M_Tempo = FMath::Sqrt(Rig.Size / UsualSize);
	double Bottom = Rig.HipCentre.Z;
	for (const FPDHullBall& Ball : Rig.Hull)
	{
		Bottom = FMath::Min(Bottom, Ball.Centre.Z - Ball.Radius);
	}
	M_StingLength = FMath::Max((Bottom - Rig.Sting.Z) * StingShare, 0.02 * Rig.Size);
	M_Claws.SetNum(Rig.Legs.Num());
	StartPhase(EPDGrabPhase::Crouch, CrouchSeconds * M_Tempo);
	M_Pose.Pivot = Rig.HipCentre;
}

void FPDLegsGrab::Leave()
{
	using namespace PDLegsGrabPrivate;
	bM_LeavesSoon = M_Phase == EPDGrabPhase::Leap;
	if (M_Phase == EPDGrabPhase::Hold)
	{
		StartPhase(EPDGrabPhase::CrouchToLeave, LeaveSeconds * M_Tempo);
	}
}

void FPDLegsGrab::StartPhase(const EPDGrabPhase Phase, const double Seconds)
{
	M_Phase = Phase;
	M_Elapsed = 0.0;
	M_PhaseSeconds = Seconds;
}

void FPDLegsGrab::AddCrouch(const FVector& Direction, const double Crouch, const double Push)
{
	using namespace PDLegsGrabPrivate;
	const double Low = Crouch * (1.0 - Push);
	M_Pose.Offset += FVector(0.0, 0.0, M_Size * (PushRise * Push - CrouchDepth * Low)) +
		Direction * (M_Size * (PushForward * Push - CrouchBack * Low));
	M_Pose.Rotation = MakeLean(Direction, FMath::Lerp(CrouchLean * Crouch, PushLean, Push)) * M_Pose.Rotation;
}

void FPDLegsGrab::UpdateCrouch(
	const FPDLegRig& Rig, const FPDBodyPose& Standing, const FVector& Direction, const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	M_Elapsed += Seconds;
	const double Share = M_Elapsed / M_PhaseSeconds;
	const FVector Before = M_Pose.Offset;
	M_Pose = Standing;
	AddCrouch(Direction, FMath::SmoothStep(0.0, SinkEnd, Share), FMath::Square(Get01(PushStart, 1.0, Share)));
	M_Speed = Seconds > 0.0 ? (M_Pose.Offset - Before) / Seconds : FVector::ZeroVector;
}

void FPDLegsGrab::PushOff(const FPDLegRig& Rig, const FPDBodyPose& Pose, const TConstArrayView<FVector> Claws,
	const FPDCreatureMotion& Leaving, const FPDCreatureMotion& Landing, const bool bLeaves)
{
	using namespace PDLegsGrabPrivate;
	M_HipsLeftAt = Leaving.ToWorld(Pose.ToComponent(Rig.HipCentre));
	M_TurnLeftAt = Leaving.Rotation * Pose.Rotation;
	const double Distance = GetFlat(Landing.ToWorld(Rig.HipCentre) - M_HipsLeftAt).Size();
	M_Arc = ArcBase + ArcPerDistance * Distance;
	StartPhase(bLeaves ? EPDGrabPhase::LeapOff : EPDGrabPhase::Leap,
		M_Tempo * FMath::Clamp(FlightBase + Distance / FlightSpeed, ShortestFlight, LongestFlight));
	for (int32 Leg = 0; Leg < M_Claws.Num(); ++Leg)
	{
		FClaw& Claw = M_Claws[Leg];
		Claw.State = EClaw::Left;
		Claw.LeftAt = Claws[Leg];
		Claw.Position = Landing.ToLocal(Claws[Leg]);
		Claw.Late = M_Tempo * (bLeaves ? 0.0 : M_Random.GetBetween(EarliestTouch, LatestTouch));
		if (not bLeaves)
		{
			Claw.Hold = ChooseHold(Rig.Legs[Leg], Leg);
		}
	}
}

void FPDLegsGrab::Land()
{
	using namespace PDLegsGrabPrivate;
	StartPhase(EPDGrabPhase::Hold, MAX_dbl);
	M_Place.Snap(GetFlat(M_Pose.Offset));
	M_Place.Speed = GetFlat(M_Speed) * LandingSlide;
	M_Sting.Snap(FVector(-M_Pose.Offset.Z / M_StingLength, 0.0, 0.0));
	M_Sting.Speed.X = FMath::Clamp(-M_Speed.Z, 0.0, FastestLanding) / M_StingLength;
	M_Turn.Snap(FVector(M_Pose.Rotation.X, M_Pose.Rotation.Y, M_Pose.Rotation.Z) * (M_Pose.Rotation.W < 0.0 ? -2.0 : 2.0));
	// The weight of the landing drives the sting in at once.
	M_CycleShare = ThrustEnd;
	M_CycleSeconds = LongestStroke * M_Tempo;
	M_NextGripSeconds = M_Random.GetBetween(ShortestGrip, LongestGrip);
	if (bM_LeavesSoon)
	{
		Leave();
	}
}

FPDGrabHold FPDLegsGrab::GetHoldInFrame(const int32 Leg) const
{
	FPDGrabHold Hold;
	const FClaw& Claw = M_Claws[Leg];
	if (M_Phase == EPDGrabPhase::LeapOff || Claw.Hold == INDEX_NONE)
	{
		Hold.Claw = Claw.Ground;
		Hold.Approach = Claw.Ground + FVector(0.0, 0.0, PDLegsGrabPrivate::OverGun);
		return Hold;
	}
	Hold = M_Plan.Holds[Leg][Claw.Hold];
	const auto ToFrame = [this](const FVector& Place)
	{
		return M_Plan.Seat.GetRotation().UnrotateVector(Place - M_Plan.Seat.GetLocation());
	};
	Hold.Claw = ToFrame(Hold.Claw);
	Hold.Approach = ToFrame(Hold.Approach);
	Hold.Outward = M_Plan.Seat.GetRotation().UnrotateVector(Hold.Outward);
	return Hold;
}

void FPDLegsGrab::Update(const FPDLegRig& Rig, const FPDCreatureMotion& Frame, const double Seconds)
{
	if (Seconds <= 0.0)
	{
		return;
	}
	M_Elapsed += Seconds;
	const FVector Before = M_Pose.Offset;
	UpdateGun(Seconds);
	if (M_Phase == EPDGrabPhase::Leap || M_Phase == EPDGrabPhase::LeapOff)
	{
		UpdateFlight(Rig, Frame, Seconds);
	}
	else
	{
		UpdateHold(Rig, Frame, Seconds);
	}
	M_Speed = (M_Pose.Offset - Before) / Seconds;
}

void FPDLegsGrab::UpdateFlight(const FPDLegRig& Rig, const FPDCreatureMotion& Frame, const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	const double Share = FMath::Clamp(M_Elapsed / M_PhaseSeconds, 0.0, 1.0);
	const FVector From = Frame.ToLocal(M_HipsLeftAt);
	const FVector Direction = GetFlat(M_Pose.Pivot - From).GetSafeNormal();
	const FVector Up = Frame.DirectionToLocal(FVector::UpVector);
	M_Pose.Offset = FMath::Lerp(From, M_Pose.Pivot, Share) + Up * (4.0 * M_Arc * Share * (1.0 - Share)) - M_Pose.Pivot;
	const double Back = FMath::SmoothStep(0.0, LeanBackEnd, Share);
	const double Level = FMath::SmoothStep(LevelStart, 1.0, Share);
	// The turn at the start already holds the lean of the push.
	const FQuat Heading = FQuat::Slerp(Frame.Rotation.Inverse() * M_TurnLeftAt, FQuat::Identity, FMath::SmoothStep(0.0, 0.85, Share));
	M_Pose.Rotation = (MakeLean(Direction, ClawsFirstLean * Back * (1.0 - Level)) * Heading).GetNormalized();
	for (int32 Leg = 0; Leg < M_Claws.Num(); ++Leg)
	{
		UpdateFlyingClaw(Rig.Legs[Leg], M_Claws[Leg], Leg, Frame, Seconds);
	}
}

FVector FPDLegsGrab::GetClawInFlight(const FPDLeg& Leg, const FVector& Direction) const
{
	using namespace PDLegsGrabPrivate;
	const double Share = M_Elapsed / M_PhaseSeconds;
	const FVector Outward = GetFlat(Leg.GetRestTip() - Leg.GetHip()).GetSafeNormal();
	const FVector Forward = GetFlat(M_Pose.Rotation.UnrotateVector(Direction));
	const FVector Trailing = Outward * 0.34 - Forward * 0.2 - FVector(0.0, 0.0, 0.66);
	// Wide open, like a hand that is about to close.
	const FVector Open = Outward * 0.76 + Forward * 0.06 - FVector(0.0, 0.0, 0.24);
	const FVector Arm = FMath::Lerp(Trailing, Open, FMath::SmoothStep(0.12, 0.55, Share)) * Leg.Length;
	return Leg.GetHip() + Arm.GetClampedToSize(1.1 * Leg.MinReach, 0.94 * Leg.Length);
}

void FPDLegsGrab::UpdateFlyingClaw(const FPDLeg& Leg, FClaw& Claw, const int32 Index, const FPDCreatureMotion& Frame,
	const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	if (Claw.State == EClaw::Left)
	{
		Claw.Position = Frame.ToLocal(Claw.LeftAt);
		const FVector Tip = M_Pose.ToRest(Claw.Position);
		const bool bReaches = FVector::Dist(Tip, Leg.GetHip()) < LongestReach * Leg.Length;
		if (M_Elapsed < LastPush * M_PhaseSeconds && bReaches && GetNeededLift(Leg, Claw.Position) < DragsThrough)
		{
			return;
		}
		Claw.State = EClaw::Flying;
		Claw.Tip.Snap(Leg.GetHip() + (Tip - Leg.GetHip()).GetClampedToMaxSize(LongestReach * Leg.Length));
	}
	if (Claw.State == EClaw::Flying)
	{
		const FVector Direction = GetFlat(-M_Pose.Offset).GetSafeNormal();
		Claw.Tip.Update(GetClawInFlight(Leg, Direction), TipFrequency / M_Tempo, TipDamping, Seconds);
		Claw.Position = M_Pose.ToComponent(Claw.Tip.Value);
		KeepClear(Leg, Claw, Seconds);
		const double Needed = M_Tempo * (M_Phase == EPDGrabPhase::LeapOff ? LeaveReachTime : ReachTime);
		if (M_Elapsed >= M_PhaseSeconds + Claw.Late - Needed)
		{
			Reach(Index, Needed);
		}
		return;
	}
	UpdateReach(Index, Seconds);
}

double FPDLegsGrab::GetNeededLift(const FPDLeg& Leg, const FVector& Claw) const
{
	using namespace PDLegsGrabPrivate;
	FPDLeg::FPose Pose;
	Leg.Solve(M_Pose.ToRest(Claw), Pose);
	const FVector Ahead = M_Speed * LiftLookAhead;
	double Needed = 0.0;
	double Along = 0.0;
	for (int32 Part = 0; Part < Leg.NumParts; ++Part)
	{
		const double Length = FVector::Dist(Pose.Joints[Part], Pose.Joints[Part + 1]);
		for (double Step = 1.0; Step <= LiftSteps; ++Step)
		{
			const double Share = (Along + Length * Step / LiftSteps) / Leg.Length;
			const FVector Point = M_Pose.ToComponent(FMath::Lerp(Pose.Joints[Part], Pose.Joints[Part + 1], Step / LiftSteps));
			for (const FVector& Place : {Point, Point + Ahead})
			{
				const FVector OnHull = M_HullInFrame.GetRotation().UnrotateVector(Place - M_HullInFrame.GetLocation());
				bool bIsTurret = false;
				const double Deep = M_Target.GetHeight(OnHull, bIsTurret) + FlyingRoom - OnHull.Z;
				Needed = FMath::Max(Needed, Deep / FMath::Max(Share, 0.3));
			}
		}
		Along += Length;
	}
	return FMath::Min(Needed, Leg.Length);
}

void FPDLegsGrab::KeepClear(const FPDLeg& Leg, FClaw& Claw, const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	Claw.Lift.Update(FVector(GetNeededLift(Leg, Claw.Position), 0.0, 0.0), KeepClearFrequency / M_Tempo, 1.0, Seconds);
	Claw.Position += M_HullInFrame.GetRotation().GetUpVector() * FMath::Max(Claw.Lift.Value.X, 0.0);
	const FVector Hip = M_Pose.ToComponent(Leg.GetHip());
	Claw.Position = Hip + (Claw.Position - Hip).GetClampedToMaxSize(LongestReach * Leg.Length);
}

void FPDLegsGrab::Reach(const int32 Leg, const double Seconds)
{
	FClaw& Claw = M_Claws[Leg];
	Claw.State = EClaw::Reaching;
	Claw.From = Claw.Position;
	Claw.Progress = 0.0;
	Claw.ReachSeconds = Seconds;
}

void FPDLegsGrab::UpdateReach(const int32 Leg, const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	FClaw& Claw = M_Claws[Leg];
	if (Claw.State != EClaw::Reaching)
	{
		return;
	}
	Claw.Progress = FMath::Min(Claw.Progress + Seconds / Claw.ReachSeconds, 1.0);
	const FPDGrabHold Hold = GetHoldInFrame(Leg);
	// Out beside the hull first, then it snaps shut.
	const FVector Beside = FMath::Lerp(Claw.From, Hold.Approach, FMath::SmoothStep(0.0, ApproachEnd, Claw.Progress));
	Claw.Position = FMath::Lerp(Beside, Hold.Claw, FMath::Square(Get01(CloseStart, 1.0, Claw.Progress)));
	if (Claw.Progress >= 1.0)
	{
		Claw.State = EClaw::Hooked;
		Claw.bHasHeld = true;
	}
}

double FPDLegsGrab::GetPumping() const
{
	using namespace PDLegsGrabPrivate;
	if (M_CycleShare < PullEnd)
	{
		return FMath::Lerp(RestDepth, PulledDepth, FMath::SmoothStep(0.0, PullEnd, M_CycleShare));
	}
	if (M_CycleShare < ThrustEnd)
	{
		return 1.0;
	}
	const double Pulse = Get01(ThrustEnd, PulseEnd, M_CycleShare);
	const double Squeezing = FMath::Square(FMath::Sin(UE_DOUBLE_PI * NumPulses * Pulse));
	return FMath::Lerp(1.0 - PulseDepth * Squeezing, RestDepth, FMath::SmoothStep(PulseEnd, 1.0, M_CycleShare));
}

void FPDLegsGrab::UpdateHold(const FPDLegRig& Rig, const FPDCreatureMotion& Frame, const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	const bool bLeaves = M_Phase == EPDGrabPhase::CrouchToLeave;
	M_CycleShare += Seconds / M_CycleSeconds;
	if (M_CycleShare >= 1.0)
	{
		M_CycleShare = 0.0;
		M_CycleSeconds = M_Random.GetBetween(ShortestStroke, LongestStroke) * M_Tempo;
		const double Heading = M_Random.GetBetween(0.0, UE_DOUBLE_TWO_PI);
		M_Gnaw = FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * FMath::DegreesToRadians(GnawDegrees);
	}
	// The vehicle pulls it along: the body stays behind and swings back.
	const FVector Pull = Frame.DirectionToLocal(GetFlat(Frame.Acceleration));
	const FVector Swaying = Pull * (-1.0 / (Pull.Size() + AccelerationOfHalfSway));
	const FVector Leaning = FVector::CrossProduct(FVector::UpVector, Swaying) * LargestLean;
	const double Work = GetPumping();
	M_Place.Update(Swaying * (LargestSway * M_Size), PlaceFrequency / M_Tempo, PlaceDamping, Seconds);
	M_Turn.Update(Leaning + M_Gnaw * (bLeaves ? 0.0 : Work), TurnFrequency / M_Tempo, TurnDamping, Seconds);
	M_Sting.Update(FVector(bLeaves ? 0.0 : Work, 0.0, 0.0), StingFrequency / M_Tempo, StingDamping, Seconds);
	M_Pose.Offset = M_Place.Value - FVector(0.0, 0.0, M_StingLength * FMath::Min(M_Sting.Value.X, DeepestSting));
	M_Pose.Rotation = MakeTurn(M_Turn.Value);
	if (bLeaves)
	{
		const double Share = M_Elapsed / M_PhaseSeconds;
		AddCrouch(FVector::ZeroVector, 0.0, FMath::Square(Get01(PushStart, 1.0, Share)));
	}
	UpdateGrips(Seconds);
	for (int32 Leg = 0; Leg < M_Claws.Num(); ++Leg)
	{
		if (M_Claws[Leg].State == EClaw::Left || M_Claws[Leg].State == EClaw::Flying)
		{
			// The time in the air was shorter than one of its steps.
			Reach(Leg, ReachTime * M_Tempo);
		}
		DodgeGun(Rig.Legs[Leg], Leg, Seconds);
		UpdateReach(Leg, Seconds);
	}
}

void FPDLegsGrab::UpdateGrips(const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	M_NextGripSeconds -= Seconds;
	const bool bAllHold = not M_Claws.ContainsByPredicate([](const FClaw& Claw)
	{
		return Claw.State != EClaw::Hooked;
	});
	if (M_NextGripSeconds > 0.0 || not bAllHold || M_Phase != EPDGrabPhase::Hold)
	{
		return;
	}
	// One leg lets go and digs its claw in anew.
	M_NextGripSeconds = M_Random.GetBetween(ShortestGrip, LongestGrip);
	Reach(FMath::Min(static_cast<int32>(M_Random.Get01() * M_Claws.Num()), M_Claws.Num() - 1), GripSeconds * M_Tempo);
}

void FPDLegsGrab::UpdateGun(const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	const FVector Gun = M_Target.GunTo;
	const FVector Speed = bM_KnowsGun ? (Gun - M_LastGun) / Seconds : FVector::ZeroVector;
	M_GunSpeed += (Speed - M_GunSpeed) * (1.0 - FMath::Exp(-GunSpeedEase * Seconds));
	M_LastGun = Gun;
	const double Yaw = M_Target.TurretYaw;
	const double Turned = bM_KnowsGun ? FMath::Atan2(FMath::Sin(Yaw - M_LastTurretYaw), FMath::Cos(Yaw - M_LastTurretYaw)) : 0.0;
	M_TurretSpeed += (Turned / Seconds - M_TurretSpeed) * (1.0 - FMath::Exp(-GunSpeedEase * Seconds));
	M_LastTurretYaw = Yaw;
	bM_KnowsGun = true;
}

double FPDLegsGrab::GetGunDistance(const FPDLeg& Leg, const FVector& Claw) const
{
	using namespace PDLegsGrabPrivate;
	if (not M_Target.bHasGun)
	{
		return MAX_dbl;
	}
	const auto ToFrame = [this](const FVector& Place)
	{
		return M_Plan.Seat.GetRotation().UnrotateVector(Place - M_Plan.Seat.GetLocation());
	};
	const FVector From = ToFrame(M_Target.GunFrom);
	const FVector To = ToFrame(M_Target.GunTo);
	const FVector Soon = ToFrame(M_Target.GunTo + M_GunSpeed * GunLookAhead);
	FPDLeg::FPose Pose;
	Leg.Solve(M_Pose.ToRest(Claw), Pose);
	double Nearest = MAX_dbl;
	for (int32 Part = 0; Part < Leg.NumParts; ++Part)
	{
		const FVector Upper = M_Pose.ToComponent(Pose.Joints[Part]);
		const FVector Lower = M_Pose.ToComponent(Pose.Joints[Part + 1]);
		Nearest = FMath::Min(Nearest, GetDistanceBetween(Upper, Lower, From, To));
		Nearest = FMath::Min(Nearest, GetDistanceBetween(Upper, Lower, From, Soon));
	}
	return Nearest;
}

bool FPDLegsGrab::GetHitsTurret(const FPDLeg& Leg, const FVector& Claw) const
{
	using namespace PDLegsGrabPrivate;
	if (not M_Target.bHasTurret)
	{
		return false;
	}
	FPDLeg::FPose Pose;
	Leg.Solve(M_Pose.ToRest(Claw), Pose);
	for (int32 Part = 0; Part < Leg.NumParts; ++Part)
	{
		for (double Step = 1.0; Step <= LiftSteps; ++Step)
		{
			const FVector Point = M_Pose.ToComponent(FMath::Lerp(Pose.Joints[Part], Pose.Joints[Part + 1], Step / LiftSteps));
			const FVector OnHull = M_Plan.Seat.GetLocation() + M_Plan.Seat.GetRotation().RotateVector(Point);
			for (const double Ahead : {0.0, 0.5 * GunLookAhead, GunLookAhead})
			{
				// What is there in a moment is now this far back round the axis.
				const FQuat Back(FVector::UpVector, -M_TurretSpeed * Ahead);
				const FVector Now = M_Target.Axis + Back.RotateVector(OnHull - M_Target.Axis);
				bool bIsTurret = false;
				const double Height = M_Target.GetHeight(Now, bIsTurret);
				if (bIsTurret && Height > OnHull.Z - TurretRoom)
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool FPDLegsGrab::GetIsInTheWay(const FPDLeg& Leg, const FVector& Claw) const
{
	return GetGunDistance(Leg, Claw) < PDLegsGrabPrivate::GunClearance || GetHitsTurret(Leg, Claw);
}

int32 FPDLegsGrab::ChooseHold(const FPDLeg& Leg, const int32 Index) const
{
	using namespace PDLegsGrabPrivate;
	const TArray<FPDGrabHold>& Holds = M_Plan.Holds[Index];
	const int32 Num = M_Claws.Num();
	for (int32 Hold = 0; Hold < Holds.Num(); ++Hold)
	{
		bool bIsFree = true;
		for (const int32 Neighbour : {(Index + 1) % Num, (Index + Num - 1) % Num})
		{
			const int32 Other = M_Claws[Neighbour].Hold;
			const double Between = Other == INDEX_NONE ? -1.0
				: FVector::DotProduct(M_Plan.Holds[Neighbour][Other].Outward, Holds[Hold].Outward);
			bIsFree &= Between < FMath::Cos(UE_DOUBLE_TWO_PI * LeastBetweenLegs);
		}
		const FVector Claw = M_Plan.Seat.GetRotation().UnrotateVector(Holds[Hold].Claw - M_Plan.Seat.GetLocation());
		if (bIsFree && not GetIsInTheWay(Leg, Claw))
		{
			return Hold;
		}
	}
	return Holds.IsEmpty() ? INDEX_NONE : FMath::Max(M_Claws[Index].Hold, 0);
}

void FPDLegsGrab::DodgeGun(const FPDLeg& Leg, const int32 Index, const double Seconds)
{
	using namespace PDLegsGrabPrivate;
	FClaw& Claw = M_Claws[Index];
	if (Claw.Hold == INDEX_NONE)
	{
		return;
	}
	const FPDGrabHold Hold = GetHoldInFrame(Index);
	const bool bIsNear = GetIsInTheWay(Leg, Hold.Claw);
	Claw.GunNearSeconds = bIsNear ? Claw.GunNearSeconds + Seconds : 0.0;
	Claw.GunClearSeconds = bIsNear ? 0.0 : Claw.GunClearSeconds + Seconds;
	if (bIsNear && Claw.State != EClaw::Lifted)
	{
		Claw.State = EClaw::Lifted;
		Claw.Tip.Snap(Claw.Position);
	}
	if (Claw.State != EClaw::Lifted)
	{
		return;
	}
	const double GunHeight = FMath::Max(M_Target.GunFrom.Z, M_Target.GunTo.Z) - M_Plan.Seat.GetLocation().Z;
	const FVector Above = GetFlat(Hold.Claw + Hold.Outward * LiftOut) + FVector(0.0, 0.0, GunHeight + OverGun);
	Claw.Tip.Update(Above, LiftFrequency / M_Tempo, LiftDamping, Seconds);
	Claw.Position = Claw.Tip.Value;
	if (Claw.GunClearSeconds > ClearFor)
	{
		Reach(Index, GripSeconds * M_Tempo);
		return;
	}
	// The gun stays where the claw wants to be: it takes hold beside it.
	const int32 Beside = Claw.GunNearSeconds > WaitsFor ? ChooseHold(Leg, Index) : Claw.Hold;
	if (Beside != Claw.Hold)
	{
		Claw.Hold = Beside;
		Claw.GunNearSeconds = 0.0;
		Reach(Index, GripSeconds * M_Tempo);
	}
}

double FPDLegsGrab::GetFraction() const
{
	using namespace PDLegsGrabPrivate;
	if (M_Phase != EPDGrabPhase::Leap && M_Phase != EPDGrabPhase::Hold)
	{
		return 0.0;
	}
	double Held = 0.0;
	for (const FClaw& Claw : M_Claws)
	{
		Held += Claw.bHasHeld ? 1.0 / M_Claws.Num() : 0.0;
	}
	const bool bHasStung = M_Phase == EPDGrabPhase::Hold && (M_Elapsed > M_Tempo * ShortestFlight ||
		M_Sting.Value.X > FirstStingShare);
	return 0.6 * Held + (bHasStung ? 0.4 : 0.0);
}

double FPDLegsGrab::GetStingDepth() const
{
	return GetIsOnVehicle() ? FMath::Clamp(M_Sting.Value.X, 0.0, 1.0) : 0.0;
}
