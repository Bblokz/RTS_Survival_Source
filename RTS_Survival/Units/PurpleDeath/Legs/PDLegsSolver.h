// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegGait.h"
#include "PDLegRig.h"
#include "PDLegsBody.h"
#include "PDLegsDeath.h"
#include "PDLegsFringe.h"
#include "PDLegsGrab.h"
#include "PDLegsMotion.h"
#include "PDLegsThrow.h"
#include "PDLegsTuning.h"

/** What a claw is doing. */
enum class EPDFootState : uint8
{
	Planted,
	Swinging,
	// Held up and stabbed forward by a lunge.
	Lunging,
	// Jumps, or holds on to a vehicle.
	Grabbing,
	Dead
};

/** Why a claw was lifted; decides how the step looks. */
enum class EPDStepStyle : uint8
{
	Walk,
	// Puts itself right after a stop: lower and calmer.
	Settle,
	// Feels around while the creature stands.
	Feel
};

/** One claw. All places are in the world, in cm. */
struct FPDFoot
{
	EPDFootState State = EPDFootState::Planted;
	EPDStepStyle Style = EPDStepStyle::Walk;
	// Its turn in the gait has come; it lifts as soon as its neighbours stand.
	bool bIsDue = false;
	// The ground under Foothold has not been looked up yet.
	bool bNeedsGround = false;

	FVector Position = FVector::ZeroVector;
	FVector LiftedFrom = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
	// Where Target moves to; differs from it for a moment when the ground turns out higher or lower than guessed.
	FVector Foothold = FVector::ZeroVector;

	double Progress = 0.0;
	// Progress at which the foothold was chosen last.
	double LastAimed = 0.0;
	double SwingSeconds = 0.3;
	double Height = 10.0;
	double SideWave = 0.0;
	// This step's own small miss of the ideal foothold.
	FVector Stray = FVector::ZeroVector;
	double PlantedSeconds = 0.0;
	// This leg's own natural place, as an offset in the space of the resting creature.
	FVector HomeOffset = FVector::ZeroVector;
};

/** The solver asks for the ground under one foothold. */
struct FPDGroundQuestion
{
	int32 Leg = INDEX_NONE;
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
};

/**
 * Makes a creature walk from nothing but its own movement and the ground: plants claws in the world, picks footholds
 * ahead, carries the body on the claws and bends the legs. Plain C++: the anim proxy runs Update on a worker thread and
 * answers the ground questions on the game thread, the unit tests do both themselves.
 */
class RTS_SURVIVAL_API FPDLegsSolver
{
public:
	// The stab of a lunge lands at this share of its time.
	static constexpr float LungeHitFraction = 0.5f;

	/**
	 * @param InRig Legs and free parts of the skeleton.
	 * @param InTuning Values from the mesh.
	 * @param Seed Gives this creature a walk of its own.
	 */
	void Init(FPDLegRig InRig, const FPDLegsTuning& InTuning, uint32 Seed);
	bool GetIsReady() const { return bM_IsReady; }
	const FPDLegRig& GetRig() const { return M_Rig; }

	/**
	 * @return True when the creature has to be set down anew at this place: at its spawn, after a teleport and after a
	 * time without updates.
	 */
	bool GetHasToRestart(const FTransform& Component, double Seconds) const;
	/** Stands the creature at this place at once, all claws planted. Answer the ground questions before the next update. */
	void Restart(const FTransform& Component);

	void GetGroundQuestions(TArray<FPDGroundQuestion>& OutQuestions) const;
	/**
	 * @param Leg The leg of the question.
	 * @param bHasGround False when nothing was hit; the claw then stands at the height of the creature itself.
	 * @param Ground Point that was hit.
	 */
	void AnswerGround(int32 Leg, bool bHasGround, const FVector& Ground);

	/** Moves everything to the creature's new place. Long frames are cut into steps. */
	void Update(const FTransform& Component, double Seconds);

	/** Far away: no ground questions and no life while standing. Coming back from there it is set down anew. */
	void SetIsFar(bool bIsFar);

