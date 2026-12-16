# UWeaponState, FGetAsyncTarget, AProjectile, UHealthComponent, FRTS_AOE (multiplayer research)

Status: research notes, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Laser, flamethrower, ICBM, StandaloneTurret, HullWeapon, MultiTrace and BulletStream were checked by grep only.
Overview: `Architecture_HostVsLockstep_Multiplayer.md`.

## What it does today

### Target search
- `FGetAsyncTarget` is an `FRunnable` that sleeps 0.1 s of wall-clock time per loop
  (`Game/GameState/GameUnitManager/GetTargetUnitThread/GetAsyncTarget.cpp:35-62`, sleep at 58).
- It picks the N closest hostile units, preferred type first (255-287), and posts answers to the game thread in a
  batched `AsyncTask` (309-319). The frame they land on depends on wall-clock time.
- The unit snapshot is rebuilt every 1 s and is already filtered by fog (`GameUnitManager.cpp:520-541,803-873`).
- The same thread serves strategic-AI queries (322-418).
- `AllGameUnitThread` is dead code.
- AOE, AOE behaviour and medic use world async sweeps plus a game-thread hop
  (`Utils/AOE/FRTS_AOE.cpp:870-923`, `AOEBehaviourComponent.cpp:232-259`, `MedicComponent.cpp:254-278`).

### Visibility gates targeting
`RTSIsVisibleTarget` (`Utils/FunctionLibary.cpp:417-434`): for a human viewer a target is valid only if
`not IsHidden()`, and that flag is set by the fog GPU readback. Called at `WeaponTargetingData.cpp:198`,
`CPPTurretsMaster.cpp:1473`, `InfantryWeaponMaster.cpp:438`, `HullWeaponComponent.cpp:1079`,
`StandaloneTurret.cpp:917`. See `FowManager_FowComp_Visibility_Multiplayer.md`.

### Hit resolution
- Trace weapons: async line trace against physics; damage on completion (`Weapons/WeaponData/WeaponData.cpp:2385-2437,2588-2612`).
  The tracer is cosmetic (2762-2765). Small arms draw from a 1024-entry Niagara pool, no actors.
- Shells: pooled `AProjectile` actors (64, growing to 512) moved by `UProjectileMovementComponent` at variable dt,
  swept by a repeating timer (`Weapons/Projectile/Projectile.cpp:528-536,2155-2243`).
- Penetration is read from `GetActorLocation()` when the trace completes, not the impact point (3542-3546):
  frame-dependent.
- Bounce is pure geometry, armour vs penetration (2812-2817). No ricochet or crit roll.

### Rolls (all unseeded global `FMath`)
Dispersion (`FRTSWeaponHelpers.cpp:251-252,300-301,317-318`), damage variance (329), armour-pen variance at fire
time (`WeaponData.cpp:3010-3014` and 7 copies), ammo detonation and overmatch (`Projectile.cpp:2737,2751,3283`),
burst length (`WeaponData.cpp:1538`), cooldown/reload variance (1826), bomb scatter (`BombActor.cpp:252,401`),
turret idle yaw (`CPPTurretsMaster.cpp:408-420`). About 75 gameplay sites in this area, about 26 cosmetic.
Gameplay and cosmetic rolls share one stream, so seeding it would not help.

### Fire timing
- Driven by `FTimerManager`: search tick (`CPPTurretsMaster.cpp:274`), burst/cooldown/reload (`WeaponData.cpp:1500-1697`).
- The shot never waits for an anim notify; `PlayWeaponAnimation` is cosmetic (1432-1438).
- But: turret yaw advances by `speed * DeltaTime` and gates firing (`CPPTurretsMaster.cpp:155-162,1724-1731,2098-2150`);
  the launch point is read from a mesh socket (`WeaponData.cpp:1798-1806`) whose pose can be stale when the
  optimizer has stopped skeletal ticking (`RTSOptimizer.cpp:253-254`).

### Order-dependent results
First valid target wins (`CPPTurretsMaster.cpp:1471-1492`); distance ties go to array order
(`GetAsyncTarget.cpp:186,195`); AOE damages while iterating a weak-pointer-keyed `TMap` (`FRTS_AOE.cpp:474-497`).

### Damage and death
- Single choke point: `UHealthComponent::TakeDamage` (`RTSComponents/HealthComponent.cpp:160-203`), reached via the
  `AActor::TakeDamage` overrides (`HpPawnMaster.cpp:85`, `HpCharacterObjectsMaster.cpp:138`,
  `HPActorObjectsMaster.cpp:55`, `TeamWeapon.cpp:809`).
- Bypasses: `SetCurrentHealth` (205), shield damage (`WeaponData.cpp:2510-2536`), vehicle-module damage events.
- XP flows from the killing shot (`ExperienceComponent.cpp:23-47`). Behaviours and suppression count down by DeltaTime
  (`Behaviours/BehaviourComp.cpp:72-73`).

