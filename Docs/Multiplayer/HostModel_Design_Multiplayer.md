# Host-model design: player state, command router, replication, visibility, match flow (multiplayer)

Status: design discussion, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Research behind it: `Architecture_HostVsLockstep_Multiplayer.md` and the six system notes in this folder.
Items marked **(assumption)** have not been checked in code or Blueprint.

## 0. Decisions so far (owner, 2026-12-15)

| # | Decision | Pick |
| --- | --- | --- |
| D1 | Architecture | Host-authoritative listen server |
| D2 | Target modes | **Co-op: 2 humans vs 1 AI**, and **1v1 humans**. So: at most 2 humans, one client connection. |
| D5 | Infantry sync | Squad sends a compact soldier array; client soldiers are local puppets |
| D6 | Co-op economy | Fully separate: each human has own resources, harvesters, tech, cards, abilities |
| D7 | Camera-keyed optimizer | Key on both players' views: the host throttles only what neither camera sees |
| D8 | Movement and timer format (owner, 2026-12-17) | **Predicted keyframes** (section 5.1): the host sends timestamped keyframes with a prediction and corrects on change. No full history, no rewind. Stock Unreal replication stays for slow values |
| D9 | Moving ground units (owner, 2026-12-17) | **Path plus progress** (section 5.2): the host sends a unit's whole path once, then only small progress updates; the client slides along the path and takes its facing from it. The client does NOT steer or simulate. Keyframes (5.1) stay as the fallback and for timing. Measure path adherence on the host first |
| D10 | Wall gates (owner, 2026-12-17) | **Client computes locally**: a client's gate runs its own vehicle detection on the positions it is shown; not gated, no host event |
| D11 | Crushed crops and purely visual crush props (owner, 2026-12-17) | **Client computes locally** from shown vehicle positions; no network traffic |
| D12 | Destruction that matters to gameplay: apartments, props that block or give cover, destructible spline walls (owner, 2026-12-17) | **Host event, client plays it**: only the host decides a break; the client plays the same break; debris may differ |
| D13 | Spline-built walls and actor rows at map start (owner, 2026-12-17) | **Local spawn on both sides with matching ids** (spline name plus index) so host events can address a piece; not replicated, not gated by gate 5 |
| D14 | Shells and other aimed or armour-resolving projectiles (owner, 2026-12-17) | **Host's shot replayed exactly**: launch event with the host's final start position, launch velocity (dispersion already applied, no seed) and time; the client flies the same ballistic arc; impact event with target, impact point relative to the target and the result (penetrated, bounced, module). The client never decides where a shell goes. Reason: attack ground is used to aim at weak armour plates |
| D15 | Small arms (owner agreed in principle, 2026-12-17) | **Firing state, client generates the shots**: host sends started/stopped firing at a target; the client makes tracers and impacts, timed to the host's damage events. Damage, kills and suppression come from the host only. The split follows the existing code (small arms projectile manager vs projectile actors with armour calculation), not a calibre number |
| D16 | Further client-side computation (planned, measure first) | Candidates: soldiers placed from their squad's keyframes plus formation offsets; turret aim from target id; aircraft runs, paradrops and ability effects from launch parameters; looser movement tolerance outside the client's camera view. Measurement of shot rates and soldier formation offsets comes first |
| D17 | Random choices (owner, 2026-12-17) | **Seeded on both sides where the inputs are map data only, host-decided everywhere else.** Seeded: random props placed at map start (`ARTSActorProxy`, done: pick = match seed + the proxy's place, `FRTSSeededMapRoll`), procedural generation of the landscape divider (open: its PCG graph must be checked), the random spread of soldiers' formation offsets (only if the squad stream of D16 is built), cosmetic variation. Never a shared random stream: a seed per actor, so the order of asking does not matter. Host-decided and sent: shell dispersion, damage rolls, reload and cooldown variation, AI choices, scavenge rewards (their inputs are the live game, which a client does not hold exactly). The match seed today is the map's own seed (`ARTSLandscapeDivider::Seed`, map data); a per-match seed chosen in the lobby must reach both sides before the map starts. Gain: no announcements at map start and stable places as ids; no measurable change during a battle |
| D18 | Soldiers and team weapon crews on a client (owner, 2026-12-17; confirms D5) | **Squad-only, puppets.** Only the squad controller is known to the network. The client builds its own soldiers from a roster and moves them by squad id and slot number. Host soldiers do not replicate in a networked match. Needs: roster, slot numbers that never change (today the soldier array is compacted on a death), death and reinforcement messages. Engine replication of each soldier (the step 4 plan's proposal) is rejected: about six times more tracked objects and host work per soldier |
| D19 | Squad controllers and team weapon guns spawned during a match (owner, 2026-12-17) | **Replicated squad actor**: in a networked match the host marks them replicated; the engine creates them on the client and delivers the roster reliably, also to a late joiner |
| D20 | Aircraft attitude (owner, 2026-12-17) | **Pitch and roll are sent** in a small extra stream per aircraft; not derived from motion |
| D21 | Rate limit of the state stream (owner, 2026-12-17) | **Set at runtime**: the channel raises the engine's cap for its connection and enforces one budget of 90 KB/s, of which movement may use at most 60 so events always have room. No config change |

Consequences of D2: only **one client** hangs on the host's upload, which removes most of the bandwidth risk
(naive worst case ~1 Mbit/s instead of ~3.4). Host CPU remains the thing to watch.

## 1. The picture

```
        CLIENT PC                                   HOST PC
 ┌───────────────────────┐   orders (reliable)   ┌──────────────────────────────┐
 │ Input, UI, selection  │ ────────────────────► │ Command router: check owner  │
 │ Command router        │                       │ Full simulation (as today):  │
 │                       │   state (10-20 Hz)    │  nav, physics, AI, targeting │
 │ Puppet world:         │ ◄──────────────────── │  damage, economy, timers     │
 │  interpolated units   │   events (batched)    │ Visibility grid per team     │
 │  local fog picture    │ ◄──────────────────── │ Replication + event stream   │
 │  local VFX/sound/anim │                       │ Host's own UI and fog        │
 └───────────────────────┘                       └──────────────────────────────┘
```

The host is also a player. Single-player is the same code with no client attached.

## 2. Players

Four ideas that are one today (`RTSPlayers.h:15,57`) get split:

| Idea | Meaning | How code asks |
| --- | --- | --- |
| Owner index | 1-4, who owns a unit | `OwningPlayer` (unchanged) |
| Human player | A slot driven by a person | `FRTSPlayers::IsHumanPlayer(Owner)` becomes a slot lookup, no longer `== 1` |
| Local viewer | The player this PC shows | New: `FRTSPlayers::GetLocalPlayer(World)` |
| Collision side | Side A = player 1, side B = players 2-4 | New name for what `RTSPlayerCollision.cpp:30,51,140` asks through `IsHumanPlayer` today |

Every current "is the human" site (~175 files) becomes one of: *is a human* (economy, tech, XP), or *is the local
viewer* (UI, voice lines, healthbar colour, fog picture, selection).

**Per-player state object** (new; one per human slot, on the host, replicated to its owner and allies):
resources, tech, upgrade tables, global abilities and cooldowns, card deck, commander. It replaces the members on
`ACPPController` (`CPPController.h:2170,2179,2203`) and every "first controller" lookup
(`Commands.cpp:4280-4289`, `TrainerComponent.cpp:1180`, `Harvester.cpp:401`, `ResourceDropOff.cpp:62-72`).
Unreal's `APlayerState` is the natural base: it exists per player and replicates. `ACPPController` keeps input,
camera and UI only.

**Collision sides.** Channels today are "human side vs AI side" with owner mask bits; two hostile AI players on the
same side already fight each other correctly (four-player FFA test). So a second human can sit on side B as
player 2 with no new channels. But the collision code picks the side by calling `IsHumanPlayer`
(`Utils/CollisionSetup/RTSPlayerCollision.cpp:30,51,140`). Once player 2 counts as human, those calls must ask
"is side A" instead, or in 1v1 both humans would trace the same weapon channel and shots would pass through.

Other things that ride on the same two-way split and need the same treatment:
- hull-vs-hull physics blocking;
- closed-gate nav areas (P1 PlayerSide, P2 EnemySide);
- **unit stat and upgrade tables**, split player-vs-enemy (`CPPGameState.cpp:197,783`). In co-op, human 2 would share
  the "enemy" table with the AI, so human 2's research could buff the AI. **Per-player tables are a phase 1
  requirement.**

`APlayerState` replicates to everyone by default; in 1v1 resources, tech and queues must be owner-only fields.

## 3. Orders: one command router

Every player input becomes a small struct:

```
FRTSPlayerCommand
  Type            (move, attack, build, train, cancel, research, ability, sell, rally, ...)
  IssuingPlayer   (filled in by the host from the connection, never trusted from the client)
  Units[]         (ids)
  Location, TargetId
  PayloadId       (unit class / tech / ability / building)
  Flags           (queue, attack-move, ...)
```

- UI and controller code **build** commands; they no longer call units, trainers, tech items or abilities directly.
- `Submit(Command)`: on the host it executes at once; on a client it is sent to the host (reliable).
- Host: check that the sender owns the units and can afford the action, then run it through today's paths
  (`ICommands`, `TrainerComponent::AddToQueue`, tech, abilities, expansion placement, sell, rally).
- AI keeps calling `ICommands` directly on the host.
- Research timers move from the widget (`TechItem.cpp:174`) into the per-player state.
- Click decoding (`ExecuteCommandsForEachUnitSelected`, `CPPController.cpp:4939`) stays local; its **result** is the command.

Selection, control groups, placement ghosts and previews stay local.

## 4. What clients run

Clients do not run rules. Instead of gating all ~1,800 files, close a few gates that starve the rest
**(hypothesis, to be proven in phase 2)**:

1. No AI controllers and no navigation on clients: nothing moves by itself.
2. Target search is host-only: weapons never get a target, so they never fire by themselves.
3. `UHealthComponent::TakeDamage` (and its three bypasses) does nothing on clients.
4. Trainer, construction, research, capture and ability timers start on the host only.
5. Spawning goes through the host only; map-placed units are host-owned and replicated, not duplicated.
6. Overlap and hit handlers that write state are host-only. Replicated vehicles still move on clients, so their
   overlaps still fire there: crush and breach (`DestructableEnvActor.cpp:68-117`), crop scans, pickups, supply
   capture, death blast. On clients these must wait for the host's event.

Blueprint graphs that change gameplay state need the same gates; 724 Blueprints are unread. This is the biggest
unknown of the whole plan.

Vehicles on clients are kinematic: no Chaos drive, position comes from interpolation.

## 5. State from host to client

| Thing | How | Content |
| --- | --- | --- |
| Vehicles, aircraft, team weapons | Replicated actor, movement as predicted keyframes (5.1) | Position, yaw/pitch/roll, velocity, turret yaw, gun state |
| Squads (D5) | One replicated squad object with a soldier array; squad centre as predicted keyframes (5.1) | Per soldier: offset from squad centre, facing, stance/move bits, alive, health |
| Buildings, expansions | Replicated actor | State (packed / deploying / built), start and expected end time of the current step (5.1), health |
| Health | From the `UHealthComponent` choke point | Current health, death |
| Per-player state | To owner and allies only | Resources, tech, queues, cooldowns |
| Match state | To all | Teams, timers, win/lose |

- Clients keep a short buffer and **interpolate** between keyframes (~100 ms behind).
- Idle units go dormant and cost nothing.
- Soldier AI controllers never replicate.

**Soldier identity.** Client soldiers are not replicated actors, yet shots, deaths, health bars, attack orders,
garrisons and vehicle crews point at single soldiers. The network address of a soldier is **squad id + slot index**.
- A slot index is never reused while the squad lives; a dead soldier leaves a hole.
- Reinforce: the host adds a slot; the client spawns a puppet for it.
- Merge / takeover: soldiers get new slots in the receiving squad; the client moves the puppets across.
- Cargo and garrison: a per-soldier "inside X, seat N" field in the array; the client attaches the puppet.
- `ASquadController` (`Units/SquadController.h:323`, an `AActor`) is the carrier. Squad code that reads soldier actors directly (health, weapons, cover) must
  work on puppets on the client.
- Animations with a known start time (deploy, construction) play locally from "started at T".

## 5.1 Predicted keyframes for movement and timers (D8, owner 2026-12-17)

Taken from the Planetary Annihilation "ChronoCam" article (forrestthewoods.com, 2013), which the owner asked to
be read. That game has the same base as this plan: the server runs the rules, clients run none, nothing is
deterministic, and an enemy unit a player's units cannot see is not updated for that player (by **player vision**,
not by camera view). What it adds is the format of the data.

**Status: intended format, unproven.** Nothing here is built. It is proven or dropped by the phase 2 measurement
below.

### What we take

1. **Movement as timestamped keyframes with a prediction.** The host does not send "the position now" many times a
   second. It sends "at time T0 at A, at time T1 at B" for the path segment the unit is on, and a new keyframe only
   when the host's own plan changes (new order, blocked, stopped, hit, path replanned). The client draws the unit
   by interpolating at "host time minus the buffer".
   - A unit that stands still costs nothing after its last keyframe.
   - A wrong prediction costs the keyframe plus its correction. Where predictions fail too often (a unit pushed
     around in a melee of vehicles, aircraft in a turn) plain frequent keyframes are cheaper; choose per unit kind
     from measurement.
   - Extra keyframes between host ticks are allowed where the eye needs them (a shell landing, a vehicle stopping).
2. **"Predict as far as you can" for every timer.** Training, construction, research, cooldowns, capture, deploy
   and pack: send start time and expected end time once. A change of rate (second builder, pause, hold) sends a
   corrected end. No per-tick progress values. Section 5 already had "start time of the current step"; this adds
   the end and the correction.
3. **Values in steps, not interpolated**, for integers and flags (ammo, stance, order list).
4. One-off events are the "pulses" of the article: section 6 already covers them.

### What we do not take

- **Full history, seek, rewind, replay from curves.** It needs every client system to be computable from a time
  value alone, with nothing depending on the previous frame. The article calls that demanding in a custom engine,
  with reverse particles and animation unsolved. Here the client is Unreal actors, Niagara, animation Blueprints
  and 724 unread Blueprints that assume time runs forward. The client keeps only the short buffer it interpolates
  in.
- **Replacing Unreal replication as a whole.** Slow values (health, state, owner, per-player state) stay ordinary
  replicated properties. Keyframes are built on top only for movement and timers.
- **Filtering by camera view.** Not in the article and not wanted: own off-screen units must stay on the minimap,
  selectable and audible, and a camera jump would pop units in. Filtering stays by team vision (section 7,
  phase 4), decided by the host visibility grid.

### Why it matters more here than there

Their servers sat in data centres with about 1 Mbit per player. Our host is a home PC on a home upload line.
The phase 0 spike measured about 90 KB/s average with stock per-actor movement replication
(`Phase0Spike_BattleReplication_Results_Multiplayer.md`); that is the figure to beat.

### What phase 2 must do with it

- Write vehicle and squad movement replication as predicted keyframes from the start, not stock
  `SetReplicateMovement` first and a rewrite later.
- Needs a shared clock: the client's estimate of host time, and the size of the interpolation buffer.
- Measure on the same battle as the spike: bytes per second, keyframes and corrections per unit per second, and
  how far a client unit is from the host unit (position error). Compare with 90 KB/s.
- Decide per unit kind (vehicle, squad, aircraft, team weapon) whether prediction pays or frequent keyframes are
  cheaper.

### Not answered by the article

How commands travel from client to host, input delay, and reconnecting. Those stay phase 3 questions.

## 5.2 Path plus progress for moving ground units (D9, owner 2026-12-17)

The owner asked whether clients could follow paths themselves so units need not keep sending positions. Taken in
this form:

- **Path message, once per order, reliable:** the whole route as points, sent when the host creates or replans the
  unit's path. It carries a path id.
- **Progress update, small:** path id, host time T, distance along the path at T, speed. Sent only when the unit is
  ahead of or behind what the last update predicts by more than a tolerance (braking, blocked, pushed), and when it
  stops.
- **Facing is not sent** while the unit is on its path: the client looks along the route and turns at the unit's turn
  rate. This removes the failure the keyframe reviews found on curves (the host predicting yaw through a curve).
- **The client slides, it does not steer.** No movement component, no physics, no avoidance on the client: it places
  the unit at the host's progress on the route. A client that really followed the path would drift from the host
  (steering PID, stuck window, pushing, terrain) and corrections would fight its own simulation.
- **Off the path:** when the host's unit is further from its route than a tolerance (shoved, avoidance, reversing
  into a bay, crushed-through obstacles), that unit falls back to predicted keyframes (5.1) until it is back on a
  route.
