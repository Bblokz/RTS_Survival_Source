// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormSolver.h"

#include "PDWormCoil.h"

namespace PDWormActionsPrivate
{
	// A unit that goes this far or this fast no longer stands.
	constexpr double WalksAway = 90.0;
	constexpr double WalksOff = 60.0;

	constexpr double BurstSpeed = 850.0;
	constexpr double BurstAcceleration = 2200.0;
	constexpr double DiveSpeed = 760.0;
	constexpr double DiveAcceleration = 900.0;
	constexpr double ClimbSpeed = 900.0;
	// It slows down before the end of its way.
	constexpr double EndSpeed = 200.0;
	constexpr double EndGain = 2.0;
	// Narrowest bend of a body, in its longest bones.
	constexpr double BendBones = 3.1;
	constexpr int32 NumRoomTrials = 6;
	constexpr double MoreRoom = 1.15;
	// Radius that it looks for, as a share of that room.
	constexpr double WidestBend = 0.8;
	// From the hole to what it holds: closer by, the neck would have to bend too sharply.
	constexpr double LeastDragReach = 0.38;
	constexpr double MostDragReach = 0.45;
	// Between two joints of a neck that becomes a part of the way.
	constexpr int32 NumFrozenPoints = 6;

	constexpr double CoilHeight = 4.7;
	// The head stands across the turret, high over the ring. A search over many tanks and ways up found these: the neck
	// bends only so far, and from here its mouth really gets down to the roof.
	constexpr double RestTurn = 2.65;
	constexpr double RestOfRing = 1.04;
	constexpr double RestHeight = 5.1;
	constexpr double RestPitch = -0.63;
	constexpr double StingOfRing = 0.1;
	constexpr double StingDrawn = 0.77;
	constexpr double StingTurn = 2.65;
	constexpr double StingPitch = -0.05;
	constexpr double FirstSting = 0.7;
	constexpr double StingEvery = 2.6;
	constexpr double StingSeconds = 1.5;
	constexpr double LeaveSeconds = 0.9;
	constexpr double LatestLeave = 2.4;
	constexpr double CalmSpeed = 60.0;
	constexpr double LeaveRoom = 260.0;

	FVector GetFlatDirection(const FVector& Direction, const FVector& Otherwise)
	{
		const FVector Flat = FVector(Direction.X, Direction.Y, 0.0).GetSafeNormal();
		return Flat.IsZero() ? Otherwise : Flat;
	}
}

bool FPDWormSolver::Surface(const FVector& Look)
{
	using namespace PDWormActionsPrivate;
	const bool bCan = M_Phase == EPDWormPhase::Crawls || M_Phase == EPDWormPhase::Dives;
	if (M_Way == EPDWormWay::Screw || not bCan)
	{
		return false;
	}
	M_Look = Look;
	const FVector Head = M_Trail.GetHead().Position;
	const FVector Direction = M_Trail.GetHeadDirection();
	const FVector Flat = GetFlatDirection(Direction, M_UnitForward);
	const double Bend = BendBones * M_Rig.GetLongestBone();
	const double Height = FMath::Max(M_Ground, Head.Z + 0.6 * Bend);
	// The more it points down, the more room it needs to turn.
	const double Run = Bend * (1.0 + FMath::Max(-Direction.Z, 0.0));
	const FVector Hole(Head.X + Flat.X * Run, Head.Y + Flat.Y * Run, Height);
	M_Course.Start(Head, FMath::Max(M_Driver.GetSpeed(), 150.0));
	M_Course.AddBend(Direction, Hole, (Flat * 0.3 + FVector::UpVector).GetSafeNormal());
	M_StandsFor = M_Unit;
	ChangePhase(EPDWormPhase::BreaksOut);
	return true;
}

void FPDWormSolver::BreakOut(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	M_Trail.MoveHead(M_Course.Advance(BurstSpeed, BurstAcceleration, Seconds));
	if (not M_Course.GetIsDone())
	{
		return;
	}
	M_Arm.SetStance(M_Arm.GetOwnStance());
	M_Arm.Start(M_Trail.GetHead(), M_Course.GetEndDirection(), M_Course.GetSpeed(), M_Look);
	ChangePhase(EPDWormPhase::Raised);
}

