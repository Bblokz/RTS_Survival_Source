# Architecture: host-authoritative vs deterministic lockstep (multiplayer research)

Status: research notes, 2026-12-15. No code was changed. Paths are relative to `Source/RTS_Survival/` unless stated.
Evidence was gathered by five read-only code sweeps; Blueprint defaults could not be read (editor bridge was down).

Companion notes (same folder):

- `VehiclePhysics_InfantryMovement_Navigation_Multiplayer.md`
- `WeaponsTargeting_Damage_Multiplayer.md`
- `FowManager_FowComp_Visibility_Multiplayer.md`
- `PlayerIdentity_Orders_Economy_Multiplayer.md`
- `EnvironmentDestruction_Walls_Cover_Multiplayer.md`
- `EnemyAI_Skirmish_Abilities_Buildings_Multiplayer.md`

## 1. The two models

Both models need **no rented servers**: one player's PC is the host in either. So the "no servers" wish does not
choose between them.

| | Deterministic lockstep | Host-authoritative (listen server) |
| --- | --- | --- |
| What travels | Only player orders | Orders up to the host; unit state and events down to clients |
| Who simulates | Every PC runs the full game and must get bit-identical results | Only the host runs the game rules; clients show what the host says |
| Bandwidth | Tiny, independent of unit count | Grows with unit count (see section 4) |
| What may differ per PC | **Nothing that can ever feed back into gameplay** | **Everything that is not sent**: all looks, debris, shaders, sounds |
| Failure mode | Desync: games silently drift apart, very hard to debug | Lag or jitter on clients; host has zero latency |
| Cheating | Map hack possible (every PC knows everything) | Host can cheat; clients only know what is sent to them |
| Host leaves | Others could continue | Match ends (host migration is a separate big job) |

## 2. Why lockstep does not fit this codebase

Lockstep needs every PC to compute the same floats in the same order. The current simulation is built on things
that do not do that:

1. **Vehicles are Chaos rigid bodies pushed by forces** on the physics thread at 100 Hz
   (`Units/Tanks/TrackedTank/TrackPhysicsMovementComp/TrackPhysicsMovement.cpp:113,511,573`;
   `Config/DefaultEngine.ini:524-525`). The Chaos contact solver is not bit-identical across CPUs.
2. **Infantry use the stock CharacterMovementComponent** with a variable frame time (`ASquadUnit` is an `ACharacter`).
3. **The navmesh rebuilds tiles at runtime on worker threads** (`RuntimeGeneration=DynamicModifiersOnly`, ini:241),
   so the frame a path changes on differs per PC.
4. **Target search runs on a thread that sleeps 0.1 s of wall-clock time**
   (`Game/GameState/GameUnitManager/GetTargetUnitThread/GetAsyncTarget.cpp:58`).
5. **Fog of war comes back from the GPU** and decides what weapons may shoot (`Utils/FunctionLibary.cpp:417-434`).
6. **The optimizer changes tick rates from the local camera** (`RTSComponents/RTSOptimizer/RTSOptimizer.cpp:352-388`),
   and unseen soldiers are teleported to their goal (`SquadUnit.cpp` `PlaceUnseenUnitOnPlannedPosition`, ~1559).
7. **Units, weapons and buildings spawn after async asset loads** (49 files), so spawn order follows disk speed.
8. **Roughly 150 gameplay rolls use the unseeded global `FMath` stream**, shared with cosmetic rolls.
9. **245 `TActorIterator` / `GetAllActorsOfClass` sites** and pointer-keyed maps whose order follows spawn history.

Fixing this means replacing vehicle physics, infantry movement, nav rebuilds, targeting, fog, timers and spawning
with fixed-step deterministic versions. That is a rebuild of the simulation, and afterwards every new feature
must be written desync-safe. Verdict: **not recommended**.

Important for the "some parts can be exempt" idea: in lockstep a part is only exempt if it can **never** feed back
into gameplay. The sweeps found many "visual" things that do feed back today (tossed turrets regain collision where
physics dropped them, apartment debris moves cover, wall holes change breach damage). In lockstep each of those is a
desync source. In the host model they are harmless.

