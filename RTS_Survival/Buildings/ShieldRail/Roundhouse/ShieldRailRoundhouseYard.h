// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "ShieldRailRoundhouseYard.generated.h"

UENUM(BlueprintType)
enum class EShieldRailWagonKind : uint8
{
	// Pulls and pushes the others; the train starts with it.
	Motor,
	Rocket,
	Flak,
	Troop
};

enum class EShieldRailStallState : uint8
{
	Empty,
	Building,
	Ready
};

/** Why a wagon cannot be bought. */
enum class EShieldRailWagonRefusal : uint8
{
	None,
	MotorFirst,
	OneMotor,
	Full,
	// The train is out.
	TrainIsOut
};

/** @brief One stall and the wagon that belongs in it, also while that is out on the track. */
struct FShieldRailStall
{
	EShieldRailStallState State = EShieldRailStallState::Empty;
	EShieldRailWagonKind Kind = EShieldRailWagonKind::Motor;
	double SecondsLeft = 0.0;
	// From 0, burnt out, to 1. The guns of a burnt wagon are gone until it is paid for again.
	double Health = 1.0;

	bool GetIsBurnt() const { return Health <= 0.0; }
};

/** @brief The books of a roundhouse: what is in its stalls, and the health of the train while that is at home. Plain data. */
class FShieldRailRoundhouseYard
{
public:
	const TArray<FShieldRailStall>& GetStalls() const { return M_Stalls; }
	EShieldRailWagonRefusal CheckWagon(EShieldRailWagonKind Kind) const;
	/** @return The stall with a burnt wagon of this kind, which costs only half; INDEX_NONE without one. */
	int32 FindBurnt(EShieldRailWagonKind Kind) const;
	/** Starts a wagon, or a burnt one again. @return Its stall, or INDEX_NONE when CheckWagon says no. */
	int32 AddWagon(EShieldRailWagonKind Kind, double Seconds);
	/** Time passes for what is being built. @return Whether a wagon got ready. */
	bool Advance(double Seconds);

	/** @return The stalls whose wagons can leave, in the order of the train; empty without a motor wagon. */
	TArray<int32> GetTrain() const;
	bool GetIsBuilding() const;

	void SetIsOut(const bool bIsOut) { bM_IsOut = bIsOut; }
	bool GetIsOut() const { return bM_IsOut; }
	/** The train is lost, or belongs to another roundhouse now. */
	void Clear();
	/** A stall that is hit loses what is in it. */
	void ClearStall(const int32 Stall) { M_Stalls[Stall] = FShieldRailStall(); }

	/** @return The health of the train that GetTrain gives, from 0 to 1. */
	double GetTrainHealth() const;
	/** Shares the health of the whole train out over its wagons; the back ones take the damage. */
	void SetTrainHealth(const TArray<int32>& Train, double Health);
	/** @brief Repairs the first damaged wagon that is not burnt. @param Amount In wagons. @return What was used. */
	double Repair(double Amount);
	bool GetNeedsRepair() const;

private:
	TArray<FShieldRailStall> M_Stalls;
	bool bM_IsOut = false;

public:
	FShieldRailRoundhouseYard();
};

namespace ShieldRailTrainDamage
{
	/**
	 * @brief The steps at which wagons burn out: from the back, and the motor wagon only with the whole train.
	 * @param Health Of the whole train, from 0 to 1.
	 * @param WagonCount How many wagons it has.
	 */
	int32 GetBurntCount(double Health, int32 WagonCount);
}
