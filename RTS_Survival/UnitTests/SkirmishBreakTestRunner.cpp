// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

// Skirmish break test (-SkirmishBreak on RTS_ToCopySmall): a Soviet and a Strike Division skirmish AI build up side by
// side while the test destroys what each of them depends on, at the worst moment, and then waits for the AI to recover.
// The two AIs are put on one team: in the first run they fought, the Soviets wiped the Strike Division out and the
// later Strike scenarios had nothing left to sabotage. -SkirmishBreakHostile lets them fight again (the duel covers it).
//  Soviet           a building killed while it is constructed; the refinery killed with its harvesters out; every
//                   harvester killed; the construction crane killed while its queue builds; a pit killed that is
//                   joined to a defense line's trench; barracks and factory killed in one frame; the whole base and
//                   army killed in one frame.
//  Strike Division  a truck killed on its way; a truck killed while it unpacks; the supply crane killed while its
//                   queue builds; every harvester killed; the barracks killed; the HQ killed; everything killed.
//  Reload           the level is restarted with both AIs in mid game (Restart Level), and both must build up again.
// A scenario whose moment never comes is a FAIL (skipped=[...]): a pass must mean the sabotage really happened.
// Sampled the whole run: no AI point pool below zero, no unit at NaN, no dead unit left in the game unit manager. A
// soldier that steps over the test map's border and is put back is only logged (soldier_fell); a unit that dies or is
// destroyed out there fails the run (no_unit_is_lost_out_of_the_world). Error log lines are counted per message and the top ones printed for triage.
// Writes RTS_SKIRMISH_BREAK RESULT PASS|FAIL ...; compiled wherever the map tests are (never the plain Shipping exe).

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDevice.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "LandscapeProxy.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/EnergyComponent/EnergyComp.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Stats/Stats.h"
#include "Tickable.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishBreak, Log, All);

namespace RTS::UnitTests::SkirmishBreak
{
	using EBxp = EBuildingExpansionType;

	constexpr int32 SovietPlayer = 3;
	constexpr int32 StrikePlayer = 4;
	constexpr float KillDamage = 100000000.f;
	constexpr double StartDelayRealSeconds = 5.0;
	constexpr double DefaultRealTimeLimitSeconds = 3000.0;
	constexpr float DefaultTimeDilation = 4.f;
	// The duel fixture's flat field on RTS_ToCopySmall, one base either side of it.
	const FVector ArenaCentre(16796, -15808, 0);
	// Far enough from the map's east border (X 24896) that the Strike base and its soldiers stay on the map: at
	// 6500 the base stood 1600 cm from the border and the test measured the border, not the AI.
	constexpr float BaseOffsetFromCentre = 5000.f;
	const FVector ResourceOffsets[] = {FVector(-800, -3200, 0), FVector(800, -3200, 0)};
	const TCHAR* const ResourcePaths[] =
	{
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	// Build time, not the budget, decides how fast a base recovers: the test is about recovery, not about income.
	constexpr int32 BuildingPointFloor = 60;
	constexpr int32 TrainingPointFloor = 30;
	constexpr double TopUpIntervalSeconds = 2.0;
	constexpr double InvariantSampleSeconds = 1.0;
	constexpr double StatusIntervalSeconds = 60.0;
	constexpr double NudgeIntervalSeconds = 40.0;
	constexpr float DefaultWaitBudgetSeconds = 600.f;
	constexpr float DefaultRecoveryBudgetSeconds = 500.f;
	constexpr float DefaultSettleSeconds = 4.f;
	constexpr float QuietSettleSeconds = 40.f;
	constexpr float FellOutOfWorldZ = -200000.f;
	// The arena's ground lies above z 0: a soldier this far down fell through or past it.
	constexpr float FallingSoldierZ = -1500.f;
	// The ground recovery's log lines for a unit that fell out of the world and could not be put back.
	const TCHAR* const FellOutOfWorldMarker = TEXT("RTS_FELL_OUT_OF_WORLD");
	const TCHAR* const FellLostSoldierMarker = TEXT("it dies");
	const TCHAR* const FellLostVehicleMarker = TEXT("it is destroyed");
	// The edge probe walks out from a base in steps until the landscape and the navmesh have both ended.
	constexpr float EdgeProbeStep = 50.f;
	constexpr float EdgeProbeReach = 8000.f;
	constexpr float EdgeProbeTraceHeight = 100000.f;
	constexpr int32 RebuiltBaseBuildingCount = 3;
	constexpr int32 PostReloadBuildingCount = 2;
	constexpr int32 MaxLoggedOffenders = 8;
	constexpr int32 TopErrorMessagesToPrint = 40;
	constexpr int32 ErrorKeyLength = 140;

	bool GetIsAlive(const AActor* Actor)
	{
		return IsValid(Actor) && not Actor->IsActorBeingDestroyed();
	}

	/** Counts error lines from every thread while the test runs, grouped by category and message start. */
	class FBreakLogCounter final : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
			CountUnitLostToFall(Message);
			// NoLogging covers colour changes and plain prints, which are no errors.
			if (Level == ELogVerbosity::NoLogging || Level > ELogVerbosity::Error || Message == nullptr)
			{
				return;
			}
			FString Key = Category.ToString() + TEXT(": ") + FString(Message).Left(ErrorKeyLength);
			// Numbers (actor suffixes, locations) would split one problem into many keys.
			for (TCHAR& Character : Key)
			{
				if (FChar::IsDigit(Character))
				{
					Character = TEXT('#');
				}
			}
			FScopeLock Lock(&M_Lock);
			M_Total++;
			M_CountByKey.FindOrAdd(Key)++;
		}

		virtual bool CanBeUsedOnAnyThread() const override { return true; }

		int32 GetTotal()
		{
			FScopeLock Lock(&M_Lock);
			return M_Total;
		}

		int32 GetUnitsLostToFalls()
		{
			FScopeLock Lock(&M_Lock);
			return M_UnitsLostToFalls;
		}

		TArray<TPair<FString, int32>> GetSortedCounts()
		{
			FScopeLock Lock(&M_Lock);
			TArray<TPair<FString, int32>> Sorted;
			for (const TPair<FString, int32>& Pair : M_CountByKey)
			{
				Sorted.Add(Pair);
			}
			Sorted.Sort([](const TPair<FString, int32>& Left, const TPair<FString, int32>& Right)
			{
				return Left.Value > Right.Value;
			});
			return Sorted;
		}

	private:
		/** A unit that fell out of the world and found no ground to return to logs that it dies or is destroyed. */
		void CountUnitLostToFall(const TCHAR* Message)
		{
			if (Message == nullptr || FCString::Strstr(Message, FellOutOfWorldMarker) == nullptr
				|| (FCString::Strstr(Message, FellLostSoldierMarker) == nullptr
					&& FCString::Strstr(Message, FellLostVehicleMarker) == nullptr))
			{
				return;
			}
			FScopeLock Lock(&M_Lock);
			M_UnitsLostToFalls++;
		}

