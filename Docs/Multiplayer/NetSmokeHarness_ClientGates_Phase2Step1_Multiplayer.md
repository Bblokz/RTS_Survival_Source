# URTSNetSmokeSubsystem, run_net_smoke.ps1, client gates 1 and 2 (multiplayer, phase 2 step 1)

Status: written 2026-12-17. The first version compiled and its first run passed (82 s, client connected from the
command line, 5 gate checks PASS). The fixes of the review that followed (net role helper, three more quiet
controller checks, run id, runner hardening, soldiers per squad) are **not built and not run yet**.
Paths relative to `Source/`. Design context: `HostModel_Design_Multiplayer.md` sections 4, 9 and 12.

## 1. What this step adds

1. A fast two-process test: a headless listen-server host and a headless client on one PC, both logging what
   their world holds once a second, and a script that compares the two logs.
2. The first two client gates of design section 4: a client spawns no AI controllers for units and starts no
   target search.

Nothing replicates yet. The test is there to show that **as numbers**, so later steps can drive them to the target.

## 2. How to run

```
powershell -File Source/Tools/Multiplayer/run_net_smoke.ps1 -Label step1
powershell -File Source/Tools/Multiplayer/run_net_smoke.ps1 -Label quick -Seconds 20
```

| Parameter | Default | Meaning |
| --- | --- | --- |
| `-Label` | (required) | Output folder `Saved/Multiplayer/<Label>/` |
| `-Seconds` | 60 | How long both sides log digests after the client is in the map |
| `-Map` | `/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall` | Map the host opens with `?listen` |
| `-SampleDivisor` | 1 | A unit is logged every second when the checksum of its key is a multiple of this. 1 = all |
| `-ClientRendered` | off | Client renders offscreen instead of `-nullrhi` |
| `-JoinerGameController` | off | The joining player keeps the game's own controller class on the host (see 6) |
| `-ExtraHostFlags`, `-ExtraClientFlags` | none | Extra switches as one text: names separated by commas, no spaces, without their leading dash (`-ExtraHostFlags HostVisibilityGrid,Foo=3`) |

Needs a Development editor build. Run time = host map load + client map load + `-Seconds` + about 15 s.

What the script does:
0. Deletes the label's old logs and results; stops with `reasons=old_file_in_use` (exit code 2) when one cannot be
   deleted, because a process of an earlier run still holds it. Makes a run id (`-NetSmokeRunId=<guid>`), which both
   processes echo in `HOST_LISTENING`, `CLIENT_IN_MAP` and `RESULT`; the script accepts only lines with its own id.
1. Asks the system for a free UDP port (binds port 0 on 127.0.0.1, reads the port, closes the socket).
2. Starts the host: `<Map>?listen -game -port=<port> -RenderOffscreen -unattended -nosound -NetSmokeHost`,
   own `-abslog`.
3. Waits for the host's line `RTS_NET_SMOKE HOST_LISTENING`. The host logs it when the world is a listen server,
   its player controller exists and 5 s of game time have passed (the match was started and unpaused). The port
   the client gets is the one in the engine's own line `IpNetDriver listening on port N`, because the engine may
   bind a later port when the asked one was taken.
4. Starts the client: `127.0.0.1:<port> -game -nullrhi -unattended -nosound -NetSmokeClient`, own `-abslog`.
5. Waits until both processes have ended by themselves (each quits 2 s after its RESULT line) or a time limit
   passes. Then, in a `finally` block that also runs when the script is interrupted, stops **only** the two
   processes it started that still run, each with the processes it started itself (`taskkill /PID <pid> /T /F`).
6. Writes `results.txt`, `errors_host.txt`, `errors_client.txt`, runs `compare_net_smoke.py` (writes
   `compare.txt`) and prints `RTS_NET_SMOKE RUNNER RESULT PASS|FAIL`.

**What the runner's PASS means** (exit code 0): both sides logged RESULT PASS with this run's id, both processes
ended with exit code 0, none had to be stopped, the client logged at least `Seconds - 2` digests and the host's last
digest held units. It says the harness ran and the gate checks held. It does **not** say the client's view is right;
`compare.txt` says how wrong it is. `RTS_NET_SMOKE RUNNER WARNING host_fired_no_shots` is printed when the host's
weapons fired nothing, because the check `gate2_no_weapon_fired_on_client` then proves nothing.