- **Shared with 5.1:** the host clock estimate, blending of corrections, sequence/epoch and acknowledgement.
- **Loss:** the path is reliable; a lost progress update leaves the unit slightly early or late on a route it knows.

**Status: measured 2026-12-17, NOT adopted for vehicles.** Results: `PathAdherence_Measurement_Multiplayer.md` and
`PathAdherence_KeyframeReplay_Results_Multiplayer.md`. Vehicles steer at the next path point, drive arcs and cut
corners (acceptance radius), so on a mission tracked vehicles are a median 108 cm (p95 702 cm) from their navigation
path and aligned with it 40% of the time. Replayed on 240 s of recorded mission motion, per moving unit-second:
velocity-only keyframes 83.5 B/s (error <= 20 cm); keyframes with the nav path 180 B/s; with the pursuit line 150 B/s;
path plus progress without fallback 15 B/s but 92 cm median / 678 cm p95 error; with keyframe fallback 69 B/s, 49 cm
p95 error, 51 deg facing error, 65% of the time on the fallback. **Decision for vehicles: velocity-only keyframes
(5.1), no path.** Levers if bytes matter: tolerance 40 cm / 6 deg gives 58 B/s; passing the physics yaw rate 75 B/s.
**Infantry: undecided** - on clean straight runs soldiers are 2 cm (p95 78 cm) from their path and both modes are
cheap (about 5 B/s), but 99% of mission samples were optimizer-stepped; needs a recording with un-throttled soldiers,
and the send rule must run when a soldier's movement ticks, not every sample. All modes stay under the 90 KB/s
budget at 325 moving units (velocity-only as recorded: 61 KB/s; tick-aligned: 19 KB/s).

