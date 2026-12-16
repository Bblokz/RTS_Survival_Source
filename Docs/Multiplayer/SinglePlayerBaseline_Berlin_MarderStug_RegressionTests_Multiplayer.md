# USinglePlayerBaselineSubsystem, run_sp_baseline, compare_sp_baseline: single-player regression tests (multiplayer)

Status: built 2026-12-16; probe run passed; first baseline being recorded (section 7). Test code only: the recorder
is behind `RTS_WITH_MAP_TESTS` and is not in the shipping game.

Purpose: before and during the multiplayer work, show that single-player on `Ger_Berlin` and
`Ger_MarderStugMission` (a) did not get slower beyond the normal run-to-run spread and (b) still behaves: enemy AI,
missions, units, combat, economy. Design context: `HostModel_Design_Multiplayer.md` section 12.

## 1. Method

1. Record a **baseline**: every scenario 3 times on the code before a change.
2. Make the change. Record a **candidate** the same way.
3. `compare_sp_baseline.py` gives a verdict per scenario.

The games are not deterministic, so two runs never match exactly. Three baseline runs give the **noise band**; only
what falls outside it counts. Behaviour is compared by shape (did it happen, in the same range), not by exact numbers.

## 2. Scenarios

All run in the Development editor's game mode (`UnrealEditor-Cmd.exe ... -game`), rendered offscreen at 1280x720,
frame cap and smoothing off, sound off, own user directory, one at a time, 12 game minutes.

| Scenario | Map | Driver (already existed) | What it exercises |
| --- | --- | --- | --- |
| `berlin_soak` | Ger_Berlin | `-RTSSoak -RTSSoakSeed=1337`: bot plays the human | Harvesting, training, building, expansions, attack waves, enemy AI reacting to a player |
| `berlin_chain` | Ger_Berlin | `-RTSMapSmokeTest -RTSMissionChainAudit` | Every mission of the map fires; owners, enemy formations, who damaged whom |
| `marder_chain` | Ger_MarderStugMission | same | Same on the StuG/Marder mission; heavy combat (9,000 shots in 3 minutes in the probe) |
| `berlin_idle`, `marder_idle` (optional) | both | `-RTSMapSmokeTest` only | Player does nothing: mission script and enemy AI alone. Most repeatable timing |

Not in this quick gate: the chaos test (`-RTSChaos`: order spam, cargo, mass kills, trenches, expansions). It is
compiled only into the packaged Shipping test build; run it at milestones with the existing
`Source/Tools/Debugging/batch_chaos_rrtest.txt`.

## 3. What is recorded

`USinglePlayerBaselineSubsystem` (`Utils/RTSMapTests/SinglePlayerBaseline/`, switch `-RTSSpBaseline`) writes one row
per 10 game seconds to `sp_baseline_windows.csv`:

- **Time per frame** (paused frames excluded): frame, game thread, render thread, GPU; average, p50, p95, p99, max.
- **Hitches**: frames over 50 ms and over 100 ms.
- **Units** per owner (player 1, player 2, other): vehicles, soldiers, structures.
- **Activity** in the window: units spawned and destroyed per owner, shots fired (magazine drops), weapons, actors.
- **Missions**: active count; the set of mission classes ever active goes to `sp_baseline_missions.txt`.
- **Standalone check**: net mode, net driver, number of player controllers.

With `-RTSSpBaselineCsvProfile` Unreal's CSV profiler also runs (`sp_baseline_profile.csv`): game-thread time per
engine category (physics, animation, actor ticks, navigation, ...). Used to say **where** a slowdown is.

The drivers add their own verdicts to `game.log`: `RTS_SOAK RESULT`, `RTS_MAP_SMOKE_TEST RESULT` (error, ensure and
fatal counts), `RTS_MCA RESULT` plus `summary.md` (owners, formations, damage table).

`meta.json` per run: both repositories' commits and number of uncommitted files, GPU memory in use, other Unreal
processes running, the full command line.

## 4. Verdict rules (`compare_sp_baseline.py`)

| Check | FAIL | warn |
| --- | --- | --- |
| Game thread p50 / p95 / p99 / average, frame p50 / p95, render p50, GPU p50 | Candidate median run is more than 5% above the **slowest** baseline run | Above the slowest baseline run at all |
| Hitches per minute | | More than 1.5x the worst baseline run |
| Driver RESULT lines | PASS in every baseline run, not PASS in every candidate run | |
| Standalone | Any window not standalone, a net driver, or not exactly one player controller | |
| Missions | A mission class active in every baseline run, in no candidate run | |
| Activity (spawned, destroyed, shots, peak units, peak missions) | Above zero in every baseline run, zero in every candidate run | Outside half..double of the baseline range |
| Error log | An error kind no baseline run logged (numbers and instance ids stripped) | A known kind more than 3x as often |

The first three windows (warm-up) are left out of the timing. `--tolerance` and `--warmup` change the defaults.
The 5% is a starting value: **what counts as "too much" is the owner's call** (open question 1).

## 5. How to run

```
powershell -File Source/Tools/SinglePlayerBaseline/run_sp_baseline.ps1 -Label <name> [-Runs 3] [-Minutes 12]
python Source/Tools/SinglePlayerBaseline/compare_sp_baseline.py <Root>/<baseline> [<Root>/<candidate>]
```