		FCriticalSection M_Lock;
		TMap<FString, int32> M_CountByKey;
		int32 M_Total = 0;
		int32 M_UnitsLostToFalls = 0;
	};

	/** The verdict so far; kept outside the runner so it survives the level restart. */
	struct FBreakTotals
	{
		int32 ChecksPassed = 0;
		int32 ChecksFailed = 0;
		int32 SabotagesApplied = 0;
		int32 Kills = 0;
		int32 Reloads = 0;
		int32 Errors = 0;
		int32 BadPositions = 0;
		int32 NegativePointSamples = 0;
		int32 FallenSoldiers = 0;
		int32 UnitsLostToFalls = 0;
		TArray<FString> FailedCheckNames;
		TArray<FString> SkippedScenarios;
		double RunStartRealSeconds = 0.0;
	};

	FBreakTotals GTotals;

	enum class EBreakScenarioState : uint8
	{
		Waiting,
		Applied,
		Done
	};

	/** One sabotage: what to wait for, what to destroy then, and what the AI must have again afterwards. */
	struct FBreakScenario
	{
		FString Name;
		// Destroys the target once the moment is there; false while there is nothing to break yet.
		TFunction<bool()> TryApply;
		// Optional: brings the moment about when the base is complete and nothing is being built or moved any more.
		TFunction<void()> Nudge;
		TFunction<bool()> HasRecovered;
		float WaitBudgetSeconds = DefaultWaitBudgetSeconds;
		float RecoveryBudgetSeconds = DefaultRecoveryBudgetSeconds;
		// Deaths, refunds and the AI's next think play out before recovery is asked for.
		float SettleSeconds = DefaultSettleSeconds;
		EBreakScenarioState State = EBreakScenarioState::Waiting;
		double StateStartSeconds = -1.0;
		double NextNudgeSeconds = 0.0;
	};

	/**
	 * @brief Runs the skirmish break scenarios on one game world; created when a world initialises with -SkirmishBreak
	 * on the command line and removed with that world. The second world (after the restart) only checks the rebuild.
	 */
	class FSkirmishBreakTestRunner final : public FTickableGameObject
	{
	public:
		explicit FSkirmishBreakTestRunner(UWorld& InWorld);
		virtual ~FSkirmishBreakTestRunner() override;

		virtual void Tick(float DeltaTime) override;
		virtual TStatId GetStatId() const override;
		virtual bool IsTickable() const override { return not bM_IsDone && M_World.IsValid(); }
		virtual bool IsTickableWhenPaused() const override { return true; }

		bool GetIsForWorld(const UWorld* World) const { return M_World.Get() == World; }

	private:
		// --- Flow ---
		bool TryStartFixture();
		bool SpawnResources(const FVector& BaseAnchor) const;
		ASkirmishEnemyController* SpawnSide(int32 Player, bool bStrikeDivision, const FVector& Anchor) const;
		void KeepGameRunning() const;
		void TickQueue(TArray<FBreakScenario>& Queue, int32& Index);
		void TickWaitingScenario(FBreakScenario& Scenario, int32& Index);
		void TickAppliedScenario(FBreakScenario& Scenario, int32& Index);
		void RestartLevel();
		void Finish(const TCHAR* Reason);
		double GetSeconds() const;

		// --- Scenarios ---
		void BuildSovietScenarios();
		void BuildSovietDefenseScenarios();
		void BuildStrikeScenarios();
		void BuildStrikeEndScenarios();
		void BuildPostReloadScenarios();
		FBreakScenario MakeStrikeTruckScenario(const TCHAR* Name, bool bWhileUnpacking);

		// --- World queries ---
		template <typename ActorType, typename PredicateType>
		TArray<ActorType*> FindOwned(int32 Player, PredicateType Predicate) const;
		TArray<ABuildingExpansion*> FindStandingBuildings(int32 Player, EBxp Type) const;
		ABuildingExpansion* FindRefineryWithHarvesters() const;
		TArray<ATankMaster*> FindHarvesters(int32 Player) const;
		TArray<ANomadicVehicle*> FindDeployedNomads(int32 Player, ENomadicSubtype Subtype) const;
		int32 CountStandingStructures(int32 Player) const;
		const FSkirmishDefenseLine* FindJoinedLine(const ARTSFieldTrench* OnlyThisTrench) const;
		ABuildingExpansion* FindUnjoinedSovietPit() const;
		USkirmishConstructionComponent* GetSovietConstruction() const;
		USkirmishDefenseLineComponent* GetSovietDefenseLines() const;
		UStrikeDivisionSkirmishComponent* GetStrike() const;

		// --- Sabotage ---
		void Kill(AActor* Actor);
		template <typename ActorType>
		void KillAll(const TArray<ActorType*>& Actors);
		void KillEverythingOf(int32 Player);

		// --- Checks ---
		void Check(bool bPassed, const FString& Name, const FString& Details = FString());
		void TopUpPoints() const;
		void SampleInvariants();
		void CheckStaleUnitManagerEntries(const FString& When);
		void SampleFallingSoldiers();
		/** @brief The human builds nothing here: energy that moves while AI energy components exist came from the AI. */
		void SampleHumanEnergy();
		/** @return How many energy components stand on actors of the two AI players, with their summed energy. */
		int32 CountAIEnergyComponents(int32& OutEnergySum) const;
		void LogStatus() const;
		void LogStrikeTrucks() const;
		/** @return What blocks the ground channel at the point and whether the navmesh covers it, for logs. */
		FString DescribeGroundAt(const FVector& Point) const;
		/** @brief Logs how far the landscape and the navmesh reach from a base, east, west, north and south. */
		void LogMapEdges(const TCHAR* Side, const FVector& Anchor) const;
		void LogTopErrors();

		TWeakObjectPtr<UWorld> M_World;
		TSharedPtr<FBreakLogCounter> M_LogCounter;
		TWeakObjectPtr<ASkirmishEnemyController> M_Soviet;
		TWeakObjectPtr<ASkirmishEnemyController> M_Strike;
		TArray<FBreakScenario> M_SovietQueue;
		TArray<FBreakScenario> M_StrikeQueue;
		int32 M_SovietIndex = 0;
		int32 M_StrikeIndex = 0;
		double M_FirstTickRealSeconds = 0.0;
		double M_RealTimeLimitSeconds = DefaultRealTimeLimitSeconds;
		double M_NextTopUpSeconds = 0.0;
		double M_NextInvariantSeconds = 0.0;
		double M_NextStatusSeconds = 0.0;
		float M_TimeDilation = DefaultTimeDilation;
		int32 M_ErrorsAtStart = 0;
		bool bM_FixtureStarted = false;
		bool bM_TopUpPoints = true;
		bool bM_RestartLevel = true;
		bool bM_IsDone = false;
		TSet<FString> M_PositionOffenders;
		bool bM_AlliedAIs = true;
		bool bM_HasHumanEnergyAtStart = false;
		bool bM_HumanEnergyMoved = false;
		int32 M_HumanEnergySupplyAtStart = 0;
		int32 M_HumanEnergyDemandAtStart = 0;

		// Scenario memory: what was destroyed, so recovery asks for the same thing again.
		EBxp M_SovietKilledBuildingType = EBxp::BXT_Invalid;
		int32 M_CraneDefenseCountAtKill = 0;
		TWeakObjectPtr<ARTSFieldTrench> M_KilledPitTrench;
	};

	// Registration

	TArray<TUniquePtr<FSkirmishBreakTestRunner>> GActiveRunners;

	bool GetWasRequestedOnCommandLine()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishBreak"));
	}

	void HandlePostWorldInitialization(UWorld* World, const UWorld::InitializationValues)
	{
		if (not IsValid(World) || not World->IsGameWorld() || not GetWasRequestedOnCommandLine())
		{
			return;
		}
		for (const TUniquePtr<FSkirmishBreakTestRunner>& Runner : GActiveRunners)
		{
			if (Runner.IsValid() && Runner->GetIsForWorld(World))
			{
				return;
			}
		}
		GActiveRunners.Add(MakeUnique<FSkirmishBreakTestRunner>(*World));
	}

	void HandleWorldCleanup(UWorld* World, bool, bool)
	{
		for (int32 Index = GActiveRunners.Num() - 1; Index >= 0; --Index)
		{
			if (GActiveRunners[Index].IsValid() && GActiveRunners[Index]->GetIsForWorld(World))
			{
				GActiveRunners.RemoveAtSwap(Index);
			}
		}
	}

	struct FBreakRegistration
	{
		FDelegateHandle PostWorldInitializationHandle;
		FDelegateHandle WorldCleanupHandle;

		FBreakRegistration()
		{
			PostWorldInitializationHandle = FWorldDelegates::OnPostWorldInitialization.AddStatic(&HandlePostWorldInitialization);
			WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddStatic(&HandleWorldCleanup);
		}

		~FBreakRegistration()
		{
			FWorldDelegates::OnPostWorldInitialization.Remove(PostWorldInitializationHandle);
			FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		}
	};

	FBreakRegistration GRegistration;

	// ------------------------------------------------------------------------------------------------------------------
	// Flow
	// ------------------------------------------------------------------------------------------------------------------

	FSkirmishBreakTestRunner::FSkirmishBreakTestRunner(UWorld& InWorld)
		: M_World(&InWorld)
	{
		(void)FParse::Value(FCommandLine::Get(), TEXT("SkirmishBreakSpeed="), M_TimeDilation);
		(void)FParse::Value(FCommandLine::Get(), TEXT("SkirmishBreakRealSeconds="), M_RealTimeLimitSeconds);
		bM_TopUpPoints = not FParse::Param(FCommandLine::Get(), TEXT("SkirmishBreakNoTopUp"));
		bM_RestartLevel = not FParse::Param(FCommandLine::Get(), TEXT("SkirmishBreakNoRestart"));
		bM_AlliedAIs = not FParse::Param(FCommandLine::Get(), TEXT("SkirmishBreakHostile"));
		M_LogCounter = MakeShared<FBreakLogCounter>();
		GLog->AddOutputDevice(M_LogCounter.Get());
		if (GTotals.RunStartRealSeconds == 0.0)
		{
			GTotals.RunStartRealSeconds = FPlatformTime::Seconds();
		}
		UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK BEGIN map=%s pass=%d speed=%.1f top_up=%d"),
		       *InWorld.GetMapName(), GTotals.Reloads, M_TimeDilation, bM_TopUpPoints ? 1 : 0);
	}

	FSkirmishBreakTestRunner::~FSkirmishBreakTestRunner()
	{
		if (M_LogCounter.IsValid() && GLog != nullptr)
		{
			GTotals.Errors += M_LogCounter->GetTotal() - M_ErrorsAtStart;
			GTotals.UnitsLostToFalls += M_LogCounter->GetUnitsLostToFalls();
			GLog->RemoveOutputDevice(M_LogCounter.Get());
		}
	}

	TStatId FSkirmishBreakTestRunner::GetStatId() const
	{
		RETURN_QUICK_DECLARE_CYCLE_STAT(FSkirmishBreakTestRunner, STATGROUP_Tickables);
	}

	double FSkirmishBreakTestRunner::GetSeconds() const
	{
		const UWorld* World = M_World.Get();
		return IsValid(World) ? World->GetTimeSeconds() : 0.0;
	}

	void FSkirmishBreakTestRunner::KeepGameRunning() const
	{
		UWorld* World = M_World.Get();
		ACPPController* Controller = IsValid(World) ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
		if (not IsValid(Controller))
		{
			return;
		}
		UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
		{
			StartGameControl->PlayerStartedGame();
		}
		if (Controller->GetIsGameOnPause())
		{
			Controller->PauseAndLockGame(false);
			Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	void FSkirmishBreakTestRunner::Tick(const float DeltaTime)
	{
		if (bM_IsDone || not M_World.IsValid())
		{
			return;
		}
		const double RealNow = FPlatformTime::Seconds();
		if (M_FirstTickRealSeconds == 0.0)
		{
			M_FirstTickRealSeconds = RealNow;
		}
		if (RealNow - M_FirstTickRealSeconds < StartDelayRealSeconds)
		{
			return;
		}
		KeepGameRunning();
		if (not bM_FixtureStarted)
		{
			if (not TryStartFixture())
			{
				Check(false, TEXT("fixture_setup"));
				Finish(TEXT("fixture_setup_failed"));
			}
			return;
		}
		if (RealNow - GTotals.RunStartRealSeconds > M_RealTimeLimitSeconds)
		{
			Check(false, TEXT("finished_within_time_limit"));
			Finish(TEXT("real_time_limit"));
			return;
		}
		const double Now = GetSeconds();
		if (bM_TopUpPoints && Now >= M_NextTopUpSeconds)
		{
			M_NextTopUpSeconds = Now + TopUpIntervalSeconds;
			TopUpPoints();
		}
		if (Now >= M_NextInvariantSeconds)
		{
			M_NextInvariantSeconds = Now + InvariantSampleSeconds;
			SampleInvariants();
			SampleFallingSoldiers();
			SampleHumanEnergy();
		}
		if (Now >= M_NextStatusSeconds)
		{
			M_NextStatusSeconds = Now + StatusIntervalSeconds;
			LogStatus();
		}
		TickQueue(M_SovietQueue, M_SovietIndex);
		TickQueue(M_StrikeQueue, M_StrikeIndex);
		if (M_SovietQueue.IsValidIndex(M_SovietIndex) || M_StrikeQueue.IsValidIndex(M_StrikeIndex))
		{
			return;
		}
		CheckStaleUnitManagerEntries(GTotals.Reloads == 0 ? TEXT("after_sabotage") : TEXT("after_restart"));
		if (bM_RestartLevel && GTotals.Reloads == 0)
		{
			RestartLevel();
			return;
		}
		Finish(TEXT("all_scenarios_ran"));
	}

	bool FSkirmishBreakTestRunner::TryStartFixture()
	{
		UWorld* World = M_World.Get();
		if (not World->GetMapName().EndsWith(TEXT("RTS_ToCopySmall")) || not IsValid(World->GetFirstPlayerController()))
		{
			return false;
		}
		if (URTSGameInstance* Instance = World->GetGameInstance<URTSGameInstance>();
			IsValid(Instance) && not Instance->GetHasPlayerFaction())
		{
			Instance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
		}
		const FVector SovietAnchor = ArenaCentre - FVector(BaseOffsetFromCentre, 0, 0);
		const FVector StrikeAnchor = ArenaCentre + FVector(BaseOffsetFromCentre, 0, 0);
		if (bM_AlliedAIs)
		{
			// Every new world starts free for all, so the team holds until the level restart and is set again after it.
			FRTSPlayers::SetPlayerTeam(StrikePlayer, FRTSPlayers::GetPlayerTeam(SovietPlayer));
		}
		M_Soviet = SpawnSide(SovietPlayer, false, SovietAnchor);
		M_Strike = SpawnSide(StrikePlayer, true, StrikeAnchor);
		if (not M_Soviet.IsValid() || not M_Strike.IsValid())
		{
			return false;
		}
		UGameplayStatics::SetGlobalTimeDilation(World, M_TimeDilation);
		if (GEngine != nullptr)
		{
			// A refused defense line slot is logged at Verbose; a pit that never joins a trench is explained there.
			GEngine->Exec(World, TEXT("Log LogSkirmishConstruction Verbose"));
		}
		M_ErrorsAtStart = M_LogCounter->GetTotal();
		LogMapEdges(TEXT("soviet"), SovietAnchor);
		LogMapEdges(TEXT("strike"), StrikeAnchor);
		// Where the earlier runs put fallen soldiers back, far north of the arena, only to see them fall again.
		for (const FVector& Point : {FVector(25080, 13832, 0), FVector(25080, 25688, 0), FVector(25327, 16796, 0),
		                             FVector(24000, 16796, 0), FVector(25080, -14000, 0), FVector(24900, -14000, 0)})
		{
			UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK ground_probe %s %s"), *Point.ToCompactString(),
			       *DescribeGroundAt(Point));
		}
		if (GTotals.Reloads == 0)
		{
			BuildSovietScenarios();
			BuildSovietDefenseScenarios();
			BuildStrikeScenarios();
			BuildStrikeEndScenarios();
		}
		else
		{
			BuildPostReloadScenarios();
		}
		bM_FixtureStarted = true;
		UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK fixture pass=%d soviet_scenarios=%d strike_scenarios=%d"),
		       GTotals.Reloads, M_SovietQueue.Num(), M_StrikeQueue.Num());
		return true;
	}

	bool FSkirmishBreakTestRunner::SpawnResources(const FVector& BaseAnchor) const
	{
		UWorld* World = M_World.Get();
		const FVector VerticalTrace(0, 0, 50000);
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(ResourcePaths); ++Index)
		{
			const FVector Site = BaseAnchor + ResourceOffsets[Index];
			FHitResult Hit;
			UClass* ResourceClass = LoadClass<AActor>(nullptr, ResourcePaths[Index]);
			if (not IsValid(ResourceClass)
				|| not World->LineTraceSingleByChannel(Hit, Site + VerticalTrace, Site - VerticalTrace, COLLISION_TRACE_LANDSCAPE))
			{
				UE_LOG(LogSkirmishBreak, Error, TEXT("RTS_SKIRMISH_BREAK no resource class or ground for %s"), ResourcePaths[Index]);
				return false;
			}
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (not IsValid(World->SpawnActor<AActor>(ResourceClass, Hit.ImpactPoint, FRotator::ZeroRotator, Parameters)))
			{
				return false;
			}
		}
		return true;
	}

	ASkirmishEnemyController* FSkirmishBreakTestRunner::SpawnSide(const int32 Player, const bool bStrikeDivision,
	                                                              const FVector& Anchor) const
	{
		UWorld* World = M_World.Get();
		const FVector VerticalTrace(0, 0, 50000);
		FHitResult Hit;
		if (not World->LineTraceSingleByChannel(Hit, Anchor + VerticalTrace, Anchor - VerticalTrace, COLLISION_TRACE_LANDSCAPE)
			|| not SpawnResources(Hit.ImpactPoint))
		{
			return nullptr;
		}
		const FTransform Transform(FRotator::ZeroRotator, Hit.ImpactPoint);
		ASkirmishEnemyController* Controller = World->SpawnActorDeferred<ASkirmishEnemyController>(
			ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(Controller))
		{
			return nullptr;
		}
		Controller->ConfigureSkirmishPlayer(Player, bStrikeDivision, ESkirmishPersonality::Balanced, ESkirmishBuildFocus::Normal);
		Controller->FinishSpawning(Transform);
		return Controller;
	}

	void FSkirmishBreakTestRunner::TickQueue(TArray<FBreakScenario>& Queue, int32& Index)
	{
		if (not Queue.IsValidIndex(Index))
		{
			return;
		}
		FBreakScenario& Scenario = Queue[Index];
		if (Scenario.StateStartSeconds < 0.0)
		{
			Scenario.StateStartSeconds = GetSeconds();
			Scenario.NextNudgeSeconds = GetSeconds() + NudgeIntervalSeconds;
			UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK scenario_waiting %s at %.0fs"), *Scenario.Name, GetSeconds());
		}
		if (Scenario.State == EBreakScenarioState::Waiting)
		{
			TickWaitingScenario(Scenario, Index);
			return;
		}
		TickAppliedScenario(Scenario, Index);
	}

	void FSkirmishBreakTestRunner::TickWaitingScenario(FBreakScenario& Scenario, int32& Index)
	{
		const double Now = GetSeconds();
		if (Scenario.TryApply())
		{
			++GTotals.SabotagesApplied;
			UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK sabotage_applied %s at %.0fs waited=%.0fs"),
			       *Scenario.Name, Now, Now - Scenario.StateStartSeconds);
			Scenario.State = EBreakScenarioState::Applied;
			Scenario.StateStartSeconds = Now;
			return;
		}
		if (Scenario.Nudge && Now >= Scenario.NextNudgeSeconds)
		{
			Scenario.NextNudgeSeconds = Now + NudgeIntervalSeconds;
			Scenario.Nudge();
		}
		if (Now - Scenario.StateStartSeconds <= Scenario.WaitBudgetSeconds)
		{
			return;
		}
		GTotals.SkippedScenarios.Add(Scenario.Name);
		Check(false, Scenario.Name + TEXT("_applied"), TEXT("the moment to sabotage never came"));
		Scenario.State = EBreakScenarioState::Done;
		++Index;
	}

	void FSkirmishBreakTestRunner::TickAppliedScenario(FBreakScenario& Scenario, int32& Index)
	{
		const double SinceApplied = GetSeconds() - Scenario.StateStartSeconds;
		if (SinceApplied < Scenario.SettleSeconds)
		{
			return;
		}
		const bool bRecovered = Scenario.HasRecovered();
		if (not bRecovered && SinceApplied <= Scenario.RecoveryBudgetSeconds)
		{
			return;
		}
		Check(bRecovered, Scenario.Name + TEXT("_recovered"), FString::Printf(TEXT("after=%.0fs"), SinceApplied));
		Scenario.State = EBreakScenarioState::Done;
		++Index;
	}

	void FSkirmishBreakTestRunner::RestartLevel()
	{
		UWorld* World = M_World.Get();
		bM_IsDone = true;
		++GTotals.Reloads;
		LogTopErrors();
		const FString LevelName = UGameplayStatics::GetCurrentLevelName(World, true);
		UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK restarting %s with both AIs in mid game"), *LevelName);
		// The same call as the escape menu's Restart Level.
		UGameplayStatics::OpenLevel(World, FName(*LevelName));
	}

	void FSkirmishBreakTestRunner::Finish(const TCHAR* Reason)
	{
		if (bM_IsDone)
		{
			return;
		}
		bM_IsDone = true;
		LogStatus();
		LogTopErrors();
		const int32 Errors = GTotals.Errors + M_LogCounter->GetTotal() - M_ErrorsAtStart;
		// A soldier that steps off the map border is put back by the ground recovery; only one it could not save is a
		// failure (RTS_ToCopySmall's navmesh hangs over its border, so soldiers do step off it).
		const int32 UnitsLostToFalls = GTotals.UnitsLostToFalls + M_LogCounter->GetUnitsLostToFalls();
		Check(UnitsLostToFalls == 0, TEXT("no_unit_is_lost_out_of_the_world"), FString::Printf(TEXT("lost=%d"), UnitsLostToFalls));
		const bool bPassed = GTotals.ChecksFailed == 0;
		UE_LOG(LogSkirmishBreak, Display,
		       TEXT("RTS_SKIRMISH_BREAK RESULT %s reason=%s checks_passed=%d checks_failed=%d sabotages=%d kills=%d restarts=%d bad_positions=%d fallen_soldiers=%d units_lost_to_falls=%d negative_point_samples=%d errors=%d failed=[%s] skipped=[%s]"),
		       bPassed ? TEXT("PASS") : TEXT("FAIL"), Reason, GTotals.ChecksPassed, GTotals.ChecksFailed,
		       GTotals.SabotagesApplied, GTotals.Kills, GTotals.Reloads, GTotals.BadPositions, GTotals.FallenSoldiers,
		       UnitsLostToFalls, GTotals.NegativePointSamples, Errors, *FString::Join(GTotals.FailedCheckNames, TEXT(",")),
		       *FString::Join(GTotals.SkippedScenarios, TEXT(",")));
		FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
	}

	// ------------------------------------------------------------------------------------------------------------------
	// World queries
	// ------------------------------------------------------------------------------------------------------------------

	template <typename ActorType, typename PredicateType>
	TArray<ActorType*> FSkirmishBreakTestRunner::FindOwned(const int32 Player, PredicateType Predicate) const
	{
		TArray<ActorType*> Found;
		UWorld* World = M_World.Get();
		if (not IsValid(World))
		{
			return Found;
		}
		for (TActorIterator<ActorType> It(World); It; ++It)
		{
			ActorType* Actor = *It;
			if (FRTSPlayers::GetOwningPlayerOfActor(Actor) == Player && UEnemyFallbackSubsystem::GetIsUnitActorAlive(Actor)
				&& Predicate(*Actor))
			{
				Found.Add(Actor);
			}
		}
		return Found;
	}

	TArray<ABuildingExpansion*> FSkirmishBreakTestRunner::FindStandingBuildings(const int32 Player, const EBxp Type) const
	{
		return FindOwned<ABuildingExpansion>(Player, [Type](const ABuildingExpansion& Building)
		{
			return Building.GetBuildingExpansionType() == Type && Building.GetIsStanding();
		});
	}

	ABuildingExpansion* FSkirmishBreakTestRunner::FindRefineryWithHarvesters() const
	{
		const TArray<ABuildingExpansion*> Refineries = FindOwned<ABuildingExpansion>(SovietPlayer, [](const ABuildingExpansion& Building)
		{
			const USovietRefineryComponent* Refinery = Building.FindComponentByClass<USovietRefineryComponent>();
			return IsValid(Refinery) && Building.GetIsStanding() && Refinery->GetIsRefineryActive()
				&& not Refinery->GetHarvesters().IsEmpty();
		});
		return Refineries.IsEmpty() ? nullptr : Refineries[0];
	}

	TArray<ATankMaster*> FSkirmishBreakTestRunner::FindHarvesters(const int32 Player) const
	{
		return FindOwned<ATankMaster>(Player, [](const ATankMaster& Tank)
		{
			return IsValid(Tank.FindComponentByClass<UHarvester>());
		});
	}

	TArray<ANomadicVehicle*> FSkirmishBreakTestRunner::FindDeployedNomads(const int32 Player, const ENomadicSubtype Subtype) const
	{
		return FindOwned<ANomadicVehicle>(Player, [Subtype](const ANomadicVehicle& Nomad)
		{
			const URTSComponent* RTSComponent = Nomad.FindComponentByClass<URTSComponent>();
			return IsValid(RTSComponent) && RTSComponent->GetSubtypeAsNomadicSubtype() == Subtype
				&& Nomad.GetNomadicStatus() == ENomadStatus::Building;
		});
	}

	int32 FSkirmishBreakTestRunner::CountStandingStructures(const int32 Player) const
	{
		const int32 Buildings = FindOwned<ABuildingExpansion>(Player, [](const ABuildingExpansion& Building)
		{
			return Building.GetIsStanding();
		}).Num();
		const int32 DeployedNomads = FindOwned<ANomadicVehicle>(Player, [](const ANomadicVehicle& Nomad)
		{
			return Nomad.GetNomadicStatus() == ENomadStatus::Building;
		}).Num();
		return Buildings + DeployedNomads;
	}

	const FSkirmishDefenseLine* FSkirmishBreakTestRunner::FindJoinedLine(const ARTSFieldTrench* OnlyThisTrench) const
	{
		const USkirmishDefenseLineComponent* DefenseLines = GetSovietDefenseLines();
		if (not IsValid(DefenseLines))
		{
			return nullptr;
		}
		for (const FSkirmishDefenseSite& Site : DefenseLines->GetSites())
		{
			for (const FSkirmishDefenseLine& Line : Site.Lines)
			{
				const bool bIsAsked = OnlyThisTrench == nullptr || Line.Trench.Get() == OnlyThisTrench;
				if (bIsAsked && Line.bPitJoined && Line.Trench.IsValid()
					&& UEnemyFallbackSubsystem::GetIsUnitActorAlive(Line.Pit.Get()) && Line.Pit->GetIsStanding())
				{
					return &Line;
				}
			}
		}
		return nullptr;
	}

	ABuildingExpansion* FSkirmishBreakTestRunner::FindUnjoinedSovietPit() const
	{
		TSet<const ABuildingExpansion*> LinePits;
		if (const USkirmishDefenseLineComponent* DefenseLines = GetSovietDefenseLines())
		{
			for (const FSkirmishDefenseSite& Site : DefenseLines->GetSites())
			{
				for (const FSkirmishDefenseLine& Line : Site.Lines)
				{
					LinePits.Add(Line.Pit.Get());
				}
			}
		}
		const TArray<ABuildingExpansion*> Pits = FindOwned<ABuildingExpansion>(SovietPlayer, [&LinePits](const ABuildingExpansion& Building)
		{
			const EBxp Type = Building.GetBuildingExpansionType();
			const bool bIsPit = Type == EBxp::BTX_RusDShKPit || Type == EBxp::BTX_Rus53KPit
				|| Type == EBxp::BTX_Rus120MortarPit || Type == EBxp::BTX_RusBS3Pit;
			return bIsPit && Building.GetIsStanding() && not LinePits.Contains(&Building);
		});
		return Pits.IsEmpty() ? nullptr : Pits[0];
	}

	USkirmishConstructionComponent* FSkirmishBreakTestRunner::GetSovietConstruction() const
	{
		const ASkirmishEnemyController* Controller = M_Soviet.Get();
		return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishConstructionComponent>() : nullptr;
	}

	USkirmishDefenseLineComponent* FSkirmishBreakTestRunner::GetSovietDefenseLines() const
	{
		const ASkirmishEnemyController* Controller = M_Soviet.Get();
		return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishDefenseLineComponent>() : nullptr;
	}

	UStrikeDivisionSkirmishComponent* FSkirmishBreakTestRunner::GetStrike() const
	{
		const ASkirmishEnemyController* Controller = M_Strike.Get();
		return IsValid(Controller) ? Controller->FindComponentByClass<UStrikeDivisionSkirmishComponent>() : nullptr;
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Sabotage
	// ------------------------------------------------------------------------------------------------------------------

	void FSkirmishBreakTestRunner::Kill(AActor* Actor)
	{
		if (not GetIsAlive(Actor))
		{
			return;
		}
		++GTotals.Kills;
		UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK kill %s at %s"), *Actor->GetName(),
		       *Actor->GetActorLocation().ToCompactString());
		UGameplayStatics::ApplyDamage(Actor, KillDamage, nullptr, nullptr, UDamageType::StaticClass());
	}

	template <typename ActorType>
	void FSkirmishBreakTestRunner::KillAll(const TArray<ActorType*>& Actors)
	{
		for (ActorType* Actor : Actors)
		{
			Kill(Actor);
		}
	}

	void FSkirmishBreakTestRunner::KillEverythingOf(const int32 Player)
	{
		const auto Everything = [](const AActor&) { return true; };
		KillAll(FindOwned<ABuildingExpansion>(Player, Everything));
		KillAll(FindOwned<ATankMaster>(Player, Everything));
		const UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(M_World.Get());
		if (not IsValid(Manager))
		{
			return;
		}
		// Copy: the soldiers leave the manager's own list as they die.
		const TArray<ASquadUnit*> Soldiers = Manager->GetSquadUnitsOfPlayer(static_cast<uint8>(Player));
		KillAll(Soldiers);
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Soviet scenarios
	// ------------------------------------------------------------------------------------------------------------------

	void FSkirmishBreakTestRunner::BuildSovietScenarios()
	{
		FBreakScenario UnderConstruction;
		UnderConstruction.Name = TEXT("soviet_building_killed_under_construction");
		UnderConstruction.TryApply = [this]()
		{
			const TArray<ABuildingExpansion*> Sites = FindOwned<ABuildingExpansion>(SovietPlayer, [](const ABuildingExpansion& Building)
			{
				return Building.GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild;
			});
			if (Sites.IsEmpty())
			{
				return false;
			}
			M_SovietKilledBuildingType = Sites[0]->GetBuildingExpansionType();
			Kill(Sites[0]);
			return true;
		};
		UnderConstruction.HasRecovered = [this]()
		{
			return not FindStandingBuildings(SovietPlayer, M_SovietKilledBuildingType).IsEmpty();
		};
		M_SovietQueue.Add(MoveTemp(UnderConstruction));

		FBreakScenario Refinery;
		Refinery.Name = TEXT("soviet_refinery_killed_with_harvesters_out");
		Refinery.TryApply = [this]()
		{
			ABuildingExpansion* Target = FindRefineryWithHarvesters();
			Kill(Target);
			return IsValid(Target);
		};
		Refinery.HasRecovered = [this]() { return IsValid(FindRefineryWithHarvesters()); };
		M_SovietQueue.Add(MoveTemp(Refinery));

		FBreakScenario Harvesters;
		Harvesters.Name = TEXT("soviet_all_harvesters_killed");
		Harvesters.TryApply = [this]()
		{
			if (not IsValid(FindRefineryWithHarvesters()))
			{
				return false;
			}
			KillAll(FindHarvesters(SovietPlayer));
			return true;
		};
		Harvesters.HasRecovered = [this]() { return IsValid(FindRefineryWithHarvesters()); };
		M_SovietQueue.Add(MoveTemp(Harvesters));

		FBreakScenario Trainers;
		Trainers.Name = TEXT("soviet_barracks_and_factory_killed_in_one_frame");
		Trainers.TryApply = [this]()
		{
			const TArray<ABuildingExpansion*> Barracks = FindStandingBuildings(SovietPlayer, EBxp::BTX_RusBarracks);
			const TArray<ABuildingExpansion*> Factories = FindStandingBuildings(SovietPlayer, EBxp::BTX_RusFactory);
			if (Barracks.IsEmpty() || Factories.IsEmpty())
			{
				return false;
			}
			KillAll(Barracks);
			KillAll(Factories);
			return true;
		};
		Trainers.HasRecovered = [this]()
		{
			return not FindStandingBuildings(SovietPlayer, EBxp::BTX_RusBarracks).IsEmpty()
				&& not FindStandingBuildings(SovietPlayer, EBxp::BTX_RusFactory).IsEmpty();
		};
		M_SovietQueue.Add(MoveTemp(Trainers));
	}

	void FSkirmishBreakTestRunner::BuildSovietDefenseScenarios()
	{
		// A full perimeter stops the crane queue and leaves the line slots empty: one pit less reopens both.
		const auto KillOnePitOffTheLines = [this]() { Kill(FindUnjoinedSovietPit()); };

		FBreakScenario Crane;
		Crane.Name = TEXT("soviet_crane_killed_while_its_queue_builds");
		Crane.TryApply = [this]()
		{
			const USkirmishConstructionComponent* Construction = GetSovietConstruction();
			const TArray<ABuildingExpansion*> Cranes = FindStandingBuildings(SovietPlayer, EBxp::BTX_RusConstructionCrane);
			if (not IsValid(Construction) || not Construction->GetIsCraneQueueBusy() || Cranes.IsEmpty())
			{
				return false;
			}
			M_CraneDefenseCountAtKill = Construction->GetCraneDefenseCount();
			KillAll(Cranes);
			return true;
		};
		Crane.Nudge = KillOnePitOffTheLines;
		// The pit the crane had started still finishes, and the base queue raises a new crane.
		Crane.HasRecovered = [this]()
		{
			const USkirmishConstructionComponent* Construction = GetSovietConstruction();
			return IsValid(Construction) && Construction->GetCraneDefenseCount() > M_CraneDefenseCountAtKill
				&& not FindStandingBuildings(SovietPlayer, EBxp::BTX_RusConstructionCrane).IsEmpty();
		};
		M_SovietQueue.Add(MoveTemp(Crane));

		FBreakScenario SlotPit;
		SlotPit.Name = TEXT("soviet_pit_killed_that_is_joined_to_a_trench");
		SlotPit.TryApply = [this]()
		{
			const FSkirmishDefenseLine* Line = FindJoinedLine(nullptr);
			if (Line == nullptr)
			{
				return false;
			}
			M_KilledPitTrench = Line->Trench;
			Kill(Line->Pit.Get());
			return true;
		};
		SlotPit.Nudge = KillOnePitOffTheLines;
		// The trench outlives its pit, and a new pit takes the same slot and joins the same trench.
		SlotPit.HasRecovered = [this]()
		{
			return M_KilledPitTrench.IsValid() && FindJoinedLine(M_KilledPitTrench.Get()) != nullptr;
		};
		SlotPit.WaitBudgetSeconds = 2.f * DefaultWaitBudgetSeconds;
		M_SovietQueue.Add(MoveTemp(SlotPit));

		FBreakScenario Wipe;
		Wipe.Name = TEXT("soviet_base_and_army_killed_in_one_frame");
		Wipe.TryApply = [this]()
		{
			KillEverythingOf(SovietPlayer);
			return true;
		};
		Wipe.HasRecovered = [this]()
		{
			const ASkirmishEnemyController* Controller = M_Soviet.Get();
			UEnemyStrategicAIComponent* Strategy = IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
			return IsValid(Strategy) && CountStandingStructures(SovietPlayer) >= RebuiltBaseBuildingCount
				&& Strategy->GetAliveBuildingTrainedUnitCount() > 0;
		};
		M_SovietQueue.Add(MoveTemp(Wipe));
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Strike Division scenarios
	// ------------------------------------------------------------------------------------------------------------------

	FBreakScenario FSkirmishBreakTestRunner::MakeStrikeTruckScenario(const TCHAR* Name, const bool bWhileUnpacking)
	{
		// Shared with the recovery check: the building the dead truck was going to be.
		const TSharedRef<ENomadicSubtype> KilledSubtype = MakeShared<ENomadicSubtype>(ENomadicSubtype::Nomadic_None);
		const auto GetSubtype = [](const ANomadicVehicle& Nomad)
		{
			const URTSComponent* RTSComponent = Nomad.FindComponentByClass<URTSComponent>();
			return IsValid(RTSComponent) ? RTSComponent->GetSubtypeAsNomadicSubtype() : ENomadicSubtype::Nomadic_None;
		};
		FBreakScenario Scenario;
		Scenario.Name = Name;
		Scenario.TryApply = [this, KilledSubtype, GetSubtype, bWhileUnpacking]()
		{
			const TArray<ANomadicVehicle*> Trucks = FindOwned<ANomadicVehicle>(StrikePlayer, [&](const ANomadicVehicle& Nomad)
			{
				const ENomadStatus Status = Nomad.GetNomadicStatus();
				const bool bIsUnpacking = Status == ENomadStatus::CreatingBuildingRotating
					|| Status == ENomadStatus::CreatingBuildingTruckAnim || Status == ENomadStatus::CreatingBuildingMeshAnim;
				// The HQ is never replaced: its loss is the last scenario.
				return GetSubtype(Nomad) != ENomadicSubtype::Nomadic_GerHq
					&& (bWhileUnpacking ? bIsUnpacking : Status == ENomadStatus::Truck);
			});
			if (Trucks.IsEmpty())
			{
				return false;
			}
			*KilledSubtype = GetSubtype(*Trucks[0]);
			Kill(Trucks[0]);
			return true;
		};
		// With every building of the plan standing no truck is ordered any more: losing one starts the next truck.
		Scenario.Nudge = [this]()
		{
			KillAll(FindDeployedNomads(StrikePlayer, ENomadicSubtype::Nomadic_GerMechanizedDepot));
		};
		Scenario.HasRecovered = [this, KilledSubtype]()
		{
			return not FindDeployedNomads(StrikePlayer, *KilledSubtype).IsEmpty();
		};
		return Scenario;
	}

	void FSkirmishBreakTestRunner::BuildStrikeScenarios()
	{
		M_StrikeQueue.Add(MakeStrikeTruckScenario(TEXT("strike_truck_killed_on_its_way"), false));
		M_StrikeQueue.Add(MakeStrikeTruckScenario(TEXT("strike_truck_killed_while_unpacking"), true));

		FBreakScenario Crane;
		Crane.Name = TEXT("strike_crane_killed_while_its_queue_builds");
		Crane.TryApply = [this]()
		{
			const UStrikeDivisionSkirmishComponent* Strike = GetStrike();
			ABuildingExpansion* StandingCrane = IsValid(Strike) && Strike->GetIsCraneQueueBusy() ? Strike->GetStandingCrane() : nullptr;
			Kill(StandingCrane);
			return IsValid(StandingCrane);
		};
		// The crane queue stops at its pit limit: one pit less starts it again.
		Crane.Nudge = [this]()
		{
			const TArray<ABuildingExpansion*> Pits = FindOwned<ABuildingExpansion>(StrikePlayer, [](const ABuildingExpansion& Building)
			{
				return Building.GetBuildingExpansionType() != EBxp::BTX_GerSupplyCrane && Building.GetIsStanding();
			});
			Kill(Pits.IsEmpty() ? nullptr : Pits[0]);
		};
		Crane.HasRecovered = [this]()
		{
			const UStrikeDivisionSkirmishComponent* Strike = GetStrike();
			return IsValid(Strike) && IsValid(Strike->GetStandingCrane());
		};
		M_StrikeQueue.Add(MoveTemp(Crane));

		FBreakScenario Harvesters;
		Harvesters.Name = TEXT("strike_all_harvesters_killed");
		Harvesters.TryApply = [this]()
		{
			const TArray<ATankMaster*> Found = FindHarvesters(StrikePlayer);
			KillAll(Found);
			return not Found.IsEmpty();
		};
		Harvesters.HasRecovered = [this]() { return not FindHarvesters(StrikePlayer).IsEmpty(); };
		M_StrikeQueue.Add(MoveTemp(Harvesters));
	}

	void FSkirmishBreakTestRunner::BuildStrikeEndScenarios()
	{
		FBreakScenario Barracks;
		Barracks.Name = TEXT("strike_barracks_killed");
		Barracks.TryApply = [this]()
		{
			const TArray<ANomadicVehicle*> Found = FindDeployedNomads(StrikePlayer, ENomadicSubtype::Nomadic_GerBarracks);
			KillAll(Found);
			return not Found.IsEmpty();
		};
		Barracks.HasRecovered = [this]()
		{
			return not FindDeployedNomads(StrikePlayer, ENomadicSubtype::Nomadic_GerBarracks).IsEmpty();
		};
		M_StrikeQueue.Add(MoveTemp(Barracks));

		// The Strike Division never replaces its HQ, so nothing is rebuilt here: the rest of the base must keep
		// running without it, and the checks sampled every second must stay clean.
		FBreakScenario HQ;
		HQ.Name = TEXT("strike_hq_killed");
		HQ.TryApply = [this]()
		{
			const TArray<ANomadicVehicle*> Found = FindDeployedNomads(StrikePlayer, ENomadicSubtype::Nomadic_GerHq);
			KillAll(Found);
			return not Found.IsEmpty();
		};
		HQ.HasRecovered = [this]() { return IsValid(GetStrike()); };
		HQ.SettleSeconds = QuietSettleSeconds;
		M_StrikeQueue.Add(MoveTemp(HQ));

		FBreakScenario Wipe;
		Wipe.Name = TEXT("strike_everything_killed_in_one_frame");
		Wipe.TryApply = [this]()
		{
			KillEverythingOf(StrikePlayer);
			return true;
		};
		Wipe.HasRecovered = [this]() { return IsValid(GetStrike()); };
		Wipe.SettleSeconds = QuietSettleSeconds;
		M_StrikeQueue.Add(MoveTemp(Wipe));
	}

	void FSkirmishBreakTestRunner::BuildPostReloadScenarios()
	{
		const auto Nothing = []() { return true; };
		FBreakScenario Soviet;
		Soviet.Name = TEXT("soviet_builds_again_after_level_restart");
		Soviet.TryApply = Nothing;
		Soviet.HasRecovered = [this]() { return CountStandingStructures(SovietPlayer) >= PostReloadBuildingCount; };
		M_SovietQueue.Add(MoveTemp(Soviet));

		FBreakScenario Strike;
		Strike.Name = TEXT("strike_builds_again_after_level_restart");
		Strike.TryApply = Nothing;
		Strike.HasRecovered = [this]() { return CountStandingStructures(StrikePlayer) >= PostReloadBuildingCount; };
		M_StrikeQueue.Add(MoveTemp(Strike));
		// The restart itself is the sabotage of this pass; the two entries above count it once each.
	}

	// ------------------------------------------------------------------------------------------------------------------
	// Checks
	// ------------------------------------------------------------------------------------------------------------------

	void FSkirmishBreakTestRunner::Check(const bool bPassed, const FString& Name, const FString& Details)
	{
		if (bPassed)
		{
			++GTotals.ChecksPassed;
		}
		else
		{
			++GTotals.ChecksFailed;
			GTotals.FailedCheckNames.AddUnique(Name);
		}
		UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK CHECK %s %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
		       *Name, *Details);
	}

	void FSkirmishBreakTestRunner::TopUpPoints() const
	{
		for (const TWeakObjectPtr<ASkirmishEnemyController>& Side : {M_Soviet, M_Strike})
		{
			const ASkirmishEnemyController* Controller = Side.Get();
			UEnemyStrategicAIComponent* Strategy = IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
			if (not IsValid(Strategy))
			{
				continue;
			}
			if (Strategy->GetBuildingPoints() < BuildingPointFloor)
			{
				Strategy->AddBuildingPoints(BuildingPointFloor);
			}
			if (Strategy->MapTest_GetTrainingPoints() < TrainingPointFloor)
			{
				Strategy->AddBonusTrainingPoints(TrainingPointFloor);
			}
		}
	}

	void FSkirmishBreakTestRunner::SampleInvariants()
	{
		for (const TWeakObjectPtr<ASkirmishEnemyController>& Side : {M_Soviet, M_Strike})
		{
			const ASkirmishEnemyController* Controller = Side.Get();
			const UEnemyStrategicAIComponent* Strategy = IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
			if (not IsValid(Strategy) || (Strategy->GetBuildingPoints() >= 0 && Strategy->MapTest_GetTrainingPoints() >= 0))
			{
				continue;
			}
			if (GTotals.NegativePointSamples++ == 0)
			{
				Check(false, TEXT("point_pools_never_negative"), FString::Printf(TEXT("player=%d building=%d training=%d"),
					Controller->GetControlledPlayer(), Strategy->GetBuildingPoints(), Strategy->MapTest_GetTrainingPoints()));
			}
		}
		for (const int32 Player : {SovietPlayer, StrikePlayer})
		{
			for (const ATankMaster* Tank : FindOwned<ATankMaster>(Player, [](const AActor&) { return true; }))
			{
				const FVector Location = Tank->GetActorLocation();
				if ((not Location.ContainsNaN() && Location.Z >= FellOutOfWorldZ) || M_PositionOffenders.Contains(Tank->GetName()))
				{
					continue;
				}
				M_PositionOffenders.Add(Tank->GetName());
				if (GTotals.BadPositions++ < MaxLoggedOffenders)
				{
					Check(false, TEXT("no_unit_at_nan_or_below_the_world"), Tank->GetName() + TEXT(" ") + Location.ToString());
				}
			}
		}
	}

	void FSkirmishBreakTestRunner::SampleFallingSoldiers()
	{
		for (const int32 Player : {SovietPlayer, StrikePlayer})
		{
			for (const ASquadUnit* Soldier : FindOwned<ASquadUnit>(Player, [](const AActor&) { return true; }))
			{
				const FVector Location = Soldier->GetActorLocation();
				if (Location.Z >= FallingSoldierZ || M_PositionOffenders.Contains(Soldier->GetName()))
				{
					continue;
				}
				M_PositionOffenders.Add(Soldier->GetName());
				if (GTotals.FallenSoldiers++ < MaxLoggedOffenders)
				{
					UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK soldier_fell player=%d %s %s"), Player,
					       *Soldier->GetName(), *Location.ToCompactString());
				}
			}
		}
	}

	int32 FSkirmishBreakTestRunner::CountAIEnergyComponents(int32& OutEnergySum) const
	{
		int32 Count = 0;
		OutEnergySum = 0;
		for (TObjectIterator<UEnergyComp> It; It; ++It)
		{
			const UEnergyComp* Energy = *It;
			const AActor* Owner = IsValid(Energy) && Energy->GetWorld() == M_World.Get() ? Energy->GetOwner() : nullptr;
			const int32 Player = IsValid(Owner) ? FRTSPlayers::GetOwningPlayerOfActor(Owner) : 0;
			if (Player != SovietPlayer && Player != StrikePlayer)
			{
				continue;
			}
			++Count;
			OutEnergySum += Energy->GetEnergySupplied();
		}
		return Count;
	}

	void FSkirmishBreakTestRunner::SampleHumanEnergy()
	{
		const UPlayerResourceManager* Resources = FRTS_Statics::GetPlayerResourceManager(M_World.Get());
		if (not IsValid(Resources))
		{
			return;
		}
		const int32 Supply = Resources->GetPlayerEnergySupply();
		const int32 Demand = Resources->GetPlayerEnergyDemand();
		if (not bM_HasHumanEnergyAtStart)
		{
			bM_HasHumanEnergyAtStart = true;
			M_HumanEnergySupplyAtStart = Supply;
			M_HumanEnergyDemandAtStart = Demand;
		}
		if (bM_HumanEnergyMoved || (Supply == M_HumanEnergySupplyAtStart && Demand == M_HumanEnergyDemandAtStart))
		{
			return;
		}
		int32 AIEnergySum = 0;
		const int32 AIEnergyComponents = CountAIEnergyComponents(AIEnergySum);
		bM_HumanEnergyMoved = true;
		Check(false, TEXT("ai_buildings_leave_the_human_energy_alone"),
		      FString::Printf(TEXT("human supply %d->%d demand %d->%d at %.0fs; AI energy components=%d (sum %d)"),
		                      M_HumanEnergySupplyAtStart, Supply, M_HumanEnergyDemandAtStart, Demand, GetSeconds(),
		                      AIEnergyComponents, AIEnergySum));
	}

	void FSkirmishBreakTestRunner::CheckStaleUnitManagerEntries(const FString& When)
	{
		const UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(M_World.Get());
		if (not IsValid(Manager))
		{
			return;
		}
		int32 Stale = 0;
		FString Examples;
		const auto CountStale = [&Stale, &Examples](const AActor* Actor)
		{
			if (GetIsAlive(Actor))
			{
				return;
			}
			if (++Stale <= MaxLoggedOffenders)
			{
				Examples += (Actor == nullptr ? FString(TEXT("null")) : Actor->GetName()) + TEXT(" ");
			}
		};
		for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
		{
			const uint8 PlayerByte = static_cast<uint8>(Player);
			for (const ATankMaster* Tank : Manager->GetPlayerTanks(PlayerByte)) { CountStale(Tank); }
			for (const ASquadUnit* Soldier : Manager->GetSquadUnitsOfPlayer(PlayerByte)) { CountStale(Soldier); }
			for (const ABuildingExpansion* Building : Manager->GetPlayerBxps(PlayerByte)) { CountStale(Building); }
		}
		Check(Stale == 0, TEXT("unit_manager_has_no_dead_units_") + When, FString::Printf(TEXT("stale=%d %s"), Stale, *Examples));
	}

	void FSkirmishBreakTestRunner::LogStatus() const
	{
		const USkirmishConstructionComponent* Construction = GetSovietConstruction();
		const USkirmishDefenseLineComponent* DefenseLines = GetSovietDefenseLines();
		const UStrikeDivisionSkirmishComponent* Strike = GetStrike();
		const auto Everything = [](const AActor&) { return true; };
		UE_LOG(LogSkirmishBreak, Display,
		       TEXT("RTS_SKIRMISH_BREAK status t=%.0fs soviet[scenario=%d structures=%d built=%d crane_pits=%d joined=%d trench_m=%.0f tanks=%d harvesters=%d] strike[scenario=%d structures=%d deployed=%d produced=%d crane_pits=%d tanks=%d harvesters=%d] errors=%d"),
		       GetSeconds(), M_SovietIndex, CountStandingStructures(SovietPlayer),
		       IsValid(Construction) ? Construction->GetConstructedBuildingCount() : -1,
		       IsValid(Construction) ? Construction->GetCraneDefenseCount() : -1,
		       IsValid(DefenseLines) ? DefenseLines->GetJoinedPitCount() : -1,
		       IsValid(DefenseLines) ? DefenseLines->GetDugMetres() : -1.f,
		       FindOwned<ATankMaster>(SovietPlayer, Everything).Num(), FindHarvesters(SovietPlayer).Num(),
		       M_StrikeIndex, CountStandingStructures(StrikePlayer),
		       IsValid(Strike) ? Strike->GetDeployedBuildingCount() : -1, IsValid(Strike) ? Strike->GetProducedUnitCount() : -1,
		       IsValid(Strike) ? Strike->GetCraneDefenseCount() : -1,
		       FindOwned<ATankMaster>(StrikePlayer, Everything).Num(), FindHarvesters(StrikePlayer).Num(),
		       M_LogCounter->GetTotal() - M_ErrorsAtStart);
		LogStrikeTrucks();
		int32 AIEnergySum = 0;
		const int32 AIEnergyComponents = CountAIEnergyComponents(AIEnergySum);
		const UPlayerResourceManager* Resources = FRTS_Statics::GetPlayerResourceManager(M_World.Get());
		UE_LOG(LogSkirmishBreak, Display,
		       TEXT("RTS_SKIRMISH_BREAK human_energy supply=%d demand=%d ai_energy_components=%d ai_energy_sum=%d"),
		       IsValid(Resources) ? Resources->GetPlayerEnergySupply() : -1,
		       IsValid(Resources) ? Resources->GetPlayerEnergyDemand() : -1, AIEnergyComponents, AIEnergySum);
	}

	void FSkirmishBreakTestRunner::LogStrikeTrucks() const
	{
		const UStrikeDivisionSkirmishComponent* Strike = GetStrike();
		if (not IsValid(Strike))
		{
			return;
		}
		UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK strike_orders %s building_points=%d training_points=%d"),
		       *Strike->DescribeOrders(), Strike->GetBuildingPoints(), Strike->GetTrainingPoints());
		for (ANomadicVehicle* Nomad : FindOwned<ANomadicVehicle>(StrikePlayer, [](const AActor&) { return true; }))
		{
			const URTSComponent* RTSComponent = Nomad->FindComponentByClass<URTSComponent>();
			FVector Destination = FVector::ZeroVector;
			const bool bHasDestination = Strike->GetDeploymentDestination(Nomad, Destination);
			UE_LOG(LogSkirmishBreak, Display,
			       TEXT("RTS_SKIRMISH_BREAK strike_nomad %s subtype=%d status=%d command=%d at=%s speed=%.0f site=%s site_distance=%.0f site_ground=%s"),
			       *Nomad->GetName(),
			       IsValid(RTSComponent) ? static_cast<int32>(RTSComponent->GetSubtypeAsNomadicSubtype()) : -1,
			       static_cast<int32>(Nomad->GetNomadicStatus()), static_cast<int32>(Nomad->GetActiveCommandID()),
			       *Nomad->GetActorLocation().ToCompactString(), Nomad->GetVelocity().Size(),
			       bHasDestination ? *Destination.ToCompactString() : TEXT("none"),
			       bHasDestination ? FVector::Dist2D(Destination, Nomad->GetActorLocation()) : -1.f,
			       bHasDestination ? *DescribeGroundAt(Destination) : TEXT("-"));
		}
	}

	FString FSkirmishBreakTestRunner::DescribeGroundAt(const FVector& Point) const
	{
		UWorld* World = M_World.Get();
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (not IsValid(World) || not IsValid(Navigation))
		{
			return TEXT("no_world");
		}
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(
			Hit, FVector(Point.X, Point.Y, EdgeProbeTraceHeight), FVector(Point.X, Point.Y, -EdgeProbeTraceHeight),
			COLLISION_TRACE_LANDSCAPE);
		FNavLocation Projected;
		const bool bOnNav = Navigation->ProjectPointToNavigation(
			Point, Projected, FVector(EdgeProbeStep, EdgeProbeStep, EdgeProbeTraceHeight));
		return FString::Printf(TEXT("ground=%s@z%.0f navmesh=%s"),
		                       bHit ? *GetNameSafe(Hit.GetActor()) : TEXT("none"), bHit ? Hit.ImpactPoint.Z : 0.f,
		                       bOnNav ? *FString::Printf(TEXT("z%.0f"), Projected.Location.Z) : TEXT("none"));
	}

	void FSkirmishBreakTestRunner::LogMapEdges(const TCHAR* Side, const FVector& Anchor) const
	{
		UWorld* World = M_World.Get();
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (not IsValid(World) || not IsValid(Navigation))
		{
			return;
		}
		const FVector Directions[] = {FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0)};
		const FVector NavProbeExtent(EdgeProbeStep, EdgeProbeStep, EdgeProbeTraceHeight);
		for (const FVector& Direction : Directions)
		{
			float LandscapeEnd = -1.f;
			float NavEnd = -1.f;
			float NavOffLandscape = 0.f;
			for (float Distance = 0.f; Distance <= EdgeProbeReach; Distance += EdgeProbeStep)
			{
				const FVector Point = Anchor + Direction * Distance;
				FHitResult Hit;
				const bool bOnLandscape = World->LineTraceSingleByChannel(
					Hit, Point + FVector(0, 0, EdgeProbeTraceHeight), Point - FVector(0, 0, EdgeProbeTraceHeight),
					COLLISION_TRACE_LANDSCAPE) && IsValid(Hit.GetActor()) && Hit.GetActor()->IsA<ALandscapeProxy>();
				FNavLocation Projected;
				const bool bOnNav = Navigation->ProjectPointToNavigation(Point, Projected, NavProbeExtent)
					&& FVector::DistSquared2D(Projected.Location, Point) < FMath::Square(EdgeProbeStep);
				LandscapeEnd = bOnLandscape ? Distance : LandscapeEnd;
				NavEnd = bOnNav ? Distance : NavEnd;
				NavOffLandscape += bOnNav && not bOnLandscape ? EdgeProbeStep : 0.f;
			}
			UE_LOG(LogSkirmishBreak, Display,
			       TEXT("RTS_SKIRMISH_BREAK map_edge side=%s direction=%s landscape_reaches_cm=%.0f nav_reaches_cm=%.0f nav_off_landscape_cm=%.0f"),
			       Side, *Direction.ToCompactString(), LandscapeEnd, NavEnd, NavOffLandscape);
		}
	}

	void FSkirmishBreakTestRunner::LogTopErrors()
	{
		const TArray<TPair<FString, int32>> Sorted = M_LogCounter->GetSortedCounts();
		for (int32 Index = 0; Index < FMath::Min(Sorted.Num(), TopErrorMessagesToPrint); ++Index)
		{
			UE_LOG(LogSkirmishBreak, Display, TEXT("RTS_SKIRMISH_BREAK top_error pass=%d count=%d %s"),
			       GTotals.Reloads, Sorted[Index].Value, *Sorted[Index].Key);
		}
	}
}

#endif // RTS_WITH_MAP_TESTS