	void PlayLunge(const FVector& WorldTarget, double Seconds);
	bool GetIsLunging() const { return M_Lunge.bIsActive; }
	void SetBraced(const bool bBraced) { bM_IsBraced = bBraced; }
	/** @param Weight Of what it carries high on its back, from 0 to 1. The walk gets slower and sways. */
	void SetCarriedWeight(const double Weight) { M_CarriedWeight = FMath::Clamp(Weight, 0.0, 1.0); }
	/**
	 * @brief Presses itself down, pumps and lobs a pod out of the tube on its back.
	 * @param WorldDirection Where the pod goes.
	 * @param Seconds The whole throw; the pod leaves at FPDLegsThrow::ReleaseShare of it.
	 */
	void PlayThrow(const FVector& WorldDirection, double Seconds);
	const FPDLegsThrow& GetThrow() const { return M_Throw; }
	bool GetIsBraceSettled() const;
	void PlayRecoil(double Strength, const FVector& WorldDirection);
	/**
	 * @brief The creature topples; without legs it slams down on its belly.
	 * @param bSinksAway True when the body has to be gone after the tuned time of a squad creature.
	 * @param WorldPush Where the last hit pushed it, so it falls that way. Zero when nobody knows.
	 * @param WorldLoad What it carries and must not fall onto, in the world.
	 */
	void StartDeath(bool bSinksAway, const FVector& WorldPush = FVector::ZeroVector, TConstArrayView<FPDHullBall> WorldLoad = {});
	bool GetIsDead() const { return M_DeadSeconds >= 0.0; }

	/**
	 * @brief Jumps onto a vehicle and holds on to it. Call MoveGrabbed before every update from now on.
	 * @param Target The vehicle.
	 * @param Hull Place of its hull in the world.
	 * @return False when it cannot hold on there or is busy with another vehicle.
	 */
	bool StartGrab(const FPDGrabTarget& Target, const FTransform& Hull);
	/** Tells where the vehicle and its gun are now. */
	void MoveGrabbed(const FPDGrabTarget& Target, const FTransform& Hull);
	/** Lets go and jumps to the place where the mesh is. */
	void StopGrab();
	/** @return True while the pose is not relative to the place of the mesh but to GetFrame. */
	bool GetIsDrawnElsewhere() const { return GetIsGrabbing() || bM_HasOwnFrame; }
	/** @return Whether it still needs to know where the vehicle is. */
	bool GetNeedsVehicle() const { return GetIsGrabbing() || bM_FellOffVehicle; }
	bool GetIsGrabbing() const { return M_Grab.GetIsActive(); }
	const FPDLegsGrab& GetGrab() const { return M_Grab; }
	/** @return Place in the world where the mesh belongs while it sits on the vehicle, for its attachment and its shapes. */
	FTransform GetGrabSeat() const;

	// Results of the last update, for the pose and the tests.
	const TArray<FPDFoot>& GetFeet() const { return M_Feet; }
	const TArray<FPDLeg::FPose>& GetLegPoses() const { return M_LegPoses; }
	const FPDBodyPose& GetBodyPose() const { return GetTopples() ? M_Death.GetPose() : M_DrawnBody; }
	const FPDLegsDeath& GetDeath() const { return M_Death; }
	const FPDLegsFringe& GetFringe() const { return M_Fringe; }
	/** What the pose is relative to. It is the place of the mesh, except on a vehicle: see GetFrame. */
	const FPDCreatureMotion& GetMotion() const { return M_Motion; }
	/** @return Place in the world that the pose of the body is relative to. */
	FTransform GetFrame() const { return FTransform(M_Motion.Rotation, M_Motion.Location, FVector(M_Motion.Scale)); }
	/** @return World place of a joint of a leg as it is drawn; the last joint is the claw. */
	FVector GetDrawnJoint(int32 Leg, int32 Joint) const;

private:
	struct FLunge
	{
		bool bIsActive = false;
		FVector WorldTarget = FVector::ZeroVector;
		double Seconds = 1.0;
		double Elapsed = 0.0;
		// The two legs nearest to the target.
		int32 Legs[2] = {INDEX_NONE, INDEX_NONE};
	};

	FPDLegRig M_Rig;
	FPDLegsTuning M_Tuning;
	FPDLegsRandom M_Random;
	FPDLegGait M_Gait;
	FPDLegsBody M_Body;
	FPDLegsFringe M_Fringe;
	FPDLegsDeath M_Death;
	FPDLegsGrab M_Grab;
	FPDCreatureMotion M_Motion;
	// The body as it is drawn: on its feet, in a jump, or on its way from one to the other.
	FPDBodyPose M_DrawnBody;
	TArray<FPDFoot> M_Feet;
	TArray<FPDLeg::FPose> M_LegPoses;
	FLunge M_Lunge;

