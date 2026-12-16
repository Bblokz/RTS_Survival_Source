# Phase 0 spike results: UNetSpikeBattleRunner, stock replication of vehicles, soldiers and buildings (multiplayer)

Status: measured 2026-12-15. Throwaway code in `Source/RTS_NetSpike` (editor-only module) and
`Source/Tools/NetSpike`. No class, Blueprint, map or config of the game was changed.
Design context: `HostModel_Design_Multiplayer.md` section 13.

## 1. What was run

- Host and client as two processes on one PC (loopback), Development editor build, map `RTS_ToCopySmall`.
  Host renders offscreen at 640x360 (fog needs a renderer); client has no renderer.
- Per player: 50 vehicles (5 types), 50 squads (4 types), 20 buildings asked. Spawned in total:
  **100 vehicles, 450 soldiers, 36 buildings = 586 replicated actors** (4 buildings of one type have no class).
  Player 1 German, player 2 Soviet; both use German building types.
- Replication switched on per spawned actor at runtime: `SetReplicates`, `SetReplicateMovement`, always relevant.
  Squad controllers are **not** replicated. Nothing is dormant, filtered or compressed beyond what Unreal does.
- Connection cap raised from Unreal's default 100,000 bytes/s to 4,000,000 so the real demand shows.
  Server network tick rate left at the default 30 Hz.
- Phases (seconds): idle without client 10, march without client 24, client joins, idle 15, march at 20 updates/s 24,
  march at 10 updates/s 24, march with 50 ms added delay 24, march with 150 ms delay and 2% packet loss 24, fight 60.
  March = every vehicle and squad walks 30 m sideways and back. Fight = everyone attack-moves to the centre.
- Both processes write every unit's position, facing, speed, health and hidden flag 10 times per second with the
  same clock; units are paired by their network id.

Three full runs (run 3 in section 2.1):
- **Run 1**: game as it is. Output `Saved/NetSpike/battle_full1`.
- **Run 2**: `-NetSpikeNoOptimizer`, the host's `URTSOptimizer` switched off on all 586 units, so the host ticks
  every unit at full rate regardless of its camera. Output `Saved/NetSpike/battle_full2_nooptimizer`.

Run again:
`Source/Tools/NetSpike/run_net_battle_spike.ps1` (add `-ExtraHostArguments '-NetSpikeNoOptimizer'` for run 2), then
`python Source/Tools/NetSpike/analyse_net_battle.py <output directory>`.

## 2. Bandwidth, host to one client (KB/s; 1 KB = 1000 bytes)

| Phase | Run 1 avg | Run 1 peak | Run 2 avg | Run 2 peak |
| --- | --- | --- | --- | --- |
| Join burst (first 8 s) | 280 | 1,094 | 248 | 922 |
| Idle, most units standing | 39 | 40 | 34 | 42 |
| March, 20 updates/s | 55 | 62 | **89** | **133** |
| March, 10 updates/s | 38 | 46 | 59 | 91 |
| March, 20/s, +50 ms delay | 53 | 62 | 86 | 134 |
| March, 20/s, +150 ms, 2% loss | 54 | 63 | 89 | 134 |
| Fight | 38 | 62 | 60 | 126 |

Join burst total: about 2.1-2.3 MB.

Reading:
- **These are movement numbers only.** The spike sends positions and facing. It sends no shots, no damage, no
  deaths and no health, so the fight row is a **floor**, not a ceiling: combat traffic is unmeasured.
- **Run 2 is the honest number.** In run 1 the host only moved its soldiers about twice a second (see section 4),
  so they had little to send.
- With ~325 units moving out of 555, stock replication needs **~90 KB/s average and ~135 KB/s peak** (about
  1.1 Mbit/s peak) for one client. That is over Unreal's default 100 KB/s cap, so the cap must be raised or the
  data made smaller.
- Halving the update rate saves about a third, not half.
- **Idle is not free with stock replication**: 34-39 KB/s while 6 vehicles and 24-84 soldiers were moving. Which
  actors sent that was not measured (a per-actor network profile would tell). The design's "idle units cost nothing"
  will not come for free; it needs dormancy or an own movement format.
- Delay and packet loss do not change the amount sent.
- No saturation with the raised cap except during the join burst.

### 2.1 Run 3: Unreal's default connection settings (`-RateCap 0`, optimizer off)

Output `Saved/NetSpike/battle_full3_defaultcap`. Connection speed reported by the host: 100,000.

