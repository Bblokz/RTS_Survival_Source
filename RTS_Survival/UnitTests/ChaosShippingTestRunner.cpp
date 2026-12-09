// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

// Chaos test (-RTSChaos): runs on whatever map is loaded (unit test maps, Ger_IntroMission, Ger_Berlin) once the
// player has units, and tries to break the game the way a careless player, a racing timer or a dying unit would:
//  Spam      random commands from every unit's own card, with hostile targets (nothing, itself, allies, far off the
//            map, under the ground) and random queue/replace, many per frame.
//  Kill      long shift-queues then death a few frames later; attack orders whose target dies the next frame.
//  Cargo     squads entering transports that die while they board or ride.
//  Trench    the procedural field trench with a same-point double click, an over-long drag, a self-crossing loop,
//            a start far outside the build radius, a double start, a dig cancelled half way, out-of-range piece
//            removal and the trench removed while soldiers take cover in it.
//  Bxp       building expansions damaged and killed, their owner packed/unpacked every frame and killed with
//            expansions on it.
//  EnemyAI   the enemy controller's formation, attack, converge and retreat orders with empty, duplicated, dead
//            and off-map input, then half the units killed mid-order.
//  Doomsday  (unit test maps only) the HQ dies while a trench is drawn, then every unit of both sides dies in one frame.
// Each phase is followed by checks that can fail: no unit at NaN or below the world, no dead unit left in the
// game unit manager, no expansion that outlives its owner, no trench preview left after placing stopped, no
// negative resource. Error log lines are counted per message and the top ones printed for triage.
// Writes RTS_CHAOS RESULT PASS|FAIL ... ; only compiled into the RTS_SurvivalShippingMapTests target.

#include "CoreMinimal.h"

#ifndef RTS_WITH_SHIPPING_MAP_TESTS
#define RTS_WITH_SHIPPING_MAP_TESTS 0
#endif

#if RTS_WITH_SHIPPING_MAP_TESTS

#include "EngineUtils.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LandscapeProxy.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDevice.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatData.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourSquadRetreat/SquadRetreatBehaviour.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Stats/Stats.h"
#include "Tickable.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSChaos, Log, All);

namespace RTS::UnitTests::Chaos
{
	constexpr uint8 PlayerIndex = 1;
	constexpr uint8 EnemyIndex = 2;
	constexpr float KillDamage = 100000000.f;
	constexpr float DefaultStartDelaySeconds = 20.f;
	constexpr float DefaultSpamSeconds = 45.f;
	constexpr float DefaultKillSeconds = 30.f;
	constexpr int32 DefaultDispatchesPerTick = 6;
	constexpr int32 DefaultMinAlivePlayerUnits = 4;
	constexpr int32 MinAliveEnemyUnits = 2;
	constexpr float KillCycleSeconds = 1.f;
	constexpr int32 QueuedCommandsBeforeKill = 6;
	constexpr float MaxKillDelaySeconds = 0.6f;
	constexpr float InvariantSampleSeconds = 0.5f;
	constexpr float QuietSecondsBeforeChecks = 6.f;
	constexpr float CargoBoardSeconds = 3.f;
	constexpr float CargoAfterKillSeconds = 4.f;
	constexpr int32 MaxCargoPairs = 3;
	constexpr float TransportSpawnTimeoutSeconds = 15.f;
	constexpr float TransportSpawnOffsetCm = 600.f;
	const TCHAR* DefaultTransportClassPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/"
		"Sdkfz251_Transport/Ger_ArmoredCar_251_Transport.Ger_ArmoredCar_251_Transport_C");
	constexpr float NearRingCm = 700.f;
	constexpr float OffMapOffsetCm = 1000000.f;
	constexpr float BelowGroundOffsetCm = 100000.f;
	constexpr float FellOutOfWorldZ = -200000.f;
	// A soldier this far past the landscape border, or this high above the landscape's top, was thrown off the map.
	constexpr float SoldierOutsideMapMarginCm = 10000.f;
	constexpr float SoldierAboveMapMarginCm = 30000.f;
	// A shown soldier that moves faster than this between two frames was teleported or thrown; logged for diagnosis.
	constexpr float SoldierJumpSpeedCmPerSecond = 6000.f;
	constexpr float SoldierJumpMinDistanceCm = 600.f;
	constexpr int32 MaxLoggedSoldierJumps = 40;
	// No soldier walks this fast, also not with retreat, sprint, stress and veterancy on him at once.
	constexpr float RunawayWalkSpeedCmPerSecond = 4000.f;
	// Stands in for a stress or march that starts before a retreat and ends during it.
	constexpr float OverlappingSpeedEffectFactor = 1.5f;
	constexpr float SpeedEffectTolerance = 0.01f;
	constexpr float TrenchStepCm = 120.f;
	constexpr float TrenchCircleRadiusCm = 700.f;
	constexpr float TrenchStartFromHQCm = 2500.f;
	constexpr float TrenchFarOutsideCm = 30000.f;
	constexpr float TrenchLengthToleranceCm = 400.f;
	constexpr float TrenchDigSecondsBeforeCancel = 4.f;
	constexpr float BxpWaitSeconds = 4.f;
	constexpr int32 BxpPackSpamFrames = 12;
	constexpr float EnemyAIOrderSeconds = 3.f;
	constexpr float EnemyAISettleSeconds = 8.f;
	constexpr int32 MaxLoggedOffenders = 8;
	constexpr int32 TopErrorMessagesToPrint = 40;
	constexpr int32 ErrorKeyLength = 140;
	constexpr int32 DefaultSeed = 1337;
	constexpr int32 SoldierCoverOrderCount = 4;

	bool GetWasRequestedOnCommandLine()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("RTSChaos"));
	}

	bool GetIsUnitTestMap(const UWorld& World)
	{
		const FString MapName = World.GetMapName();
		return MapName.Contains(TEXT("UT_")) || MapName.Contains(TEXT("RTS_ToCopy")) || MapName.Contains(TEXT("TestCover"));
	}

	bool GetIsAlive(const AActor* Actor)
	{
		return IsValid(Actor) && not Actor->IsActorBeingDestroyed();
	}

	/** Counts error lines from every thread while the chaos runs, grouped by category and message start. */
	class FChaosLogCounter final : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
			if (Level > ELogVerbosity::Error || Message == nullptr)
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
		FCriticalSection M_Lock;
		TMap<FString, int32> M_CountByKey;
		int32 M_Total = 0;
	};

	enum class EChaosPhase : uint8
	{
		WaitForGame,
		Spam,
		// Before Kill, while the transports and squads are still alive.
		Cargo,
		Kill,
		Trench,
		Bxp,
		EnemyAI,
		Doomsday,
		FinalQuiet,
		Complete,
	};

	struct FPendingKill
	{
		TWeakObjectPtr<AActor> Actor;
		double KillAtSeconds = 0.0;
	};

	struct FCargoPair
	{
		TWeakObjectPtr<AActor> Squad;
		TWeakObjectPtr<AActor> Transport;
	};




/**
 * @brief Drives the chaos phases on one game world; created when a world initialises with -RTSChaos on the command
 * line and removed with that world. Logs RTS_CHAOS lines, and with -RTSTestExitOnComplete quits when done unless the
 * map smoke test (-RTSMapSmokeTest) owns the end of the run.
 */
class FRTSChaosShippingTestRunner final : public FTickableGameObject
{
public:
	explicit FRTSChaosShippingTestRunner(UWorld& InWorld);
	virtual ~FRTSChaosShippingTestRunner() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return not bM_IsDone && M_World.IsValid(); }
	virtual bool IsTickableWhenPaused() const override { return true; }

	bool GetIsForWorld(const UWorld* World) const { return M_World.Get() == World; }

private:
	// --- Flow ---
	void TickWaitForGame();
	void EnterPhase(EChaosPhase NewPhase);
	void AdvanceToNextPhase();
	bool GetIsPhaseEnabled(EChaosPhase Phase) const;
	double GetSeconds() const;
	double GetPhaseSeconds() const { return GetSeconds() - M_PhaseStartSeconds; }
	void KeepGameRunning() const;
	void Finish();

	// --- Phases ---
	void TickSpam();
	void TickKill();
	void TickCargo();
	void RequestTransportSpawnIfNone();
	void TickTrench();
	void TickBxp();
	void SelectBxpOwnerWithMostExpansions();
	void TickEnemyAI();
	void TickDoomsday();
	void TickFinalQuiet();

	// --- Commands ---
	void DispatchRandomCommand(AActor& Unit, bool bIsPlayerUnit);
	ECommandQueueError ExecuteAbility(ICommands& Commands, const FUnitAbilityEntry& Entry, AActor& Unit,
	                                  bool bIsPlayerUnit, bool& bOutDispatched);
	AActor* PickHostileTarget(AActor& Unit, bool bIsPlayerUnit);
	FVector PickHostileLocation(const AActor& Unit, bool bIsPlayerUnit);

	// --- Units ---
	TArray<AActor*> GatherUnits(uint8 Player, bool bIncludeNomadic) const;
	TArray<AActor*> GatherSquadControllers(uint8 Player) const;
	AActor* GetRandomUnit(uint8 Player, bool bIncludeNomadic);
	bool GetMayKill(const AActor& Unit) const;
	void KillActor(AActor* Actor);
	void ScheduleKill(AActor* Actor, float DelaySeconds);
	void TickPendingKills();
	ANomadicVehicle* FindPlayerHQ() const;
	ACPPController* GetController() const;
	UGameUnitManager* GetGameUnitManager() const;

	// --- Trench helpers ---
	bool TrenchStartPlacement(UTrainerComponent& Trainer);
	void TrenchSetCursor(const FVector& Location) const;
	bool TrenchClick(const FVector& Location);
	FVector GetGroundOrFallback(const FVector2D& Point, float FallbackZ) const;
	int32 CountFieldTrenches() const;
	void TrenchAbusePieces(ARTSFieldTrench& Trench);

	// --- Checks ---
	void Check(bool bPassed, const FString& Name, const FString& Details = FString());
	void SampleUnitInvariants();
	void SampleSoldierMotion(float DeltaTime);
	void CountRunawayWalkSpeed(const ASquadUnit& Soldier);
	void CheckSpeedEffectsUndoCleanly();
	ASquadController* FindSquadForSpeedEffectCheck() const;
	FBox GetMapBoundsForSoldiers();
	FString DescribeSoldierMotion(const ASquadUnit& Soldier) const;
	void CheckStaleUnitManagerEntries(const FString& When);
	void CheckOrphanedBxps(const FString& When);
	void CheckNoTrenchPreviewLeft(const FString& When);
	void CheckResourcesNotNegative(const FString& When);
	void RunPhaseEndChecks(const FString& When);
	void LogTopErrors();

	TWeakObjectPtr<UWorld> M_World;
	TSharedPtr<FChaosLogCounter> M_LogCounter;
	FRandomStream M_Random;
	EChaosPhase M_Phase = EChaosPhase::WaitForGame;
	TSet<FString> M_EnabledPhases;
	double M_PhaseStartSeconds = 0.0;
	double M_NextActionSeconds = 0.0;
	double M_NextInvariantSampleSeconds = 0.0;
	int32 M_PhaseStep = 0;
	float M_StartDelaySeconds = DefaultStartDelaySeconds;
	float M_SpamSeconds = DefaultSpamSeconds;
	float M_KillSeconds = DefaultKillSeconds;
	int32 M_DispatchesPerTick = DefaultDispatchesPerTick;
	int32 M_MinAlivePlayerUnits = DefaultMinAlivePlayerUnits;
	bool bM_ExitOnComplete = false;
	bool bM_SmokeTestOwnsExit = false;
	bool bM_IsDone = false;

	// Counters for the result line.
	int32 M_Dispatches = 0;
	int32 M_DispatchErrors = 0;
	int32 M_Kills = 0;
	int32 M_ChecksPassed = 0;
	int32 M_ChecksFailed = 0;
	int32 M_NaNUnits = 0;
	int32 M_FellUnits = 0;
	// Living soldiers found far outside the map: thrown or teleported there, they never fall under the world.
	int32 M_FlungSoldiers = 0;
	int32 M_LoggedSoldierJumps = 0;
	// Soldiers whose walk speed ran away: speed effects that stacked or were never taken out again.
	int32 M_RunawaySpeedSoldiers = 0;
	bool bM_HasCheckedSpeedEffects = false;
	TMap<TWeakObjectPtr<const ASquadUnit>, FVector> M_LastSoldierLocations;
	FBox M_MapBoundsForSoldiers = FBox(ForceInit);
	int32 M_ErrorsAtStart = 0;
	TArray<FString> M_FailedCheckNames;
	// Phases that found nothing to test on this map; listed in the result so a PASS cannot hide them.
	TArray<FString> M_SkippedPhases;
	TSet<FString> M_PositionOffenders;

	TArray<FPendingKill> M_PendingKills;
	TArray<FCargoPair> M_CargoPairs;
	// Filled by the async spawner's callback when the Cargo phase spawns a transport.
	struct FTransportSpawnSlot
	{
		TWeakObjectPtr<AActor> Actor;
		bool bHasReturned = false;
	};
	TSharedPtr<FTransportSpawnSlot> M_TransportSpawnSlot;

	// Trench phase state.
	TWeakObjectPtr<ANomadicVehicle> M_HQ;
	TWeakObjectPtr<ARTSFieldTrench> M_TestTrench;
	TArray<FVector> M_TrenchPath;
	int32 M_TrenchPathIndex = 0;
	int32 M_TrenchCountBefore = 0;

	// Bxp phase state: the actor owning the most live expansions and those expansions.
	TWeakObjectPtr<AActor> M_BxpOwner;
	TArray<TWeakObjectPtr<ABuildingExpansion>> M_BxpOwnerExpansions;
	int32 M_BxpSpamFrame = 0;

	// Enemy AI phase state.
	TWeakObjectPtr<AEnemyController> M_EnemyController;
	TArray<TWeakObjectPtr<AActor>> M_EnemyOrderUnits;
};