Root is `Saved/SinglePlayerBaseline`. With one directory the script prints that label's numbers and spread.
A full label (3 scenarios x 3 runs) takes about 2 hours. A run without a result line is repeated once (the
command-line editor's known start-up crash).

## 6. Rules for using it

1. **Re-baseline right before each phase 1 work package**, on the same day and the same build configuration. The
   project changes daily through other sessions; an old baseline would blame their work on multiplayer.
2. **Same conditions**: no other editor rendering, GPU free, nothing else building. `meta.json` shows what ran
   beside it; a baseline recorded next to a busy editor has a wide noise band and hides small regressions.
3. **Never compare Development with Shipping numbers.** For a milestone, run the same scenarios in the packaged
   Shipping test build (the recorder is compiled into it) and keep a separate baseline.
4. `Ger_Berlin` is only loaded, never saved (the map has the skip-worktree flag).
5. A FAIL on "new error kind" is a prompt to read the error, not automatically a bug of the change.

## 7. Results

### Probe (3 minutes per scenario, 1 run, 2026-12-16)

| Scenario | Driver results | Notes |
| --- | --- | --- |
| berlin_soak | soak PASS, recorder PASS | Game thread p50 14-22 ms; ~30 player and ~270 enemy units; 17 missions active |
| berlin_chain | smoke PASS (1,486 error lines), audit PASS, recorder PASS | 17 missions seen, 5 triggers fired; game thread rises 17 -> 39 ms as fights start |
| marder_chain | smoke PASS (1,382 error lines), **audit FAIL**, recorder PASS | `P2_damaged_own_units=37`: the enemy hurt its own units 37 times. Exists **before** any multiplayer work |

The audit failure on the StuG/Marder map is today's behaviour (likely the enemy's own area fire); it is part of the
baseline, so the comparison does not blame a candidate for it. Worth a separate look.

### Baseline `before_phase1_20261216`

Recorded 2026-12-16 10:03-12:00, 3 runs x 12 minutes per scenario, all 9 runs `RTS_SPB RESULT PASS`
(standalone, one player controller). **Not a clean reference:** another session's DebugGame editor ran beside
8 of the 9 runs (two of them beside 4 runs), see each run's `meta.json`. Median (fastest..slowest run):

| Scenario | Game thread p50 ms | Game thread p95 ms | Frame p50 ms | Spread of game thread p50 | Shots | Units alive avg |
|---|---|---|---|---|---|---|
| berlin_soak | 15.8 (13.6..17.0) | 23.3 (18.8..24.7) | 18.1 (13.9..21.5) | 21% | 24,526 (7,089..25,359) | 327 |
| berlin_chain | 17.7 (15.0..20.7) | 23.9 (19.6..25.7) | 20.7 (15.0..22.8) | 32% | 6,919 (5,980..7,640) | 366 |
| marder_chain | 11.9 (11.5..12.1) | 15.3 (14.6..16.1) | 13.0 (12.8..13.3) | 5% | 18,596 (18,428..18,725) | 151 |

What this baseline shows:

- **Berlin timing noise is 21-32% between runs** on a shared PC. With the rule "fail when more than 5% above the
  slowest baseline run", a real 20% slowdown on Berlin could pass. Marder-StuG is tight (5%), so it is the map
  that can catch small slowdowns today. The quiet baseline (`before_phase1_quiet`) must show whether Berlin
  tightens up on an idle PC; if not, Berlin needs more runs or a fixed-step run.
- **`RTS_MCA` is not stable on today's code**: friendly-fire check `P2_damaged_own_units` (Berlin, 41 and 42) and
  `P1_damaged_own_units` (Marder-StuG, 87 and 31) fail in 2 of 3 runs on both maps. The compare script only fails
  a driver result that passed in every baseline run, so this does not block; it also cannot catch a regression
  there. All other mission-chain numbers are stable: Berlin 17 missions, 11 triggers, 8 completed in every run;
  Marder-StuG 2 missions, both completed, mission ends in defeat at 499-593 game seconds (nobody plays P1).
- **berlin_soak run 2 is an outlier**: it took 17.2 real minutes for 12 game minutes, recorded 40 windows instead
  of ~69 and 7,089 shots instead of ~25,000. A second DebugGame process started during it. The soak bot's
  build-up also varies a lot by itself (P1 structures 23..58), so soak activity counts are a weak signal;
  the chain scenarios are the steadier ones (spawned P2 350..378 on Berlin, shots within 2% on Marder-StuG).
- Error-line counts are steady per map (Berlin ~2,500, Marder-StuG ~7,800 per 12 minutes, 3 kinds each).

### Baseline `before_phase1_quiet` (idle PC)

Queued with `run_sp_baseline_when_quiet.ps1`; starts when no Unreal process is left. This one is meant to be the
reference for phase 1. Numbers: to be added.

## 8. Gaps (from the two take-over protection notes)

Not covered by these runs; each needs its own small test before phase 1 touches the area:

- After a take-over closes: HUD visible, input mode restored, camera unlocked, pause lock released. The smoke test
  presses every take-over itself and force-unpauses, so it **hides** restore bugs.
- Camera tours, the cinematic overlay, hold-to-skip: no test.
- `MoveCamera` alone, the camera boundary helpers, view restored to the camera pawn after the heavy-wave and runway
  shots, a mission ending while a take-over holds the screen.
- The mission audit lists camera errors in `summary.md` but does not fail on them: read it by hand.

Details: `InfoTakeover_CameraTour_CinematicOverlay_SinglePlayerProtection_Multiplayer.md` and
`MissionBase_CameraViewBlockers_MovePlayerCamera_SinglePlayerProtection_Multiplayer.md`.

## 9. Open questions

1. How much slower is acceptable? Default: 5% above the slowest baseline run on game-thread time.
2. Should the take-over state tests of section 8 be built now, before phase 1?
3. Should the suite also run a single-player skirmish map (skirmish AI), or is `-SkirmishBreak` enough for that?
