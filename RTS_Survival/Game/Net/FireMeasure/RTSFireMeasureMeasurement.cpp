// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFireMeasureMeasurement.h"

#if RTS_WITH_MAP_TESTS

#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTSFireMeasureDriver.h"
#include "RTSFireMeasureFormation.h"
#include "RTSFireMeasureWeapons.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFireMeasure, Log, All);

namespace RTSFireMeasurePrivate
{
	const TCHAR* const DriveSwitch = TEXT("FireMeasureDrive");
	const TCHAR* const StartGameSwitch = TEXT("FireMeasureStartGame");
	const TCHAR* const RunSecondsSwitch = TEXT("FireMeasureSeconds=");
	const TCHAR* const StartTimeoutSwitch = TEXT("FireMeasureStartTimeout=");

	// The HUD and the start-game gate need this much game time before the match counts as running.
	constexpr double StartDelayGameSeconds = 5.0;
	constexpr double SampleIntervalSeconds = 0.1;
	// A frame that ends just short of the interval still samples, or every sample would wait a frame longer.
	constexpr double SampleIntervalSlackSeconds = 0.005;
	constexpr double ScanIntervalSeconds = 1.0;
	constexpr double LogIntervalSeconds = 10.0;
	constexpr float ExitDelaySeconds = 2.f;
	constexpr int32 ExitCodePass = 0;
	constexpr int32 ExitCodeFail = 1;

	/** @brief Ends the process after a delay, so the last log lines are written; needs no world. */
	void RequestProcessExit(const int32 Status)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Status](float)
		{
			FPlatformMisc::RequestExitWithStatus(false, static_cast<uint8>(Status));
			return false;
		}), ExitDelaySeconds);
	}
}

namespace RTSFireMeasure
{
	FMeasurement::FMeasurement()
	{
		using namespace RTSFireMeasurePrivate;
		const TCHAR* const CommandLine = FCommandLine::Get();
		FParse::Value(CommandLine, RunSecondsSwitch, M_RunSeconds);
		FParse::Value(CommandLine, StartTimeoutSwitch, M_StartTimeoutSeconds);
		M_RunSeconds = FMath::Max(M_RunSeconds, 0);
		bM_EndsProcess = M_RunSeconds > 0;
		const bool bDrives = FParse::Param(CommandLine, DriveSwitch);
		bM_StartsGame = bDrives || FParse::Param(CommandLine, StartGameSwitch);
		if (bDrives)
		{
			M_Driver = new FBattleDriver();
		}
		if (bM_EndsProcess)
		{
			// An unattended run: error reports become one log line each instead of a dialog.
			RTSFunctionLibrary::PushModalDialogSuppression();
		}
		M_Weapons = new FWeaponFireMeasure();
		M_Formation = new FFormationMeasure();
		UE_LOG(LogRTSFireMeasure, Display,
		       TEXT("RTS_FIRE_MEASURE NOTE created run_seconds=%d starts_game=%d drives_battle=%d"), M_RunSeconds,
		       bM_StartsGame ? 1 : 0, bDrives ? 1 : 0);
	}

	FMeasurement::~FMeasurement()
	{
		delete M_Driver;
		M_Driver = nullptr;
		delete M_Formation;
		M_Formation = nullptr;
		delete M_Weapons;
		M_Weapons = nullptr;
		if (bM_EndsProcess)
		{
			RTSFunctionLibrary::PopModalDialogSuppression();
		}
	}

	void FMeasurement::Tick(UWorld& World)
	{
		using namespace RTSFireMeasurePrivate;
		if (bM_IsFinished)
		{
			return;
		}
		if (M_FirstTickRealSeconds <= 0.0)
		{
			M_FirstTickRealSeconds = FPlatformTime::Seconds();
		}
		ACPPController* Controller = FRTS_Statics::GetRTSController(&World);
		if (bM_StartsGame && IsValid(Controller))
		{
			KeepGameRunning(*Controller);
		}
		const double NowSeconds = World.GetTimeSeconds();
		if (not bM_HasStarted)
		{
			if (NowSeconds < StartDelayGameSeconds)
			{
				EndRunWhenGameDoesNotStart();
				return;
			}
			Start(NowSeconds);
		}
		M_LastTickSeconds = NowSeconds;
		if (M_Driver != nullptr && IsValid(Controller))
		{
			M_Driver->Tick(*Controller, NowSeconds);
		}
		M_Weapons->Tick(World, NowSeconds);
		if (NowSeconds - M_LastScanSeconds >= ScanIntervalSeconds)
		{
			M_LastScanSeconds = NowSeconds;
			M_Formation->ScanSquads(World);
		}
		const double DeltaSeconds = NowSeconds - M_LastSampleSeconds;
		if (DeltaSeconds >= SampleIntervalSeconds - SampleIntervalSlackSeconds)
		{
			M_LastSampleSeconds = NowSeconds;
			++M_NumSamples;
			M_Weapons->Sample(World, NowSeconds, static_cast<float>(DeltaSeconds));
			M_Formation->Sample(NowSeconds, static_cast<float>(DeltaSeconds));
		}
		if (NowSeconds - M_LastLogSeconds >= LogIntervalSeconds)
		{
			M_LastLogSeconds = NowSeconds;
			LogStats(false);
		}
		if (M_RunSeconds > 0 && NowSeconds - M_StartSeconds >= M_RunSeconds)
		{
			Finish();
		}
	}