void FPDWormSolver::Stand(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	M_Arm.Update(M_Look, Seconds);
	const bool bGoes = M_UnitVelocity.Size2D() > WalksOff || (M_Unit - M_StandsFor).Size2D() > WalksAway;
	if (bGoes && not M_Arm.GetIsStriking())
	{
		Dive();
	}
}

bool FPDWormSolver::Strike(const FVector& Target, const double Seconds)
{
	const bool bIsUp = M_Phase == EPDWormPhase::Raised || M_Phase == EPDWormPhase::Holds;
	if (not bIsUp || M_Arm.GetIsStriking())
	{
		return false;
	}
	M_Arm.Strike(Target, Seconds);
	return true;
}

bool FPDWormSolver::Drill(const FVector& Target, const double Seconds)
{
	if (M_Way != EPDWormWay::Screw || M_Phase != EPDWormPhase::Crawls)
	{
		return false;
	}
	M_DrillTarget = Target;
	M_DrillLeft = Seconds;
	return true;
}

void FPDWormSolver::FreezeArm()
{
	using namespace PDWormActionsPrivate;
	const int32 First = M_Pose.FirstFree;
	const int32 Last = M_Pose.Joints.Num() - 1;
	if (First < 1 || First >= Last)
	{
		M_Trail.Append(M_Arm.GetPoints());
		return;
	}
	// A smooth line through the joints as they were drawn: they give way where the arm bends too sharply.
	const TArray<FVector>& Joints = M_Pose.Joints;
	const FVector Beyond = Joints[Last] + M_Pose.Rotations[Last].GetForwardVector() * M_Rig.Lengths[Last - 1];
	M_Trail.CutHead(M_Trail.GetNearest(Joints[First], M_Rig.Length));
	TArray<FPDWormPoint> Line;
	for (int32 Joint = First; Joint < Last; ++Joint)
	{
		const FVector& From = Joints[Joint];
		const FVector& To = Joints[Joint + 1];
		const FVector FromPull = (To - Joints[Joint - 1]) * 0.5;
		const FVector ToPull = ((Joint + 2 <= Last ? Joints[Joint + 2] : Beyond) - From) * 0.5;
		for (int32 Index = 1; Index <= NumFrozenPoints; ++Index)
		{
			const double Share = static_cast<double>(Index) / NumFrozenPoints;
			const FVector Up = FMath::Lerp(M_Pose.Rotations[Joint].GetUpVector(), M_Pose.Rotations[Joint + 1].GetUpVector(), Share);
			Line.Add({FPDWormCourse::GetBend(From, FromPull, To, ToPull, Share), Up.GetSafeNormal(), 0.0});
		}
	}
	M_Trail.Append(Line);
}

void FPDWormSolver::PlanDive(const FVector& Direction, const double Distance)
{
	using namespace PDWormActionsPrivate;
	const FVector Head = M_Trail.GetHead().Position;
	const FVector Flat = GetFlatDirection(Direction, M_UnitForward);
	const double Bend = BendBones * M_Rig.GetLongestBone();
	const double End = M_Ground + M_Driver.GetStartHeight(bM_Shows);
	M_Course.Start(Head, 60.0);
	if (End > M_Ground - M_Rig.BodyRadius)
	{
		// It lives on the ground and lays its head down.
		FVector Down;
		FVector Unused;
		double Room = Distance + Bend;
		for (int32 Trial = 0; Trial < NumRoomTrials; ++Trial, Room *= MoreRoom)
		{
			// The higher its head, the farther away it comes down.
			Down = Head + Flat * Room;
			Down.Z = End;
			if (FPDWormCourse::FindWidest(Down - Head, M_Trail.GetHeadDirection(), Flat, Unused, Unused) * WidestBend * Bend < 1.0)
			{
				break;
			}
		}
		M_Course.AddBend(M_Trail.GetHeadDirection(), Down, Flat);
		return;
	}
	const FVector Hole = Head + Flat * Distance;
	const FVector Down = (Flat * 0.45 - FVector::UpVector).GetSafeNormal();
	M_Course.AddBend(M_Trail.GetHeadDirection(), FVector(Hole.X, Hole.Y, M_Ground), Down);
	const FVector Under = Hole + Flat * FMath::Max(1.5 * Bend, 1.2 * (M_Ground - End));
	M_Course.AddBend(Down, FVector(Under.X, Under.Y, End), Flat);
}