| Phase | Sent avg / peak KB/s | Soldiers avg / 95% cm | Vehicles avg / 95% cm |
| --- | --- | --- | --- |
| Join (8 s) | 20 / 30 (167 KB in total, against ~2 MB uncapped) | | |
| March, 20/s | 18 / 23 | 160 / 1,186 | 94 / 309 |
| March, 10/s | 18 / 26 | 148 / 1,117 | 93 / 327 |
| Fight | 16 / 25 | 66 / 397 | 69 / 361 |

Reading:
- With default settings the host sent only **~18-25 KB/s**, far less than the 100 KB/s the setting suggests and
  about a fifth of what the scene needs. **Which limiter did this was not identified** (the spike's saturation
  counter stayed at 0); it must be found before trusting any default.
- The result is what a starved connection looks like: half the soldier samples are still within 5 cm, but one in
  twenty is 11 m or more off and facing errors reach 180 degrees; vehicles trail by ~350 ms.
- So the defaults are not usable for this unit count; the connection settings are part of the work.

## 3. How far the client's view is from the host (run 2, moving units, position in cm)

| Phase | Vehicles avg / 95% | Soldiers avg / 95% | Client's view behind by |
| --- | --- | --- | --- |
| March, 20/s | 13 / 38 | 5 / 12 | ~0 ms |
| March, 10/s | 14 / 39 | 5 / 12 | ~0-20 ms |
| March, +50 ms | 17 / 46 | 35 / 51 | ~80 ms |
| March, +150 ms, 2% loss | 26 / 75 | 85 / 102 | ~160-180 ms |
| Fight | 12 / 38 | 6 / 12 | ~0 ms |

After removing the delay the leftover error is about 6 cm for soldiers and 5-13 cm for vehicles in every phase.
Standing units: 0-6 cm. Buildings: 0. Facing error: 1-3 degrees for vehicles (peaks of 10-20 degrees with 150 ms
delay); soldiers mostly under 1 degree with short spikes while turning.

Reading: **position sync is good enough for an RTS with stock replication, even at 10 updates/s and with 150 ms of
delay.** The error under delay is simply speed times delay. Rare outliers of several metres appear (unstuck
teleports, units that died).

Caveat: in run 2 the client ran at only ~12 frames per second (section 5), so its samples are coarse.

## 4. Finding: the camera-keyed optimizer breaks the client's view of soldiers

Run 1 showed soldiers on the client ~110 cm away from the host's position (95%: 220 cm), sometimes facing the
opposite way, with no delay explaining it. Cause, confirmed in the host's own samples: **78% of the samples of a
"moving" host soldier had exactly the position of 100 ms earlier** (vehicles: 0%). The host's camera was not looking
at the armies, so `URTSOptimizer` ticked soldier movement only a few times per second. The host's soldiers move in
jumps; the client smooths between them.

With the optimizer off (run 2) the soldier error fell from ~110 cm to ~5 cm.

