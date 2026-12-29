// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegGait.h"
#include "PDLegsBody.h"
#include "PDLegsGrabPlan.h"

struct FPDCreatureMotion;
struct FPDLeg;
struct FPDLegRig;

enum class EPDGrabPhase : uint8
{
	None,
	// Sinks and gathers itself, on the ground or on the vehicle.
	Crouch,
	Leap,
	Hold,
	CrouchToLeave,
	LeapOff
};

/**
 * Jumps onto a vehicle, holds on to its outline with every claw, works its sting into the roof and jumps off again.
 * Everything is in the space of a frame that the solver moves: the ground where it crouches, the seat on the vehicle,
 * or the place where it lands. So the claws ride along exactly, whatever the vehicle does.
 */
class RTS_SURVIVAL_API FPDLegsGrab
{
public:
	/**
	 * @param Rig The creature.
	 * @param InPlan Seat and holds on the vehicle.
	 * @param InTarget The vehicle.
	 * @param Random Gives this grab its own timing.
	 */
	void Start(const FPDLegRig& Rig, FPDGrabPlan InPlan, const FPDGrabTarget& InTarget, FPDLegsRandom& Random);
	/** The turret and the gun move while the creature holds on. */
	void SetTarget(const FPDGrabTarget& InTarget) { M_Target = InTarget; }
	/** Lets go alive: it crouches and jumps off. */
	void Leave();
	/** Ends the grab. It still knows the vehicle, because a dead creature has to fall off it. */
	void Reset() { StartPhase(EPDGrabPhase::None, 0.0); }
	const FPDGrabTarget& GetTarget() const { return M_Target; }
	/** @param HullInFrame Place of the hull in the frame, so that the legs keep clear of it. */
	void SetHullInFrame(const FTransform& HullInFrame) { M_HullInFrame = HullInFrame; }

	EPDGrabPhase GetPhase() const { return M_Phase; }
	bool GetIsActive() const { return M_Phase != EPDGrabPhase::None; }
	bool GetIsOnVehicle() const { return M_Phase == EPDGrabPhase::Hold || M_Phase == EPDGrabPhase::CrouchToLeave; }
	/** @return True when the crouch or the flight is over and the solver has to go on to the next frame. */
	bool GetIsPhaseOver() const { return M_Elapsed >= M_PhaseSeconds; }

	/** @return A creature standing with its sting on the roof, in the space of the hull. */
	const FTransform& GetSeat() const { return M_Plan.Seat; }

	/**
	 * @brief Goes on with the crouch on the ground, on top of how the body stands.
	 * @param Rig The creature.
	 * @param Standing Pose of the body on its feet.
	 * @param Direction Where it will jump, in component space.
	 * @param Seconds Time step.
	 */
	void UpdateCrouch(const FPDLegRig& Rig, const FPDBodyPose& Standing, const FVector& Direction, double Seconds);

	/**
	 * @brief Pushes off. The frame of the flight is where it lands.
	 * @param Rig The creature.
	 * @param Pose The body when it pushes off, in the frame that it leaves.
	 * @param Claws The claws then, in the world.
	 * @param Leaving The frame that it leaves.
	 * @param Landing The frame that it flies to.
	 * @param bLeaves True when it jumps off the vehicle.
	 */
	void PushOff(const FPDLegRig& Rig, const FPDBodyPose& Pose, TConstArrayView<FVector> Claws,
		const FPDCreatureMotion& Leaving, const FPDCreatureMotion& Landing, bool bLeaves);
	/** Where a leg comes down after it has left the vehicle, in the frame of the landing. */
	void SetLandingPlace(const int32 Leg, const FVector& Place) { M_Claws[Leg].Ground = Place; }
	/** Touches the vehicle: the flight goes over into holding on. */
	void Land();

	/** Flight and holding on. */
	void Update(const FPDLegRig& Rig, const FPDCreatureMotion& Frame, double Seconds);

	const FPDBodyPose& GetPose() const { return M_Pose; }
	/** @return Place of a claw in the frame. */
	const FVector& GetClaw(const int32 Leg) const { return M_Claws[Leg].Position; }
	/** @return Whether the claw holds on to the hull and does not move over it. */
	bool GetIsHooked(const int32 Leg) const { return M_Claws[Leg].State == EClaw::Hooked; }
	/** @return How fast the body moves in the frame. */
	FVector GetSpeed() const { return M_Speed; }

	/** @return 0 before the first claw touches, 1 when all have hooked in and the sting is through. */
	double GetFraction() const;
	/** @return How deep the sting is in the roof, from 0 to 1. */
	double GetStingDepth() const;

private:
	enum class EClaw : uint8
	{
		// Still stands where the creature pushed off.
		Left,
		Flying,
		// Closes round its hold.
		Reaching,
		Hooked,
		// Held above the gun that passes below it.
		Lifted
	};