void FPDWormSolver::Dive()
{
	if (M_Phase != EPDWormPhase::Raised)
	{
		return;
	}
	const double Height = M_Arm.GetTip().Z - M_Ground;
	FreezeArm();
	PlanDive(M_Trail.GetHeadDirection(), FMath::Max(0.8 * Height, 2.0 * M_Rig.GetLongestBone()));
	ChangePhase(EPDWormPhase::Dives);
}

void FPDWormSolver::DiveOn(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	M_Trail.MoveHead(M_Course.Advance(FMath::Max(DiveSpeed, 1.2 * M_UnitVelocity.Size2D()), DiveAcceleration, Seconds));
	if (not M_Course.GetIsDone())
	{
		return;
	}
	TakeOver(M_Trail.GetHead().Position, M_Course.GetEndDirection(), M_Course.GetSpeed());
	ChangePhase(EPDWormPhase::Crawls);
}

bool FPDWormSolver::StartDrag(const FVector& Place)
{
	using namespace PDWormActionsPrivate;
	if (M_Phase != EPDWormPhase::Raised)
	{
		return false;
	}
	M_Arm.Bite(Place);
	M_Bite = Place;
	const double Reach = (M_Trail.GetHead().Position - Place).Size2D();
	M_DragReach = FMath::Clamp(Reach, LeastDragReach * M_Rig.Length, MostDragReach * M_Rig.Length);
	M_DragLength = M_Trail.GetLength();
	M_DragDirection = GetFlatTail();
	TakeOver(M_Trail.GetPoints()[0].Position, M_DragDirection, 0.0);
	ChangePhase(EPDWormPhase::Drags);
	return true;
}

FVector FPDWormSolver::GetFlatTail() const
{
	return PDWormActionsPrivate::GetFlatDirection(-M_Trail.GetTailDirection(), -M_UnitForward);
}

void FPDWormSolver::Drag(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	if (M_UnitVelocity.Size2D() > 0.5 * WalksOff)
	{
		M_DragDirection = GetFlatDirection(M_UnitVelocity, M_DragDirection);
	}
	// The tail goes on only as far as the hole has to follow what it holds.
	const double HoleReach = FVector::DotProduct(M_Trail.GetHead().Position - M_Bite, M_DragDirection);
	const double ToTail = FVector::DotProduct(M_Trail.GetPoints()[0].Position - M_Bite, M_DragDirection);
	const FVector Goal = M_Bite + M_DragDirection * (ToTail + M_DragReach - HoleReach);
	M_Driver.Update(Goal, M_UnitVelocity, bM_Shows, Seconds);
	FeelGround(M_Driver.GetSpeed() * Seconds);
	M_Trail.MoveTail(GetDriven());
	M_Trail.CutHead(M_Trail.GetPoints()[0].Distance + M_DragLength);
	M_Arm.MoveHole(M_Trail.GetHead(), M_Trail.GetHeadDirection());
	M_Arm.Update(M_Look, Seconds);
}

void FPDWormSolver::MoveDragged(const FVector& Place)
{
	if (M_Phase == EPDWormPhase::Drags)
	{
		M_Bite = Place;
		M_Arm.Bite(Place);
	}
}

void FPDWormSolver::StopDrag()
{
	if (M_Phase != EPDWormPhase::Drags)
	{
		return;
	}
	M_Arm.Release();
	M_StandsFor = M_Unit;
	FPDWormStance Stance = M_Arm.GetOwnStance();
	Stance.Height += FMath::Max(M_Ground - M_Trail.GetHead().Position.Z, 0.0);
	M_Arm.SetStance(Stance);
	ChangePhase(EPDWormPhase::Raised);
}