// Registration

	TArray<TUniquePtr<FRTSChaosShippingTestRunner>> GActiveRunners;

	void HandlePostWorldInitialization(UWorld* World, const UWorld::InitializationValues)
	{
		if (not IsValid(World) || not World->IsGameWorld() || not GetWasRequestedOnCommandLine())
		{
			return;
		}
		for (const TUniquePtr<FRTSChaosShippingTestRunner>& Runner : GActiveRunners)
		{
			if (Runner.IsValid() && Runner->GetIsForWorld(World))
			{
				return;
			}
		}
		GActiveRunners.Add(MakeUnique<FRTSChaosShippingTestRunner>(*World));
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

	struct FChaosRegistration
	{
		FDelegateHandle PostWorldInitializationHandle;
		FDelegateHandle WorldCleanupHandle;

		FChaosRegistration()
		{
			PostWorldInitializationHandle = FWorldDelegates::OnPostWorldInitialization.AddStatic(&HandlePostWorldInitialization);
			WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddStatic(&HandleWorldCleanup);
		}

		~FChaosRegistration()
		{
			FWorldDelegates::OnPostWorldInitialization.Remove(PostWorldInitializationHandle);
			FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		}
	};

	FChaosRegistration GRegistration;
// (registration end)

// ------------------------------------------------------------------------------------------------------------------
// Flow
// ------------------------------------------------------------------------------------------------------------------

FRTSChaosShippingTestRunner::FRTSChaosShippingTestRunner(UWorld& InWorld)
	: M_World(&InWorld)
{
	int32 Seed = DefaultSeed;
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosSeed="), Seed);
	M_Random.Initialize(Seed);
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosStartDelay="), M_StartDelaySeconds);
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosSpamSeconds="), M_SpamSeconds);
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosKillSeconds="), M_KillSeconds);
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosDispatchesPerTick="), M_DispatchesPerTick);
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosMinPlayerUnits="), M_MinAlivePlayerUnits);
	FString Phases = TEXT("Spam,Kill,Cargo,Trench,Bxp,EnemyAI,Doomsday");
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosPhases="), Phases);
	TArray<FString> PhaseNames;
	Phases.ParseIntoArray(PhaseNames, TEXT(","), true);
	for (const FString& PhaseName : PhaseNames)
	{
		M_EnabledPhases.Add(PhaseName.TrimStartAndEnd());
	}
	bM_ExitOnComplete = FParse::Param(FCommandLine::Get(), TEXT("RTSTestExitOnComplete"));
	bM_SmokeTestOwnsExit = FParse::Param(FCommandLine::Get(), TEXT("RTSMapSmokeTest"));
	M_LogCounter = MakeShared<FChaosLogCounter>();
	GLog->AddOutputDevice(M_LogCounter.Get());
	UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS BEGIN map=%s seed=%d phases=%s start_delay=%.0f spam=%.0f kill=%.0f"),
	       *InWorld.GetMapName(), Seed, *Phases, M_StartDelaySeconds, M_SpamSeconds, M_KillSeconds);
}

FRTSChaosShippingTestRunner::~FRTSChaosShippingTestRunner()
{
	if (M_LogCounter.IsValid() && GLog != nullptr)
	{
		GLog->RemoveOutputDevice(M_LogCounter.Get());
	}
	if (not bM_IsDone)
	{
		UE_LOG(LogRTSChaos, Warning, TEXT("RTS_CHAOS world ended before the chaos finished (phase %d)."),
		       static_cast<int32>(M_Phase));
	}
}

TStatId FRTSChaosShippingTestRunner::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(FRTSChaosShippingTestRunner, STATGROUP_Tickables);
}

double FRTSChaosShippingTestRunner::GetSeconds() const
{
	const UWorld* World = M_World.Get();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

UGameUnitManager* FRTSChaosShippingTestRunner::GetGameUnitManager() const
{
	return FRTS_Statics::GetGameUnitManager(M_World.Get());
}

ACPPController* FRTSChaosShippingTestRunner::GetController() const
{
	UWorld* World = M_World.Get();
	return IsValid(World) ? Cast<ACPPController>(UGameplayStatics::GetPlayerController(World, 0)) : nullptr;
}

void FRTSChaosShippingTestRunner::KeepGameRunning() const
{
	if (bM_SmokeTestOwnsExit)
	{
		// The smoke test starts the game and lifts pauses itself (and reports a locked pause as its own failure).
		return;
	}
	ACPPController* Controller = GetController();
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
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void FRTSChaosShippingTestRunner::Tick(const float DeltaTime)
{
	if (bM_IsDone || not M_World.IsValid())
	{
		return;
	}
	KeepGameRunning();
	if (M_Phase == EChaosPhase::WaitForGame)
	{
		TickWaitForGame();
		return;
	}
	TickPendingKills();
	SampleSoldierMotion(DeltaTime);
	if (GetSeconds() >= M_NextInvariantSampleSeconds)
	{
		M_NextInvariantSampleSeconds = GetSeconds() + InvariantSampleSeconds;
		SampleUnitInvariants();
	}
	switch (M_Phase)
	{
	case EChaosPhase::Spam: TickSpam(); return;
	case EChaosPhase::Kill: TickKill(); return;
	case EChaosPhase::Cargo: TickCargo(); return;
	case EChaosPhase::Trench: TickTrench(); return;
	case EChaosPhase::Bxp: TickBxp(); return;
	case EChaosPhase::EnemyAI: TickEnemyAI(); return;
	case EChaosPhase::Doomsday: TickDoomsday(); return;
	case EChaosPhase::FinalQuiet: TickFinalQuiet(); return;
	default: return;
	}
}

void FRTSChaosShippingTestRunner::TickWaitForGame()
{
	const UWorld* World = M_World.Get();
	if (not IsValid(GetController()) || not IsValid(GetGameUnitManager()) || World->GetTimeSeconds() < M_StartDelaySeconds)
	{
		return;
	}
	if (GatherUnits(PlayerIndex, true).Num() == 0)
	{
		return;
	}
	M_ErrorsAtStart = M_LogCounter->GetTotal();
	UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS game ready after %.1fs player_units=%d enemy_units=%d errors_before=%d"),
	       World->GetTimeSeconds(), GatherUnits(PlayerIndex, true).Num(), GatherUnits(EnemyIndex, true).Num(),
	       M_ErrorsAtStart);
	EnterPhase(EChaosPhase::Spam);
	if (not GetIsPhaseEnabled(EChaosPhase::Spam))
	{
		AdvanceToNextPhase();
	}
}

bool FRTSChaosShippingTestRunner::GetIsPhaseEnabled(const EChaosPhase Phase) const
{
	switch (Phase)
	{
	case EChaosPhase::Spam: return M_EnabledPhases.Contains(TEXT("Spam"));
	case EChaosPhase::Kill: return M_EnabledPhases.Contains(TEXT("Kill"));
	case EChaosPhase::Cargo: return M_EnabledPhases.Contains(TEXT("Cargo"));
	case EChaosPhase::Trench: return M_EnabledPhases.Contains(TEXT("Trench"));
	case EChaosPhase::Bxp: return M_EnabledPhases.Contains(TEXT("Bxp"));
	case EChaosPhase::EnemyAI: return M_EnabledPhases.Contains(TEXT("EnemyAI"));
	case EChaosPhase::Doomsday:
		// Killing the HQ ends a mission; only on maps that exist for tests.
		return M_EnabledPhases.Contains(TEXT("Doomsday")) && M_World.IsValid() && GetIsUnitTestMap(*M_World.Get());
	default: return true;
	}
}

void FRTSChaosShippingTestRunner::EnterPhase(const EChaosPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetSeconds();
	M_NextActionSeconds = 0.0;
	M_PhaseStep = 0;
	UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS PHASE %d at %.1fs player_units=%d enemy_units=%d errors=%d"),
	       static_cast<int32>(NewPhase), GetSeconds(), GatherUnits(PlayerIndex, true).Num(),
	       GatherUnits(EnemyIndex, true).Num(), M_LogCounter->GetTotal() - M_ErrorsAtStart);
}

void FRTSChaosShippingTestRunner::AdvanceToNextPhase()
{
	EChaosPhase Next = M_Phase;
	do
	{
		Next = static_cast<EChaosPhase>(static_cast<uint8>(Next) + 1);
	}
	while (Next < EChaosPhase::FinalQuiet && not GetIsPhaseEnabled(Next));
	EnterPhase(Next);
}