	struct FClaw
	{
		EClaw State = EClaw::Left;
		FVector Position = FVector::ZeroVector;
		// Where it stood when the creature pushed off, in the world.
		FVector LeftAt = FVector::ZeroVector;
		// Where it began to reach.
		FVector From = FVector::ZeroVector;
		FVector Ground = FVector::ZeroVector;
		// In the space of the resting body while flying, in the frame while it is lifted.
		FPDSpring Tip;
		int32 Hold = INDEX_NONE;
		// How far it is held up in the air because the vehicle is below it.
		FPDSpring Lift;
		double Progress = 0.0;
		double ReachSeconds = 0.25;
		// It touches this long after the body does.
		double Late = 0.0;
		double GunNearSeconds = 0.0;
		double GunClearSeconds = 0.0;
		bool bHasHeld = false;
	};

	EPDGrabPhase M_Phase = EPDGrabPhase::None;
	FPDGrabPlan M_Plan;
	FPDGrabTarget M_Target;
	FPDLegsRandom M_Random;
	TArray<FClaw> M_Claws;
	FPDBodyPose M_Pose;
	FVector M_Speed = FVector::ZeroVector;
	double M_Size = 100.0;
	double M_Tempo = 1.0;
	double M_StingLength = 30.0;
	double M_Elapsed = 0.0;
	double M_PhaseSeconds = 0.0;

	// The flight: hips and turn in the world when it pushed off, and the height of the arc above the straight line.
	FVector M_HipsLeftAt = FVector::ZeroVector;
	FQuat M_TurnLeftAt = FQuat::Identity;
	double M_Arc = 0.0;
	FTransform M_HullInFrame = FTransform::Identity;

	FPDSpring M_Place;
	FPDSpring M_Turn;
	// Depth of the sting in X.
	FPDSpring M_Sting;
	double M_CycleShare = 0.0;
	double M_CycleSeconds = 2.7;
	FVector M_Gnaw = FVector::ZeroVector;
	double M_NextGripSeconds = 3.0;
	FVector M_LastGun = FVector::ZeroVector;
	FVector M_GunSpeed = FVector::ZeroVector;
	double M_LastTurretYaw = 0.0;
	// Radians per second.
	double M_TurretSpeed = 0.0;
	bool bM_KnowsGun = false;
	// It was told to let go while it was still in the air.
	bool bM_LeavesSoon = false;

	void StartPhase(EPDGrabPhase Phase, double Seconds);
	FPDGrabHold GetHoldInFrame(int32 Leg) const;
	/** @param Crouch How far it has gathered itself. @param Push How far it has stretched for the jump. */
	void AddCrouch(const FVector& Direction, double Crouch, double Push);

	void UpdateFlight(const FPDLegRig& Rig, const FPDCreatureMotion& Frame, double Seconds);
	void UpdateFlyingClaw(const FPDLeg& Leg, FClaw& Claw, int32 Index, const FPDCreatureMotion& Frame, double Seconds);
	/** @return Where a claw is held in the air, in the space of the resting body. */
	FVector GetClawInFlight(const FPDLeg& Leg, const FVector& Direction) const;
	/** @return How far a claw has to go up so that its leg does not cut through the vehicle. */
	double GetNeededLift(const FPDLeg& Leg, const FVector& Claw) const;
	void KeepClear(const FPDLeg& Leg, FClaw& Claw, double Seconds);
	void Reach(int32 Leg, double Seconds);
	void UpdateReach(int32 Leg, double Seconds);

	void UpdateHold(const FPDLegRig& Rig, const FPDCreatureMotion& Frame, double Seconds);
	/** @return How deep the sting wants to be at this moment of its slow pumping, from 0 to 1. */
	double GetPumping() const;
	void UpdateGrips(double Seconds);

	void UpdateGun(double Seconds);
	void DodgeGun(const FPDLeg& Leg, int32 Index, double Seconds);
	/** @return Whether the turret or the gun is about to run into the leg when it holds on there. */
	bool GetIsInTheWay(const FPDLeg& Leg, const FVector& Claw) const;
	bool GetHitsTurret(const FPDLeg& Leg, const FVector& Claw) const;
	/** @return Distance between the gun and the leg when it holds on there, now and in a moment. */
	double GetGunDistance(const FPDLeg& Leg, const FVector& Claw) const;
	/** @return The best hold that keeps clear of the gun and of the neighbours, or none. */
	int32 ChooseHold(const FPDLeg& Leg, int32 Index) const;
};