bool FPDWormSolver::StartCoil(const FPDGrabTarget& Target, const FTransform& Hull)
{
	const bool bIsRaised = M_Phase == EPDWormPhase::Raised;
	if (M_Way == EPDWormWay::Screw || (M_Phase != EPDWormPhase::Crawls && not bIsRaised))
	{
		return false;
	}
	const FVector Head = bIsRaised ? M_Pose.Joints.Last() : M_Trail.GetHead().Position;
	const FVector Direction = Hull.GetRotation().UnrotateVector(bIsRaised
		? M_Pose.Rotations.Last().GetForwardVector() : M_Trail.GetHeadDirection());
	const FPDWormCoil Coil = FPDWormCoil::Make(M_Rig, Target, Hull.InverseTransformPosition(Head), Direction);
	if (Coil.Way.IsEmpty())
	{
		return false;
	}
	if (bIsRaised)
	{
		FreezeArm();
	}
	MoveVehicle(Target, Hull);
	M_Roof = Coil.Roof;
	M_Course.Start(Coil.Way[0], FMath::Max(M_Driver.GetSpeed(), 100.0));
	M_Course.AddPoints(Coil.Way);
	M_OnVehicle.Lay(Coil.Way[0], Direction, FPDWormTrail::Step);
	M_Trail.CutHead(M_Trail.GetHead().Distance - FPDWormTrail::Step);
	bM_HasVehicle = true;
	ChangePhase(EPDWormPhase::Climbs);
	return true;
}

void FPDWormSolver::MoveVehicle(const FPDGrabTarget& Target, const FTransform& Hull)
{
	M_Target = Target;
	M_Hull = Hull;
}

FPDWormPoint FPDWormSolver::GetCoilEnd(FVector& OutDirection) const
{
	const FPDWormPoint& End = M_OnVehicle.GetHead();
	const FQuat Turn = M_Hull.GetRotation();
	OutDirection = Turn.RotateVector(M_OnVehicle.GetHeadDirection());
	return {M_Hull.TransformPosition(End.Position), Turn.RotateVector(End.Up), End.Distance};
}

void FPDWormSolver::TowTail()
{
	const FVector Joins = M_Hull.TransformPosition(M_OnVehicle.GetPoints()[0].Position);
	if (FVector::Dist(Joins, M_Trail.GetHead().Position) < 1.0)
	{
		return;
	}
	// The vehicle came back over the way: what it covers is forgotten, so that the body does not fold.
	const double MostBack = 0.4 * M_Trail.GetLength();
	double Back = 0.0;
	while (Back < MostBack && FVector::DotProduct(Joins - M_Trail.GetHead().Position, M_Trail.GetHeadDirection()) <
		0.5 * FVector::Dist(Joins, M_Trail.GetHead().Position))
	{
		M_Trail.CutHead(M_Trail.GetHead().Distance - FPDWormTrail::Step);
		Back += FPDWormTrail::Step;
	}
	M_Trail.MoveHead(Joins);
}

void FPDWormSolver::Climb(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	TowTail();
	const double Speed = FMath::Min(ClimbSpeed, EndSpeed + EndGain * M_Course.GetRest());
	M_OnVehicle.MoveHead(M_Course.Advance(Speed, 2.0 * DiveAcceleration, Seconds));
	if (not M_Course.GetIsDone())
	{
		return;
	}
	FVector Direction;
	const FPDWormPoint End = GetCoilEnd(Direction);
	const FVector& Head = M_OnVehicle.GetHead().Position;
	const FVector Out(Head.X - M_Roof.X, Head.Y - M_Roof.Y, 0.0);
	const double Sense = FVector::CrossProduct(Out, M_OnVehicle.GetHeadDirection()).Z < 0.0 ? -1.0 : 1.0;
	const FVector Rest = FQuat(FVector::UpVector, Sense * RestTurn).RotateVector(Out);
	M_HeadRest = FVector(M_Roof.X, M_Roof.Y, Head.Z + RestHeight * M_Rig.BodyRadius) + Rest * RestOfRing;
	M_StingPlace = M_Roof + Rest * StingOfRing;
	// Of the hatches around it the highest one counts: the head may not go through them.
	const double OnRoof = FPDWormCoil::GetRestHeight(M_Target, M_StingPlace, M_Rig.BodyRadius) - M_Rig.BodyRadius;
	M_StingPlace.Z = FMath::Max(OnRoof, Head.Z - 0.5 * M_Rig.BodyRadius);
	HoldHead();
	M_Arm.Start(End, Direction, M_Course.GetSpeed(), M_Hull.TransformPosition(M_HeadRest));
	M_NextSting = FirstSting;
	ChangePhase(EPDWormPhase::Holds);
}

