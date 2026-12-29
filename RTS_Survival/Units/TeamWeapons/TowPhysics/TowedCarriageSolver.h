// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackSuspensionSolver.h"
#include "TowedCarriageData.h"

/** The hook of the truck over one frame. */
struct FTowHookMotion
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	// Level direction from the truck to where a gun hangs when both stand in line.
	FVector Backwards = FVector::BackwardVector;
	// Turning speed of the truck about the vertical (radians per second).
	float YawRate = 0.f;
};

/**
 * @brief A towed gun as a rigid body: its tow eye is held by the hook, every wheel stands on a spring, and the tyres
 * roll freely but grip sideways. Weight, trailing in turns, leaning and bouncing follow from that.
 * Pure maths per unit of mass: no world, no physics engine. The truck does not feel the gun.
 */
struct FTowedCarriageSolver
{
	static constexpr int32 MaxWheels = 16;
	// Three times the real one. Vehicles follow the ground and never fly; with real gravity a gun behind a fast truck would
	// jump more than a metre over every crater.
	static constexpr float GravityAcceleration = 3.f * 981.f;

	/**
	 * @brief Takes over the sizes of a gun; it has to be placed before it can be stepped.
	 * @param Layout Valid layout, at the size of the gun.
	 * @param Tuning How it rides.
	 */
	void Init(const FTowedCarriageLayout& Layout, const FTowedCarriageTuning& Tuning);

	/**
	 * @brief Hangs the gun on the hook without any speed.
	 * @param Hook World location of the hook.
	 * @param Rotation Rotation of the gun; its tow eye is put on the hook.
	 */
	void Place(const FVector& Hook, const FQuat& Rotation);

	/** Gives the whole gun the speed of the hook, for a gun that is hooked up while driving. */
	void SetVelocity(const FVector& Velocity);

	/**
	 * @brief Moves the gun on by one frame, in small steps.
	 * @param Hook Where the hook went.
	 * @param Samples Ground under each carrying wheel, in the order of GetWheelContact.
	 * @param DeltaSeconds Length of the frame.
	 */
	void Step(const FTowHookMotion& Hook, TConstArrayView<FTrackGroundSample> Samples, float DeltaSeconds);

	/** @return Pose of the origin of the gun's mesh. */
	FTransform GetBodyTransform() const;
	int32 GetNumWheels() const { return M_NumWheels; }
	/** @return World location of the lowest point of a carrying wheel with its spring at rest; left and right per axle. */
	/**
	 * @brief A wheel of a gun that hangs steeply on its hook does not stand on the point that is lowest when it is level.
	 * @param Gun Rotation of the gun.
	 * @param GroundNormal Zero when it is not known.
	 * @return Direction from the middle of a round wheel to where it touches the ground.
	 */
	static FVector GetDirectionToGround(const FQuat& Gun, const FVector& GroundNormal);
	FVector GetWheelContact(int32 WheelIndex) const;
	/** @return Load on the wheel in the last step, as a part of what it carries at rest. */
	float GetLoadShare(int32 WheelIndex) const;
	/** @return Angle of the steered axle to the gun in radians, positive towards +Y. */
	float GetSteerAngle() const { return M_SteerAngle; }
	/** @return How far the gun is turned to the side behind the truck, in radians. */
	float GetYawAngle(const FVector& Backwards) const;
	const FVector& GetVelocity() const { return M_Velocity; }
	const FVector& GetAngularVelocity() const { return M_AngularVelocity; }

private:
	struct FWheel
	{
		// From the centre of mass to the middle of the wheel, in the space of the gun.
		FVector Centre = FVector::ZeroVector;
		// From there to the ground.
		float Reach = 0.f;
		// A wheel in a track stands on the part of the track below it.
		bool bRound = true;
		FVector GroundNormal = FVector::ZeroVector;
		float RestLoad = 0.f;
		float Stiffness = 0.f;
		float Damping = 0.f;
		bool bSteered = false;
		float LoadShare = 0.f;
	};

