// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** @brief The tanks of one or both sides, counted for the attack on the mother nest. */
struct FCoopParisHeartCount
{
	// Fit tanks near the mother nest or at their gathering place.
	int32 Ready = 0;
	// Tanks of the present wave that are alive and not on their way to a repair.
	int32 Fighting = 0;

	FCoopParisHeartCount operator+(const FCoopParisHeartCount& Other) const { return {Ready + Other.Ready, Fighting + Other.Fighting}; }
};

/**
 * @brief How two sensible players attack the mother nest: with the tanks of both at the same time, in waves. Tanks that come
 * one by one are swallowed, and each of those gives the mother nest back more health than a tank shoots off.
 */
class FCoopParisHeartStorm
{
public:
	static constexpr int32 WantedTanks = 10;

	/** @return Whether a wave sets out now. It never waits for ever: after two and after four minutes fewer tanks will do. */
	static bool GetSetsOut(const FCoopParisHeartCount& Count, double WaitedSeconds);
	/**
	 * @brief The wave is over when hardly anybody is left of it.
	 * @param Began Tanks with which it began: a wave that began with fewer than the usual rest ends with its last tank.
	 */
	static bool GetIsOver(const FCoopParisHeartCount& Count, int32 Began);
	/**
	 * @brief A player pulls a tank back while it can still get out, so the longer the way out, the sooner.
	 * @param ClockShare How far the growth has taken the tank, 0 to 1.
	 * @param WayOutCm Length of the way out of the cover.
	 */
	static bool GetMustLeave(float ClockShare, double WayOutCm);

	/** @return Whether a wave began or ended. */
	bool Step(const FCoopParisHeartCount& Count, double Now);
	/** @brief Nothing to attack: the mother nest is closed or dead. */
	void Stop() { *this = FCoopParisHeartStorm(); }

	bool GetIsOn() const { return bM_IsOn; }
	bool GetIsAttacking() const { return bM_IsAttacking; }
	/** Counts the waves from one; zero before the first. */
	int32 GetWave() const { return M_Wave; }

private:
	bool bM_IsOn = false;
	bool bM_IsAttacking = false;
	int32 M_Wave = 0;
	int32 M_Began = 0;
	double M_Since = 0.0;
};