## Three-bucket verdict

| Bucket | Contents |
| --- | --- |
| Must agree | Target choice, turret yaw, magazine/burst/cooldown/reload state, every roll, hit actor, penetrate/bounce, health, death, XP, behaviours and suppression, per-player visibility |
| Derived locally | Aim-point world position, tracer end points, health bars, turret pitch pose |
| Purely cosmetic | Muzzle/impact/bounce VFX and SFX, decals, shell casings, debris, camera shake, recoil and fire animations |

## Under lockstep
Very high effort: ~75 rolls to a seeded sim stream, fixed-step replacements for projectile movement, async traces
and timers, a synchronous target search, deterministic fog, sorted iteration, socket-free launch points.

## Under host-authoritative
The host runs everything unchanged. Rolls happen at fire time **and** at hit time, so send both:
- Per shot (multicast, batched, unreliable): weapon id, launch point, direction after dispersion, target.
  Clients play tracer/shell visually only; no projectile replication.
- Per resolved hit: hit location, penetrated or bounced, damage; or rely on replicated health plus a death event.
- Low-rate state: turret yaw and current target, reload state, XP level, active behaviours.
- `UHealthComponent::TakeDamage` being one choke point makes health replication straightforward; the three
  bypasses need the same treatment.
- Blocker to fix first: the `IsHidden()` visibility test would make the host target by the **host's** fog for
  every human. Needs per-player visibility on the host.

## Open questions
1. How many shots per second in a large fight? **Measured 2026-12-16: ~380 bullets/s and ~16 shells/s sustained;
   see the last section.**
2. Should clients predict their own units' fire for responsiveness, or accept host timing? (Recommend: accept.)

## Client view of shots and damage (Q&A, 2026-12-16)

Design intent under the host model; nothing of this is built or measured.

- **Who decides damage:** only the host. It runs target search, dispersion and damage rolls, the trace or the
  projectile sweep, armour against penetration, `UHealthComponent::TakeDamage`. The client never deals damage.
  That is why non-determinism is harmless here: there is one simulation, not two that must agree.
- **Client weapons do not fire on their own.** On the client: no target search, no fire timers, no traces, no
  projectile sweep, no rolls. (The spike showed client copies trying to do all of this.)
- **Trace weapons (small arms, MGs):** host sends "weapon W fired, from P, direction D (dispersion applied), ended at
  E, result R". The client draws the tracer from its own muzzle socket to E and plays muzzle and impact effects.
  A burst is one message (start, count, interval, end points), not one per bullet.
- **Shells:** host sends launch point, velocity, shell type at fire time. The client flies a look-only shell from its
  existing pool along the same ballistic path: no collision, no damage. When the host's shell resolves, a hit event
  (location, penetrated / bounced, target) tells the client to stop its shell there and play the right effect.
  No projectile actor is replicated.
- **Health and death:** health changes as replicated state per unit; death is a reliable event with the death type,
  so the client plays the same kind of wreck or ragdoll (the pose itself may differ).
- **What can look off, and the remedy:**
  1. The client's copy of the target is 50-150 ms behind, so an end point sent in world space can miss the visible
     model by speed x delay (10-90 cm in the spike). Remedy: for hits on units send the end point relative to the
     target; the client attaches the impact to its own copy.
  2. The client's shell arrives slightly before or after the host's result. Remedy: the hit event ends the shell;
     if the shell arrives first it flies on for a short grace time, then fades.
  3. A lost shot event: one tracer missing, health still correct (state is resent).
  4. The player's order has a delay of one round trip before his units react; shots are not predicted on the client.
- **Size, unmeasured:** a shot is ~12-20 bytes before batching. Open question 1 (shots per second in a large fight)
  still decides the cost; MG bursts must be grouped. Events are only sent for what the receiving team can see.

## Can weapons alone be made deterministic to save data? (Q&A, 2026-12-16)

**No, not for outcomes.** A deterministic weapon only gives the same result on two PCs if its inputs are identical
too: shooter and target position, turret yaw, the frame it fires on, the collision world. Under the host model the
client's positions are 50-150 ms old and 5-90 cm off (spike), and vehicles are Chaos physics. Same rule on different
inputs = different hits. Making the inputs identical is lockstep for the whole game, which was ruled out.

**Yes, for looks, and that is where the data saving is.** The client does not need each bullet from the host:

| Tier | Weapons | Sent by host | Client does |
| --- | --- | --- | --- |
| 1. Fire state | Rifles, SMGs, MGs, flamers, lasers, bullet streams | Only changes: "weapon W engages target T" / "stopped", plus a seed | Runs the fire loop for looks: own timing, own dispersion from the seed, tracers aimed at its own copy of T. No damage. |
| 2. Shot event | Tank and AT guns, artillery, rockets, grenades, bombs | One message per shot (launch, velocity, type) and one per result (where, penetrated / bounced) | Flies a look-only shell, ends it on the result |
| 3. State | Health, death, suppression, ammo/reload shown in UI | Replicated values; death as reliable event | Shows them |

