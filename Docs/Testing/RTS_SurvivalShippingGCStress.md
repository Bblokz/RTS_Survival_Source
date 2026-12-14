# RTS_SurvivalShippingGCStress

This Win64 Shipping game target includes the existing map and mission AI runners and adds the RTSGCStress module. Only this target lists the module. Its build rules reject other targets. The unique build environment keeps its engine definitions and objects separate. No startup switch or configuration file enables these tests in the regular game.

## Build and stage

From the project directory in PowerShell, with a matching editor build and source engine, run

```powershell
$Batch = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles'
$Project = "$PWD\RTS_Survival.uproject"
$Maps = '/Game/RTS_Survival/Maps/UnitTests'
$CookMaps = @("$Maps/UT_Nomadics","$Maps/UT_EnemyAI","$Maps/RTS_ToCopySmall",
    "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame",
    "/Game/RTS_Survival/FactionSelection/RTS_FactionSelection",
    "/Game/RTS_Survival/Maps/AA_StartGameTutorial/RTS_GameStartTutorial")
foreach ($Mission in "IntroMission","Berlin","FirstMission","FrozenLake","MarderStugMission","OderWarthe","PripyatMe410","2ndOreMountains") {
    $CookMaps += "/Game/RTS_Survival/Maps/GerMissions/Ger_$Mission"
}
& "$Batch\Build.bat" RTS_SurvivalShippingGCStress Win64 Shipping "-Project=$Project" -WaitMutex
& "$Batch\..\..\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe" $Project -run=Cook -TargetPlatform=Windows "-Map=$($CookMaps -join '+')" "-OutputDir=$PWD\Saved\GCStressCookRoot\Windows" -unattended -nop4 -NoSound -NullRHI
& "$Batch\RunUAT.bat" BuildCookRun "-project=$Project" -target=RTS_SurvivalShippingGCStress -platform=Win64 -clientconfig=Shipping -skipbuild -skipcook -stage -pak -iostore -compressed "-cookoutputdir=$PWD\Saved\GCStressCookRoot" "-stagingdirectory=$PWD\Saved\GCStressStage" -unattended -nop4 -NoCompileEditor -NoCompile
```

Check each exit code before proceeding. A cook made with stale reflected layouts can crash while deserializing Blueprints before the first test. Keep test content and executable together under the dedicated stage.

## Run

```powershell
$Runner = '.\Source\Tools\Debugging\Run-GCStress.ps1'
& $Runner -Suite Unit -Frames 1
& $Runner -Suite All
```

Each suite launches a separate process with its own user directory and log under `Saved/GCStressRuns`. Use `-Stage` for another Windows test stage. The runner checks the exit code, expected summary, nonempty counts, relevant live actor samples, GC markers and failures. Missing results and timeouts fail. Roster warnings and skipped scenarios appear in the underlying summaries. Inspect them for incomplete gameplay coverage.

| Suite | Coverage |
| --- | --- |
| Unit | 20 full purges, both weapon tables and range upgrades, ability entries and subtype lookups, timed behaviour lifetime, reachability and expanding a card with a suppressed ability |
| Profile | First save, backup recovery, team colour, and protection against overwriting unreadable saves in a fresh user directory with Steam disabled |
| Menu | Start menu through faction selection into the intro mission |
| Victory | Berlin victory and return to the start menu |
| Tutorial | Tutorial startup and 150 seconds of gameplay |
| Campaign | 150 seconds per staged mission, requiring the correct destination map |
| Chaos | Random orders, kills, cargo, trenches, expansion, AI and mass destruction on UT_Nomadics with default seed 4219 |
| Crew | Import a damaged engine for each eligible vehicle, start crew repair, collect during the timer, reject duplicate activation and cancel |
| Roster | Spawn, movement, duels, death and nomadic transitions via the training roster |
| Nomadic | Expansion scenarios and the ability command sweep on UT_Nomadics |
| Mission | Enemy mission runner on UT_EnemyAI with ten additional requested GC cycles |
| Skirmish | Skirmish break and recovery on RTS_ToCopySmall |
| Team | Crew and team weapon quality scenarios on RTS_ToCopySmall |

The module collects synchronously at the end of every tenth playable frame by default. Change the interval with `-Frames`. Live checks compare unit, AI and active behaviour state across the same collection without rooting the sampled actors. Catalogue checks cover reflected IDs independently of which units the cooked maps spawn. They do not prove every weapon fired or every ability executed in gameplay.

Use `-Suite Chaos -ChaosSeed 9317` to vary the command sequence. The runner verifies the requested seed on the gameplay map. Timing can still change the outcome.

Add `-StrictMissionAI` to fail a mission, tutorial or menu flow when the strategic AI tries to use a missing decision tree. The default emits a warning because a mission may rely on scripts. Missing constructor assets also produce warnings.

The Campaign group runs Intro, Berlin, FirstMission, FrozenLake, MarderStugMission, OderWarthe, PripyatMe410 and 2ndOreMountains. Each name also works with `-Suite`. The Profile suite deliberately writes wrong-class save fixtures and expects load errors. It refuses to run against existing saves. The map runners count log errors separately from fatal errors and ensures. Review successful runs for nonfatal issues too.

For faster runs, `-Speed 4` accelerates Roster and Nomadic only. To split Roster use `-RosterShards N -RosterIndex I` with each zero-based index. Individual shards may contain only one unit type. Run every shard for full roster coverage.

Use `-Suite Team -FixedTeamStep` to repeat the team quality scenario at the fixed 30 FPS simulation step used by the team weapon quality script. Keep the variable-step result for comparison.