	void FMeasurement::LogEndOfRunOnce()
	{
		if (bM_HasLoggedEndOfRun || not bM_HasStarted)
		{
			return;
		}
		bM_HasLoggedEndOfRun = true;
		LogStats(true);
		LogResult();
	}

	void FMeasurement::KeepGameRunning(ACPPController& Controller) const
	{
		// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
		UPlayerStartGameControl* StartGameControl = Controller.FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
		{
			StartGameControl->PlayerStartedGame();
		}
		if (Controller.GetIsGameOnPause())
		{
			Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	bool FMeasurement::EndRunWhenGameDoesNotStart()
	{
		using namespace RTSFireMeasurePrivate;
		if (not bM_EndsProcess || FPlatformTime::Seconds() - M_FirstTickRealSeconds < M_StartTimeoutSeconds)
		{
			return false;
		}
		bM_IsFinished = true;
		UE_LOG(LogRTSFireMeasure, Error,
		       TEXT("RTS_FIRE_MEASURE RESULT FAIL reason=the_game_did_not_run_for_%.0f_game_seconds_within_%d_real_seconds"),
		       StartDelayGameSeconds, M_StartTimeoutSeconds);
		RequestProcessExit(ExitCodeFail);
		return true;
	}

	void FMeasurement::Start(const double NowSeconds)
	{
		bM_HasStarted = true;
		M_StartSeconds = NowSeconds;
		M_LastTickSeconds = NowSeconds;
		M_LastSampleSeconds = NowSeconds;
		M_LastLogSeconds = NowSeconds;
		// The first tick scans.
		M_LastScanSeconds = NowSeconds - RTSFireMeasurePrivate::ScanIntervalSeconds;
		UE_LOG(LogRTSFireMeasure, Display, TEXT("RTS_FIRE_MEASURE NOTE started game_seconds=%.1f"), NowSeconds);
	}

	void FMeasurement::Finish()
	{
		bM_IsFinished = true;
		LogEndOfRunOnce();
		if (bM_EndsProcess)
		{
			RTSFireMeasurePrivate::RequestProcessExit(RTSFireMeasurePrivate::ExitCodePass);
		}
	}

	void FMeasurement::LogStats(const bool bIsFinal) const
	{
		const double ElapsedSeconds = GetElapsedSeconds();
		M_Weapons->LogStats(bIsFinal, ElapsedSeconds);
		M_Formation->LogStats(bIsFinal, ElapsedSeconds);
	}

	void FMeasurement::LogResult() const
	{
		const double ElapsedSeconds = GetElapsedSeconds();
		const int64 Shots = M_Weapons->GetTotalShots();
		UE_LOG(LogRTSFireMeasure, Display,
		       TEXT("RTS_FIRE_MEASURE RESULT %s seconds=%.1f samples=%d shots=%lld damage_events=%lld deaths=%lld")
		       TEXT(" all_naive_bytes_per_s=%.1f d14_d15_bytes_per_s=%.1f d14_d15_states_through_reload_bytes_per_s=%.1f")
		       TEXT(" formation_measured_soldier_seconds=%.1f")
		       TEXT(" (PASS = a weapon fired while the measurement ran; the kind, BYTES and FORMATION lines hold the numbers)"),
		       Shots > 0 ? TEXT("PASS") : TEXT("NO_FIRE"), ElapsedSeconds, M_NumSamples, Shots,
		       M_Weapons->GetTotalDamageEvents(), M_Weapons->GetTotalDeaths(),
		       M_Weapons->GetNaiveBytesPerSecond(ElapsedSeconds), M_Weapons->GetDesignBytesPerSecond(ElapsedSeconds, 0),
		       M_Weapons->GetDesignBytesPerSecond(ElapsedSeconds, 1), M_Formation->GetMeasuredSoldierSeconds());
	}
}

#endif // RTS_WITH_MAP_TESTS