**Infantry follow-up (un-throttled soldiers in a fight, `pa_drive2`, replay note section 11):** the path idea does
help infantry in direction. Per moving soldier-second: velocity-only keyframes 74 B/s (12 cm p95 error); path plus
progress per soldier as designed 69 B/s; path re-sent only when its points changed 54 B/s; sent once per squad with
per-soldier offsets about 50 B/s (a floor; corner offsets differ by a median 78 cm), all with 45 cm p95 error, 30% of
the time on the keyframe fallback and 22 mode switches per soldier-minute. Saving about 16-25 B/s per moving soldier
= 1.6-2.5 KB/s per 100 moving soldiers of a 90 KB/s budget. **Decision: infantry also starts on velocity-only
keyframes; path-per-squad (changed-only) is the known optimisation if infantry bandwidth becomes a problem.** Not
measured: long marches on a real map.

**Original plan (kept for the record):** planned, unproven. First a host-only measurement (no networking): for each moving vehicle and squad,
how far it is from its own path and how far its real progress is from a constant-speed prediction, over a battle.
Results go in `PathAdherence_Measurement_Multiplayer.md`. If vehicles leave their routes often, the fallback share
decides whether this mode pays.

**Open:** infantry (soldiers move around a squad centre, not each along a sent path), aircraft, towed and carried
units, how path ids survive replans every few frames.