void FRTSChaosShippingTestRunner::Finish()
{
	if (bM_IsDone)
	{
		return;
	}
	bM_IsDone = true;
	M_Phase = EChaosPhase::Complete;
	LogTopErrors();
	const int32 ErrorsDuringChaos = M_LogCounter->GetTotal() - M_ErrorsAtStart;
	const bool bPassed = M_ChecksFailed == 0;
	UE_LOG(LogRTSChaos, Display,
	       TEXT("RTS_CHAOS RESULT %s checks_passed=%d checks_failed=%d dispatches=%d dispatch_errors=%d kills=%d nan_units=%d fell_units=%d flung_soldiers=%d runaway_speed_soldiers=%d errors=%d failed=[%s] skipped=[%s]"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_ChecksPassed, M_ChecksFailed, M_Dispatches, M_DispatchErrors,
	       M_Kills, M_NaNUnits, M_FellUnits, M_FlungSoldiers, M_RunawaySpeedSoldiers, ErrorsDuringChaos,
	       *FString::Join(M_FailedCheckNames, TEXT(",")),
	       *FString::Join(M_SkippedPhases, TEXT(",")));
	if (bM_ExitOnComplete && not bM_SmokeTestOwnsExit)
	{
		FPlatformMisc::RequestExit(false);
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Units
// ------------------------------------------------------------------------------------------------------------------

TArray<AActor*> FRTSChaosShippingTestRunner::GatherSquadControllers(const uint8 Player) const
{
	TArray<AActor*> Squads;
	const UGameUnitManager* Manager = GetGameUnitManager();
	if (not IsValid(Manager))
	{
		return Squads;
	}
	for (ASquadUnit* Soldier : Manager->GetSquadUnitsOfPlayer(Player))
	{
		if (not GetIsAlive(Soldier))
		{
			continue;
		}
		ASquadController* Squad = Soldier->GetSquadControllerChecked();
		if (GetIsAlive(Squad))
		{
			Squads.AddUnique(Squad);
		}
	}
	return Squads;
}

TArray<AActor*> FRTSChaosShippingTestRunner::GatherUnits(const uint8 Player, const bool bIncludeNomadic) const
{
	TArray<AActor*> Units;
	UGameUnitManager* Manager = GetGameUnitManager();
	if (not IsValid(Manager))
	{
		return Units;
	}
	for (ATankMaster* Tank : Manager->GetPlayerTanks(Player))
	{
		if (GetIsAlive(Tank) && (bIncludeNomadic || not Tank->IsA<ANomadicVehicle>()))
		{
			Units.Add(Tank);
		}
	}
	for (AAircraftMaster* Aircraft : Manager->ShippingTest_GetAircraftOfPlayer(Player))
	{
		if (GetIsAlive(Aircraft))
		{
			Units.Add(Aircraft);
		}
	}
	Units.Append(GatherSquadControllers(Player));
	return Units;
}

AActor* FRTSChaosShippingTestRunner::GetRandomUnit(const uint8 Player, const bool bIncludeNomadic)
{
	const TArray<AActor*> Units = GatherUnits(Player, bIncludeNomadic);
	return Units.Num() > 0 ? Units[M_Random.RandRange(0, Units.Num() - 1)] : nullptr;
}

bool FRTSChaosShippingTestRunner::GetMayKill(const AActor& Unit) const
{
	if (Unit.IsA<ANomadicVehicle>())
	{
		// Nomadic vehicles carry the HQ and the economy; their deaths are tested in the Bxp and Doomsday phases.
		return false;
	}
	const URTSComponent* RTSComponent = Unit.FindComponentByClass<URTSComponent>();
	const uint8 Owner = IsValid(RTSComponent) ? static_cast<uint8>(RTSComponent->GetOwningPlayer()) : PlayerIndex;
	const int32 MinimumAlive = Owner == PlayerIndex ? M_MinAlivePlayerUnits : MinAliveEnemyUnits;
	int32 PendingForOwner = 0;
	for (const FPendingKill& Pending : M_PendingKills)
	{
		const AActor* PendingActor = Pending.Actor.Get();
		const URTSComponent* PendingRTS = IsValid(PendingActor) ? PendingActor->FindComponentByClass<URTSComponent>() : nullptr;
		if (IsValid(PendingRTS) && PendingRTS->GetOwningPlayer() == Owner)
		{
			PendingForOwner++;
		}
	}
	return GatherUnits(Owner, false).Num() - PendingForOwner > MinimumAlive;
}

void FRTSChaosShippingTestRunner::KillActor(AActor* Actor)
{
	if (not GetIsAlive(Actor))
	{
		return;
	}
	M_Kills++;
	if (ASquadController* Squad = Cast<ASquadController>(Actor))
	{
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			if (GetIsAlive(Soldier))
			{
				UGameplayStatics::ApplyDamage(Soldier, KillDamage, nullptr, nullptr, UDamageType::StaticClass());
			}
		}
		return;
	}
	UGameplayStatics::ApplyDamage(Actor, KillDamage, nullptr, nullptr, UDamageType::StaticClass());
}

void FRTSChaosShippingTestRunner::ScheduleKill(AActor* Actor, const float DelaySeconds)
{
	if (not GetIsAlive(Actor))
	{
		return;
	}
	FPendingKill Pending;
	Pending.Actor = Actor;
	Pending.KillAtSeconds = GetSeconds() + DelaySeconds;
	M_PendingKills.Add(Pending);
}

void FRTSChaosShippingTestRunner::TickPendingKills()
{
	const double Now = GetSeconds();
	// Collected first: a death can start other deaths (cargo, expansions) that touch the unit lists.
	TArray<TWeakObjectPtr<AActor>> Due;
	for (int32 Index = M_PendingKills.Num() - 1; Index >= 0; --Index)
	{
		if (M_PendingKills[Index].KillAtSeconds <= Now)
		{
			Due.Add(M_PendingKills[Index].Actor);
			M_PendingKills.RemoveAtSwap(Index);
		}
	}
	for (const TWeakObjectPtr<AActor>& Actor : Due)
	{
		KillActor(Actor.Get());
	}
}

ANomadicVehicle* FRTSChaosShippingTestRunner::FindPlayerHQ() const
{
	ANomadicVehicle* AnyTrainer = nullptr;
	for (TActorIterator<ANomadicVehicle> It(M_World.Get()); It; ++It)
	{
		ANomadicVehicle* Nomadic = *It;
		const URTSComponent* RTSComponent = GetIsAlive(Nomadic) ? Nomadic->GetRTSComponent() : nullptr;
		if (not IsValid(RTSComponent) || RTSComponent->GetOwningPlayer() != PlayerIndex)
		{
			continue;
		}
		if (RTSComponent->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq)
		{
			return Nomadic;
		}
		const UTrainerComponent* Trainer = Nomadic->GetTrainerComponent();
		if (AnyTrainer == nullptr && IsValid(Trainer) && Trainer->GetIsAbleToTrain())
		{
			AnyTrainer = Nomadic;
		}
	}
	return AnyTrainer;
}

// ------------------------------------------------------------------------------------------------------------------
// Commands
// ------------------------------------------------------------------------------------------------------------------

AActor* FRTSChaosShippingTestRunner::PickHostileTarget(AActor& Unit, const bool bIsPlayerUnit)
{
	const int32 Roll = M_Random.RandRange(0, 9);
	if (Roll == 0)
	{
		return nullptr;
	}
	if (Roll == 1)
	{
		return &Unit;
	}
	if (Roll == 2)
	{
		return GetRandomUnit(bIsPlayerUnit ? PlayerIndex : EnemyIndex, true);
	}
	if (Roll == 3)
	{
		// Something that is not a unit at all: an expansion or a trench when there is one.
		for (TActorIterator<ABuildingExpansion> It(M_World.Get()); It; ++It)
		{
			if (GetIsAlive(*It) && M_Random.FRand() < 0.5f)
			{
				return *It;
			}
		}
		for (TActorIterator<ARTSFieldTrench> It(M_World.Get()); It; ++It)
		{
			if (GetIsAlive(*It))
			{
				return *It;
			}
		}
	}
	return GetRandomUnit(bIsPlayerUnit ? EnemyIndex : PlayerIndex, true);
}

FVector FRTSChaosShippingTestRunner::PickHostileLocation(const AActor& Unit, const bool bIsPlayerUnit)
{
	const FVector Origin = Unit.GetActorLocation();
	const int32 Roll = M_Random.RandRange(0, 9);
	if (Roll == 0)
	{
		return Origin;
	}
	if (Roll == 1)
	{
		return Origin + FVector(OffMapOffsetCm, -OffMapOffsetCm, 0.f);
	}
	if (Roll == 2)
	{
		return Origin - FVector(0.f, 0.f, BelowGroundOffsetCm);
	}
	if (Roll <= 4)
	{
		if (const AActor* Far = GetRandomUnit(bIsPlayerUnit ? EnemyIndex : PlayerIndex, true))
		{
			return Far->GetActorLocation();
		}
	}
	const float Angle = M_Random.FRandRange(0.f, 2.f * PI);
	return Origin + FVector(FMath::Cos(Angle) * NearRingCm, FMath::Sin(Angle) * NearRingCm, 0.f);
}

void FRTSChaosShippingTestRunner::DispatchRandomCommand(AActor& Unit, const bool bIsPlayerUnit)
{
	ICommands* Commands = Cast<ICommands>(&Unit);
	if (Commands == nullptr)
	{
		return;
	}
	const TArray<FUnitAbilityEntry> Entries = Commands->GetUnitAbilityEntries();
	if (Entries.Num() == 0)
	{
		return;
	}
	const FUnitAbilityEntry Entry = Entries[M_Random.RandRange(0, Entries.Num() - 1)];
	bool bDispatched = false;
	const ECommandQueueError Error = ExecuteAbility(*Commands, Entry, Unit, bIsPlayerUnit, bDispatched);
	if (bDispatched)
	{
		M_Dispatches++;
		M_DispatchErrors += Error == ECommandQueueError::NoError ? 0 : 1;
	}
}

ECommandQueueError FRTSChaosShippingTestRunner::ExecuteAbility(
	ICommands& Commands,
	const FUnitAbilityEntry& Entry,
	AActor& Unit,
	const bool bIsPlayerUnit,
	bool& bOutDispatched)
{
	bOutDispatched = true;
	const bool bReplace = M_Random.FRand() < 0.5f;
	AActor* const Target = PickHostileTarget(Unit, bIsPlayerUnit);
	const FVector Location = PickHostileLocation(Unit, bIsPlayerUnit);
	const FRotator Rotation(0.f, M_Random.FRandRange(-180.f, 180.f), 0.f);
	switch (Entry.AbilityId)
	{
	case EAbilityID::IdAttack: return Commands.AttackActor(Target, bReplace);
	case EAbilityID::IdAttackGround: return Commands.AttackGround(Location, bReplace);
	case EAbilityID::IdMove: return Commands.MoveToLocation(Location, bReplace, Rotation);
	case EAbilityID::IdPatrol: return Commands.PatrolToLocation(Location, bReplace);
	case EAbilityID::IdStop: return Commands.StopCommand();
	case EAbilityID::IdSwitchWeapon: return Commands.SwitchWeapons(bReplace);
	case EAbilityID::IdReverseMove: return Commands.ReverseUnitToLocation(Location, bReplace);
	case EAbilityID::IdRotateTowards: return Commands.RotateTowards(Rotation, bReplace);
	case EAbilityID::IdCreateBuilding: return Commands.CreateBuildingAtLocation(Location, Rotation, bReplace);
	case EAbilityID::IdConvertToVehicle: return Commands.ConvertToVehicle(bReplace);
	case EAbilityID::IdHarvestResource: return Commands.HarvestResource(Target, bReplace);
	case EAbilityID::IdReturnCargo: return Commands.ReturnCargo(bReplace);
	case EAbilityID::IdPickupItem: return Commands.PickupItem(nullptr, bReplace);
	case EAbilityID::IdScavenge: return Commands.ScavengeObject(Target, bReplace);
	case EAbilityID::IdDigIn: return Commands.DigIn(bReplace);
	case EAbilityID::IdBreakCover: return Commands.BreakCover(bReplace);
	case EAbilityID::IdFireRockets: return Commands.FireRockets(bReplace);
	case EAbilityID::IdCancelRocketFire: return Commands.CancelFireRockets(bReplace);
	case EAbilityID::IdThrowGrenade:
		return Commands.ThrowGrenade(Location, bReplace, static_cast<EGrenadeAbilityType>(Entry.CustomType));
	case EAbilityID::IdCancelThrowGrenade:
		return Commands.CancelThrowingGrenade(bReplace, static_cast<EGrenadeAbilityType>(Entry.CustomType));
	case EAbilityID::IdRepair: return Commands.RepairActor(Target, bReplace);
	case EAbilityID::IdReturnToBase: return Commands.ReturnToBase(bReplace);
	case EAbilityID::IdRetreat: return Commands.RetreatToLocation(Location, bReplace);
	case EAbilityID::IdEnterCargo: return Commands.EnterCargo(Target, bReplace);
	case EAbilityID::IdExitCargo: return Commands.ExitCargo(bReplace);
	case EAbilityID::IdEnableResourceConversion:
		Commands.NoQueue_SetResourceConversionTypeEnabled(true, Entry.CustomType);
		return ECommandQueueError::NoError;
	case EAbilityID::IdDisableResourceConversion:
		Commands.NoQueue_SetResourceConversionTypeEnabled(false, Entry.CustomType);
		return ECommandQueueError::NoError;
	case EAbilityID::IdCapture: return Commands.CaptureActor(Target, bReplace);
	case EAbilityID::IdReinforceSquad: return Commands.Reinforce(bReplace);
	case EAbilityID::IdApplyBehaviour:
		return Commands.ActivateBehaviourAbility(static_cast<EBehaviourAbilityType>(Entry.CustomType), bReplace);
	case EAbilityID::IdActivateMode:
		return Commands.ActivateModeAbility(static_cast<EModeAbilityType>(Entry.CustomType), bReplace);
	case EAbilityID::IdDisableMode:
		return Commands.DisableModeAbility(static_cast<EModeAbilityType>(Entry.CustomType), bReplace);
	case EAbilityID::IdFieldConstruction:
		return Commands.FieldConstruction(static_cast<EFieldConstructionType>(Entry.CustomType), bReplace, Location,
		                                  Rotation, nullptr);
	case EAbilityID::IdAttachedWeapon:
		return Commands.FireAttachedWeaponAbility(Location, bReplace,
		                                          static_cast<EAttachWeaponAbilitySubType>(Entry.CustomType));
	case EAbilityID::IdAimAbility:
		return Commands.AimAbility(Location, bReplace, static_cast<EAimAbilityType>(Entry.CustomType));
	case EAbilityID::IdCancelAimAbility:
		return Commands.CancelAimAbility(bReplace, static_cast<EAimAbilityType>(Entry.CustomType));
	case EAbilityID::IdSwapTurret:
		return Commands.SwapTurret(bReplace, static_cast<ETurretSwapAbility>(Entry.CustomType));
	case EAbilityID::IdManAbandonedTeamWeapon: return Commands.ManAbandonedTeamWeapon(Target, bReplace);
	case EAbilityID::IdTowActor:
		return Commands.TowActor(Target, static_cast<ETowedActorTarget>(Entry.CustomType), bReplace);
	case EAbilityID::IdDetachTow: return Commands.DetachTow(bReplace);
	case EAbilityID::IdRegisterUnitAsBlackboardIdle: return Commands.RegisterAsBlackboardIdle(bReplace);
	default:
		// Research spends the player's resources and tech for good; idle and helper entries are no commands.
		bOutDispatched = false;
		return ECommandQueueError::AbilityNotAllowed;
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Phases
// ------------------------------------------------------------------------------------------------------------------

void FRTSChaosShippingTestRunner::TickSpam()
{
	if (GetPhaseSeconds() >= M_SpamSeconds)
	{
		RunPhaseEndChecks(TEXT("spam"));
		AdvanceToNextPhase();
		return;
	}
	for (int32 Dispatch = 0; Dispatch < M_DispatchesPerTick; ++Dispatch)
	{
		const bool bPlayer = M_Random.FRand() < 0.6f;
		AActor* Unit = GetRandomUnit(bPlayer ? PlayerIndex : EnemyIndex, true);
		if (IsValid(Unit))
		{
			DispatchRandomCommand(*Unit, bPlayer);
		}
	}
}

void FRTSChaosShippingTestRunner::TickKill()
{
	if (GetPhaseSeconds() >= M_KillSeconds)
	{
		RunPhaseEndChecks(TEXT("kill"));
		AdvanceToNextPhase();
		return;
	}
	if (GetSeconds() < M_NextActionSeconds)
	{
		return;
	}
	M_NextActionSeconds = GetSeconds() + KillCycleSeconds;
	M_PhaseStep++;
	const bool bPlayer = (M_PhaseStep % 2) == 0;
	AActor* Unit = GetRandomUnit(bPlayer ? PlayerIndex : EnemyIndex, false);
	if (not IsValid(Unit))
	{
		return;
	}
	// A long shift-queue, then death within a few frames: the queue, timers and targets must all let go.
	for (int32 Command = 0; Command < QueuedCommandsBeforeKill && GetIsAlive(Unit); ++Command)
	{
		DispatchRandomCommand(*Unit, bPlayer);
	}
	if (GetMayKill(*Unit))
	{
		ScheduleKill(Unit, M_Random.FRandRange(0.f, MaxKillDelaySeconds));
	}
	// Every third cycle: an attack order whose target dies on the next frame.
	if (M_PhaseStep % 3 != 0)
	{
		return;
	}
	AActor* Attacker = GetRandomUnit(bPlayer ? EnemyIndex : PlayerIndex, false);
	ICommands* AttackerCommands = Cast<ICommands>(Attacker);
	if (AttackerCommands != nullptr && GetMayKill(*Unit))
	{
		(void)AttackerCommands->AttackActor(Unit, true);
		ScheduleKill(Unit, 0.f);
	}
}

void FRTSChaosShippingTestRunner::TickCargo()
{
	switch (M_PhaseStep)
	{
	case 0:
		{
			// No player transport on the map (Intro, Berlin): one is spawned beside the squads so the boarding and
			// the death under the passengers still run.
			RequestTransportSpawnIfNone();
			M_NextActionSeconds = GetSeconds() + TransportSpawnTimeoutSeconds;
			M_PhaseStep = 1;
			return;
		}
	case 1:
		{
			if (M_TransportSpawnSlot.IsValid() && not M_TransportSpawnSlot->bHasReturned && GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			M_PhaseStep = 2;
			return;
		}
	case 2:
		{
			M_CargoPairs.Empty();
			for (const uint8 Player : {PlayerIndex, EnemyIndex})
			{
				// Vehicles with cargo and garrisonable buildings (bunkers, expansions) of this player: both die with
				// soldiers inside or on their way in.
				TArray<AActor*> Transports;
				for (TActorIterator<AActor> It(M_World.Get()); It; ++It)
				{
					AActor* Candidate = *It;
					const URTSComponent* CandidateRTS = GetIsAlive(Candidate) ? Candidate->FindComponentByClass<URTSComponent>() : nullptr;
					if (not IsValid(CandidateRTS) || CandidateRTS->GetOwningPlayer() != Player || Candidate->IsA<ANomadicVehicle>()
						|| not IsValid(Candidate->FindComponentByClass<UCargo>()))
					{
						continue;
					}
					Transports.Add(Candidate);
				}
				const TArray<AActor*> Squads = GatherSquadControllers(Player);
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS cargo player=%d transports=%d squads=%d"), Player,
				       Transports.Num(), Squads.Num());
				for (int32 Index = 0; Index < FMath::Min3(Transports.Num(), Squads.Num(), MaxCargoPairs); ++Index)
				{
					ICommands* SquadCommands = Cast<ICommands>(Squads[Index]);
					if (SquadCommands == nullptr)
					{
						continue;
					}
					(void)SquadCommands->EnterCargo(Transports[Index], true);
					M_CargoPairs.Add({Squads[Index], Transports[Index]});
				}
			}
			UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS cargo pairs=%d"), M_CargoPairs.Num());
			if (M_CargoPairs.Num() == 0)
			{
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS SKIP cargo: no transport with a squad on this map"));
				M_SkippedPhases.Add(TEXT("cargo"));
				AdvanceToNextPhase();
				return;
			}
			M_NextActionSeconds = GetSeconds() + CargoBoardSeconds;
			M_PhaseStep++;
			return;
		}
	case 3:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			// Some squads ride by now, some are still walking up: the transport dies under both.
			for (const FCargoPair& Pair : M_CargoPairs)
			{
				KillActor(Pair.Transport.Get());
			}
			M_NextActionSeconds = GetSeconds() + CargoAfterKillSeconds;
			M_PhaseStep++;
			return;
		}
	default:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			int32 AttachedToDead = 0;
			for (const FCargoPair& Pair : M_CargoPairs)
			{
				ASquadController* Squad = Cast<ASquadController>(Pair.Squad.Get());
				if (not GetIsAlive(Squad))
				{
					continue;
				}
				for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
				{
					const AActor* Parent = GetIsAlive(Soldier) ? Soldier->GetAttachParentActor() : nullptr;
					if (Parent != nullptr && not GetIsAlive(Parent))
					{
						AttachedToDead++;
					}
				}
			}
			Check(AttachedToDead == 0, TEXT("cargo_no_soldier_attached_to_dead_transport"),
			      FString::Printf(TEXT("attached=%d"), AttachedToDead));
			RunPhaseEndChecks(TEXT("cargo"));
			AdvanceToNextPhase();
			return;
		}
	}
}

void FRTSChaosShippingTestRunner::RequestTransportSpawnIfNone()
{
	M_TransportSpawnSlot.Reset();
	const TArray<AActor*> Squads = GatherSquadControllers(PlayerIndex);
	if (Squads.IsEmpty())
	{
		return;
	}
	for (TActorIterator<AActor> It(M_World.Get()); It; ++It)
	{
		const URTSComponent* CandidateRTS = GetIsAlive(*It) ? It->FindComponentByClass<URTSComponent>() : nullptr;
		if (IsValid(CandidateRTS) && CandidateRTS->GetOwningPlayer() == PlayerIndex && not It->IsA<ANomadicVehicle>()
			&& IsValid(It->FindComponentByClass<UCargo>()))
		{
			return;
		}
	}
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(M_World.Get());
	if (not IsValid(Spawner))
	{
		return;
	}
	FString ClassPath = DefaultTransportClassPath;
	(void)FParse::Value(FCommandLine::Get(), TEXT("RTSChaosTransportClass="), ClassPath);
	const FVector Location = Squads[0]->GetActorLocation() + FVector(TransportSpawnOffsetCm, 0.f, 0.f);
	M_TransportSpawnSlot = MakeShared<FTransportSpawnSlot>();
	TWeakPtr<FTransportSpawnSlot> WeakSlot = M_TransportSpawnSlot;
	const bool bRequested = Spawner->AsyncSpawnClassAtLocation(
		TSoftClassPtr<AActor>(FSoftObjectPath(ClassPath)), FTrainingOption(), Location, M_World.Get(), 0,
		[WeakSlot](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			const TSharedPtr<FTransportSpawnSlot> Slot = WeakSlot.Pin();
			if (Slot.IsValid())
			{
				Slot->Actor = SpawnedActor;
				Slot->bHasReturned = true;
			}
		}, FRotator::ZeroRotator, PlayerIndex);
	UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS cargo spawning transport %s requested=%d"), *ClassPath, bRequested ? 1 : 0);
	if (not bRequested)
	{
		M_TransportSpawnSlot.Reset();
	}
}

// --- Trench ---------------------------------------------------------------------------------------------------------

FVector FRTSChaosShippingTestRunner::GetGroundOrFallback(const FVector2D& Point, const float FallbackZ) const
{
	UWorld* World = M_World.Get();
	constexpr float TraceHalfHeight = 100000.f;
	FHitResult Hit;
	const FVector Start(Point, FallbackZ + TraceHalfHeight);
	const FVector End(Point, FallbackZ - TraceHalfHeight);
	if (IsValid(World) && World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility))
	{
		return Hit.Location;
	}
	return FVector(Point, FallbackZ);
}

int32 FRTSChaosShippingTestRunner::CountFieldTrenches() const
{
	int32 Count = 0;
	for (TActorIterator<ARTSFieldTrench> It(M_World.Get()); It; ++It)
	{
		Count += GetIsAlive(*It) ? 1 : 0;
	}
	return Count;
}

bool FRTSChaosShippingTestRunner::TrenchStartPlacement(UTrainerComponent& Trainer)
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return false;
	}
	const TMap<ERTSResourceType, int32> CostPerMetre = {{ERTSResourceType::Resource_Radixite, 1}};
	Controller->StartFieldTrenchPlacement(&Trainer, CostPerMetre);
	const UFieldTrenchPlacementComponent* Placement = Controller->MapTest_GetFieldTrenchPlacement();
	return IsValid(Placement) && Placement->GetIsPlacing();
}

