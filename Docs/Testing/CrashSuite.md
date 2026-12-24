# Crash suite

Many short scenarios, played headless in a few game processes, that answer one question: does the game survive units
dying at the worst moment while the garbage collector runs? Code: `RTS_Survival/UnitTests/CrashSuite/`.

## Run it

```powershell
powershell -File D:\UE5Projects\RTS_Survival\Source\Tools\CrashSuite\run_crash_suite.ps1
```

- `-Filter Enemy.Wave` only scenarios whose name contains the text; `-Group Field,Enemy` only those groups.
- `-Full` all four kill variants per phase instead of two.
- `-SelfTest` proves that a planted stale pointer is caught. Run it after changing the suite itself.
- `-Parallel 2` fewer processes at once. By default as many as fit in the free memory (about 7 GB each), at most 5.
- Needs a DebugGame editor build, and nobody may build DebugGame while it runs: a build replaces the DLL. A process that
  ends with code 3 within seconds means just that.
- Exit code 0 only when every run passed. The last line is `RTS_CRASH_SUITE RESULT PASS|FAIL`.
- Report with the callstack of each crash: `Saved/CrashSuite/<time>/report.txt`.

## How it works

- The units that stand on the map are removed first, so a scenario only sees what it spawned itself.
- One process per group, a large group split over several, side by side, without rendering or sound, on simulated time (30 fps steps, as fast as the CPU can).
- A scenario names its kill points. It runs once without a kill, then for each kill point with all victims destroyed
  (`AActor::Destroy`) and with one victim killed by damage (its normal death path).
- Garbage is collected right after the kill, every quarter second for the next 1.5 s, then every 3 s.
- Freed memory is filled with 0x94 and held back (`FreedMemoryGuard`), so using a stale pointer crashes at once.
- Units, crewed guns and wrecks that a run leaves behind are removed before the next one.
- A crash costs one run: the script starts that process again behind it.
- A run fails on a crash, a hang, an ensure, a failed `Check`, a `WaitUntil` that is not reached in the run without a
  kill, a kill point without victims, or a unit at a NaN location. Error logs are counted and listed, not failed.
- `held` in a result line: a dead unit was still in memory at the end of the run. A hint of a leak, not a failure.

## Write a scenario

Example: `Scenarios/EnemyWaveScenarios.cpp`. Add a `.cpp` in `Scenarios/`, nothing else to register.

```cpp
#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

namespace RTSCrashSuite::MySystem
{
	struct FState { TWeakObjectPtr<ATankMaster> Tank; };
}

using namespace RTSCrashSuite;

RTS_CRASH_SCENARIO(FTankMoves, "Vehicle.Tank.Moves", EGroup::Field, TEXT("driving"))
{
	const TSharedRef<MySystem::FState> State = MakeShared<MySystem::FState>();
	Scenario.Do(TEXT("order"), [&Scenario, State] { /* spawn, give the order through the game's own entry point */ });
	Scenario.Wait(1.f);
	Scenario.KillPoint(TEXT("driving"), [State] { return TArray<AActor*>{State->Tank.Get()}; });
	Scenario.Wait(2.f);
}
#endif
```

1. Drive the real entry point that the player, the AI or the mission uses. Do not call private helpers or mock.
2. Kill what others point at: the target, the passenger, the carrier, the building with the queue, the shooter whose
   shell is in the air. Kill at the moment when something is pending: a timer, an async load, a callback, a path.
3. `Check` or `WaitUntil` that the event really happens. A run in which nothing happens proves nothing.
4. Capture shared state as `TSharedRef` by value and actors as `TWeakObjectPtr`. The scenario object outlives its steps,
   so `&Scenario` is safe in steps, but not in callbacks handed to the game: those can fire after the run.
5. Let the ground come from `GetGround`, and units hold still or weapons locked where a stray shot could end the event early.
6. Keep it short: 3 to 8 simulated seconds. Put waits after a kill long enough for the code that would use the dead unit.
7. Put helpers in a namespace of their own per file; the build merges files into one.
8. Spawn with `SpawnUnit` (player 1 is the human, 2 the enemy) and hand other actors to `Track`, so they are removed.
9. Undo changes to things that stay: player resources, controller state, selection, settings.

Check that a file compiles without building: `python Source/Tools/CrashSuite/check_compile.py <file.cpp>`.

## What it does not cover

- Anything that needs the GPU: Niagara systems and materials do not exist under `-nullrhi`.
- Co-op between two machines. The Coop group tests host-side code in one process; the replicated game is tested by
  `Tools/Multiplayer/run_net_smoke.ps1`.
- Shipping builds and cooked content: `RTS_SurvivalShippingGCStress.md`.
