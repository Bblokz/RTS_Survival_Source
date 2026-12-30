// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormSolver.h"

namespace PDWormSolverPrivate
{
	constexpr double LongestStep = 1.0 / 60.0;
	constexpr double SpareWay = 60.0;
	// How far the head goes before its unit, as a share of what the mesh shows before its middle.
	constexpr double LeadShare = 0.5;
	// A unit that jumps this far in a frame was put somewhere else.
	constexpr double JumpDistance = 900.0;
	constexpr double VelocitySeconds = 0.12;
	constexpr double GroundEvery = 80.0;
	constexpr double JoinsOver = 350.0;
	constexpr double LeaveSeconds = 0.9;
	// A screw that drills on the spot: a turn a second, with its mouth a little inside the plate.
	constexpr double DrillSpin = UE_DOUBLE_TWO_PI;
	constexpr double SpinUpSeconds = 0.25;
	constexpr double BoresIn = 40.0;
	constexpr double FurthestBore = 700.0;
	// Faster, and the thread turns it round so quickly that nobody sees it bore.
	constexpr double BoreSpeed = 850.0;
	constexpr double StandingSpeed = 40.0;
	// It unscrews at this speed, at most this far for one target.
	constexpr double BackSpeed = 950.0;
	constexpr double BackAcceleration = 2600.0;
	constexpr double FurthestBack = 1400.0;
	constexpr double NearlyThere = 45;
	// It goes back this much farther than its bend needs: with no room to spare it would only go to and fro.
	constexpr double SpareBack = 60.0;

	FVector GetLevel(const FVector& Direction, const FVector& Otherwise)
	{
		const FVector Flat = FVector(Direction.X, Direction.Y, 0.0).GetSafeNormal();
		return Flat.IsZero() ? Otherwise : Flat;
	}
}

void FPDWormSolver::Init(FPDWormRig Rig, const EPDWormWay Way, const uint32 Seed)
{
	M_Rig = MoveTemp(Rig);
	M_Way = Way;
	M_Seed = Seed;
	M_Driver.Init(FPDWormWaves::Make(M_Rig, Way));
	M_Arm.Init(M_Rig, Seed);
}

double FPDWormSolver::GetLead() const
{
	return PDWormSolverPrivate::LeadShare * M_Rig.Bones[M_Rig.Head].RestPose.GetLocation().X;
}

void FPDWormSolver::Restart(const FTransform& Unit)
{
	using namespace PDWormSolverPrivate;
	const FVector Forward = GetLevel(Unit.GetRotation().GetForwardVector(), FVector::ForwardVector);
	const double Way = M_Rig.Length + 2.0 * SpareWay;
	M_Unit = Unit.GetLocation();
	M_UnitForward = Forward;
	M_UnitVelocity = FVector::ZeroVector;
	bM_PullsBack = false;
	M_BackSpeed = 0.0;
	M_Look = M_Unit + Forward * M_Rig.Length;
	M_Ground = M_Unit.Z;
	M_GroundAhead = M_Unit.Z;
	M_Joins = FVector::ZeroVector;
	M_DrillLeft = 0.0;
	bM_HasVehicle = false;
	M_JointsBefore.Reset();
	M_Fall = FPDWormFall();
	M_Pose.Forget();
	ChangePhase(EPDWormPhase::Crawls);
	// It crawls there in thought, so that it lies in its waves.
	M_Driver.Restart(M_Unit + Forward * (GetLead() - Way), Forward, bM_Shows);
	M_Trail.Lay(M_Driver.GetPlace(M_Ground), Forward, SpareWay);
	while (M_Driver.GetWay() < Way)
	{
		M_Driver.GoOn(FPDWormTrail::Step, bM_Shows);
		M_Trail.MoveHead(M_Driver.GetPlace(M_Ground));
	}
	Draw(0.0);
}

void FPDWormSolver::ChangePhase(const EPDWormPhase Phase)
{
	M_Phase = Phase;
	M_PhaseSeconds = 0.0;
}

void FPDWormSolver::FollowUnit(const FTransform& Unit, const double Seconds)
{
	using namespace PDWormSolverPrivate;
	const FVector Place = Unit.GetLocation();
	const FVector Velocity = (Place - M_Unit) / Seconds;
	M_UnitVelocity += (Velocity - M_UnitVelocity) * (1.0 - FMath::Exp(-Seconds / VelocitySeconds));
	M_Unit = Place;
	M_UnitForward = GetLevel(Unit.GetRotation().GetForwardVector(), M_UnitForward);
}