	bool bM_IsReady = false;
	bool bM_HasStarted = false;
	bool bM_IsFar = false;
	bool bM_ComesFromFar = false;
	bool bM_IsBraced = false;
	bool bM_IsMoving = false;
	bool bM_SinksAway = false;
	double M_DeadSeconds = -1.0;
	double M_SinkDepth = 0.0;
	// Place in the walking cycle, 0 to 1.
	double M_Cycle = 0.0;
	double M_StandingSeconds = 0.0;
	double M_NextFeelSeconds = 0.0;
	double M_SettlePause = 0.0;
	// 0 stands normally, 1 is planted wide and sunk.
	double M_Brace = 0.0;
	double M_CarriedWeight = 0.0;
	FPDLegsThrow M_Throw;
	FVector M_ThrowDirection = FVector::ForwardVector;
	int32 M_LastFirstGroup = 0;
	// The hull of the vehicle that is grabbed.
	FTransform M_GrabbedHull = FTransform::Identity;
	FTransform M_LastGrabbedHull = FTransform::Identity;
	FVector M_HullVelocity = FVector::ZeroVector;
	// The ground from which it jumps; a running creature still slides on.
	FTransform M_JumpsFrom = FTransform::Identity;
	FVector M_JumpVelocity = FVector::ZeroVector;
	// What is left of the flight after it has landed on its feet.
	FVector M_LandingOffset = FVector::ZeroVector;
	FVector M_LandingTurn = FVector::ZeroVector;
	// Place of the frame of a dead creature that fell off a vehicle, seen from the mesh.
	bool bM_HasOwnFrame = false;
	bool bM_FellOffVehicle = false;
	FTransform M_OwnFrame = FTransform::Identity;
	// Where the mesh was in the last update.
	FTransform M_Component = FTransform::Identity;
	// Speed of the fastest hip over the ground, and the timing of the steps at the speed expected soon.
	double M_Speed = 0.0;
	FPDGaitTiming M_Timing;

	double GetLegLength() const { return M_Rig.Size * M_Motion.Scale; }
	/** Works out once per step what every leg asks for. */
	void MeasureSpeed();
	double GetFastestFoot() const;
	double GetSpeedSoon() const;
	FVector GetHome(int32 Leg) const;
	double GetDistanceFromHome(int32 Leg) const;

	void Step(double Seconds);
	void UpdateWalk(double Seconds);
	void StartWalking(double Speed);
	void AdvanceCycle(double Speed, const FPDGaitTiming& Timing, double Seconds);
	void LiftDueLegs(double Speed, const FPDGaitTiming& Timing);
	int32 GetNumInAir() const;
	bool GetCanLift(int32 Leg) const;
	/** @return True when a neighbour waits for its step and has stood longer. */
	bool GetHasToYield(int32 Leg) const;
	bool GetIsAtEndOfReach(int32 Leg) const;
	void UpdateStanding(double Seconds);
	void SettleClaws();
	void FeelAround();

	/**
	 * @brief Sends a claw on its way.
	 * @param Leg The leg to lift.
	 * @param Style Look of the step.
	 * @param Foothold Where it should land, seen from above; the ground is asked for afterwards.
	 * @param Seconds Time in the air.
	 * @param HeightShare Share of the tuned step height.
	 */
	void Lift(int32 Leg, EPDStepStyle Style, const FVector& Foothold, double Seconds, double HeightShare);
	FVector ChooseFoothold(int32 Leg, const FPDGaitTiming& Timing, double SecondsToLanding) const;
	FVector KeepWithinReach(int32 Leg, const FVector& Foothold, double SecondsToLanding) const;
	void SetFoothold(FPDFoot& Foot, const FVector& Foothold);

	/** @return Share of the swing per second. */
	double GetSwingRate(int32 Leg) const;
	void UpdateSwing(int32 Leg, double Seconds);
	void AimAgain(int32 Leg);
	FVector GetPlaceInSwing(const FPDFoot& Foot) const;

	void UpdateLunge(double Seconds);
	void PickLungeLegs();
	FVector GetPlaceInLunge(int32 Leg, double Share) const;
	bool GetTopples() const { return GetIsDead() && not M_Rig.Legs.IsEmpty(); }
	/** @return Place that the creature follows: the mesh, or where it jumps from, or its seat on the vehicle. */
	FTransform GetPlaceToFollow(const FTransform& Component) const;
	/** Goes on to the next part of a jump when the last one is over. */
	void ChangeGrabPhase(const FTransform& Component, double Seconds);
	void PushOff(const FTransform& Landing, bool bLeaves);
	void LandOnFeet();
	void StepGrab(double Seconds);
	void DrawBody(double Seconds);
	/** The vehicle has moved on since the last update. */
	void UpdateGrabbedHull(double Seconds);
	/** Puts a creature that dies in a jump or on a vehicle into an upright frame of its own on the ground. */
	FPDDeathStart LeaveVehicleDead();
	void UpdateObstacles();

	void UpdateThrow(double Seconds);
	void StartToppling(const FVector& WorldPush, TConstArrayView<FPDHullBall> WorldLoad);
	void UpdateDeath(double Seconds);
	/** @return How far a dead creature has sunk into the ground, in component space. */
	double GetSink();
	void UpdateBody(double Seconds, bool bSnap);
	void UpdateFringe(const FPDBodyWish& Wish, double Seconds);
	void PoseLegs();
};