## 3. Recommendation: host-authoritative, with "agreed events, local looks"

One player hosts (Unreal listen server). The host runs the game exactly as single-player runs today: Chaos
vehicles, navmesh, AI, targeting thread, timers. Clients do not simulate rules; they receive:

- **State**, at a low rate: unit position/rotation/velocity, turret yaw, health, squad membership, building state.
- **Events**: shot fired (after dispersion), hit result, unit died, prop X crushed, wall segment breached,
  gate opened, building finished, research done.

Everything else is rebuilt locally from those and may differ per PC. This gives the exemptions asked for, and more:

| Asked for | Verdict under the host model |
| --- | --- |
| Fog of war local | Rendering, minimap and hiding of actors: local. The **visibility query used by targeting** must run on the host per player. See the fog note. |
| Mission logic not deterministic | Fine; missions stay single-player. Note skirmish reuses `AMissionManager` for the end screen. |
| Procedural wall shaders local | Yes. Host sends the impact point; each PC draws its own hole. |
| Drive-over breakage looks different | Yes. Host sends "prop N broke"; fall direction, debris and sound are local. |
| Also free | Ragdolls, corpses, wreck debris, decals, craters, muzzle and impact VFX, sounds, landscape deform, camera shake, animations, the optimizer (on clients it becomes cosmetic-only). |

Costs of this model, stated plainly:

- The host has no latency; clients feel their ping on every order (a move order starts ~50-150 ms late).
- The host can cheat; a client cannot easily.
- If the host quits, the match ends.
- The host PC carries the full simulation plus the cost of sending state.
- Clients must be able to run **without** nav, AI or rules (the spike logged ~250 errors from client-side copies of
  map units trying to path; `RTS_NetSpike`).

### 3.1 Work that only the host model needs (not sized)

The lockstep list in section 2 is concrete; this list is the matching cost on the host side. None of it has been
sized yet, and it is large.

1. **Clients must not run game rules.** Today every class starts timers, ticks, spawns and deals damage on its own.
   On a client each of those must be switched off or made cosmetic (authority checks in nearly every gameplay
   class and component). Only skirmish AI components check `HasAuthority()` today (8 sites).
2. **Blueprints run on clients too.** 724 Blueprints exist; their graphs were not read for this research (the
   editor bridge was down). Any Blueprint that changes gameplay state needs the same gate.
3. **Map-placed units duplicate.** A client loads the map and gets its own copies of pre-placed units; in the spike
   these produced ~250 errors (no nav, no controller). They must be replicated host actors or host-spawned.
4. **Spawns arrive before assets.** Units and weapons are async-loaded (49 files); a client can receive a unit whose
   mesh or weapon is not loaded yet.