void FRTSChaosShippingTestRunner::TrenchSetCursor(const FVector& Location) const
{
	const ACPPController* Controller = GetController();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (IsValid(Placement))
	{
		Placement->MapTest_SetCursorOverride(Location);
	}
}

bool FRTSChaosShippingTestRunner::TrenchClick(const FVector& Location)
{
	ACPPController* Controller = GetController();
	return IsValid(Controller) && Controller->MapTest_ClickFieldTrenchAt(Location);
}

void FRTSChaosShippingTestRunner::TrenchAbusePieces(ARTSFieldTrench& Trench)
{
	const int32 PiecesBefore = Trench.GetPieceCount();
	Trench.RemovePiece(INDEX_NONE);
	Trench.RemovePiece(PiecesBefore + 100);
	Check(Trench.GetPieceCount() == PiecesBefore, TEXT("trench_out_of_range_remove_is_ignored"),
	      FString::Printf(TEXT("before=%d after=%d"), PiecesBefore, Trench.GetPieceCount()));
	if (Trench.GetPieceCount() > 0)
	{
		// The middle piece goes while soldiers may be running to its cover.
		Trench.RemovePiece(Trench.GetPieceCount() / 2);
	}
	Trench.CancelUnbuiltPieces();
	Trench.CancelUnbuiltPieces();
}