The host keeps running 35 s past the client's run length (the client may start its run up to 20 s after it is in the
map) and ends 3 s after the client has left, so the client always ends first.

Both processes get `-NoTimeouts -multihome=127.0.0.1 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate`, as the
spike's launcher did.

## 3. The lines and what each number means

Every line starts with `RTS_NET_SMOKE`. In `results.txt` each is prefixed `host: ` or `client: `.

| Line | When | Content |
| --- | --- | --- |
| `HOST_LISTENING` | host, once | Port, map, game mode, controller class joining players get |
| `CLIENT_JOINED` | host, once | The client's controller exists on the host; the host's run starts here |
| `CLIENT_IN_MAP` | client, once | The client's world is a client world; the client's run starts here |
| `DIGEST` | both, every second | Totals of the world (table below) |
| `COUNT` | both, every second, per owner | Units of that owner per kind: vehicle, building (nomadic vehicle), aircraft, soldier, squad (squad controller), bxp, other (anything else with an RTS component and health) |
| `UNIT` | both, every second, per sampled unit | Key, class, kind, origin, owner, position, yaw, speed, health, alive, hidden, has a controller, replicates, and for a squad the soldiers its controller holds (`soldiers`, -1 for other kinds) |
| `CLASS` | both, at the end, per actor class | How many actors of the class exist, split by origin, and how many are marked as replicating |
| `LOG` | both, at the end, per log category | Errors and warnings that category wrote since the world was created (up to 40 categories) |
| `CHECK PASS/FAIL` | client, at the end | The gate checks of section 4 |
| `NOTE` | both | Network failures, the client leaving, how many map units moved |
| `RESULT PASS/FAIL` | both, once | PASS = the run came to its end and no check failed. Carries the last digest's unit numbers, error, warning and ensure totals and the shot count |

**Unit key.** `M:<actor name>` for an actor loaded with the map (same name in both processes). `N:<net id>` for an
actor that arrived through replication, or that the host has sent to the client. `L:<class>#<n>` for an actor only
this process knows; L keys do not match between processes and are never sampled, only counted.

**Origin.** `map` = loaded with the map and simulated by this process. On the client that is a **second copy** of
the host's actor. `replicated` = the host drives it (client only). `local` = spawned by this process at runtime; on
the client the host knows nothing of it.

`DIGEST` fields:

