// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsMath.h"
#include "PDLegsSolver.h"

// How the creature jumps onto a vehicle, rides on it and comes off again.

namespace PDLegsSolverGrabPrivate
{
	using namespace PDLegsMath;

	// A creature that ran slides on while it crouches.
	constexpr double SlideEase = 5.0;
	constexpr double LandingEase = 9.0;
	// The body gives under a landing like this many groups of legs that come down.
	constexpr double LandingWeight = 3.0;
	constexpr double SettledSeconds = 0.01;
	// The hull of a vehicle reaches this far down, as a share of its height above the ground.
	constexpr double HullBottom = 0.25;

	FQuat MakeTurn(const FVector& TurnVector)
	{
		const double Angle = TurnVector.Size();
		return Angle > UE_DOUBLE_SMALL_NUMBER ? FQuat(TurnVector / Angle, Angle) : FQuat::Identity;
	}

	FVector GetTurnVector(const FQuat& Turn)
	{
		const FVector Axis = FVector(Turn.X, Turn.Y, Turn.Z) * (Turn.W < 0.0 ? -1.0 : 1.0);
		return Axis.GetSafeNormal() * (2.0 * FMath::Asin(FMath::Min(Axis.Size(), 1.0)));
	}
}

void FPDLegsSolver::UpdateGrabbedHull(const double Seconds)
{
	if (not GetNeedsVehicle())
	{
		return;
	}
	const FTransform Before(M_LastGrabbedHull.GetRotation(), M_LastGrabbedHull.GetLocation());
	M_HullVelocity = (M_GrabbedHull.GetLocation() - Before.GetLocation()) / Seconds;
	for (FPDFoot& Foot : M_Feet)
	{
		if (GetIsDead())
		{
			// A claw of a dead creature that has not let go yet rides along.
			const FVector OnHull = Before.GetRotation().UnrotateVector(Foot.LiftedFrom - Before.GetLocation());
			Foot.LiftedFrom = M_GrabbedHull.GetLocation() + M_GrabbedHull.GetRotation().RotateVector(OnHull);
		}
	}
	M_LastGrabbedHull = M_GrabbedHull;
}

FPDDeathStart FPDLegsSolver::LeaveVehicleDead()
{
	using namespace PDLegsSolverGrabPrivate;
	FPDDeathStart Start;
	Start.bIsOnVehicle = true;
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		Start.IsLoose.Add(not M_Grab.GetIsHooked(Leg));
	}
	const FPDCreatureMotion Before = M_Motion;
	const FPDGrabTarget& Target = M_Grab.GetTarget();
	const FVector Hips = Before.ToWorld(M_DrawnBody.ToComponent(M_Rig.HipCentre));
	const FVector HullUp = M_GrabbedHull.GetRotation().GetUpVector();
	const FVector OnGround = M_GrabbedHull.GetLocation() + HullUp * Target.GroundHeight;
	const FVector Forward = GetFlat(Before.Rotation.GetForwardVector()).GetSafeNormal();
	FPDGroundPlane Ground;
	Ground.Point = OnGround;
	Ground.Normal = HullUp;
	const double BelowHips = Ground.GetHeight(Hips) / FMath::Max(HullUp.Z, 0.5);
	const FTransform Frame(FQuat(FVector::UpVector, FMath::Atan2(Forward.Y, Forward.X)),
		Hips - FVector(0.0, 0.0, BelowHips), FVector(Before.Scale));
	M_Motion.Restart(Frame);
	M_OwnFrame = Frame.GetRelativeTransform(M_Component);
	bM_HasOwnFrame = true;
	bM_FellOffVehicle = true;

	Start.Pose.Pivot = M_DrawnBody.Pivot;
	Start.Pose.Rotation = Frame.GetRotation().Inverse() * Before.Rotation * M_DrawnBody.Rotation;
	Start.Pose.Offset = M_Motion.ToLocal(Hips) - M_Rig.HipCentre;
	Start.Ground.Point = M_Motion.ToLocal(OnGround);
	Start.Ground.Normal = M_Motion.DirectionToLocal(HullUp);
	const FVector Flying = Before.Rotation.RotateVector(M_Grab.GetSpeed()) * Before.Scale;
	Start.Velocity = M_Motion.DirectionToLocal(Before.Velocity + Flying) / Before.Scale;
	// Off to the nearer side, over the flank and not over the bow.
	const FVector OnHull = M_GrabbedHull.GetRotation().UnrotateVector(Hips - M_GrabbedHull.GetLocation());
	const double Side = OnHull.Y + M_Random.GetSigned() * GetLegLength() < 0.0 ? -1.0 : 1.0;
	Start.Push = M_Motion.DirectionToLocal(M_GrabbedHull.GetRotation().RotateVector(FVector(0.0, Side, 0.0)));
	return Start;
}