void FRTSChaosShippingTestRunner::TickTrench()
{
	ACPPController* Controller = GetController();
	ANomadicVehicle* HQ = M_HQ.Get();
	UTrainerComponent* Trainer = IsValid(HQ) ? HQ->GetTrainerComponent() : nullptr;
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (M_PhaseStep == 0)
	{
		M_HQ = FindPlayerHQ();
		HQ = M_HQ.Get();
		Trainer = IsValid(HQ) ? HQ->GetTrainerComponent() : nullptr;
		constexpr float HQDeployTimeoutSeconds = 60.f;
		constexpr float HQDeployFastForwardSeconds = 5.f;
		const bool bHQCanTrain = IsValid(Trainer) && Trainer->GetIsAbleToTrain();
		if (IsValid(HQ) && not bHQCanTrain && GetPhaseSeconds() < HQDeployTimeoutSeconds)
		{
			// A packed HQ (truck) is deployed first, as a player would; headless runs may never finish the montage.
			if (HQ->GetIsInTruckMode() && M_NextActionSeconds == 0.0)
			{
				(void)HQ->CreateBuildingAtLocation(HQ->GetActorLocation(), HQ->GetActorRotation(), true);
				M_NextActionSeconds = GetSeconds() + HQDeployFastForwardSeconds;
			}
			else if (M_NextActionSeconds > 0.0 && GetSeconds() >= M_NextActionSeconds)
			{
				(void)HQ->ShippingTest_ForceFinishConversionToBuilding();
			}
			return;
		}
		M_NextActionSeconds = 0.0;
		if (not bHQCanTrain || not IsValid(Placement))
		{
			UE_LOG(LogRTSChaos, Display,
			       TEXT("RTS_CHAOS SKIP trench: no player HQ that can train (hq=%s trainer=%d truck=%d status=%d)"),
			       IsValid(HQ) ? *HQ->GetName() : TEXT("none"), IsValid(Trainer) ? 1 : 0,
			       IsValid(HQ) && HQ->GetIsInTruckMode() ? 1 : 0,
			       IsValid(HQ) ? static_cast<int32>(HQ->GetNomadicStatus()) : -1);
			M_SkippedPhases.Add(TEXT("trench"));
			AdvanceToNextPhase();
			return;
		}
		if (UPlayerResourceManager* Resources = Controller->GetPlayerResourceManager())
		{
			constexpr int32 TestRadixite = 100000;
			Resources->AddResource(ERTSResourceType::Resource_Radixite, TestRadixite);
		}
		M_TrenchCountBefore = CountFieldTrenches();
		M_PhaseStep = 1;
		return;
	}
	if (not IsValid(Trainer) || not IsValid(Placement) || not IsValid(HQ))
	{
		Check(false, TEXT("trench_hq_survives_trench_phase"));
		AdvanceToNextPhase();
		return;
	}
	const FVector HQLocation = HQ->GetActorLocation();
	const FVector2D HQ2D(HQLocation);
	const FVector2D Forward(HQ->GetActorForwardVector());
	const FVector Start = GetGroundOrFallback(HQ2D + Forward * TrenchStartFromHQCm, HQLocation.Z);
	switch (M_PhaseStep)
	{
	case 1:
		{
			// Same point clicked twice: either nothing is built or a minimal trench; never a broken one.
			(void)TrenchStartPlacement(*Trainer);
			TrenchSetCursor(Start);
			(void)TrenchClick(Start);
			const bool bConfirmed = TrenchClick(Start);
			ARTSFieldTrench* Trench = bConfirmed ? Placement->MapTest_GetLastConfirmedTrench() : nullptr;
			Check(not bConfirmed || (IsValid(Trench) && Trench->GetPieceCount() > 0), TEXT("trench_same_point_double_click"),
			      FString::Printf(TEXT("confirmed=%d pieces=%d"), bConfirmed ? 1 : 0,
			                      IsValid(Trench) ? Trench->GetPieceCount() : -1));
			Controller->StopFieldTrenchPlacement();
			M_PhaseStep++;
			return;
		}
	case 2:
		{
			// A drag twice the maximum length, a step per frame.
			(void)TrenchStartPlacement(*Trainer);
			const FVector2D Side(-Forward.Y, Forward.X);
			const FVector LongStart = GetGroundOrFallback(HQ2D + Side * TrenchStartFromHQCm, HQLocation.Z);
			M_TrenchPath.Reset();
			constexpr float LongDragCm = 12000.f;
			for (float Distance = 0.f; Distance <= LongDragCm; Distance += TrenchStepCm)
			{
				M_TrenchPath.Add(GetGroundOrFallback(FVector2D(LongStart) + Side * Distance, LongStart.Z));
			}
			TrenchSetCursor(M_TrenchPath[0]);
			(void)TrenchClick(M_TrenchPath[0]);
			M_TrenchPathIndex = 1;
			M_PhaseStep++;
			return;
		}
	case 3:
	case 6:
		{
			if (M_TrenchPathIndex < M_TrenchPath.Num())
			{
				// Every 10 m of drag: how much trench the plan holds, to see where an over-long drag stops planning.
				constexpr int32 StepsPerSample = 8;
				if (M_PhaseStep == 3 && M_TrenchPathIndex % StepsPerSample == 0)
				{
					const TArray<FFieldTrenchPiecePlacement> SamplePlan = Placement->MapTest_GetPlannedPieces();
					UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS trench_drag drag_cm=%.0f pieces=%d length_cm=%.0f drawing=%d"),
					       M_TrenchPathIndex * TrenchStepCm, SamplePlan.Num(), FieldTrenchLayout::GetTotalLengthCm(SamplePlan),
					       Placement->GetIsDrawing() ? 1 : 0);
				}
				TrenchSetCursor(M_TrenchPath[M_TrenchPathIndex++]);
				return;
			}
			const TArray<FFieldTrenchPiecePlacement> Plan = Placement->MapTest_GetPlannedPieces();
			const float LengthCm = FieldTrenchLayout::GetTotalLengthCm(Plan);
			bool bFinite = true;
			for (const FFieldTrenchPiecePlacement& Piece : Plan)
			{
				bFinite &= not Piece.Location.ContainsNaN() && not FMath::IsNaN(Piece.Yaw);
			}
			const bool bConfirmed = TrenchClick(M_TrenchPath.Last());
			const FString Name = M_PhaseStep == 3 ? TEXT("trench_overlong_drag_capped") : TEXT("trench_self_crossing_loop");
			constexpr float MaximumTrenchLengthCm = 6000.f;
			// The drag starts on buildable ground, so a long drag keeps the buildable part (capped at the build radius,
			// a slope or the maximum length) instead of planning nothing.
			const bool bLongDragKeepsTrench = M_PhaseStep != 3 ||
				(Plan.Num() > 0 && LengthCm <= MaximumTrenchLengthCm + TrenchLengthToleranceCm);
			Check(bFinite && bLongDragKeepsTrench, Name,
			      FString::Printf(TEXT("pieces=%d length_cm=%.0f finite=%d confirmed=%d"), Plan.Num(), LengthCm,
			                      bFinite ? 1 : 0, bConfirmed ? 1 : 0));
			Controller->StopFieldTrenchPlacement();
			// The long trench is abused below; on cramped maps it may not fit, then the loop trench is used.
			if (bConfirmed && (M_PhaseStep == 3 || not M_TestTrench.IsValid()))
			{
				M_TestTrench = Placement->MapTest_GetLastConfirmedTrench();
			}
			M_PhaseStep++;
			return;
		}
	case 4:
		{
			// Started far outside any build radius, and placement started twice while drawing.
			(void)TrenchStartPlacement(*Trainer);
			const FVector Far = GetGroundOrFallback(HQ2D + Forward * TrenchFarOutsideCm, HQLocation.Z);
			TrenchSetCursor(Far);
			(void)TrenchClick(Far);
			(void)TrenchStartPlacement(*Trainer);
			(void)TrenchStartPlacement(*Trainer);
			TrenchSetCursor(Far + FVector(TrenchStartFromHQCm, 0.f, 0.f));
			M_PhaseStep++;
			return;
		}
	case 5:
		{
			(void)TrenchClick(GetGroundOrFallback(HQ2D + Forward * (TrenchFarOutsideCm + TrenchStartFromHQCm), HQLocation.Z));
			Controller->StopFieldTrenchPlacement();
			Controller->StopFieldTrenchPlacement();
			CheckNoTrenchPreviewLeft(TEXT("far_and_double_start"));
			// A loop of 1.3 turns that crosses itself.
			(void)TrenchStartPlacement(*Trainer);
			M_TrenchPath.Reset();
			const FVector2D Centre = HQ2D - Forward * TrenchStartFromHQCm;
			constexpr int32 LoopPoints = 48;
			constexpr float LoopTurns = 1.3f;
			for (int32 Point = 0; Point <= LoopPoints; ++Point)
			{
				const float Angle = 2.f * PI * LoopTurns * Point / LoopPoints;
				M_TrenchPath.Add(GetGroundOrFallback(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * TrenchCircleRadiusCm,
				                                     HQLocation.Z));
			}
			TrenchSetCursor(M_TrenchPath[0]);
			(void)TrenchClick(M_TrenchPath[0]);
			M_TrenchPathIndex = 1;
			M_PhaseStep++;
			return;
		}
	case 7:
		{
			// Soldiers take cover in the long trench while it is dug; then it is cut up and cancelled under them.
			ARTSFieldTrench* Trench = M_TestTrench.Get();
			if (not IsValid(Trench))
			{
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS trench: no confirmed long trench to abuse"));
				M_PhaseStep = 9;
				return;
			}
			const TArray<AActor*> Squads = GatherSquadControllers(PlayerIndex);
			for (int32 Index = 0; Index < FMath::Min(Squads.Num(), SoldierCoverOrderCount); ++Index)
			{
				if (ICommands* SquadCommands = Cast<ICommands>(Squads[Index]))
				{
					(void)SquadCommands->EnterCargo(Trench, true);
				}
			}
			M_NextActionSeconds = GetSeconds() + TrenchDigSecondsBeforeCancel;
			M_PhaseStep++;
			return;
		}
	case 8:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			if (ARTSFieldTrench* Trench = M_TestTrench.Get())
			{
				TrenchAbusePieces(*Trench);
				Trench->Destroy();
			}
			M_NextActionSeconds = GetSeconds() + TrenchDigSecondsBeforeCancel;
			M_PhaseStep++;
			return;
		}
	default:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			Controller->StopFieldTrenchPlacement();
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			CheckNoTrenchPreviewLeft(TEXT("trench_end"));
			UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS trench trenches_before=%d after=%d"), M_TrenchCountBefore,
			       CountFieldTrenches());
			RunPhaseEndChecks(TEXT("trench"));
			AdvanceToNextPhase();
			return;
		}
	}
}