| Field | Meaning | Target on the client |
| --- | --- | --- |
| `t` | `FPlatformTime::Seconds()`, the same clock in both processes on one PC; pairs host and client samples | |
| `wt` | World time of this process | |
| `actors`, `pawns` | All actors / pawns in the world | Close to the host's |
| `possessed_pawns` | Pawns with any controller | 1 (the client's own spectator) |
| `ai_controllers` | AI controller actors | 0 (gate 1) |
| `nav` | A navigation system exists | 0 (gate 1) |
| `units` | Units of all kinds | = host |
| `units_map` | Units that are the client's own copies of map actors | 0 |
| `units_replicated` | Units the host drives | = host's `units` |
| `units_local` | Units this process spawned itself (soldiers of the client's own squad copies, ...) | 0 |
| `units_with_controller` | Units that have a controller | 0 (gate 1) |
| `sampled`, `truncated` | UNIT lines of this digest; truncated = more than 200 were due (raise `-SampleDivisor`) | |
| `map_units_moved` | Map units further than 1 m from where they stood in the first digest | Not a check: copies still fall and settle by physics |
| `weapons`, `shots` | Weapon objects found, and rounds that left their magazines since the run began | shots 0 (gate 2) |
| `net_bytes`, `channels` | Bytes sent to the client (host) or received (client), open channels | |

`compare.txt` puts host and client side by side: the last digest, units per owner, which sampled keys exist on
one side only, how far the client's view of a shared unit is from the host's (position, yaw, health, alive, hidden,
owner), the soldiers each side holds per squad key (the number the "no soldier spawn on a client" step must bring
to the host's), actor classes whose counts differ or that the client spawned itself, errors per log category and the most
frequent client error texts.

### Expected first run (nothing replicates yet)

- `units_replicated=0` on the client. All its units are `map` copies or `local` spawns.
- Shared `M:` keys exist (map-placed vehicles and squad controllers) but they are two separate simulations:
  health "differs" as soon as the host's units fight, position drifts.
- Soldiers are `local` on both sides (each side's squad controller copies spawn their own), so they appear in
  `COUNT` and `CLASS` only.
- `ai_controllers=0`, `nav=0`, `units_with_controller=0`, `shots=0` on the client; the host has all of them.
- Thousands of client errors (the spike counted about 12,000 in about 85 kinds): no `ACPPController` on the
  client, laser weapon setup, optimizer, spatial voice lines. With gates 1 and 2 the path-finding and
  "failed to cast SpawnedController" groups should be gone.
- Owner and health of map copies come from the Blueprint defaults, not from the host.

## 4. Client gates made

A gate is the test `FRTSNetRole::GetIsConnectedClient` (`RTS_Survival/Game/Net/RTSNetRole.h`): the world has a
net driver **and** its net mode is `NM_Client`. In a standalone game it is one pointer test that fails.

**Why not `IsNetMode(NM_Client)` alone.** `NM_Client` does not mean "connected to a host". A world without a net
driver derives its net mode from where it is about to go (`UWorld::InternalGetNetMode` ->
`AttemptDeriveFromURL`): a standalone world reports `NM_Client` from the moment a join is asked for (pending net
game or next URL with a host) until the host's map is loaded, and a world that plays a replay reports the replay's
mode. A bare net-mode gate would therefore switch rules off in a single-player world that is about to join, or in
a replay. The reverse case: while a client's world is torn down its net driver is already gone and the world
reports `NM_Standalone`; the gates are open there, as they are with a bare net-mode test. Nothing in these gates
runs during teardown (they sit in spawn, BeginPlay and order paths), but later gates in EndPlay paths must not rely
on either test.

| Gate | File | What it does on a client |
| --- | --- | --- |
| 1 | `RTS_Survival/Units/Squads/SquadUnit/SquadUnit.cpp` `ASquadUnit::PostInitializeComp_SetupAISquadUnit` | Does not spawn and possess an `AAISquadUnit` when the soldier has no controller |
| 1 | same file, `ASquadUnit::GetAISquadUnitChecked` | Returns null without the error report and without the repair spawn |
| 1 | `RTS_Survival/Units/Tanks/TankMaster.cpp` `ATankMaster::RepairAIControllerReference` | Returns false at once (the engine spawns no default controller on a client, so the repair could only report a failed cast) |
| 1 (quiet) | `RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.cpp` `ATrackedTankMaster::GetIsValidAITankController` | Returns false without the "AITankController not initialised" report, which a client would write on every call |
| 1 (quiet) | `RTS_Survival/Resources/Harvester/Harvester.cpp` `UHarvester::GetIsValidAIController` | Returns false without the "AI controller is not valid in Harvester" report |
| 1 (quiet) | `RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp` `ANomadicVehicle::GetIsValidAINomadicVehicle` | Returns false without the "AINomadicVehicle not initialised" report |
| 2 | `RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.cpp` `UGameUnitManager::Initialize` | Does not create `FGetAsyncTarget`, so its thread never starts. `RequestClosestTargets` then takes its existing "no processor" path: the callback is called inside the call with no targets. All six target requesters go through that function |

Condition in all seven: `FRTSNetRole::GetIsConnectedClient(*this)`. The three "quiet" rows change no behaviour
on a client beyond the missing error line: the functions returned false there already.

What a client's requesters do with the immediate empty answer:
- Four keep a "search pending" flag that they set before the request and clear in the callback
  (`CPPTurretsMaster.cpp` `GetClosestTarget`, `HullWeaponComponent.cpp` `GetClosestTarget`,
  `InfantryWeaponMaster.cpp`, `StandaloneTurret.cpp` `RequestClosestTargets`). On a client the flag is cleared
  inside the call, so each of them asks again on every search tick and gets the empty answer again. None asks again
  from inside its callback, so there is no recursion; the cost is one function call per search tick.
- Two keep no flag (`RTSTargetAcquisition.cpp` `RequestAttackMoveTarget` and `SearchForClosestTarget`); their
  callbacks run inside the call with nothing to do.
- The strategic AI (`RequestStrategicAIRequests`) gets an empty result batch inside the call and processes it as
  "nothing found" (`EnemyStrategicAIComponent::OnStrategicAIResultsReceived`); see section 5.

What the engine already does for gate 1 (nothing to change): `APawn::SpawnDefaultController` returns on a client
(`Pawn.cpp:361`), auto-possession is skipped on a client (`Pawn.cpp:145`), and no navigation system is created on a
client (`bAllowClientSideNavigation=False` in `Config/DefaultEngine.ini`). So the five `SpawnDefaultController`
call sites of the game (`RTSAsyncSpawner.cpp:602,979`, `RTSUnitOwnerSpawning.cpp:139`, `SovietAirSupplyPad.cpp:371`,
`GlobalAbilityHelpers.cpp:79`) need no gate.

Every `M_AISquadUnit->` use was read: all sit behind `GetIsValidAISquadUnit()` or `IsValid(M_AISquadUnit)`
(`StartPlannedMoveFromNearestNavigableLocation` through its only caller), so a null controller is not dereferenced.

Checks the client makes (CHECK lines): `gate1_no_ai_controllers`, `gate1_no_unit_has_a_controller`,
`gate1_no_navigation_system`, `gate2_no_weapon_fired_on_client` (means little when the host's `shots` is 0 too),
`gate2_target_request_answered_without_search` (the client asks `RequestClosestTargets` for targets in a huge radius
and must be answered inside the call with none).

## 5. Found but not made

| Where | What | Why not |
| --- | --- | --- |
| `GameUnitManager.cpp` `UGameUnitManager::Initialize`, the timers below the gate | `UpdateActorData` still builds a target snapshot every interval on a client and drops it; `UpdateDetailedActorData` returns early | Harmless waste. Gating the timers would also stop `CleanupInvalidActorReferences`, which the client still needs |
| `GameUnitManager.cpp` `RequestStrategicAIRequests` | Answered inside the call with an empty result batch on a client (existing "no processor" path), which the enemy AI then processes as a real answer | The requester is `Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp:2185`; the enemy AI must not run on a client at all, and `Enemy/` is in use by another session. Proposed: the enemy controllers do not start their timers when `FRTSNetRole::GetIsConnectedClient` |
| `Units/SquadController.cpp` (in use by another session) | A map-placed squad controller on the client spawns its own soldiers and gives them orders. `GeneratePaths` setup (about line 1998-2012) fails on the client with "no navigation system" | This is gate 5 (no duplicates), and the file may not be touched. Proposed: `ASquadController` spawns no soldiers when `FRTSNetRole::GetIsConnectedClient`; later it is the replicated carrier of the soldier array |
| Direct target sources that do not use `RequestClosestTargets`: AOE sweeps (`Utils/AOE/FRTS_AOE.cpp`), `MedicComponent`, `AOEBehaviourComponent` | Still run on a client | They are damage/heal paths, covered by gates 3 and 6 |
| Search timers of turrets, hull weapons, infantry weapons, standalone turrets | Still tick on a client and get an empty answer each time | Cheap; stopping them is part of "weapons are puppets" later |
| Vehicle physics | Map copies still simulate Chaos on the client | Design: client vehicles become kinematic when they replicate |
| `Units/Aircraft/AircraftMaster/AAircraftMaster.cpp` (in use by another session) | Not read: whether aircraft move without a controller | Check when the file is free |

## 6. Test scaffolding that a later step must replace

- **Joining players are plain spectators.** On `HOST_LISTENING` the host sets, on the running game mode instance,
  `PlayerControllerClass = APlayerController`, `HUDClass = AHUD` and `bStartPlayersAsSpectators`. Without it a second
  `ACPPController` would begin play on the host, which nothing supports yet. `-JoinerGameController` switches this
  off, to measure what the game's own controller does. The client therefore has no `ACPPController`, which causes
  many of its errors; that is the truthful state today.
- **Nothing is spawned.** The test only watches what the map holds. A later step that replicates units will want
  the host to spawn a known set (the spike's `BuildSpawnPlan` is the model).
- The host starts the match as the other map tests do (`UPlayerStartGameControl::PlayerStartedGame`, force unpause).

## 7. Single-player: where the new code is switched off

| Code | Condition that is false in a standalone game |
| --- | --- |
| `URTSNetSmokeSubsystem` and everything it calls (world reader, log counter) | `ShouldCreateSubsystem` returns true only with `-NetSmokeHost` or `-NetSmokeClient` on the command line; compiled to stubs when `RTS_WITH_MAP_TESTS` is 0 (Shipping) |
| Two hunks in `SquadUnit.cpp` | `FRTSNetRole::GetIsConnectedClient(*this)`, inside the existing `!IsValid(M_AISquadUnit)` branch (not reached while the soldier has its controller) |
| One hunk in `TankMaster.cpp` | `FRTSNetRole::GetIsConnectedClient(*this)`, first line of the repair function (only reached when the tank's controller reference is invalid) |
| One hunk each in `TrackedTankMaster.cpp`, `Harvester.cpp`, `NomadicVehicle.cpp` | `FRTSNetRole::GetIsConnectedClient(*this)`, after the existing "is valid" test and before the error report (only reached when the controller is missing, which is an error in single player and still reported there) |
| One hunk in `GameUnitManager.cpp` | `not FRTSNetRole::GetIsConnectedClient(*this)` around the creation of the processor, once at BeginPlay. No test was added to the per-request path |
| The smoke subsystem's client side | Starts its run only when `FRTSNetRole::GetIsConnectedClient(World)`: the start-up world, which reports `NM_Client` while the join is pending, never counts as "in the map" |

`GetIsConnectedClient` is false in every standalone world, also one that is about to join a host, because such a
world has no net driver.

Before-copies of the six edited files: scratchpad `p2s1_before/` of the session that wrote this.

## 8. The spike module against the game module

`Source/RTS_NetSpike` and `Source/Tools/NetSpike` are untouched and still work as before.

| | Spike (`RTS_NetSpike`) | This step (`RTS_Survival/Game/Net/Smoke`) |
| --- | --- | --- |
| Loaded | `-ExecCmds="Module Load RTS_NetSpike"`, editor target only | World subsystem of the game module, created by a switch; no map-test code in Shipping |
| Start | Both start on `/Engine/Maps/Entry` and travel from code | Map and address on the command line (`<Map>?listen`, `127.0.0.1:<port>`) |
| Replication | Switches stock replication on per spawned unit from outside | Switches nothing on: reports what the game replicates by itself |
| Units | Spawns 100 vehicles, 100 squads, 40 buildings and orders them | Watches the map's own units |
| Output | CSV samples 10 times a second, bandwidth and CPU stats, analysed by `analyse_net_battle.py` | Log lines once a second, compared by `compare_net_smoke.py` |
| Still only in the spike | Bandwidth per phase, host replication time, net emulation (delay, loss), rate caps, shot statistics per weapon class, the client-orders-a-tank test (`UNetSpikeRunner`, `ANetSpikePlayerController`) | |
| Moved over | Joiners as spectators, start and unpause of the match, pairing by net id and a shared clock, the magazine-drop shot count, counting client errors, modal dialog suppression | |

## 9. Not verified

Shown by the first run: the host boots straight into `<Map>?listen` and the client connects from
`127.0.0.1:<port>` on the command line.

The review fixes were not compiled or run. Open points:
- Whether both processes end with exit code 0 after `RequestExitWithStatus`; the runner now demands it.
- Whether the world subsystem ticks in the client's start-up world before the host's map is loaded. If not, a client
  that never connects logs no RESULT line and the script reports `no_client_result_line` at its time limit.
- Callers of `ATankMaster::GetIsValidAIController` in ability components (`TankAimAbilityComponent.cpp:87,112`,
  `FlareAimAbilityComponent.cpp:145,170`, `RifleGrenadeVolleyAimAbilityComponent.cpp:346,366`) were not read for
  reports of their own; they run on orders, which a client does not give yet.
- Whether `RTS_ToCopySmall` holds hostile units in range of each other. If the host's `shots` stays 0 the
  `gate2_no_weapon_fired_on_client` check says nothing; the direct request check still does.
- The difficulty picker: the spike clicked it on the host, the other map tests on this map do not. If the host never
  reaches `HOST_LISTENING`, look there first.