5. **Replication itself**: which properties, which events, relevancy by fog, rates, and smoothing on the client.
6. **Join and leave flow**: lobby, loading sync (the game's pause gates had to be bypassed in the spike), disconnects.

Even so, this is additive work around a simulation that stays as it is. Lockstep replaces the simulation.

## 4. The one real risk: bandwidth at high unit counts

**No population cap was found** for the player (searched C++ for population, supply, unit cap, housing, command
points and similar; a cap could still live in Blueprint or data tables). A rough worst case for four players is
~900 soldiers and ~120 vehicles. That figure **assumes ~40 squads and ~30 vehicles per player** with squads of 5-6;
it is an assumption, not a measurement.

Rough cost if every unit were sent naively at 10 Hz: 900 soldiers x ~12 bytes + 120 vehicles x ~24 bytes
= ~14 KB per update = **~140 KB/s per client**, ~420 KB/s (~3.4 Mbit/s) upload for three clients. Most home
connections can carry that raw number, but not with comfortable headroom on weak lines, and it is above Unreal's
default per-connection limit. See section 9 (correction of an earlier, too strong wording).

Ways to bring it down (all standard; listed so the design can plan for them):

1. **Send only what that player can see.** Fog already defines this. It also removes map hacks.
2. **Replicate squads, not soldiers.** Send squad goal/formation and per-soldier deaths; clients walk soldiers locally.
3. **Idle units send nothing.** Most units stand still most of the time.
4. **Lower rates for far or slow units**, full rate only in fights.
5. **A population cap for multiplayer** (design decision).

Shots: small arms are already traces with a pooled Niagara draw (no actors). Send fire events, batched; do not
replicate projectile actors.

## 5. Connecting players without servers

- LAN and direct IP work with stock Unreal, nothing else needed.
- Over the internet, home routers block incoming connections. The usual free answer for a Steam game is Steam's
  networking relay with Steam lobbies/invites. **Not verified for this project**: no OnlineSubsystem, Steam or
  SteamSockets plugin is enabled today (`RTS_Survival.uproject`, `Config/DefaultEngine.ini`; only template comments
  in `RTS_Survival.Build.cs:92-94`). `SteamCapture/` is a video capture tool, not networking.

## 6. Work that is needed under either model (so the choice can wait)

1. **"Player 1 is the local human" must go.** ~175 files assume it; resources, tech and global abilities are
   members of the one `ACPPController`. A second human cannot own resources today.
2. **All player input through one serialisable command layer.** Unit orders already pass `ICommands`, but training,
   research, global abilities, expansion placement, sell and rally points are called straight from UI.
3. **Per-player visibility that gameplay can query without the GPU of one PC.**
4. **Gameplay must stop depending on the local camera or renderer** (optimizer tick rates, unseen-unit teleport).

Steps 1, 2 and 4 can be built and tested in single-player before any networking exists.

## 7. Open decisions (six options each, for the question dialog)

**D1 was decided by the owner on 2026-12-15: host-authoritative listen server (option A).** Design continues in
`HostModel_Design_Multiplayer.md`.

**D2 (owner, 2026-12-15): two target modes, co-op 2 humans vs 1 AI and 1v1 humans; at most 2 humans.**
Infantry sync: squad sends a soldier array.

**D1. Architecture**
A. Host-authoritative listen server (recommended).
B. Host-authoritative, 1v1 only, to cap bandwidth.
C. Deterministic lockstep, full simulation rebuild.
D. Lockstep for a new simplified "multiplayer ruleset" (kinematic units), single-player keeps physics.
E. Host-authoritative, plus replays by recording the replicated state stream (order-only replays need determinism, so they are not possible).
F. Decide after a bandwidth prototype (100 replicated units in a fight).

**D2. Scope of the first multiplayer version**
A. Co-op: 2 humans vs AI skirmish (recommended as the first milestone).
B. 1v1 skirmish, humans only.
C. 1v1 plus AI players.
D. 2v2 humans.
E. Up to 4 humans free for all.
F. Co-op survival mode.

Why A first: allied humans can share one fog view and stay on the existing "human side" collision channels, and
the AI already works. It still forces the per-player economy, the command layer and unit replication, which every
other option needs too. Human vs human then adds per-enemy visibility and the human-vs-human collision side.

**D3. Population in multiplayer**
A. Cap by supply points per player (recommended).
B. Cap squads and vehicles separately.
C. No cap; rely on visibility filtering.
D. Cap only in 3-4 player matches.
E. Host-selectable cap in the lobby.
F. Decide after the bandwidth prototype.

**D4. Connection**
A. Steam lobbies + Steam relay (recommended; to be verified).
B. LAN / direct IP only.
C. Both.
D. Epic Online Services.
E. Direct IP with manual port forwarding.
F. Decide later; build on LAN first.

## 8. How a client sees the game under the host model (Q&A, 2026-12-15)

- **Clients send only input**: orders such as "these units move there", "train this", "research that". A few
  small messages per second at most.
- **The host simulates everything**, including the other players' units: pathfinding, physics, targeting, damage.
- **Clients do not get every unit every frame.** The host sends snapshots at a low rate (about 10-20 per second),
  and only for units that changed and that the player can see. A client renders at its own frame rate (60+) and
  **interpolates** between the last two snapshots, so movement looks smooth. Units are drawn ~50-100 ms in the past.
- **Idle units cost nothing.** A unit that stands still is not re-sent. (Target, not what stock replication did in
  the phase 0 spike: a mostly standing army still cost 34-39 KB/s. Needs dormancy or an own movement format.)
- **One-off things are events, not state**: shot fired, unit died, prop crushed, building finished.
- **Everything visual is made locally** from that: animation, tracks, dust, tracers, debris, sound, fog picture.
- **Own orders feel delayed by one ping** (order goes up, movement comes back). To hide that, the client reacts at
  once with local feedback only: selection voice line, move marker, order confirmation. The unit starts moving when
  the host says so. Predicting own-unit movement on the client is possible but not advised for physics vehicles.
- **Packet loss**: snapshots are sent unreliably; a lost one is simply replaced by the next. Events that must not be
  lost (death, building finished) are sent reliably.

## 9. The host's upload limit (Q&A, 2026-12-15)

Units: 1 Mbit/s = 125 KB/s. Figures below are general knowledge, not measured for this project.

| Connection | Typical upload |
| --- | --- |
| Old DSL | 1-2 Mbit/s |
| VDSL / cable | 5-50 Mbit/s |
| Fibre | 100+ Mbit/s |
| 4G/5G, hotel or shared Wi-Fi | Unstable, often 1-10 Mbit/s |

Naive worst case from section 4: ~1.1 Mbit/s per client, ~3.4 Mbit/s for three clients. A design target of
**under ~0.25 Mbit/s (30 KB/s) per client in a heavy fight** would run on nearly any line.

Risks, most important first:

1. **Host CPU, not the wire.** Unreal checks every replicated actor for changes every network tick. ~2,000 actors
   (soldiers plus their controllers, vehicles, buildings) is heavy on the game thread of a PC that already runs the
   whole simulation. Controllers must not replicate; soldiers should be folded into squads; idle actors go dormant.
2. **Engine and relay caps.** Unreal limits bytes per connection by config. Confirmed in this project's
   UE 5.5 `BaseEngine.ini`: `MaxClientRate` = `MaxInternetClientRate` = 100000 bytes/s (100 KB/s), and the server
   network tick rate is 30 Hz. Measured demand of stock replication in a 555-unit battle, movement only (no shots, damage or deaths): ~90 KB/s
   average, ~135 KB/s peak (`Phase0Spike_BattleReplication_Results_Multiplayer.md`), so the cap must be raised or the data made smaller. When the cap is hit, updates are delayed, not lost: units lag and rubber-band
   exactly in the biggest fights. A Steam relay has its own send-rate setting (not verified).
3. **Bursts.** Averages are fine; a 200-unit fight with many shots and deaths in one second is the peak that matters.
4. **A saturated upload hurts everyone at once**: all clients get lag, and the host's own household traffic suffers.
5. **Weak-line hosts** (old DSL, mobile, Wi-Fi with packet loss). Mitigation: let the player with the best line host;
   show a connection quality warning in the lobby.
6. **Scaling with player count**: upload grows per client, so 1v1 or two-player co-op costs a third of a four-player
   match. Another reason to start small.

What makes the number small: send only what the player sees, squads instead of soldiers, nothing for idle units,
lower rates away from fights, small quantised values, batched fire events. A measurement prototype (about 100 units
in a fight, two PCs) should come before committing to unit counts.

## 10. What other Unreal RTS games did (web search, 2026-12-15)

- **Tempest Rising (UE5):** no public statement found on its network model. Weak indirect hint: players report it
  shipped without multiplayer replays or observer slots, which lockstep games usually get almost for free. Not proof.
- **Stormgate (UE5):** lockstep, but through its own separate simulation engine (SnowPlay) running beside Unreal;
  Unreal is used for rendering and tools.
- **Bannermen (UE4):** lockstep written by hand (Photon), with a separate simulation thread beside Unreal's main thread.
- Epic forum consensus: Unreal has no built-in lockstep and its physics is not deterministic; the working pattern is
  "own deterministic simulation, Unreal as renderer".

Takeaway: the Unreal RTS games known to use lockstep did not make Unreal deterministic; they wrote a second
simulation outside it. This project's simulation is Unreal itself (Chaos, CharacterMovement, navmesh), which is
the reason lockstep here means a rebuild.
