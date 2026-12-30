// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegRig.h"

/** An arm of the Carrier: three parts and a claw of three hooks. Numbers are bones. */
struct FPDCarrierArm
{
	static constexpr int32 NumParts = 4;
	// arm_a, arm_b, arm_c and the claw.
	TStaticArray<int32, NumParts> Parts{InPlace, INDEX_NONE};
	TArray<int32> Hooks;

	// Where the claw hangs, as an angle from straight down, and how fast that changes.
	FVector2D Swing = FVector2D::ZeroVector;
	FVector2D SwingSpeed = FVector2D::ZeroVector;
	// 0 closed, 1 open.
	double Open = 1.0;
};

/** Moves the bones of the Carrier. It knows nothing of the engine; places are those of the mesh, X is forward. */
class RTS_SURVIVAL_API FPDCarrierBody
{
public:
	// When the arms and the bag have come to rest after StartDeath.
	static constexpr double DeathSeconds = 2.6;

	/** @param OutProblem Says which bone is missing; empty when the skeleton suits. */
	void Init(TArray<FPDRigBone> Bones, uint32 Seed, FString& OutProblem);
	/** @param Unit Place of the mesh. @param Velocity In the world, cm/s. */
	void Update(const FTransform& Unit, const FVector& Velocity, double Seconds);
	void SetNumCarried(const int32 Num) { M_NumCarried = Num; }
	void StartDeath(const FVector& WorldPush);

	bool GetIsReady() const { return not M_Bones.IsEmpty(); }
	bool GetIsDead() const { return bM_IsDead; }
	/** @return One place for each bone, in the space of the mesh. */
	const TArray<FTransform>& GetPose() const { return M_Pose; }
	const TArray<FPDRigBone>& GetBones() const { return M_Bones; }
	const TArray<FPDCarrierArm>& GetArms() const { return M_Arms; }
	/** @return Middle of the bag. */
	FVector GetBagPlace() const;

private:
	TArray<FPDRigBone> M_Bones;
	TArray<FPDCarrierArm> M_Arms;
	TArray<int32> M_Necks;
	TArray<int32> M_Lobes;
	int32 M_Body = INDEX_NONE;
	int32 M_Head = INDEX_NONE;

	// For each bone: its turn from the rest pose and its size, both in the space of the mesh.
	TArray<FQuat> M_Turns;
	TArray<double> M_Sizes;
	double M_Lift = 0.0;
	TArray<FTransform> M_Pose;

	int32 M_NumCarried = 0;
	double M_Time = 0.0;
	double M_Beat = 0.0;
	double M_Flies = 0.0;
	bool bM_HasPlace = false;
	double M_LastYaw = 0.0;
	double M_YawSpeed = 0.0;
	double M_YawGain = 0.0;
	FVector2D M_Velocity = FVector2D::ZeroVector;
	// In the space of the mesh.
	FVector2D M_Acceleration = FVector2D::ZeroVector;
	FVector2D M_Lean = FVector2D::ZeroVector;
	FVector2D M_LeanSpeed = FVector2D::ZeroVector;
	FVector2D M_BagLean = FVector2D::ZeroVector;
	FVector2D M_BagLeanSpeed = FVector2D::ZeroVector;

	bool bM_IsDead = false;
	FTransform M_Unit = FTransform::Identity;
	double M_DeadSeconds = 0.0;
	double M_LiftAtDeath = 0.0;
	TArray<FQuat> M_TurnsAtDeath;
	// Turn of the bag when it lies on the ground.
	FQuat M_LyingTurn = FQuat::Identity;

	int32 FindBone(const TCHAR* Name, FString& OutProblem) const;
	FVector GetRest(const int32 Bone) const { return M_Bones[Bone].RestPose.GetLocation(); }
	/** @return From the middle of the hub to the middle of the bag, at rest. */
	FVector GetToBag() const;

	void FeelMotion(const FTransform& Unit, const FVector& Velocity, double Seconds);
	void Step(double Seconds);
	void SwingArm(int32 Index, double Seconds);
	double GetPump(double Later) const;

	void PoseAlive();
	void PoseArm(int32 Index);
	void PosePump(double Slack);
	void PoseHooks(const FPDCarrierArm& Arm);

	void PoseDead();
	/** Lays an arm on the ground, curled up; no joint goes under it. */
	void FoldArm(int32 Index);
	/** Turns hub, neck and bag. @param Share 1 is lying on the ground. */
	void TipOver(const FQuat& Lying, double Share);

	/** Works out the places of all bones from the turns and sizes. */
	void Assemble();
	FVector GetPlaceOn(int32 Bone) const;
};
