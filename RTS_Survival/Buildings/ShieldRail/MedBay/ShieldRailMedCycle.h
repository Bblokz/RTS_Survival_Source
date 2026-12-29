// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailMedHood.h"

enum class EShieldRailMedStage : uint8
{
	Empty,
	// A squad was sent and walks to its places.
	Coming,
	// It stands on its places and is healed as soon as the hood is down.
	Treating,
	// It is whole; the hood opens so far that it can walk out.
	Opening
};

/** @brief What the world says about the squad of the bay at one moment. */
struct FShieldRailMedSigns
{
	// Somebody of the squad is alive.
	bool bIsAlive = false;
	// The last order of the squad is the one the bay gave it.
	bool bIsOrderOurs = false;
	bool bIsEverybodyInPlace = false;
	// Gives up a squad that does not get to its places.
	bool bIsLost = false;
	// A squad beside the bay, and one with a man somewhere else, is healed under the open hood.
	bool bIsUnderHood = false;
	// Nobody else stands where the hood comes down.
	bool bIsHoodFree = false;
	bool bIsWhole = false;
};

enum class EShieldRailMedStep : uint8
{
	None,
	// It has arrived; keep it on its places.
	Settle,
	// It is whole and free to walk; give it its normal behaviour back and send it out.
	SendOut,
	// Another order, or nobody left: give it its normal behaviour back and nothing else.
	LetGo
};

/** @brief The work of the med bay as plain data: one squad at a time, and a hood that never waits for anybody to get out. */
class FShieldRailMedCycle
{
public:
	/** A squad was sent in. */
	void Expect();
	/** Forgets the squad at once and opens fast. */
	void Abort();
	EShieldRailMedStep Advance(double Seconds, const FShieldRailMedSigns& Signs);

	EShieldRailMedStage GetStage() const { return M_Stage; }
	bool GetIsHealing() const { return bM_IsHealing; }
	/** @return Whether the lamps shine and the stove burns. */
	bool GetIsWorking() const { return M_Stage == EShieldRailMedStage::Treating; }
	const FShieldRailMedHoodDrive& GetHood() const { return M_Hood; }

private:
	EShieldRailMedStage M_Stage = EShieldRailMedStage::Empty;
	FShieldRailMedHoodDrive M_Hood;
	bool bM_IsHealing = false;
	// Until the hood is open, or a new squad is sent.
	bool bM_IsUrgent = false;

	EShieldRailMedStep Decide(const FShieldRailMedSigns& Signs);
};