## 6. Events from host to client

One event stream per client, sent once per network tick:

- **Unreliable, batched** (losing one is harmless): shot fired (weapon, launch point, direction after dispersion,
  target), hit result (location, penetrated or bounced), wall impact point.
- **Reliable** (must arrive): death and death type, prop crushed, fence piece broken, wall breached, gate toggled,
  tossed-part settle transform, apartment slot broken, building finished, research done, ability used, pickup taken.

Clients turn events into looks: tracers, shells, impact VFX, wall holes, debris, ragdolls, sound.
Map props need ids that match on both PCs (map actors by name; instanced props by index).

## 7. Visibility

- **Host:** a coarse CPU grid, stamped from all units a few times per second. As built (2026-12-17,
  `HostVisibilityGrid_FowManager_FowComp_Targeting_Multiplayer.md`) it holds one bit per **player** in each cell and
  combines allies at lookup, which gives the per-team answer without a rebuild when teams change. It answers
  "can team T see unit X". It replaces `not IsHidden()` in `RTSIsVisibleTarget` (`Utils/FunctionLibary.cpp:417-434`)
  and decides which enemy units are sent to the client at all.
- **Client:** today's Niagara fog picture, fed by its own and allied units. It hides and shows actors locally through
  a path that is not the replicated `bHidden` flag.
