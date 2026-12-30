// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegsGrabPlan.h"
#include "PDWormArm.h"
#include "PDWormDriver.h"
#include "PDWormFall.h"
#include "PDWormPose.h"
#include "PDWormRig.h"
#include "PDWormTrail.h"

/** What a worm does. */
enum class EPDWormPhase : uint8
{
	// Follows its unit.
	Crawls,
	// Comes up out of the ground.
	BreaksOut,
	// Stands out of the ground, sways and strikes.
	Raised,
	// Goes back into the ground head first, and the body follows over the same arch.
	Dives,
	// Drags something behind it, tail first.
	Drags,
	// On its way round a vehicle.
	Climbs,
	// Wound round the vehicle.
	Holds,
	// Raises its head off the vehicle before it goes.
	Leaves,
	Dead
};

/** A place where the body goes into the ground or comes out of it. */
struct FPDWormHole
{
	FVector Place = FVector::ZeroVector;
	// Of the body, from tail to head.
	FVector Direction = FVector::UpVector;
	double Radius = 0.0;
	// How fast the body slides through it.
	double Speed = 0.0;
};

/** A question for the ground under a place. */
struct FPDWormQuestion
{
	// A joint of the dead body, or INDEX_NONE for the end that leads a living worm.
	int32 Joint = INDEX_NONE;
	FVector From = FVector::ZeroVector;
};

/** Numbers of a worm that is built like a corkscrew, in cm and radians. */
struct FPDWormScrew
{
	double Radius = 72.0;
	double ForwardPerTurn = 161.5;
	// The outer side of the straight mesh: its back at the neck, and turned like this for every cm towards the head.
	double OuterPerCm = -0.0044;
};

/** Moves the body of a worm. It knows nothing of the engine; places are in the world. */
class RTS_SURVIVAL_API FPDWormSolver
{
public:
	void Init(FPDWormRig Rig, EPDWormWay Way, uint32 Seed);
	void SetScrew(const FPDWormScrew& Screw) { M_Screw = Screw; }
	/** Lays the worm out behind its unit, as if it had just come there. */
	void Restart(const FTransform& Unit);
	void Update(const FTransform& Unit, double Seconds);

	void GetGroundQuestions(TArray<FPDWormQuestion>& OutQuestions) const;
	void AnswerGround(int32 Joint, double Height);

	/** Whether its waves come out of the ground when it crawls. */
	void SetShown(const bool bShows) { bM_Shows = bShows; }
	/** @return False when it cannot: dead, on a vehicle, or a worm that only drills. */
	bool Surface(const FVector& Look);
	void LookAt(const FVector& Look) { M_Look = Look; }
	bool Strike(const FVector& Target, double Seconds);
	/** Bores its head into a place and keeps turning there for so long. @return False when it is no crawling screw. */
	bool Drill(const FVector& Target, double Seconds);
	void Dive();
	/** Bites something and drags it: the tail follows the unit, the mouth stays at the place. */
	bool StartDrag(const FVector& Place);
	void MoveDragged(const FVector& Place);
	void StopDrag();
	bool StartCoil(const FPDGrabTarget& Target, const FTransform& Hull);
	void MoveVehicle(const FPDGrabTarget& Target, const FTransform& Hull);
	void StopCoil();
	void StartDeath(bool bSinksAway);

	EPDWormPhase GetPhase() const { return M_Phase; }
	bool GetIsOnVehicle() const { return bM_HasVehicle; }
	/** @return 1 when it has wound itself round the vehicle, less on the way there and away. */
	double GetCoilFraction() const;
	const FPDWormRig& GetRig() const { return M_Rig; }
	const FPDWormPose& GetPose() const { return M_Pose; }
	const FPDWormArm& GetArm() const { return M_Arm; }
	const FPDWormTrail& GetTrail() const { return M_Trail; }
	/** @return Height of the ground where its head is. */
	double GetGround() const { return M_Ground; }
	FVector GetMouth() const;
	double GetJaws() const;
	/** @return 1 when the stylet is pushed out as far as it goes. */
	double GetStylet() const;
	const TArray<FPDWormHole>& GetHoles() const { return M_Holes; }
	/** @return How fast the head goes, in cm/s. */
	double GetHeadSpeed() const { return M_HeadSpeed; }
	const FPDWormFall& GetFall() const { return M_Fall; }

private:
	FPDWormRig M_Rig;
	EPDWormWay M_Way = EPDWormWay::Humps;
	FPDWormScrew M_Screw;
	FVector M_DrillTarget = FVector::ZeroVector;
	double M_DrillLeft = 0.0;
	// It unscrews along its own way first when the plate stands too far to the side to bore there in one bend.
	bool bM_PullsBack = false;
	double M_BackSpeed = 0.0;
	// Since it began to drill; it does not go back without end.
	double M_PulledBack = 0.0;
	// Radians that it turned on the spot, and how fast it does.
	double M_Spin = 0.0;
	double M_SpinSpeed = 0.0;
	uint32 M_Seed = 0;
	EPDWormPhase M_Phase = EPDWormPhase::Crawls;
	double M_PhaseSeconds = 0.0;