void FPDWormSolver::HoldHead()
{
	using namespace PDWormActionsPrivate;
	const FVector ToRest = M_HeadRest - M_OnVehicle.GetHead().Position;
	const FVector ToRoof = M_Roof - M_HeadRest;
	const double Turn = FMath::Atan2(FVector::CrossProduct(ToRest, ToRoof).Z, ToRest.X * ToRoof.X + ToRest.Y * ToRoof.Y);
	FPDWormStance Stance;
	Stance.Height = ToRest.Z;
	Stance.Reach = ToRest.Size2D();
	Stance.Pitch = RestPitch;
	Stance.Sway = 0.5;
	Stance.Turn = Turn;
	Stance.StrikeTurn = Turn < 0.0 ? -StingTurn : StingTurn;
	Stance.StrikePitch = StingPitch;
	Stance.DrawnReach = StingDrawn;
	M_Arm.SetStance(Stance);
}

void FPDWormSolver::Hold(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	TowTail();
	FVector Direction;
	const FPDWormPoint End = GetCoilEnd(Direction);
	M_Arm.MoveHole(End, Direction);
	if (M_PhaseSeconds > M_NextSting && not M_Arm.GetIsStriking())
	{
		M_NextSting = M_PhaseSeconds + StingEvery;
		M_Arm.Strike(M_Hull.TransformPosition(M_StingPlace), StingSeconds);
	}
	M_Arm.Update(M_Hull.TransformPosition(M_HeadRest), Seconds);
}

void FPDWormSolver::StopCoil()
{
	using namespace PDWormActionsPrivate;
	if (M_Phase != EPDWormPhase::Climbs && M_Phase != EPDWormPhase::Holds)
	{
		return;
	}
	if (M_Phase == EPDWormPhase::Climbs)
	{
		FVector Direction;
		const FPDWormPoint End = GetCoilEnd(Direction);
		M_Arm.Start(End, Direction, M_Course.GetSpeed(), M_Hull.TransformPosition(M_Roof));
	}
	FPDWormStance Stance = M_Arm.GetOwnStance();
	Stance.Height = CoilHeight * M_Rig.BodyRadius;
	Stance.Reach = Stance.Height;
	Stance.Pitch = 0.0;
	M_Arm.SetStance(Stance);
	ChangePhase(EPDWormPhase::Leaves);
}

void FPDWormSolver::Leave(const double Seconds)
{
	using namespace PDWormActionsPrivate;
	TowTail();
	FVector Direction;
	const FPDWormPoint End = GetCoilEnd(Direction);
	const FVector Middle = M_Hull.TransformPosition(M_Roof);
	M_Arm.MoveHole(End, Direction);
	M_Arm.Update(End.Position + Direction * M_Rig.Length, Seconds);
	const bool bIsCalm = M_Arm.GetTipVelocity().Size() < CalmSpeed || M_PhaseSeconds > LatestLeave;
	if (M_PhaseSeconds < LeaveSeconds || not bIsCalm || M_Arm.GetIsStriking())
	{
		return;
	}
	// From now on its whole way lies still in the world, and it slides off the vehicle along it.
	TArray<FPDWormPoint> Coils;
	for (const FPDWormPoint& Point : M_OnVehicle.GetPoints())
	{
		Coils.Add({M_Hull.TransformPosition(Point.Position), M_Hull.GetRotation().RotateVector(Point.Up), Point.Distance});
	}
	M_Trail.Append(Coils);
	FreezeArm();
	M_Ground = M_Hull.TransformPosition(FVector(0.0, 0.0, M_Target.GroundHeight)).Z;
	const FVector Flat = GetFlatDirection(M_Trail.GetHeadDirection(), M_UnitForward);
	const double ToMiddle = FVector::DotProduct(Middle - M_Trail.GetHead().Position, Flat);
	PlanDive(Flat, ToMiddle + 0.5 * M_Target.Parts[0].Field->GetBox().GetSize().Size2D() + LeaveRoom);
	bM_HasVehicle = false;
	M_StandsFor = M_Unit;
	ChangePhase(EPDWormPhase::Dives);
}

void FPDWormSolver::StartDeath(const bool bSinksAway)
{
	if (M_Phase == EPDWormPhase::Dead || M_Pose.Joints.IsEmpty())
	{
		return;
	}
	bM_SinksAway = bSinksAway;
	M_Fall.Start(M_Rig, M_Pose, M_JointsBefore, M_LastSeconds, M_Ground, M_Seed);
	ChangePhase(EPDWormPhase::Dead);
}