void FPDLegsSolver::UpdateObstacles()
{
	using namespace PDLegsSolverGrabPrivate;
	TArray<FPDDeathObstacle> Obstacles;
	for (const FPDGrabPart& Part : M_Grab.GetTarget().Parts)
	{
		if (not Part.Field)
		{
			continue;
		}
		const FBox& Box = Part.Field->GetBox();
		const double Bottom = Part.bIsTurret ? Box.Min.Z : FMath::Min(Box.Min.Z, HullBottom * M_Grab.GetTarget().GroundHeight);
		const FVector Low(Box.Min.X, Box.Min.Y, Bottom);
		const FVector High(Box.Max.X, Box.Max.Y, Part.Field->GetHighest());
		const FTransform Place = Part.Place * FTransform(M_GrabbedHull.GetRotation(), M_GrabbedHull.GetLocation());
		FPDDeathObstacle Obstacle;
		Obstacle.HalfSize = (High - Low) * Part.Place.GetScale3D() * (0.5 / M_Motion.Scale);
		Obstacle.Place = FTransform(M_Motion.Rotation.Inverse() * Place.GetRotation(),
			M_Motion.ToLocal(Place.TransformPosition((High + Low) * 0.5)));
		Obstacle.Velocity = M_Motion.DirectionToLocal(M_HullVelocity) / M_Motion.Scale;
		Obstacles.Add(Obstacle);
	}
	M_Death.SetObstacles(MoveTemp(Obstacles));
}

bool FPDLegsSolver::StartGrab(const FPDGrabTarget& Target, const FTransform& Hull)
{
	if (not bM_HasStarted || GetIsDead() || GetIsGrabbing() || M_Rig.Legs.IsEmpty() || not Target.GetIsValid())
	{
		return false;
	}
	const FVector Heading = Hull.GetRotation().UnrotateVector(M_Motion.Rotation.GetForwardVector());
	FPDGrabPlan Plan = FPDGrabPlan::Make(M_Rig, Target, Heading);
	if (not Plan.GetIsPossible())
	{
		return false;
	}
	M_Lunge.bIsActive = false;
	bM_IsBraced = false;
	M_GrabbedHull = Hull;
	M_LastGrabbedHull = Hull;
	M_JumpsFrom = GetFrame();
	M_JumpVelocity = PDLegsMath::GetFlat(M_Motion.Velocity);
	M_Grab.Start(M_Rig, MoveTemp(Plan), Target, M_Random);
	return true;
}

void FPDLegsSolver::MoveGrabbed(const FPDGrabTarget& Target, const FTransform& Hull)
{
	M_GrabbedHull = Hull;
	M_Grab.SetTarget(Target);
}

void FPDLegsSolver::StopGrab()
{
	if (M_Grab.GetPhase() == EPDGrabPhase::Crouch)
	{
		// It has not jumped yet and simply stands up.
		M_Grab.Reset();
		M_LandingOffset = M_DrawnBody.Offset - M_Body.GetPose().Offset;
		M_LandingTurn = PDLegsSolverGrabPrivate::GetTurnVector(M_DrawnBody.Rotation * M_Body.GetPose().Rotation.Inverse());
		return;
	}
	M_Grab.Leave();
}

FTransform FPDLegsSolver::GetGrabSeat() const
{
	const FTransform& Seat = M_Grab.GetSeat();
	const FTransform Hull(M_GrabbedHull.GetRotation(), M_GrabbedHull.GetLocation());
	return FTransform(Seat.GetRotation(), Seat.GetLocation(), FVector(M_Motion.Scale)) * Hull;
}

FTransform FPDLegsSolver::GetPlaceToFollow(const FTransform& Component) const
{
	switch (M_Grab.GetPhase())
	{
	case EPDGrabPhase::Crouch:
		return M_JumpsFrom;
	case EPDGrabPhase::Leap:
	case EPDGrabPhase::Hold:
	case EPDGrabPhase::CrouchToLeave:
		return GetGrabSeat();
	default:
		return bM_HasOwnFrame ? M_OwnFrame * Component : Component;
	}
}

