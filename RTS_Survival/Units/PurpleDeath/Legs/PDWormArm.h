// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegGait.h"
#include "PDWormRig.h"
#include "PDWormTrail.h"

/** A smooth way that the head follows with a speed of its own. */
class RTS_SURVIVAL_API FPDWormCourse
{
public:
	void Start(const FVector& From, double Speed);
	/**
	 * @brief Adds a bend.
	 * @param Direction Of the way at its start.
	 * @param To Where it ends.
	 * @param EndDirection Of the way at its end.
	 */
	void AddBend(const FVector& Direction, const FVector& To, const FVector& EndDirection);
	void AddPoints(const TArray<FVector>& Points);
	/** @return Next place of the head. */
	FVector Advance(double WantedSpeed, double Acceleration, double Seconds);

	bool GetIsDone() const { return M_Way >= M_Length; }
	double GetSpeed() const { return M_Speed; }
	double GetRest() const { return M_Length - M_Way; }
	double GetShare() const { return M_Length > 0.0 ? M_Way / M_Length : 1.0; }
	FVector GetEndDirection() const;

	/**
	 * @param Between From the start of a bend to its end.
	 * @param FromPull Direction at the start, as long as it runs straight on.
	 * @param ToPull The same at the end.
	 * @return How sharp the bend is at its sharpest, as its length as the crow flies over the radius.
	 */
	static double GetSharpness(const FVector& Between, const FVector& FromPull, const FVector& ToPull);
	/**
	 * @brief Finds the widest of some bends that all lead to the same place.
	 * @param Between From its start to its end.
	 * @param Direction At its start.
	 * @param EndDirection At its end.
	 * @param OutFromPull Of that bend, at its start.
	 * @param OutToPull The same at its end.
	 * @return One over its smallest radius, in cm.
	 */
	static double FindWidest(const FVector& Between, const FVector& Direction, const FVector& EndDirection, FVector& OutFromPull,
		FVector& OutToPull);
	/** @return Point on a bend from one place and direction to another. */
	static FVector GetBend(const FVector& From, const FVector& FromPull, const FVector& To, const FVector& ToPull, double Share);

private:
	TArray<FVector> M_Points;
	int32 M_Next = 1;
	// Made since the last point.
	double M_Rest = 0.0;
	double M_Way = 0.0;
	double M_Length = 0.0;
	double M_Speed = 0.0;
};

/** How a raised worm holds itself when nothing else happens. */
struct FPDWormStance
{
	double Height = 390.0;
	double Reach = 230.0;
	// How the head is held; below 0 it looks down.
	double Pitch = -0.35;
	double Sway = 1.0;
	// Where the head looks, seen from above, against the line from the hole to the head.
	double Turn = 0.0;
	// The same when it strikes, and the pitch that it then has; 0 works it out from where the target is.
	double StrikeTurn = 0.0;
	double StrikePitch = 0.0;
	// Before a strike it draws back to this share of its reach.
	double DrawnReach = 0.55;
};

/**
 * @brief The free part of a worm that stands out of the ground: from the hole, or from its last coil, to its head. It sways,
 * looks at something, draws back and strikes. The rest of the body slides on through the hole as much as it needs.
 */
class RTS_SURVIVAL_API FPDWormArm
{
public:
	// The mouth hits after this part of a strike.
	static constexpr double HitShare = 0.42;

	void Init(const FPDWormRig& Rig, uint32 Seed);
	/**
	 * @param Hole Where the free part begins.
	 * @param Direction Of the body in the hole.
	 * @param Speed Of the head as it comes out.
	 * @param Look What it looks at.
	 */
	void Start(const FPDWormPoint& Hole, const FVector& Direction, double Speed, const FVector& Look);
	/** The hole moves on, because the ground is ploughed up or the vehicle moves. */
	void MoveHole(const FPDWormPoint& Hole, const FVector& Direction);
	void SetStance(const FPDWormStance& Stance) { M_Stance = Stance; }
	const FPDWormStance& GetOwnStance() const { return M_OwnStance; }
	void Strike(const FVector& Target, double Seconds);
	/** Keeps the mouth at a place, until Release. */
	void Bite(const FVector& Place);
	void Release() { bM_Bites = false; }
	void Update(const FVector& Look, double Seconds);

	const TArray<FPDWormPoint>& GetPoints() const { return M_Points; }
	const FVector& GetTip() const { return M_Points.Last().Position; }
	const FVector& GetTipDirection() const { return M_TipDirection; }
	const FVector& GetTipVelocity() const { return M_TipVelocity; }
	bool GetIsStriking() const { return M_StrikeSeconds > 0.0; }
	bool GetIsBiting() const { return bM_Bites; }
	double GetStrikeShare() const { return GetIsStriking() ? M_StruckFor / M_StrikeSeconds : 0.0; }
	/** @return How far from its hole it can strike, in cm. */
	double GetLongestStrike() const { return M_LongestStrike; }
	/** @return 1 when the jaws are wide open. */
	double GetJaws() const;
	/** @return 1 when the needle is pushed out: just before the hit and while the mouth stays in the target. */
	double GetStylet() const;

private:
	FPDWormStance M_OwnStance;
	FPDWormStance M_Stance;
	FPDWormPoint M_Hole;
	FVector M_HoleDirection = FVector::UpVector;
	double M_HeadLength = 0.0;
	double M_LongestStrike = 0.0;
	// Narrowest bend, as one over its radius.
	double M_Curvature = 0.0;
	// Large worms move slowly.
	double M_Tempo = 1.0;
	double M_Time = 0.0;
	double M_Phase = 0.0;
	// Angle round the hole, distance from it, height above it.
	FPDSpring M_Tip;
	// Pitch of the head, and how far it is turned aside from the direction of the tip.
	FPDSpring M_Head;
	// The middle of the arm stays behind when the head moves.
	FPDSpring M_Lag;
	FVector M_TipDirection = FVector::ForwardVector;
	FVector M_TipVelocity = FVector::ZeroVector;
	double M_StrikeSeconds = 0.0;
	double M_StruckFor = 0.0;
	FVector M_Target = FVector::ZeroVector;
	FVector M_StrikesFrom = FVector::ZeroVector;
	FVector M_HeadFrom = FVector::ZeroVector;
	bool bM_IsDashing = false;
	bool bM_Bites = false;
	// How far the arm runs straight on at the hole and at the head, as a share of the distance between them.
	double M_HoleRun = 1.2;
	double M_TipRun = 1.2;
	TArray<FPDWormPoint> M_Points;

	/** @return Angle, distance and height of the joint of the head when the mouth is at this place. */
	FVector GetTipFor(const FVector& Mouth, FVector& OutHead) const;
	/** @return The same angle, on the shorter way from the one that the tip has. */
	double GetNearAngle(double Angle) const;
	/** @return Pitch that the head can have at its height: it bends over slowly as it comes up. */
	double GetPitchHere(double Wanted) const;
	void Rest(const FVector& Look, double Seconds);
	void StrikeOn(const FVector& Look, double Seconds);
	void MakePoints(double Seconds);
	/** Spreads bends that are too sharp for the joints over their neighbours. */
	void Soften();
	/** Lets the arm run straight on farther at one end or the other, whichever makes its sharpest bend wider. */
	void EaseBends(const FVector& Tip, double Seconds);
	/** @return How sharp the sharpest bend is with these runs, as one over its radius. */
	double GetSharpness(const FVector& Tip, double HoleRun, double TipRun) const;
	FVector GetTipPlace() const;
};