// --- Bxp ------------------------------------------------------------------------------------------------------------

void FRTSChaosShippingTestRunner::TickBxp()
{
	ACPPController* Controller = GetController();
	switch (M_PhaseStep)
	{
	case 0:
		{
			SelectBxpOwnerWithMostExpansions();
			if (not M_BxpOwner.IsValid())
			{
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS SKIP bxp_owner: no actor owns a live expansion on this map"));
				M_SkippedPhases.Add(TEXT("bxp_owner"));
			}
			// Every other expansion is chipped and every third one killed outright; the chosen owner's are kept intact
			// so it dies with its expansions on it.
			int32 Index = 0;
			TArray<ABuildingExpansion*> Bxps;
			for (TActorIterator<ABuildingExpansion> It(M_World.Get()); It; ++It)
			{
				if (GetIsAlive(*It) && not M_BxpOwnerExpansions.Contains(TWeakObjectPtr<ABuildingExpansion>(*It)))
				{
					Bxps.Add(*It);
				}
			}
			for (ABuildingExpansion* Bxp : Bxps)
			{
				constexpr float ChipDamage = 300.f;
				UGameplayStatics::ApplyDamage(Bxp, ChipDamage, nullptr, nullptr, UDamageType::StaticClass());
				if (Index++ % 3 == 0)
				{
					KillActor(Bxp);
				}
			}
			UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS bxp other_expansions=%d owner=%s owner_expansions=%d"), Bxps.Num(),
			       M_BxpOwner.IsValid() ? *M_BxpOwner->GetName() : TEXT("none"), M_BxpOwnerExpansions.Num());
			M_BxpSpamFrame = 0;
			M_PhaseStep++;
			return;
		}
	case 1:
		{
			// A nomadic owner is packed and unpacked every frame before it dies.
			ANomadicVehicle* Nomadic = Cast<ANomadicVehicle>(M_BxpOwner.Get());
			if (not GetIsAlive(Nomadic) || not IsValid(Controller) || M_BxpSpamFrame >= BxpPackSpamFrames)
			{
				M_PhaseStep++;
				return;
			}
			if (M_BxpSpamFrame % 2 == 0)
			{
				Controller->ConvertBackToVehicle(Nomadic);
			}
			else
			{
				Controller->CancelVehicleConversion(Nomadic);
			}
			M_BxpSpamFrame++;
			return;
		}
	case 2:
		{
			KillActor(M_BxpOwner.Get());
			M_NextActionSeconds = GetSeconds() + BxpWaitSeconds;
			M_PhaseStep++;
			return;
		}
	default:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			if (M_BxpOwnerExpansions.Num() > 0)
			{
				int32 Survivors = 0;
				for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_BxpOwnerExpansions)
				{
					ABuildingExpansion* Bxp = Expansion.Get();
					Survivors += GetIsAlive(Bxp) && Bxp->IsUnitAlive() ? 1 : 0;
				}
				Check(not GetIsAlive(M_BxpOwner.Get()) || not M_BxpOwner->IsUnitAlive(),
				      TEXT("bxp_owner_died"), M_BxpOwner.IsValid() ? M_BxpOwner->GetName() : FString(TEXT("gone")));
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS bxp owner_died expansions=%d still_alive=%d"),
				       M_BxpOwnerExpansions.Num(), Survivors);
			}
			CheckOrphanedBxps(TEXT("bxp"));
			RunPhaseEndChecks(TEXT("bxp"));
			AdvanceToNextPhase();
			return;
		}
	}
}

void FRTSChaosShippingTestRunner::SelectBxpOwnerWithMostExpansions()
{
	// Owners resolved from the expansions themselves (nomadic buildings, Soviet base buildings, components).
	TMap<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<ABuildingExpansion>>> ExpansionsByOwner;
	const ANomadicVehicle* PlayerHQ = FindPlayerHQ();
	for (TActorIterator<ABuildingExpansion> It(M_World.Get()); It; ++It)
	{
		ABuildingExpansion* Bxp = *It;
		const UObject* OwnerObject = GetIsAlive(Bxp) ? Bxp->GetBuildingExpansionOwner().GetObject() : nullptr;
		if (OwnerObject == nullptr)
		{
			continue;
		}
		const UActorComponent* OwnerComponent = Cast<UActorComponent>(OwnerObject);
		AActor* OwnerActor = IsValid(OwnerComponent) ? OwnerComponent->GetOwner() : Cast<AActor>(const_cast<UObject*>(OwnerObject));
		if (not GetIsAlive(OwnerActor) || OwnerActor == PlayerHQ)
		{
			continue;
		}
		ExpansionsByOwner.FindOrAdd(OwnerActor).Add(Bxp);
	}
	M_BxpOwner.Reset();
	M_BxpOwnerExpansions.Reset();
	for (const TPair<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<ABuildingExpansion>>>& Pair : ExpansionsByOwner)
	{
		if (Pair.Value.Num() > M_BxpOwnerExpansions.Num())
		{
			M_BxpOwner = Pair.Key;
			M_BxpOwnerExpansions = Pair.Value;
		}
	}
}

// --- Enemy AI ------------------------------------------------------------------------------------------------------

void FRTSChaosShippingTestRunner::TickEnemyAI()
{
	AEnemyController* EnemyController = M_EnemyController.Get();
	switch (M_PhaseStep)
	{
	case 0:
		{
			for (TActorIterator<AEnemyController> It(M_World.Get()); It; ++It)
			{
				M_EnemyController = *It;
				break;
			}
			EnemyController = M_EnemyController.Get();
			if (not IsValid(EnemyController))
			{
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS SKIP enemy_ai: no enemy controller"));
				M_SkippedPhases.Add(TEXT("enemy_ai"));
				AdvanceToNextPhase();
				return;
			}
			TArray<ATankMaster*> Tanks;
			TArray<ASquadController*> Squads;
			TArray<AActor*> AllUnits;
			for (AActor* Unit : GatherUnits(EnemyIndex, false))
			{
				if (ATankMaster* Tank = Cast<ATankMaster>(Unit))
				{
					Tanks.Add(Tank);
					AllUnits.Add(Tank);
				}
				else if (ASquadController* Squad = Cast<ASquadController>(Unit))
				{
					Squads.Add(Squad);
					AllUnits.Add(Squad);
				}
			}
			const AActor* PlayerUnit = GetRandomUnit(PlayerIndex, true);
			const FVector PlayerLocation = IsValid(PlayerUnit) ? PlayerUnit->GetActorLocation() : FVector::ZeroVector;
			const FVector OffMap = PlayerLocation + FVector(OffMapOffsetCm, OffMapOffsetCm, 0.f);
			// Empty input everywhere.
			EnemyController->MoveFormationToLocation({}, {}, {}, FRotator::ZeroRotator);
			EnemyController->MoveFormationToLocation(Squads, Tanks, {}, FRotator::ZeroRotator);
			(void)EnemyController->ConvergePatrolFormationsOnLocation({}, PlayerLocation, 1.f);
			(void)EnemyController->SendUnitsToAttackLocation({}, PlayerLocation, FAttackMoveWaveSettings());
			(void)EnemyController->RetreatUnitToRallyPoint(nullptr, PlayerLocation);
			EnemyController->StopWave(INDEX_NONE);
			constexpr int32 UnknownWaveId = 987654;
			EnemyController->StopWave(UnknownWaveId);
			if (AllUnits.Num() == 0)
			{
				UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS enemy_ai: no enemy units; only empty-input orders ran"));
				M_PhaseStep = 3;
				M_NextActionSeconds = GetSeconds();
				return;
			}
			// Duplicated units, an off-map waypoint, zero width; then an attack, converge and retreat on top.
			TArray<ATankMaster*> DuplicatedTanks = Tanks;
			DuplicatedTanks.Append(Tanks);
			TArray<ASquadController*> DuplicatedSquads = Squads;
			DuplicatedSquads.Append(Squads);
			EnemyController->MoveFormationToLocation(DuplicatedSquads, DuplicatedTanks, {OffMap}, FRotator::ZeroRotator, 0, 0.f);
			EnemyController->MoveFormationToLocation(Squads, Tanks, {PlayerLocation, PlayerLocation, PlayerLocation},
			                                         FRotator::ZeroRotator);
			(void)EnemyController->SendUnitsToAttackLocation(AllUnits, PlayerLocation, FAttackMoveWaveSettings());
			(void)EnemyController->ConvergePatrolFormationsOnLocation(AllUnits, PlayerLocation, 0.f, 0.f);
			M_EnemyOrderUnits.Reset();
			for (AActor* Unit : AllUnits)
			{
				M_EnemyOrderUnits.Add(Unit);
			}
			M_NextActionSeconds = GetSeconds() + EnemyAIOrderSeconds;
			M_PhaseStep++;
			return;
		}
	case 1:
		{
			if (GetSeconds() < M_NextActionSeconds || not IsValid(EnemyController))
			{
				M_PhaseStep = IsValid(EnemyController) ? M_PhaseStep : 3;
				return;
			}
			// Half of the ordered units die mid-order; one of them is first sent to a rally point.
			for (int32 Index = 0; Index < M_EnemyOrderUnits.Num(); Index += 2)
			{
				AActor* Unit = M_EnemyOrderUnits[Index].Get();
				if (not GetIsAlive(Unit) || not GetMayKill(*Unit))
				{
					continue;
				}
				if (Index == 0)
				{
					(void)EnemyController->RetreatUnitToRallyPoint(Unit, Unit->GetActorLocation());
				}
				KillActor(Unit);
			}
			const AActor* PlayerUnit = GetRandomUnit(PlayerIndex, true);
			const FVector PlayerLocation = IsValid(PlayerUnit) ? PlayerUnit->GetActorLocation() : FVector::ZeroVector;
			EnemyController->RetreatAllFormations(PlayerLocation, EPostRetreatCounterStrategy::Attack, 1.f, 2.f);
			// The dead are still in the list: orders on them must be refused, not crash.
			TArray<AActor*> WithDead;
			for (const TWeakObjectPtr<AActor>& Unit : M_EnemyOrderUnits)
			{
				if (AActor* Actor = Unit.Get())
				{
					WithDead.Add(Actor);
				}
			}
			(void)EnemyController->SendUnitsToAttackLocation(WithDead, PlayerLocation, FAttackMoveWaveSettings());
			M_NextActionSeconds = GetSeconds() + EnemyAISettleSeconds;
			M_PhaseStep++;
			return;
		}
	case 2:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			int32 DeadInFormations = 0;
			if (IsValid(EnemyController))
			{
				for (const AActor* Actor : EnemyController->GetAllTankActorsInFormations())
				{
					DeadInFormations += GetIsAlive(Actor) ? 0 : 1;
				}
				for (const AActor* Actor : EnemyController->GetAllSquadControllerActorsInFormations())
				{
					DeadInFormations += GetIsAlive(Actor) ? 0 : 1;
				}
			}
			Check(DeadInFormations == 0, TEXT("enemy_ai_formations_drop_dead_units"),
			      FString::Printf(TEXT("dead_in_formations=%d"), DeadInFormations));
			M_PhaseStep++;
			return;
		}
	default:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			RunPhaseEndChecks(TEXT("enemy_ai"));
			AdvanceToNextPhase();
			return;
		}
	}
}