void FPDLegsSolver::ChangeGrabPhase(const FTransform& Component, const double Seconds)
{
	using namespace PDLegsSolverGrabPrivate;
	if (M_Grab.GetPhase() == EPDGrabPhase::Crouch)
	{
		M_JumpVelocity *= FMath::Exp(-SlideEase * Seconds);
		M_JumpsFrom.AddToTranslation(M_JumpVelocity * Seconds);
	}
	if (not GetIsGrabbing() || not M_Grab.GetIsPhaseOver())
	{
		return;
	}
	switch (M_Grab.GetPhase())
	{
	case EPDGrabPhase::Crouch:
		PushOff(GetGrabSeat(), false);
		break;
	case EPDGrabPhase::Leap:
		M_Grab.Land();
		break;
	case EPDGrabPhase::CrouchToLeave:
		PushOff(Component, true);
		break;
	case EPDGrabPhase::LeapOff:
		LandOnFeet();
		break;
	default:
		break;
	}
}

void FPDLegsSolver::PushOff(const FTransform& Landing, const bool bLeaves)
{
	const FPDCreatureMotion Leaving = M_Motion;
	TArray<FVector, TInlineAllocator<8>> Claws;
	for (FPDFoot& Foot : M_Feet)
	{
		Claws.Add(Foot.Position);
		Foot.State = EPDFootState::Grabbing;
		Foot.bNeedsGround = false;
	}
	M_Motion.Restart(Landing);
	M_Grab.PushOff(M_Rig, M_DrawnBody, Claws, Leaving, M_Motion, bLeaves);
	if (not bLeaves)
	{
		return;
	}
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		SetFoothold(M_Feet[Leg], M_Motion.ToWorld(GetHome(Leg)));
		M_Grab.SetLandingPlace(Leg, GetHome(Leg));
	}
}

void FPDLegsSolver::LandOnFeet()
{
	using namespace PDLegsSolverGrabPrivate;
	const FPDBodyPose Flown = M_DrawnBody;
	M_Grab.Reset();
	for (FPDFoot& Foot : M_Feet)
	{
		Foot.State = EPDFootState::Planted;
		Foot.Position = Foot.Foothold;
		Foot.Target = Foot.Foothold;
		Foot.bIsDue = false;
	}
	bM_IsMoving = false;
	M_StandingSeconds = SettledSeconds;
	MeasureSpeed();
	UpdateBody(0.0, true);
	M_LandingOffset = Flown.Offset - M_Body.GetPose().Offset;
	M_LandingTurn = GetTurnVector(Flown.Rotation * M_Body.GetPose().Rotation.Inverse());
	M_Body.Land(LandingWeight);
	DrawBody(0.0);
}

void FPDLegsSolver::DrawBody(const double Seconds)
{
	using namespace PDLegsSolverGrabPrivate;
	const double Left = FMath::Exp(-LandingEase * Seconds);
	M_LandingOffset *= Left;
	M_LandingTurn *= Left;
	M_DrawnBody = M_Body.GetPose();
	M_DrawnBody.Offset += M_LandingOffset;
	M_DrawnBody.Rotation = MakeTurn(M_LandingTurn) * M_DrawnBody.Rotation;
}

void FPDLegsSolver::StepGrab(const double Seconds)
{
	if (M_Grab.GetPhase() == EPDGrabPhase::Crouch)
	{
		const FVector Direction = PDLegsMath::GetFlat(
			M_Motion.ToLocal(GetGrabSeat().GetLocation())).GetSafeNormal();
		M_Grab.UpdateCrouch(M_Rig, M_DrawnBody, Direction, Seconds);
		M_DrawnBody = M_Grab.GetPose();
		return;
	}
	for (int32 Leg = 0; Leg < M_Feet.Num() && M_Grab.GetPhase() == EPDGrabPhase::LeapOff; ++Leg)
	{
		// By now somebody has looked at the ground below it.
		const double Ground = M_Feet[Leg].Foothold.Z;
		M_Feet[Leg].Foothold = PDLegsMath::GetFlat(M_Motion.ToWorld(GetHome(Leg))) + FVector(0.0, 0.0, Ground);
		M_Grab.SetLandingPlace(Leg, M_Motion.ToLocal(M_Feet[Leg].Foothold));
	}
	M_Grab.SetHullInFrame(FTransform(
		M_Motion.Rotation.Inverse() * M_GrabbedHull.GetRotation(), M_Motion.ToLocal(M_GrabbedHull.GetLocation())));
	M_Grab.Update(M_Rig, M_Motion, Seconds);
	M_DrawnBody = M_Grab.GetPose();
	for (int32 Leg = 0; Leg < M_Feet.Num(); ++Leg)
	{
		M_Feet[Leg].Position = M_Motion.ToWorld(M_Grab.GetClaw(Leg));
	}
	FPDBodyWish Wish;
	Wish.Acceleration = M_Motion.DirectionToLocal(PDLegsMath::GetFlat(M_Motion.Acceleration));
	Wish.YawRate = M_Motion.YawRate;
	UpdateFringe(Wish, Seconds);
}
