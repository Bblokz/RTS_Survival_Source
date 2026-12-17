// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class ACPPController;
class UWorld;

namespace RTSFireMeasure
{
	class FBattleDriver;
	class FFormationMeasure;
	class FWeaponFireMeasure;

	/**
	 * @brief The host-only measurement behind URTSFireMeasureSubsystem: runs the weapon fire part and the infantry
	 * formation part side by side, logs both every 10 game seconds and at the end, and ends the process after
	 * -FireMeasureSeconds=N game seconds.
	 * It only reads the game. Two switches make it write: -FireMeasureStartGame (press the start button and
	 * unpause, as a headless run needs) and -FireMeasureDrive (FBattleDriver).
	 */
	class FMeasurement
	{
	public:
		FMeasurement();
		~FMeasurement();

		FMeasurement(const FMeasurement&) = delete;
		FMeasurement& operator=(const FMeasurement&) = delete;

		void Tick(UWorld& World);
		/** @brief Logs the lines of the end of the run when the run did not get to them itself. */
		void LogEndOfRunOnce();

	private:
		/** @brief Starts and unpauses the game as the player's start button does. */
		void KeepGameRunning(ACPPController& Controller) const;
		/** @return Whether the run is over because the game did not start in time. */
		bool EndRunWhenGameDoesNotStart();
		void Start(double NowSeconds);
		void Finish();
		void LogStats(bool bIsFinal) const;
		void LogResult() const;
		double GetElapsedSeconds() const { return M_LastTickSeconds - M_StartSeconds; }

		// Settings read from the command line.
		int32 M_RunSeconds = 0;
		int32 M_StartTimeoutSeconds = 300;
		bool bM_StartsGame = false;
		// With a run length the measurement ends the process itself, as the launch script expects.
		bool bM_EndsProcess = false;

		bool bM_HasStarted = false;
		bool bM_IsFinished = false;
		bool bM_HasLoggedEndOfRun = false;
		double M_FirstTickRealSeconds = 0.0;
		double M_StartSeconds = 0.0;
		double M_LastTickSeconds = 0.0;
		double M_LastSampleSeconds = 0.0;
		double M_LastScanSeconds = 0.0;
		double M_LastLogSeconds = 0.0;
		int32 M_NumSamples = 0;

		// Owned.
		FWeaponFireMeasure* M_Weapons = nullptr;
		FFormationMeasure* M_Formation = nullptr;
		// Owned; only with -FireMeasureDrive.
		FBattleDriver* M_Driver = nullptr;
	};
}

#endif // RTS_WITH_MAP_TESTS