Cost of switching it off, host frame time while marching **without** a client: 18.4 ms -> 40.7 ms (Development
build, 586 units, all in motion). So the optimizer more than halves host CPU in this scene. This supports decision
D7 (key the optimizer on both players' views) and shows why "off everywhere" would be expensive.

## 5. CPU

| | Run 1 | Run 2 (optimizer off) |
| --- | --- | --- |
| Host frame, march, no client | 18.4 ms | 40.7 ms |
| Host frame, march 20/s, with client | 19.7 ms | 48.7 ms |
| Of which Unreal's replication time per frame | 0.9 ms | 2.0 ms |
| Host frame, fight | 30.2 ms | 48.3 ms |
| Client frame, average (no renderer) | 23.9 ms | 27.5 ms |

Reading:
- Replicating 586 actors costs the host about 1-2 ms per frame of measured replication time. The whole frame got
  1-8 ms longer with a client attached; the two march phases are not identical scenes, so treat that as a range.
- **The client costs about as much as a host that draws nothing: 24-27 ms per frame.** (An earlier version of
  this note said 44-79 ms; that average wrongly included loading hitches.) See 5.1 for where it goes.
- Numbers are from a Development editor build with offscreen rendering on one PC that ran both processes; a
  packaged build on two PCs will differ.

### 5.1 Where the client's frame goes (profiled 2026-12-15)

Unreal's CSV profiler on the client, 2,500 frames with ~550 units present, average frame 20.8 ms. Output
`Saved/NetSpike/battle_profA` (as is) and `battle_profB` (error reports reduced to one log line, `-NetSpikeQuietErrors`).

| Game-thread part | ms per frame | Share |
| --- | --- | --- |
| Physics | 6.0 | 29% |
| Animation (450 soldier skeletons) | 5.1 | 25% |
| Character movement (soldiers) | 3.6 | 17% |
| Actor ticks (game code) | 2.6 | 13% |
| Other world tick, timers, queues | ~1.9 | 9% |
| Receiving network data + notifies | 0.6 | 3% |

- **The errors are not the cause.** With cheap error reports the profiled frame was the same (20.8 ms both); over
  the whole run 23.0 against 25.5 ms, so at most ~10%.
- **The network is not the cause either**: 0.6 ms.
- The client is slow because it **simulates and animates every unit itself**: full physics for vehicles and
  capsules, a full animation update for every soldier, and character movement for every soldier.
- Nothing throttles it: `URTSOptimizer` fails on the client ("Failed to set player controller for URTSOptimizer"),
  so no unit is ever slowed down or skipped, on screen or off.
- What a real client should do: no physics simulation for replicated units (kinematic bodies), a cheap movement
  mode for soldier proxies, the optimizer working from the client's own camera, and no game ticks on proxies.
- Not measured: the same breakdown on the host, and a client with a renderer.

## 6. What breaks on the client (the to-do list for the client gates)

Client log: **about 12,000 error lines in ~85 kinds** per run (host: ~540 in ~40 kinds). Largest groups:

| Lines | Message | Meaning |
| --- | --- | --- |
| ~5,400 | No laser beam system was set up for the laser weapon | Client copies set up and run weapons |
| ~1,400-2,400 | No valid controller found for spatial voice line player | Units look for the game's player controller |
| ~830 | Move to self path finding failed | Client copies try to path-find |
| ~1,400 | No navigation system / no agent config / no nav data for pawn | Client has no navigation |
| ~590 | Failed to set player controller for URTSOptimizer | Same controller assumption |
| ~140 | Failed to cast RTSPlayerController to ACPPController | Joining player has another controller class |
| ~140 | Failed to cast SpawnedController to AITankMaster | Client copies spawn AI controllers |
| many | Variable found uninitialised in soldier / weapon objects | Initialisation that only the host path does |

Other observations:
- **Fog hides units on the client through the replicated hidden flag**: 54-62% of all unit samples were hidden on
  the client. Checked per sample: before the fight the client's hidden flag equals the host's in 100% of samples
  (all of player 1's units shown, all of player 2's hidden); in the fight 97-99.7%, the rest being the network
  delay. So the client shows exactly the host player's fog. Hiding must leave the replicated `bHidden` path.
- **Owner is not replicated**: player 2's buildings read as player 1 on the client (Blueprint default).
- **Health does not sync, and does not even start equal**: the client's soldiers show 100 where the host has 160,
  buildings 3,200 against 7,200 (the host applies values at spawn that the client copy never gets). Vehicles start
  equal (960 / 960) and drift apart once damage starts: 15-17% of fight samples differ.
- The client also keeps its own 24 map-placed units (local copies).
- No crash in four runs.

## 7. What this means for the design

1. **Movement bandwidth is not the blocker for two players.** A heavy scene (555 units, most moving) needs
   ~1.1 Mbit/s peak for movement with no optimisation at all. Combat events come on top and are unmeasured. The
   planned measures (squad arrays, dormancy, visibility filter) make room for them.
2. **The default connection settings are not usable** (run 3: ~18-25 KB/s got through, soldiers up to 11 m off).
   Find the limiter and raise it.
3. **The join burst** (~2 MB, ~1 MB/s peak) needs a loading phase before the match starts.
4. **Position sync works** with stock movement replication; 10 updates per second is enough.
5. **The optimizer must know both views** (D7) before any client plays; it is the difference between 5 cm and
   110 cm soldier error, and it is worth ~20 ms of host frame time in this scene.
6. **Client gates are the big job**, as expected: the error list above is the first inventory.
7. Not measured: fire events, health and death sync, turret facing, real internet, a packaged build, two PCs,
   more than one client, a client with a renderer.

## 8. Limits of these numbers

- Run 2 is an upper bound for **movement** traffic only; run 1 understates soldier traffic. Neither contains
  combat traffic.
- The host ran at 20-25 frames per second in run 2, so "20 updates/s" was close to every frame.
- Armies stood 100 m apart and some long-range fire started during the march phases (unit counts fell by a few
  percent before the fight).
- Loopback has no real latency or loss; the delay and loss phases use Unreal's built-in emulation on the host's
  outgoing packets only.