// --- Doomsday -------------------------------------------------------------------------------------------------------

void FRTSChaosShippingTestRunner::TickDoomsday()
{
	ACPPController* Controller = GetController();
	switch (M_PhaseStep)
	{
	case 0:
		{
			// The HQ dies while a trench is half drawn from it.
			ANomadicVehicle* HQ = FindPlayerHQ();
			UTrainerComponent* Trainer = IsValid(HQ) ? HQ->GetTrainerComponent() : nullptr;
			if (IsValid(Trainer) && Trainer->GetIsAbleToTrain() && TrenchStartPlacement(*Trainer))
			{
				const FVector Start = HQ->GetActorLocation() + HQ->GetActorForwardVector() * TrenchStartFromHQCm;
				TrenchSetCursor(Start);
				(void)TrenchClick(Start);
				TrenchSetCursor(Start + HQ->GetActorRightVector() * TrenchStartFromHQCm);
			}
			KillActor(HQ);
			M_NextActionSeconds = GetSeconds() + 1.f;
			M_PhaseStep++;
			return;
		}
	case 1:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			CheckNoTrenchPreviewLeft(TEXT("hq_died_while_drawing"));
			// Every unit of both sides, nomadic vehicles and expansions too, in one frame.
			TArray<AActor*> Everyone = GatherUnits(PlayerIndex, true);
			Everyone.Append(GatherUnits(EnemyIndex, true));
			for (TActorIterator<ABuildingExpansion> It(M_World.Get()); It; ++It)
			{
				Everyone.Add(*It);
			}
			for (AActor* Actor : Everyone)
			{
				KillActor(Actor);
			}
			UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS doomsday killed=%d"), Everyone.Num());
			M_NextActionSeconds = GetSeconds() + QuietSecondsBeforeChecks;
			M_PhaseStep++;
			return;
		}
	default:
		{
			if (GetSeconds() < M_NextActionSeconds)
			{
				return;
			}
			if (IsValid(Controller))
			{
				Controller->StopFieldTrenchPlacement();
			}
			CheckOrphanedBxps(TEXT("doomsday"));
			AdvanceToNextPhase();
			return;
		}
	}
}

void FRTSChaosShippingTestRunner::TickFinalQuiet()
{
	if (GetPhaseSeconds() < QuietSecondsBeforeChecks)
	{
		return;
	}
	RunPhaseEndChecks(TEXT("final"));
	CheckOrphanedBxps(TEXT("final"));
	Finish();
}

// ------------------------------------------------------------------------------------------------------------------
// Checks
// ------------------------------------------------------------------------------------------------------------------

void FRTSChaosShippingTestRunner::Check(const bool bPassed, const FString& Name, const FString& Details)
{
	if (bPassed)
	{
		M_ChecksPassed++;
	}
	else
	{
		M_ChecksFailed++;
		M_FailedCheckNames.AddUnique(Name);
	}
	UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS CHECK %s %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Name, *Details);
}

void FRTSChaosShippingTestRunner::SampleUnitInvariants()
{
	for (const uint8 Player : {PlayerIndex, EnemyIndex})
	{
		for (const AActor* Unit : GatherUnits(Player, true))
		{
			const FVector Location = Unit->GetActorLocation();
			const bool bNaN = Location.ContainsNaN();
			const bool bFell = not bNaN && Location.Z < FellOutOfWorldZ;
			if (not bNaN && not bFell)
			{
				continue;
			}
			const FString Name = Unit->GetName();
			if (M_PositionOffenders.Contains(Name))
			{
				continue;
			}
			M_PositionOffenders.Add(Name);
			M_NaNUnits += bNaN ? 1 : 0;
			M_FellUnits += bFell ? 1 : 0;
			if (M_PositionOffenders.Num() <= MaxLoggedOffenders)
			{
				UE_LOG(LogRTSChaos, Warning, TEXT("RTS_CHAOS bad_position unit=%s location=%s phase=%d"), *Name,
				       *Location.ToString(), static_cast<int32>(M_Phase));
			}
		}
	}
}

FBox FRTSChaosShippingTestRunner::GetMapBoundsForSoldiers()
{
	if (M_MapBoundsForSoldiers.IsValid || not M_World.IsValid())
	{
		return M_MapBoundsForSoldiers;
	}
	for (TActorIterator<ALandscapeProxy> Landscape(M_World.Get()); Landscape; ++Landscape)
	{
		M_MapBoundsForSoldiers += Landscape->GetComponentsBoundingBox(true);
	}
	if (M_MapBoundsForSoldiers.IsValid)
	{
		M_MapBoundsForSoldiers.Min -= FVector(SoldierOutsideMapMarginCm, SoldierOutsideMapMarginCm, -FellOutOfWorldZ);
		M_MapBoundsForSoldiers.Max += FVector(SoldierOutsideMapMarginCm, SoldierOutsideMapMarginCm, SoldierAboveMapMarginCm);
	}
	return M_MapBoundsForSoldiers;
}

FString FRTSChaosShippingTestRunner::DescribeSoldierMotion(const ASquadUnit& Soldier) const
{
	const UCharacterMovementComponent* Movement = Soldier.GetCharacterMovement();
	const USkeletalMeshComponent* Mesh = Soldier.GetMesh();
	const UAnimInstance* AnimInstance = IsValid(Mesh) ? Mesh->GetAnimInstance() : nullptr;
	const UPrimitiveComponent* Base = Soldier.GetMovementBase();
	const USceneComponent* Root = Soldier.GetRootComponent();
	const USceneComponent* AttachParent = IsValid(Root) ? Root->GetAttachParent() : nullptr;
	return FString::Printf(
		TEXT("mode=%d velocity=%s base=%s.%s attached_to=%s.%s hidden=%d collision=%d command=%d root_motion=%d montage=%s tick_interval=%.2f"),
		IsValid(Movement) ? static_cast<int32>(Movement->MovementMode) : -1,
		IsValid(Movement) ? *Movement->Velocity.ToCompactString() : TEXT("-"),
		IsValid(Base) ? *GetNameSafe(Base->GetOwner()) : TEXT("none"), *GetNameSafe(Base),
		IsValid(AttachParent) ? *GetNameSafe(AttachParent->GetOwner()) : TEXT("none"), *GetNameSafe(AttachParent),
		Soldier.IsHidden() ? 1 : 0, Soldier.GetActorEnableCollision() ? 1 : 0,
		static_cast<int32>(Soldier.GetActiveCommand()), Soldier.IsPlayingRootMotion() ? 1 : 0,
		IsValid(AnimInstance) ? *GetNameSafe(AnimInstance->GetCurrentActiveMontage()) : TEXT("-"),
		IsValid(Movement) ? Movement->PrimaryComponentTick.TickInterval : -1.f);
}

void FRTSChaosShippingTestRunner::SampleSoldierMotion(const float DeltaTime)
{
	const FBox MapBounds = GetMapBoundsForSoldiers();
	TMap<TWeakObjectPtr<const ASquadUnit>, FVector> Locations;
	for (TActorIterator<ASquadUnit> Soldier(M_World.Get()); Soldier; ++Soldier)
	{
		if (not GetIsAlive(*Soldier))
		{
			continue;
		}
		const FVector Location = Soldier->GetActorLocation();
		Locations.Add(*Soldier, Location);
		CountRunawayWalkSpeed(**Soldier);
		const FVector* Previous = M_LastSoldierLocations.Find(*Soldier);
		const float Moved = Previous ? static_cast<float>(FVector::Dist(*Previous, Location)) : 0.f;
		const bool bJumped = not Soldier->IsHidden() && Moved > SoldierJumpMinDistanceCm
			&& Moved > SoldierJumpSpeedCmPerSecond * FMath::Max(DeltaTime, KINDA_SMALL_NUMBER);
		if (bJumped && M_LoggedSoldierJumps < MaxLoggedSoldierJumps)
		{
			++M_LoggedSoldierJumps;
			UE_LOG(LogRTSChaos, Warning, TEXT("RTS_CHAOS soldier_jump unit=%s from=%s to=%s dt=%.3f phase=%d %s"),
			       *Soldier->GetName(), *Previous->ToCompactString(), *Location.ToCompactString(), DeltaTime,
			       static_cast<int32>(M_Phase), *DescribeSoldierMotion(**Soldier));
		}
		const bool bOutsideMap = MapBounds.IsValid && not Location.ContainsNaN() && not MapBounds.IsInsideOrOn(Location);
		if (not bOutsideMap || M_PositionOffenders.Contains(Soldier->GetName()))
		{
			continue;
		}
		M_PositionOffenders.Add(Soldier->GetName());
		++M_FlungSoldiers;
		UE_LOG(LogRTSChaos, Warning, TEXT("RTS_CHAOS flung_soldier unit=%s location=%s phase=%d %s"), *Soldier->GetName(),
		       *Location.ToCompactString(), static_cast<int32>(M_Phase), *DescribeSoldierMotion(**Soldier));
	}
	M_LastSoldierLocations = MoveTemp(Locations);
}

void FRTSChaosShippingTestRunner::CountRunawayWalkSpeed(const ASquadUnit& Soldier)
{
	const UCharacterMovementComponent* Movement = Soldier.GetCharacterMovement();
	if (not IsValid(Movement) || Movement->MaxWalkSpeed < RunawayWalkSpeedCmPerSecond)
	{
		return;
	}
	const FString OffenderKey = Soldier.GetName() + TEXT("_walk_speed");
	if (M_PositionOffenders.Contains(OffenderKey))
	{
		return;
	}
	M_PositionOffenders.Add(OffenderKey);
	++M_RunawaySpeedSoldiers;
	UE_LOG(LogRTSChaos, Warning,
	       TEXT("RTS_CHAOS runaway_walk_speed unit=%s max_walk_speed=%.0f max_acceleration=%.0f phase=%d %s"),
	       *Soldier.GetName(), Movement->MaxWalkSpeed, Movement->MaxAcceleration, static_cast<int32>(M_Phase),
	       *DescribeSoldierMotion(Soldier));
}

ASquadController* FRTSChaosShippingTestRunner::FindSquadForSpeedEffectCheck() const
{
	for (AActor* Unit : GatherUnits(PlayerIndex, false))
	{
		ASquadController* Squad = Cast<ASquadController>(Unit);
		if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoaded())
		{
			continue;
		}
		const UBehaviourComp* Behaviours = Squad->GetBehaviourComponentOfSquad();
		// A squad that is retreating right now would lose its own retreat behaviour to this check.
		const bool bIsRetreating = not IsValid(Behaviours)
			|| Behaviours->GetBehavioursByClass(USquadRetreatBehaviour::StaticClass()).Num() > 0;
		if (not bIsRetreating && Squad->GetSquadUnitsChecked().Num() > 0)
		{
			return Squad;
		}
	}
	return nullptr;
}