- **Co-op:** both humans are one team and share one grid: nothing is filtered between them.
- **1v1:** two grids; the client only receives enemies its team can see (also stops map hacks).
- **AI vision** on the host can stay on the existing second GPU pass at first; moving it to the same grid later
  makes the host renderer-independent.

## 7.1 Optimizer on the host (D7)

- The client sends its camera view area to the host a few times per second (a small unreliable message).
- `URTSOptimizer` (`RTSComponents/RTSOptimizer/RTSOptimizer.cpp:352-388`) treats a unit as "in view" if it is in
  **either** player's view; gameplay tick throttling and the unseen-soldier teleport (`SquadUnit.cpp` ~1559) apply
  only when neither sees it.
- The teleport test uses `WasRecentlyRendered` today, which only knows the host's screen; it must use the same
  "either view" answer.
- A margin around the client's view covers fast camera moves and message delay.
- In co-op with shared vision a player may watch the ally's fight: that is covered, because it is their camera.
- In single-player there is one view, so behaviour is unchanged.
- On the client the optimizer stays local and cosmetic (animation, mesh ticks).

## 8. Match flow

1. Host opens a lobby; the client joins (LAN / direct IP first).
2. Both pick faction, commander, cards; the host holds the one match setup (`FSkirmishMatchSetup` extended with a
   second human slot; `Resolve` no longer demands exactly one human, `SkirmishSetupTypes.cpp:68-70`).