Tier 1 costs nothing per bullet. Its price: a client tracer may look like a hit while the host rolled a miss, or
the other way round. For small arms at RTS zoom this is not readable; health and deaths are always the host's.

**Rough size, estimate only (not measured):**
- Per-bullet events, naive: 450 soldiers x ~1 burst/s x ~12 bytes = ~5 KB/s; 100 vehicles x ~0.2 shots/s x 2
  messages x ~20 bytes = ~1 KB/s. Small next to ~90 KB/s of movement.
- With tier 1: engage changes maybe every few seconds per weapon = well under 1 KB/s; tier 2 stays ~1 KB/s.
- So shots are not the bandwidth problem; movement is. Still to measure: real shots per second in a fight.

## Shots per second, measured (phase 0 spike, 2026-12-16)

Answers open question 1. Run `Saved/NetSpike/battle_shots1` (optimizer off on the host): 100 vehicles, 450 soldiers,
36 buildings, 760-965 weapons. The spike host reads every weapon's magazine each frame; a drop is that many rounds
(`host_shots.csv`, one row per second). No game code changed.

Fight phase, both armies attack-move into each other (60 s; the first 10 s are the approach):

| | Sustained (seconds 20-50) | Peak second |
| --- | --- | --- |
| Bullets (trace weapons) | ~380 /s | 535 |
| Bursts of those (gap > 0.3 s starts a burst) | ~130 /s | 207 |
| Trace weapons firing in a given second | ~90-150 | 228 |
| Shells, rockets, lasers, strafe guns | ~16 /s | 28 |
| "Started firing" moments (no shot for 3 s before) | ~45 /s | 155 |

Rounds by weapon class over the whole run: trace 15,184; projectile 913; aircraft strafe gun 644; laser 82;
arch projectile 29; railgun 9.

What it means for the event stream (message sizes are estimates, counts are measured):

| Scheme for small arms | Messages /s | At ~12-14 bytes each |
| --- | --- | --- |
| One per bullet | ~380, peak 535 | ~4.6 KB/s, peak ~6.4 |
| One per burst | ~130, peak 207 | ~1.8 KB/s, peak ~2.9 |
| Fire state only (tier 1) | ~45, peak 155 | ~0.4 KB/s, peak ~1.2 |

Shells with a fire and a result message of ~20 bytes each: ~0.6 KB/s, peak ~1.1.

- Even the naive scheme is ~5-6% of the ~90 KB/s movement stream. Shots are not the bandwidth problem.
- The 3 s rule overcounts "started firing" (a reload longer than 3 s counts as a new start), so tier 1 is an upper
  figure.
- Limits: one battle, one map, ~450 soldiers thinning to ~250 by the end; headers and batching overhead not
  included; an MG-heavy army would fire more.

## Preventing ghost shells on the client (Q&A, 2026-12-16)

Ghost shell = the client shows a shell doing something the host did not decide: passing through a tank that was hit,
exploding where nothing happened, flying on after its hit, or hanging in the air. Design rules, none built yet:

1. **The client shell decides nothing.** No collision, no overlap, no damage, no impact effect of its own. It is an
   animation between a start and an end that both come from the host.
2. **Every shell has an id; both its messages are reliable.** Fire (id, weapon, launch, velocity, type, host time)
   and result (id, end point, what was hit, penetrated / bounced / ground / expired). Measured: ~16 shells/s, peak
   28, so reliable delivery costs ~1 KB/s. A shell can then never lose its ending.
3. **One clock for units and shells.** Events carry the host's time; the client plays them on the same delayed
   clock it uses to show unit positions. Fire and result travel with the same delay, so the result normally arrives
   just as the client's shell reaches that point.
4. **Impact effects only on the host's result.** Explosion, penetration sparks, bounce, decal and sound are started
   by the result message, never by the client shell reaching something.
5. **Hits on units are sent relative to the target.** The client bends the last part of the flight towards that
   spot on its own copy of the target, so the shell ends on the visible model even if the copy is 10-90 cm off.
6. **Late result:** the shell keeps flying its arc for a short grace time (about 150 ms beyond the expected end),
   then fades with no effect. When the result arrives after that, the impact effect still plays at the right place.
7. **Result without a shell** (client joined mid-flight, shell was not visible at launch): play the impact only.
8. **Fog:** send a shell if its launch or its end is visible to the receiving team; a shell from the dark appears
   at the fog edge instead of popping in mid-screen.
9. **Pool hygiene:** a look-only shell is returned to the pool by its result, by the grace timeout or by a hard
   maximum lifetime. Nothing else may keep it alive.

What remains visible after this: the bend in rule 5 on very fast crossing targets, and the fade in rule 6 during a
network hiccup. Neither shows a hit or an explosion that did not happen on the host.

Small arms need less: tracers are instant and are drawn only from a host burst message with its end points.