/**
 * @brief A fixed walk speed, as a crew has while it pushes its gun, with one effect that ends and one that
 * starts while the speed is fixed.
 * @param Soldiers The soldiers to try it on; they end with the speed they started with.
 * @param SpeedsBefore Their walk speeds before the check, in the same order.
 * @return Largest relative walk speed error: against the fixed speed while it is held, and afterwards against
 * the speed that the effects still active give.
 */
float MeasureWalkSpeedOverrideError(const TArray<ASquadUnit*>& Soldiers, const TArray<float>& SpeedsBefore)
{
	constexpr float FixedWalkSpeed = 90.f;
	const float Effect = OverlappingSpeedEffectFactor;
	float LargestError = 0.f;
	const auto AddError = [&LargestError](const ASquadUnit& Soldier, const float Expected)
	{
		const float Now = Soldier.GetCharacterMovement()->MaxWalkSpeed;
		LargestError = FMath::Max(LargestError, FMath::Abs(Now - Expected) / FMath::Max(Expected, KINDA_SMALL_NUMBER));
	};
	for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
	{
		ASquadUnit& Soldier = *Soldiers[Index];
		Soldier.ScaleMovementSpeed(Effect, Effect);
		Soldier.SetWalkSpeedOverride(FixedWalkSpeed);
		Soldier.ScaleMovementSpeed(1.f / Effect, 1.f / Effect);
		AddError(Soldier, FixedWalkSpeed);
		Soldier.ScaleMovementSpeed(Effect, Effect);
		AddError(Soldier, FixedWalkSpeed);
		Soldier.ClearWalkSpeedOverride();
		AddError(Soldier, SpeedsBefore[Index] * Effect);
		Soldier.ScaleMovementSpeed(1.f / Effect, 1.f / Effect);
		AddError(Soldier, SpeedsBefore[Index]);
	}
	return LargestError;
}

/**
 * A retreat ordered twice and ended twice, and a retreat that outlives a stress or march that started before it:
 * afterwards every soldier must walk exactly as fast as before. Both left soldiers faster for good.
 */
void FRTSChaosShippingTestRunner::CheckSpeedEffectsUndoCleanly()
{
	ASquadController* Squad = bM_HasCheckedSpeedEffects ? nullptr : FindSquadForSpeedEffectCheck();
	if (not IsValid(Squad))
	{
		return;
	}
	bM_HasCheckedSpeedEffects = true;
	UBehaviourComp* Behaviours = Squad->GetBehaviourComponentOfSquad();
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	const TSubclassOf<UBehaviour> Retreat = USquadRetreatBehaviour::StaticClass();
	// Largest relative difference between the walk speed now and the given speeds times the expected factor.
	const auto GetLargestSpeedError = [&Soldiers](const TArray<float>& Speeds, const float ExpectedFactor)
	{
		float LargestError = 0.f;
		for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
		{
			const float Expected = FMath::Max(Speeds[Index] * ExpectedFactor, KINDA_SMALL_NUMBER);
			const float Now = Soldiers[Index]->GetCharacterMovement()->MaxWalkSpeed;
			LargestError = FMath::Max(LargestError, FMath::Abs(Now - Expected) / Expected);
		}
		return LargestError;
	};
	TArray<float> SpeedsBefore;
	for (const ASquadUnit* Soldier : Soldiers)
	{
		SpeedsBefore.Add(Soldier->GetCharacterMovement()->MaxWalkSpeed);
	}
	Behaviours->AddBehaviour(Retreat);
	const float RetreatFactor = SpeedsBefore[0] > KINDA_SMALL_NUMBER
		                            ? Soldiers[0]->GetCharacterMovement()->MaxWalkSpeed / SpeedsBefore[0]
		                            : 1.f;
	Behaviours->AddBehaviour(Retreat);
	const float ErrorWhileOrderedTwice = GetLargestSpeedError(SpeedsBefore, RetreatFactor);
	Behaviours->RemoveBehaviour(Retreat);
	Behaviours->RemoveBehaviour(Retreat);
	const float ErrorAfterOrderedTwice = GetLargestSpeedError(SpeedsBefore, 1.f);
	for (ASquadUnit* Soldier : Soldiers)
	{
		Soldier->ScaleMovementSpeed(OverlappingSpeedEffectFactor, OverlappingSpeedEffectFactor);
	}
	Behaviours->AddBehaviour(Retreat);
	for (ASquadUnit* Soldier : Soldiers)
	{
		Soldier->ScaleMovementSpeed(1.f / OverlappingSpeedEffectFactor, 1.f / OverlappingSpeedEffectFactor);
	}
	Behaviours->RemoveBehaviour(Retreat);
	const float ErrorAfterOverlap = GetLargestSpeedError(SpeedsBefore, 1.f);
	const float ErrorWithFixedSpeed = MeasureWalkSpeedOverrideError(Soldiers, SpeedsBefore);
	const bool bUndoneCleanly = ErrorWhileOrderedTwice < SpeedEffectTolerance
		&& ErrorAfterOrderedTwice < SpeedEffectTolerance && ErrorAfterOverlap < SpeedEffectTolerance
		&& ErrorWithFixedSpeed < SpeedEffectTolerance;
	Check(bUndoneCleanly, TEXT("squad_speed_effects_undo_cleanly"),
	      FString::Printf(TEXT("squad=%s soldiers=%d retreat_factor=%.2f error_while_twice=%.3f error_after_twice=%.3f error_after_overlap=%.3f error_with_fixed_speed=%.3f"),
	                      *Squad->GetName(), Soldiers.Num(), RetreatFactor, ErrorWhileOrderedTwice,
	                      ErrorAfterOrderedTwice, ErrorAfterOverlap, ErrorWithFixedSpeed));
}

void FRTSChaosShippingTestRunner::CheckStaleUnitManagerEntries(const FString& When)
{
	const UGameUnitManager* Manager = GetGameUnitManager();
	if (not IsValid(Manager))
	{
		return;
	}
	int32 Stale = 0;
	FString Examples;
	auto CountStale = [&Stale, &Examples](const AActor* Actor)
	{
		if (GetIsAlive(Actor))
		{
			return;
		}
		Stale++;
		if (Stale <= MaxLoggedOffenders)
		{
			Examples += (Actor == nullptr ? FString(TEXT("null")) : Actor->GetName()) + TEXT(" ");
		}
	};
	for (const uint8 Player : {PlayerIndex, EnemyIndex})
	{
		for (const ATankMaster* Tank : Manager->GetPlayerTanks(Player)) { CountStale(Tank); }
		for (const ASquadUnit* Soldier : Manager->GetSquadUnitsOfPlayer(Player)) { CountStale(Soldier); }
		for (const AAircraftMaster* Aircraft : Manager->ShippingTest_GetAircraftOfPlayer(Player)) { CountStale(Aircraft); }
		for (const ABuildingExpansion* Bxp : Manager->GetPlayerBxps(Player)) { CountStale(Bxp); }
	}
	Check(Stale == 0, TEXT("unit_manager_has_no_dead_units_") + When, FString::Printf(TEXT("stale=%d %s"), Stale, *Examples));
}

void FRTSChaosShippingTestRunner::CheckOrphanedBxps(const FString& When)
{
	int32 Orphans = 0;
	FString Examples;
	for (TActorIterator<ABuildingExpansion> It(M_World.Get()); It; ++It)
	{
		const ABuildingExpansion* Bxp = *It;
		if (not GetIsAlive(Bxp) || Bxp->GetStatus() == EBuildingExpansionStatus::BXS_NotUnlocked)
		{
			continue;
		}
		const UObject* OwnerObject = Bxp->GetBuildingExpansionOwner().GetObject();
		if (OwnerObject == nullptr)
		{
			// Standalone and map-placed expansions (e.g. the Berlin forge station parts) never had an owner.
			continue;
		}
		// An owner can be a component (as ABuildingExpansion::GetBuildingExpansionOwnerActor resolves it).
		const UActorComponent* OwnerComponent = Cast<UActorComponent>(OwnerObject);
		const AActor* OwnerActor = IsValid(OwnerComponent) ? OwnerComponent->GetOwner() : Cast<AActor>(OwnerObject);
		if (GetIsAlive(OwnerActor))
		{
			continue;
		}
		Orphans++;
		if (Orphans <= MaxLoggedOffenders)
		{
			Examples += FString::Printf(TEXT("%s(status=%d) "), *Bxp->GetName(), static_cast<int32>(Bxp->GetStatus()));
		}
	}
	Check(Orphans == 0, TEXT("bxp_dies_with_owner_") + When, FString::Printf(TEXT("orphans=%d %s"), Orphans, *Examples));
}

void FRTSChaosShippingTestRunner::CheckNoTrenchPreviewLeft(const FString& When)
{
	const ACPPController* Controller = GetController();
	const UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Placement))
	{
		return;
	}
	const bool bPlacing = Placement->GetIsPlacing();
	const ARTSFieldTrench* Preview = Placement->MapTest_GetPreviewTrench();
	// While placing the preview is expected; once placing stopped it must be gone.
	Check(bPlacing || not GetIsAlive(Preview), TEXT("trench_no_preview_left_") + When,
	      FString::Printf(TEXT("placing=%d preview=%d"), bPlacing ? 1 : 0, GetIsAlive(Preview) ? 1 : 0));
}

void FRTSChaosShippingTestRunner::CheckResourcesNotNegative(const FString& When)
{
	const ACPPController* Controller = GetController();
	const UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return;
	}
	FString Negative;
	for (const ERTSResourceType Type : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
	                                    ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel,
	                                    ERTSResourceType::Resource_Ammo})
	{
		const int32 Amount = Resources->GetResourceAmount(Type);
		if (Amount < 0)
		{
			Negative += FString::Printf(TEXT("%d=%d "), static_cast<int32>(Type), Amount);
		}
	}
	Check(Negative.IsEmpty(), TEXT("resources_not_negative_") + When, Negative);
}

void FRTSChaosShippingTestRunner::RunPhaseEndChecks(const FString& When)
{
	CheckStaleUnitManagerEntries(When);
	CheckResourcesNotNegative(When);
	Check(M_NaNUnits == 0 && M_FellUnits == 0 && M_FlungSoldiers == 0, TEXT("units_have_sane_positions_") + When,
	      FString::Printf(TEXT("nan=%d fell=%d flung_soldiers=%d"), M_NaNUnits, M_FellUnits, M_FlungSoldiers));
	Check(M_RunawaySpeedSoldiers == 0, TEXT("soldiers_have_sane_walk_speed_") + When,
	      FString::Printf(TEXT("runaway_speed_soldiers=%d"), M_RunawaySpeedSoldiers));
	CheckSpeedEffectsUndoCleanly();
	UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS after_%s dispatches=%d kills=%d errors=%d"), *When, M_Dispatches,
	       M_Kills, M_LogCounter->GetTotal() - M_ErrorsAtStart);
}

void FRTSChaosShippingTestRunner::LogTopErrors()
{
	const TArray<TPair<FString, int32>> Sorted = M_LogCounter->GetSortedCounts();
	for (int32 Index = 0; Index < FMath::Min(Sorted.Num(), TopErrorMessagesToPrint); ++Index)
	{
		// Printed at Display so the counter does not count its own report.
		UE_LOG(LogRTSChaos, Display, TEXT("RTS_CHAOS ERROR count=%d %s"), Sorted[Index].Value, *Sorted[Index].Key);
	}
}

} // namespace RTS::UnitTests::Chaos

#endif