3. Host travels to the map; the client follows and preloads the unit assets it will need.
4. A "both ready" gate replaces today's pause-based start gate (`PlayerStartGameControl.cpp:82`).
5. Play. Pause is host-only (or off). The nuke hit-stop time dilation (`RadixiteNuke.cpp:766`) becomes a local
   effect or is dropped in multiplayer.
6. End: win/lose per team. Client leaves: co-op hands its units to the remaining human; 1v1 is a win for the host.
   Host leaves: match ends.

## 9. The path to both modes

Co-op is a subset of 1v1, so one path serves both. Each phase ends in something that can be tested.

| Phase | Work | Ends with |
| --- | --- | --- |
| **0. Spike: spectator on a real map** | Extend the existing `RTS_NetSpike`: a client joins a real skirmish map as a spectator with vehicles replicated the stock way. Count client errors, list Blueprints that misbehave, measure host CPU and bytes. Days, not weeks; throwaway code | Proof (or not) that "clients without rules" works here, and a list of what breaks, **before** the large phase 1 |
| **1. Single-player groundwork** (no networking) | Per-player state object; split human / local viewer / owner; command router with local execution; research timer out of the widget; simulation independent of the local camera (optimizer, unseen-unit teleport); host visibility grid used by targeting | Single-player plays the same (the optimizer gains a list of views, with one entry). Test: a scripted "second human" in slot 2 with its own resources plays through the router in a headless run |
| **2. Spectator** | Listen server on LAN; client loads the map without duplicates, nav or rules (the five gates); vehicles, squads, buildings, health replicate, movement and timers as predicted keyframes (5.1), measured against the phase 0 spike; event stream; client fog and UI in view-only mode | A second PC **watches** a host-vs-AI skirmish and it looks right. Bandwidth and host CPU measured here |
| **3. Co-op 2 humans vs 1 AI** | Client sends commands; own per-player state and UI on the client; lobby with two human slots; ready gate; leave rules | **Co-op on LAN** |
| **4. 1v1 humans** | Per-team grids and send-only-what-is-seen; human-vs-human collision side; win/lose; AI aimed at "all hostile humans" not "the first controller" (`EnemyAttackRoute.cpp:212`) | **1v1 on LAN** |
| **5. Internet** | Steam lobby and relay (to be verified), connection quality UI, tuning | Play over the internet |