void FPDWormSolver::Update(const FTransform& Unit, const double Seconds)
{
	using namespace PDWormSolverPrivate;
	if (Seconds <= 0.0)
	{
		return;
	}
	const TArray<FVector> Before = M_Pose.Joints;
	if (M_Phase == EPDWormPhase::Dead)
	{
		DrawDead(Seconds);
		return;
	}
	const bool bRides = bM_HasVehicle || M_Phase == EPDWormPhase::Drags;
	if (not bRides && FVector::Dist(Unit.GetLocation(), M_Unit) > JumpDistance)
	{
		Restart(Unit);
		return;
	}
	M_JointsBefore = Before;
	M_LastSeconds = Seconds;
	FollowUnit(Unit, Seconds);
	const int32 NumSteps = FMath::CeilToInt32(Seconds / LongestStep);
	for (int32 Index = 0; Index < NumSteps; ++Index)
	{
		Step(Seconds / NumSteps);
	}
	Draw(Seconds);
	M_HeadSpeed = FVector::Dist(M_Pose.Joints.Last(), Before.Last()) / Seconds;
}

void FPDWormSolver::Step(const double Seconds)
{
	M_PhaseSeconds += Seconds;
	switch (M_Phase)
	{
	case EPDWormPhase::Crawls:
		Crawl(Seconds);
		break;
	case EPDWormPhase::BreaksOut:
		BreakOut(Seconds);
		break;
	case EPDWormPhase::Raised:
		Stand(Seconds);
		break;
	case EPDWormPhase::Dives:
		DiveOn(Seconds);
		break;
	case EPDWormPhase::Drags:
		Drag(Seconds);
		break;
	case EPDWormPhase::Climbs:
		Climb(Seconds);
		break;
	case EPDWormPhase::Holds:
		Hold(Seconds);
		break;
	case EPDWormPhase::Leaves:
		Leave(Seconds);
		break;
	default:
		break;
	}
	M_Trail.TrimTail(M_Rig.Length + PDWormSolverPrivate::SpareWay);
}

void FPDWormSolver::TakeOver(const FVector& Place, const FVector& Direction, const double Speed)
{
	M_Driver.Restart(Place, Direction, bM_Shows);
	M_Driver.SetSpeed(Speed);
	M_Joins = FVector(0.0, 0.0, Place.Z - M_Driver.GetPlace(M_Ground).Z);
}

FVector FPDWormSolver::GetDriven() const
{
	const double Left = 1.0 - FMath::SmoothStep(0.0, 1.0, M_Driver.GetWay() / PDWormSolverPrivate::JoinsOver);
	return M_Driver.GetPlace(M_Ground) + M_Joins * Left;
}

void FPDWormSolver::FeelGround(const double Way)
{
	M_Ground += (M_GroundAhead - M_Ground) * FMath::Min(Way / PDWormSolverPrivate::GroundEvery, 1.0);
}

bool FPDWormSolver::Spin(const double Seconds)
{
	using namespace PDWormSolverPrivate;
	const bool bDrills = M_DrillLeft > 0.0;
	M_DrillLeft -= bDrills ? Seconds : 0.0;
	M_PulledBack = bDrills ? M_PulledBack : 0.0;
	M_SpinSpeed += ((bDrills ? DrillSpin : 0.0) - M_SpinSpeed) * (1.0 - FMath::Exp(-Seconds / SpinUpSeconds));
	M_Spin = FMath::Fmod(M_Spin + M_SpinSpeed * Seconds, UE_DOUBLE_TWO_PI);
	return bDrills && M_UnitVelocity.SizeSquared2D() < FMath::Square(StandingSpeed);
}

FVector FPDWormSolver::GetBoreGoal(const FVector& Place) const
{
	using namespace PDWormSolverPrivate;
	// The head goes round with the thread, so only a part of its length points forward.
	const double Thread = FVector2D(UE_DOUBLE_TWO_PI * M_Screw.Radius, M_Screw.ForwardPerTurn).Size();
	const double Before = M_Rig.HeadLength * M_Screw.ForwardPerTurn / Thread - BoresIn;
	const FVector Head = M_Trail.GetHead().Position;
	const FVector ToPlate = GetLevel(M_DrillTarget - Head, M_Trail.GetHeadDirection());
	const FVector FromPlace = M_DrillTarget - ToPlate * Before - Place;
	return Place + FVector(FromPlace.X, FromPlace.Y, 0.0).GetClampedToMaxSize(FurthestBore);
}