	FVector M_Unit = FVector::ZeroVector;
	FVector M_UnitForward = FVector::ForwardVector;
	FVector M_UnitVelocity = FVector::ZeroVector;
	// Where the unit stood when the worm stood up.
	FVector M_StandsFor = FVector::ZeroVector;

	double M_Ground = 0.0;
	double M_GroundAhead = 0.0;
	bool bM_Shows = true;
	FVector M_Look = FVector::ZeroVector;

	FPDWormDriver M_Driver;
	// What is left between the driver and the end that it leads, after it took over.
	FVector M_Joins = FVector::ZeroVector;
	FPDWormTrail M_Trail;
	FPDWormCourse M_Course;
	FPDWormArm M_Arm;
	// While it drags: from the tail to the hole.
	double M_DragLength = 0.0;
	// What it holds, and how far the hole is from there.
	FVector M_Bite = FVector::ZeroVector;
	double M_DragReach = 0.0;
	FVector M_DragDirection = FVector::ForwardVector;

	bool bM_HasVehicle = false;
	FPDGrabTarget M_Target;
	FTransform M_Hull = FTransform::Identity;
	// The part of its way that is on the vehicle, in the space of the hull.
	FPDWormTrail M_OnVehicle;
	FVector M_Roof = FVector::ZeroVector;
	// Where the head rests and where it strikes, in the space of the hull.
	FVector M_HeadRest = FVector::ZeroVector;
	FVector M_StingPlace = FVector::ZeroVector;
	double M_NextSting = 0.0;

	TArray<FPDWormPoint> M_Line;
	FPDWormPose M_Pose;
	TArray<FVector> M_JointsBefore;
	double M_LastSeconds = 0.0;
	double M_HeadSpeed = 0.0;
	double M_Pulse = 0.0;
	TArray<FPDWormHole> M_Holes;
	FPDWormFall M_Fall;
	bool bM_SinksAway = false;

	void ChangePhase(EPDWormPhase Phase);
	void FollowUnit(const FTransform& Unit, double Seconds);
	void Step(double Seconds);
	double GetLead() const;
	void Crawl(double Seconds);
	/** Turns the screw while it drills. @return Whether it drills and its unit stands. */
	bool Spin(double Seconds);
	/** @return Where the head has to go so that the mouth is in the plate. */
	FVector GetBoreGoal(const FVector& Place) const;
	/** Unscrews when the goal is too close beside it. @return Whether it still goes back. */
	bool PullBack(const FVector& Goal, double Seconds);
	void StopPullingBack();
	void BreakOut(double Seconds);
	void Stand(double Seconds);
	void DiveOn(double Seconds);
	void Drag(double Seconds);
	void Climb(double Seconds);
	void Hold(double Seconds);
	void Leave(double Seconds);
	/** Lets the driver take over an end of the trail that is at this place. */
	void TakeOver(const FVector& Place, const FVector& Direction, double Speed);
	/** @return Place that the driver gives, joined on to where its end was. */
	FVector GetDriven() const;
	/** @return Direction away from the tail, seen from above. */
	FVector GetFlatTail() const;
	/** The ground under the leading end changes slowly, so that a kerb makes no kink. */
	void FeelGround(double Way);
	/** Makes the free part of the body a part of its way. */
	void FreezeArm();
	/** @return Place at the end of the way on the vehicle, in the world. */
	FPDWormPoint GetCoilEnd(FVector& OutDirection) const;
	void TowTail();
	/** Holds the head beside the turret, a quarter turn on from the last coil, where the neck need not bend sharply. */
	void HoldHead();
	/** From the head down into the ground, or down onto it. */
	void PlanDive(const FVector& Direction, double Distance);

	bool GetIsFree() const;
	void Draw(double Seconds);
	void DrawScrew();
	FVector GetScrewPlace(double Distance, FVector& OutOuter) const;
	void Swell(double Seconds);
	void FindHoles(double Seconds);
	void DrawDead(double Seconds);
};
