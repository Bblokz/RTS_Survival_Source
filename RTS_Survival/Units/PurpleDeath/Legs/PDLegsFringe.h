// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegGait.h"
#include "PDLegsBody.h"

struct FPDFringeHair;
struct FPDJaw;
struct FPDLegRig;
struct FPDLegsTuning;

/** Movement of the creature that its loose parts follow, in component space. */
struct FPDFringeWish
{
	FVector Velocity = FVector::ZeroVector;
	FVector Acceleration = FVector::ZeroVector;
	double YawRate = 0.0;
	// -1 none, otherwise how far through the lunge it is.
	double LungeShare = -1.0;
	// How far a sac at the tail is squeezed together by a throw, from 0 to 1.
	double Squeeze = 0.0;
	// How far the tail is held up because the body squats, from 0 to 1.
	double TailUp = 0.0;
	bool bIsDead = false;
	// Turn vector of the head once it is dead.
	FVector DeadHead = FVector::ZeroVector;
	// How the body lies; dead hairs lie down on the ground below it.
	FPDBodyPose Body;
};

/** Hairs that row in waves, and the parts that hang loose: head, tail and jaws. Every turn is in component space. */
class RTS_SURVIVAL_API FPDLegsFringe
{
public:
	void Init(const FPDLegRig& Rig, FPDLegsRandom& Random);

	/**
	 * @param Rig Places of the hairs and loose parts.
	 * @param Tuning Swing and number of waves.
	 * @param Wish Movement of the creature.
	 * @param Seconds Time step.
	 */
	void Update(const FPDLegRig& Rig, const FPDLegsTuning& Tuning, const FPDFringeWish& Wish, double Seconds);

	const TArray<FQuat>& GetHairTurns() const { return M_HairTurns; }
	const TArray<FQuat>& GetTailTurns() const { return M_TailTurns; }
	/** @return Size of the first tail bone: a sac there gives lengthwise and bulges out, and it breathes. */
	const FVector& GetSacScale() const { return M_SacScale; }
	const FQuat& GetHeadTurn() const { return M_HeadTurn; }
	/** @return Radians that the jaws are open beyond their rest pose. */
	double GetJawOpening() const { return M_JawOpening; }
	/** @return The same for one jaw; a dead one below the head stays shut, the ground is in its way. */
	double GetJawOpening(const FPDJaw& Jaw) const;

private:
	TArray<FQuat> M_HairTurns;
	TArray<FQuat> M_TailTurns;
	// Each hair is a little out of step with its row.
	TArray<double> M_HairOffsets;
	FQuat M_HeadTurn = FQuat::Identity;
	FVector M_SacScale = FVector::OneVector;
	FPDSpring M_HeadLag;
	// Yaw in Z, and in Y how far the tail is held up.
	FPDSpring M_TailLag;
	double M_JawOpening = 0.0;
	// 0 alive, 1 when all strength has gone.
	double M_Limp = 0.0;
	// Limp hairs lean forward or back together, from -1 to 1.
	double M_LimpLean = 0.0;
	// Place of the wave on the left and on the right side, in strokes.
	double M_Strokes[2] = {0.0, 0.0};
	double M_Effort[2] = {0.0, 0.0};
	double M_Clock = 0.0;

	void UpdateStrokes(const FPDLegRig& Rig, const FPDLegsTuning& Tuning, const FPDFringeWish& Wish, double Seconds);
	/** @return Turn that lays a hair without strength on the ground, or lets it hang. */
	FQuat GetLimpTurn(const FPDFringeHair& Hair, double Disorder, const FPDBodyPose& Body) const;
	FQuat GetHairTurn(double Stroke, double Effort, double SwingRadians, bool bIsLeft) const;
	void UpdateSac(const FPDFringeWish& Wish);
	void UpdateLooseParts(const FPDFringeWish& Wish, double Seconds);
};