	/** One wheel on the ground during one small step. */
	struct FContact
	{
		int32 WheelIndex = 0;
		FVector Arm = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		FVector Sideways = FVector::RightVector;
		FVector Forwards = FVector::ForwardVector;
		float NormalMass = 0.f;
		float SidewaysMass = 0.f;
		float ForwardsMass = 0.f;
		float Softness = 0.f;
		float Bias = 0.f;
		float LargestImpulse = 0.f;
		float NormalImpulse = 0.f;
		float SidewaysImpulse = 0.f;
		float ForwardsImpulse = 0.f;
	};

	/** A limit on turning about one axis: it only ever pushes one way, up to the largest impulse. */
	struct FTurnLimit
	{
		FVector Axis = FVector::UpVector;
		// How the turn and the speed of the gun change per unit of impulse.
		FVector TurnAnswer = FVector::ZeroVector;
		FVector SpeedAnswer = FVector::ZeroVector;
		float Mass = 0.f;
		float WantedRate = 0.f;
		float MinImpulse = 0.f;
		float MaxImpulse = 0.f;
		float Impulse = 0.f;
	};

	/** The pull of the hook during one small step. */
	struct FHitch
	{
		FVector Arm = FVector::ZeroVector;
		FVector WantedVelocity = FVector::ZeroVector;
		FMatrix InverseMass = FMatrix::Identity;
		bool bHoldsHeight = true;
	};

	using FContacts = TArray<FContact, TInlineAllocator<MaxWheels>>;
	using FTurnLimits = TArray<FTurnLimit, TInlineAllocator<5>>;

	FTowedCarriageTuning M_Tuning;
	FWheel M_Wheels[MaxWheels];
	int32 M_NumWheels = 0;
	// Both from the centre of mass, in the space of the gun.
	FVector M_Eye = FVector::ZeroVector;
	FVector M_Origin = FVector::ZeroVector;
	FVector M_InverseInertia = FVector::OneVector;
	float M_DrawbarPlay = 0.f;
	float M_DrawbarLength = 0.f;
	// +1 when the eye is on the -X side, so that the gun's forward points away from the truck.
	float M_AwayFromTruck = 1.f;

	FVector M_Location = FVector::ZeroVector;
	FQuat M_Rotation = FQuat::Identity;
	FVector M_Velocity = FVector::ZeroVector;
	FVector M_AngularVelocity = FVector::ZeroVector;
	float M_SteerAngle = 0.f;

	void LimitGripForStability(const FTowedCarriageLayout& Layout);
	FVector GetContactArm(const FWheel& Wheel) const;
	void InitWheelLoads(const FTowedCarriageLayout& Layout, TConstArrayView<int32> CarryingAxles);
	void StepSmall(
		const FVector& HookLocation,
		const FVector& HookVelocity,
		const FTowHookMotion& Hook,
		TConstArrayView<FTrackGroundSample> Samples,
		float Seconds);
	void PrepareContacts(TConstArrayView<FTrackGroundSample> Samples, float Seconds, FContacts& OutContacts);
	FHitch PrepareHitch(const FVector& HookLocation, const FVector& HookVelocity, float Seconds) const;
	void PrepareTurnLimits(const FTowHookMotion& Hook, const FVector& HookVelocity,
		TConstArrayView<FTrackGroundSample> Samples, float Seconds, FTurnLimits& OutLimits) const;
	// Swings the whole gun about its tow eye, so that the hook does not have to pull it sideways.
	FTurnLimit MakeSwingLimit(const FVector& Axis, float WantedRate, float MaxImpulse) const;
	FTurnLimit MakeTurnLimit(const FVector& Axis, float WantedRate, float MaxImpulse) const;
	void SolveContact(FContact& Contact);
	void SolveHitch(const FHitch& Hitch);
	void SolveTurnLimit(FTurnLimit& Limit);
	void UpdateSteering(const FVector& HookVelocity, float Seconds);

	FVector ApplyInverseInertia(const FVector& WorldVector) const;
	float GetEffectiveMass(const FVector& Arm, const FVector& Direction) const;
	FVector GetPointVelocity(const FVector& Arm) const;
	void ApplyImpulse(const FVector& Arm, const FVector& Impulse);
};