Why this order:
- Phase 1 is the largest and carries no network risk; single-player keeps working throughout.
- Phase 2 proves the hard, unknown part (clients without rules, Blueprints, replication cost) before any gameplay
  depends on it.
- Co-op needs no visibility filtering and no hostile-human handling, so it comes before 1v1.

## 10. Still open (defaults I would take unless told otherwise)

| Topic | Default |
| --- | --- |
| Population cap in multiplayer | None at first; with one client, measure in phase 2 and decide then |
| Connection | LAN / direct IP through phase 4; Steam in phase 5 |
| Replays, observers, reconnect, host migration | Out of scope |
| Client-side prediction of own units | None; instant local feedback only (voice line, marker) |
| Shared control of allied units in co-op | No; each human commands their own |
| Replication system (stock, Iris, Replication Graph) and rate caps | Open: the project runs a source-built engine whose version was not checked |

## 11. Risks

1. **Blueprints on clients** (unread, 724). Mitigation: phase 2 exists to find them.
2. **Host CPU** from replicating many actors. Mitigation: squads instead of soldiers, dormancy, measure in phase 2.
3. **Phase 1 touches ~175 files** used by single-player. Mitigation: existing headless suites after each step.
4. **Client asset loading** behind replicated spawns. Mitigation: preload per match setup.
5. **Internet connectivity** depends on Steam networking not yet in the project.

## 12. Protecting single-player (owner concern, 2026-12-15)

Goal: single-player missions and single-player skirmish are affected as little as possible, in performance and in
behaviour. Single-player is "a host with no client"; the rules below keep that host path equal to today's game.

Detailed protection notes for the mission camera and take-over code (2026-12-16), with rules and regression
checklists for phase 1:
- `InfoTakeover_CameraTour_CinematicOverlay_SinglePlayerProtection_Multiplayer.md` (widgets)
- `MissionBase_CameraViewBlockers_MovePlayerCamera_SinglePlayerProtection_Multiplayer.md` (mission helpers)

Both agree on the first rule: `FRTS_Statics::GetRTSController` (first player controller) must keep meaning "the
local viewer". Phase 1 adds per-owner lookups beside it and never changes what it returns. Pause, the take-over
flags on `ACPPController` and the cinematic "optimisation off for all units" override stay direct, same-frame and
local; none of them goes through the command router.

### Rules
1. **Standalone rule.** Every piece of multiplayer code does nothing when no client is connected. Without a
   network connection Unreal runs no replication at all, so replicated properties and actors cost nothing.
2. **The host keeps today's direct paths.** On the host a shot still spawns its tracer, VFX and sound exactly where
   it does now. The event stream is built **in addition**, and only while a client is connected. Clients get their
   own event-driven path. Price: two presentation paths, so some bugs will be client-only. That price is accepted
   to keep single-player untouched.
3. **Missions are not refactored.** `Missions/`, `WorldCampaign/`, `ScriptedTriggers/` and survival waves keep
   assuming "player 1 is the human and the local viewer". That stays true in every single-player game, so the
   assumption stays correct there. Only code reachable in skirmish is changed.
4. **Blueprint-facing API does not change** (same rule as the four-player refactor). When resources and tech move
   to the per-player state, the old accessors on `ACPPController` stay and forward to the local player's state.
5. **Soldiers stay full characters on the host.** Puppets exist on clients only.
6. **New systems that replace old ones start as multiplayer-only.** The host visibility grid replaces the fog
   readback for targeting only in a multiplayer match at first. Single-player keeps the current fog-driven
   targeting until the grid is proven equal, then the owner decides whether to unify.
7. **Optimizer:** a list of views with one entry behaves as today.

