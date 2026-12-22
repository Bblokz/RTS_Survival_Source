// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "CrashSuiteBuild.h"

#if RTS_WITH_CRASH_SUITE

class AActor;
class ACPPController;
class AEnemyController;
class UWorld;
struct FTrainingOption;

/**
 * Crash suite (-RTSCrashSuite[=filter]): many short scenarios in ONE headless game process, on simulated time.
 * A scenario plays a game event step by step and names the moments at which units may die. The suite repeats it once per
 * moment, victim choice and way of dying, collects garbage right after the kill and checks the victims are really freed.
 * Freed memory is overwritten, so a stale pointer faults at once instead of once in a hundred matches.
 * How to write one: Source/Docs/Testing/CrashSuite.md.
 */
namespace RTSCrashSuite
{
	enum class EVictims : uint8 { One, All };

	enum class EDeath : uint8
	{
		// AActor::Destroy: level streaming, scripted removal, cleanup code.
		Destroy,
		// Lethal damage: the whole death path of the unit.
		Damage
	};

	/** The kill a run of a scenario makes; Phase is the name of one of its kill points, NoKillPhase for the control run. */
	struct FKillVariant
	{
		FString Phase;
		EVictims Victims = EVictims::One;
		EDeath Death = EDeath::Destroy;

		FString ToString() const;
	};

	using FVictimGetter = TFunction<TArray<AActor*>()>;

	/**
	 * @brief Handed to a scenario's build function, which queues steps on it; the steps run later, one after another.
	 * Steps must capture shared state by value (TSharedRef) and actors as TWeakObjectPtr.
	 */
	class FScenario
	{
	public:
		FScenario(UWorld& InWorld, const FKillVariant& InKill, const FVector& InArena);

		// ---- Building: call these in the build function.

		/** Runs once, in the runner's tick: never inside a gameplay callback, so killing and collecting is safe here. */
		FScenario& Do(const FString& Label, TFunction<void()> Step);

		/** Lets the game run for this many simulated seconds. */
		FScenario& Wait(float SimSeconds);

		/** Waits for a condition; not reaching it in time fails the scenario, because the event did not happen. */
		FScenario& WaitUntil(const FString& Label, TFunction<bool()> Condition, float TimeoutSimSeconds);

		/**
		 * @brief A moment at which units can die. Only acts in the run whose variant names this phase.
		 * @param Phase One of the phases the scenario was registered with.
		 * @param GetVictims Evaluated at the kill; an empty result fails the run, as nothing would be tested.
		 */
		FScenario& KillPoint(const FString& Phase, FVictimGetter GetVictims);

		/** Ends this run here when its kill was made: for steps that only make sense with the units alive. */
		FScenario& StopIfKilled();

		// ---- For use inside steps.

		UWorld& GetWorld() const;
		ACPPController* GetPlayer() const;
		AEnemyController* GetEnemy() const;
		const FKillVariant& GetKill() const { return M_Kill; }
		bool GetHasKilled() const { return bM_HasKilled; }

		/** Navigable ground, with room around it, that this scenario has for itself. */
		const FVector& GetArena() const { return M_Arena; }

		/** Arena plus an offset, put on the ground and on the navmesh when there is one near. */
		FVector GetGround(const FVector& Offset) const;

		/** Spawns a unit Blueprint for a player (1 human, 2 first AI); the suite removes it when the scenario ends. */
		AActor* SpawnUnit(const TCHAR* ClassPath, int32 Player, const FVector& Location);

		template <typename TActor>
		TActor* SpawnUnitAs(const TCHAR* ClassPath, const int32 Player, const FVector& Location)
		{
			return Cast<TActor>(SpawnUnit(ClassPath, Player, Location));
		}

		/** Any other actor the scenario made; units spawned by game code are found by the suite itself. */
		void Track(AActor* Actor);

		/** Kills one actor and expects the garbage collector to free it. Prefer KillPoint. */
		void Kill(AActor* Actor, EDeath Death);

		/** Full purge now. Every KillPoint does this already. */
		void CollectGarbageNow();

		/** Records a check; a failed one fails the scenario and is named in the report. */
		bool Check(bool bPassed, const FString& Name);

	private:
		friend class FRunner;

		struct FStep
		{
			enum class EType : uint8 { Do, Wait, WaitUntil, KillPoint, StopIfKilled };

			EType Type = EType::Do;
			FString Label;
			TFunction<void()> Action;
			TFunction<bool()> Condition;
			FVictimGetter GetVictims;
			float Seconds = 0.f;
		};

		TArray<FStep> M_Steps;
		TWeakObjectPtr<UWorld> M_World;
		FKillVariant M_Kill;
		FVector M_Arena;
		TArray<TWeakObjectPtr<AActor>> M_Tracked;
		TArray<TWeakObjectPtr<AActor>> M_Victims;
		TArray<FString> M_VictimNames;
		TArray<FString> M_FailedChecks;
		int32 M_ChecksPassed = 0;
		bool bM_HasKilled = false;
	};

	using FBuildScenario = void (*)(FScenario& Scenario);

	/** @brief Where a scenario can run; the script starts one process per group, side by side. */
	enum class EGroup : uint8
	{
		// RTS_ToCopySmall: units, buildings, weapons, player. No enemy AI interferes.
		Field,
		// UT_EnemyAI: everything that needs the map's enemy controller.
		Enemy,
		// RTS_ToCopySmall started as a skirmish.
		Skirmish,
		// Host side of a co-op match, in one process.
		Coop
	};

	/** @brief Registers a scenario at static initialisation; use the macros below. */
	struct FRegistration
	{
		FRegistration(const TCHAR* Name, EGroup Group, FBuildScenario Build, std::initializer_list<const TCHAR*> KillPhases);
	};

	const TCHAR* const NoKillPhase = TEXT("none");
}

/**
 * RTS_CRASH_SCENARIO(FEnemyWaveAttack, "Enemy.Wave.Attack", EGroup::Enemy, TEXT("submitted"), TEXT("moving"))
 * {
 *     Scenario.Do(...).KillPoint(TEXT("submitted"), ...).Wait(2.f).KillPoint(TEXT("moving"), ...);
 * }
 * Runs once without a kill, then for each phase with one or all victims, each both destroyed and killed by damage.
 */
#define RTS_CRASH_SCENARIO(Id, Name, Group, ...) \
	static void Id##_Build(RTSCrashSuite::FScenario& Scenario); \
	static const RTSCrashSuite::FRegistration Id##_Registration( \
		TEXT(Name), RTSCrashSuite::Group, &Id##_Build, {__VA_ARGS__}); \
	static void Id##_Build(RTSCrashSuite::FScenario& Scenario)

#endif // RTS_WITH_CRASH_SUITE