bool FPDWormSolver::PullBack(const FVector& Goal, const double Seconds)
{
	using namespace PDWormSolverPrivate;
	const FVector Head = M_Trail.GetHead().Position;
	const double WayBack = M_Driver.GetWayBack(Head, M_Trail.GetHeadDirection(), Goal);
	const bool bIsFarOff = FVector::DistSquared2D(Head, Goal) > FMath::Square(NearlyThere);
	bM_PullsBack |= WayBack > 0.0 && bIsFarOff && M_PulledBack < FurthestBack;
	if (not bM_PullsBack)
	{
		return false;
	}
	const bool bGoesOn = WayBack > -SpareBack && M_PulledBack < FurthestBack;
	const double MostChange = BackAcceleration * Seconds;
	M_BackSpeed += FMath::Clamp((bGoesOn ? BackSpeed : 0.0) - M_BackSpeed, -MostChange, MostChange);
	if (not bGoesOn && M_BackSpeed <= 0.0)
	{
		StopPullingBack();
		return false;
	}
	M_PulledBack += M_BackSpeed * Seconds;
	M_Trail.CutHead(M_Trail.GetHead().Distance - M_BackSpeed * Seconds);
	const double Missing = M_Rig.Length + SpareWay - M_Trail.GetLength();
	if (Missing > 0.0)
	{
		M_Trail.MoveTail(M_Trail.GetPoints()[0].Position - M_Trail.GetTailDirection() * Missing);
	}
	return true;
}

void FPDWormSolver::StopPullingBack()
{
	bM_PullsBack = false;
	M_BackSpeed = 0.0;
	TakeOver(M_Trail.GetHead().Position, M_Trail.GetHeadDirection(), 0.0);
}

void FPDWormSolver::Crawl(const double Seconds)
{
	const FVector Place = M_Unit + M_UnitForward * GetLead();
	const bool bBores = Spin(Seconds);
	const FVector Goal = bBores ? GetBoreGoal(Place) : Place;
	if (bBores && PullBack(Goal, Seconds))
	{
		return;
	}
	if (bM_PullsBack)
	{
		StopPullingBack();
	}
	M_Driver.SetAims(bBores ? PDWormSolverPrivate::BoreSpeed : 0.0);
	M_Driver.Update(Goal, bBores ? FVector::ZeroVector : M_UnitVelocity, bM_Shows, Seconds);
	FeelGround(M_Driver.GetSpeed() * Seconds);
	M_Trail.MoveHead(GetDriven());
}

void FPDWormSolver::GetGroundQuestions(TArray<FPDWormQuestion>& OutQuestions) const
{
	OutQuestions.Reset();
	if (M_Phase != EPDWormPhase::Dead)
	{
		const bool bIsTail = M_Phase == EPDWormPhase::Drags;
		OutQuestions.Add({INDEX_NONE, bIsTail ? M_Trail.GetPoints()[0].Position : M_Pose.Joints.Last()});
		return;
	}
	// One joint after the other: the ground under a body that falls does not change much.
	const int32 Joint = FMath::FloorToInt32(M_Fall.GetSeconds() * 60.0) % M_Pose.Joints.Num();
	OutQuestions.Add({Joint, M_Pose.Joints[Joint]});
}

void FPDWormSolver::AnswerGround(const int32 Joint, const double Height)
{
	if (Joint == INDEX_NONE)
	{
		M_GroundAhead = Height;
		return;
	}
	if (M_Fall.GetHasStarted())
	{
		M_Fall.SetGround(Joint, Height);
	}
}

bool FPDWormSolver::GetIsFree() const
{
	return M_Phase == EPDWormPhase::Raised || M_Phase == EPDWormPhase::Drags || M_Phase == EPDWormPhase::Holds ||
		M_Phase == EPDWormPhase::Leaves;
}

FVector FPDWormSolver::GetMouth() const
{
	return M_Pose.Joints.IsEmpty() ? M_Unit : M_Pose.Joints.Last() + M_Pose.Rotations.Last().GetForwardVector() * M_Rig.HeadLength;
}

double FPDWormSolver::GetJaws() const
{
	if (GetIsFree())
	{
		return M_Arm.GetJaws();
	}
	if (M_Phase == EPDWormPhase::Dead)
	{
		return 0.45 * FMath::Min(M_Fall.GetSeconds() / 0.5, 1.0);
	}
	// It comes out of the ground with its mouth open, and digs with small bites.
	return M_Phase == EPDWormPhase::BreaksOut ? FMath::Min(M_Course.GetShare(), 1.0) : 0.1 + 0.1 * FMath::Sin(5.0 * M_Pulse);
}

double FPDWormSolver::GetStylet() const
{
	return GetIsFree() ? M_Arm.GetStylet() : 0.0;
}

double FPDWormSolver::GetCoilFraction() const
{
	switch (M_Phase)
	{
	case EPDWormPhase::Climbs:
		return 0.95 * FMath::Min(M_Course.GetShare(), 1.0);
	case EPDWormPhase::Holds:
		return 1.0;
	case EPDWormPhase::Leaves:
		return 1.0 - FMath::Min(M_PhaseSeconds / PDWormSolverPrivate::LeaveSeconds, 1.0);
	default:
		return 0.0;
	}
}