### What still touches single-player, and how much
| Change | Kind of risk | Performance cost in single-player |
| --- | --- | --- |
| Per-player state object instead of controller members | Regression (wrong lookup, Blueprint references) | None measurable |
| Human / local viewer / collision side split | Regression in the ~175 files, minus mission folders | None |
| Per-player stat and upgrade tables | Regression in balance data lookups | None measurable; a little memory |
| Command router | Regression in order handling; training/research/abilities move off direct UI calls | One extra function call per order |
| Research timer out of the widget | Regression in tech UI | None |
| Authority gates | A gate wrongly closed on the host disables a feature | One branch per gate |

So the honest answer: **performance risk is close to zero; regression risk in phase 1 is real**, because phase 1
rewires code that single-player uses every second.

### Safety net
1. **Baseline before phase 1:** record frame time and a few gameplay counters (units alive over time, resources
   over time, match length) from fixed headless runs: one skirmish vs AI, the mission chain audit maps.
2. **Phase 1 in small steps**, each one behaviour-preserving on its own, each followed by the existing suites:
   `MissionChainAudit` (5 mission maps), `FourPlayerSkirmish`, the skirmish AI suites, the shipping test campaign.
3. **Compare against the baseline** after each step; a step that shifts the numbers is reverted or explained.
4. **Owner play-test** of one mission and one skirmish at the end of each step that touches orders or economy.
5. Multiplayer entry points (lobby, join) stay hidden from the shipped menu until phase 3 is done.

## 13. Phase 0 spike in detail (2026-12-15)

**Done 2026-12-15; results in `Phase0Spike_BattleReplication_Results_Multiplayer.md`.** Short: ~90 KB/s average and
~135 KB/s peak for 555 units with no optimisation, movement only (combat traffic unmeasured); position error 5-15 cm; the camera-keyed optimizer on the host
must know both views; the client needs its rules switched off for performance as well as correctness.

**Isolation.** Same pattern as the first spike: all code in the editor-only module `Source/RTS_NetSpike` plus a
runner script in `Source/Tools/NetSpike`. No `RTS_Survival` class, Blueprint, map or config is changed; the module
is never in a packaged build. Replication is switched on per unit instance at runtime from outside
(`SetReplicates`, `SetReplicateMovement`). Removing it = delete the two folders and three lines in
`RTS_SurvivalEditor.Target.cs`. It is throwaway code.

**Setup.** Host and client as two processes on one PC (later optionally two PCs), a real skirmish map, the host
playing a normal skirmish vs AI (AI vs AI if the host player is scripted), the client as spectator. Unreal's
built-in network emulation adds delay and packet loss to stand in for the internet.

**What it measures**
| Question | How |
| --- | --- |
| Bandwidth | Bytes per second host to client over the match, average and peak, against unit count |
| Host CPU | Time spent in network work per frame, against unit count |
| Client view error | Both sides log every unit's position and facing with a shared timestamp; the difference gives error per unit type, moving vs standing, at 0 / 50 / 150 ms delay and with packet loss |
| What breaks on a client | Client log errors grouped by class; Blueprints and components that run rules on the client |

**What the numbers mean**
- Bandwidth and CPU are an **upper bound**: stock per-actor replication, every soldier its own actor, nothing
  filtered by visibility, no squad arrays. The final design should be well below it. If even the upper bound is
  fine with one client, much of the planned optimisation can be skipped or postponed.
- Client view error is for **transforms only**. Turret facing, health, shots and deaths are not sent in a stock
  spike without touching game classes; a small spike-side helper can sample and send turret yaw if wanted.
- The client still runs the game's rules on its copies (they will search targets, fire and take damage locally).
  That is not fixed in phase 0; it is **recorded**, and the record is the to-do list for the client gates.

**What it cannot answer**
- How the final squad-array design performs.
- Anything about fog on the client if run without a renderer (`-nullrhi`); a rendered run is needed for that.
- Two real PCs over the internet.

**Decisions it feeds**
Population cap or not; how much of the replication optimisation is needed; which replication system; the optimizer
cost with throttling keyed on two views; how large the "clients run no rules" job really is.
