// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "HAL/CriticalSection.h"
#include "Misc/OutputDevice.h"

namespace RTSCrashSuite
{
	struct FRegisteredScenario
	{
		FString Name;
		EGroup Group = EGroup::Field;
		FBuildScenario Build = nullptr;
		TArray<FString> KillPhases;
	};

	TArray<FRegisteredScenario>& GetRegisteredScenarios();

	/** @brief Counts the error lines a scenario logs, from every thread. They are reported, they do not fail a run. */
	class FErrorCounter final : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override;
		virtual bool CanBeUsedOnAnyThread() const override { return true; }

		/** @return The errors since the last call, most frequent first. */
		TArray<TPair<FString, int32>> TakeCounts();

	private:
		FCriticalSection M_Lock;
		TMap<FString, int32> M_CountByMessage;
	};

	/**
	 * @brief Runs every requested scenario variant after another at the end of engine frames, when no game code is on the
	 * stack. Writes a BEGIN line before and an END line after each: a BEGIN without an END names the crash.
	 */
	class FRunner
	{
	public:
		FRunner();
		~FRunner();

	private:
		struct FRun
		{
			const FRegisteredScenario* Scenario = nullptr;
			FKillVariant Kill;
			FString Id;
		};

		enum class EState : uint8 { WaitingForGame, Running, CleaningUp, Finished };

		void OnEndFrame();
		void OnEnsure();
		bool GetIsGameReady(UWorld*& OutWorld) const;
		void KeepGameRunning(ACPPController& Player) const;

		void CollectRuns();
		void AddRunsOf(const FRegisteredScenario& Scenario, bool bFull);
		void SkipRunsOfEarlierProcess();
		void ChooseArena(UWorld& World);
		/** The map's own units cost time in every frame, shoot at the units of a scenario and make runs differ. */
		void ClearMap(UWorld& World) const;

		void BeginNextRun(UWorld& World);
		void TickSteps(UWorld& World);
		/** @return Whether the step is over; the next one may start in the same frame. */
		bool RunStep(FScenario::FStep& Step, float SecondsInStep);
		void MakeKill(const FScenario::FStep& Step);
		void TickGarbageCollection(UWorld& World);
		void BeginCleanUp(UWorld& World);
		void TickCleanUp(UWorld& World);
		void EndRun();
		void Finish();

		void RememberUnits(UWorld& World);
		void DestroyUnitsOfRun(UWorld& World) const;
		void CheckUnits(UWorld& World);
		TArray<FString> GetVictimsStillInMemory() const;
		void WriteLine(const FString& Line) const;

		TArray<FRun> M_Runs;
		TUniquePtr<FScenario> M_Scenario;
		TUniquePtr<FErrorCounter> M_Errors;
		TMap<FString, int32> M_ErrorTotals;
		// Units that stood on the map before the run; everything newer goes when the run ends.
		TSet<TWeakObjectPtr<AActor>> M_UnitsBeforeRun;
		TWeakObjectPtr<UWorld> M_World;
		FDelegateHandle M_EndFrameHandle;
		FDelegateHandle M_EnsureHandle;
		FString M_ResultsPath;
		FString M_Filter;
		EGroup M_Group = EGroup::Field;
		FVector M_Arena = FVector::ZeroVector;
		EState M_State = EState::WaitingForGame;
		int32 M_RunIndex = INDEX_NONE;
		int32 M_StepIndex = 0;
		double M_StepStart = 0.0;
		double M_StateStart = 0.0;
		double M_LastCollection = 0.0;
		double M_LastKill = -1.0;
		double M_RunStartReal = 0.0;
		double M_CollectionSeconds = 0.0;
		double M_SuiteStartReal = 0.0;
		TAtomic<int32> M_Ensures{0};
		int32 M_Collections = 0;
		int32 M_Frames = 0;
		int32 M_Failed = 0;
		int32 M_Passed = 0;
	};
}

#endif // RTS_WITH_CRASH_SUITE
