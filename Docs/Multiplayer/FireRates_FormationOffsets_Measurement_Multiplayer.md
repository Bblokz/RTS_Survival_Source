# Fire rates and formation offsets measurement: URTSFireMeasureSubsystem, run_fire_measure.ps1 (D14, D15, D16)

Status: **written on 2026-12-17, not compiled and not run yet** (a performance baseline was being recorded, so no
build and no Unreal process). Host only, single player, no networking. No existing file was edited.
Design it serves: `HostModel_Design_Multiplayer.md` decisions D14 (shells replayed from the host's launch and impact
events), D15 (small arms sent as a firing state, the client makes the shots) and D16 (soldiers placed from their
squad's keyframes plus formation offsets, turret aim from a target id). Paths relative to `Source/RTS_Survival/`
unless they start with `Tools/` or `Docs/`.

Questions it answers:
1. How many shots, shells, firing-state changes, target changes, damage events and deaths does a battle make per
   second, per kind of weapon, and what would they cost in bytes "all naive" against "D14 for projectiles plus D15
   for the rest"?
2. If the host sent one movement stream per squad instead of one per soldier, how far would each soldier be from
   "squad reference plus its formation offset", for four choices of reference, and what would that save?

## 1. How weapon fire works (inventory)

### 1.1 One base class, three fire modes
- `UWeaponState : UObject` (`Weapons/WeaponData/WeaponData.h:646`). Every shot of every weapon goes
  `Fire` (h:688, cpp:1010) -> the bound fire mode -> `virtual FireWeaponSystem()` (h:863).
- Fire modes (`EWeaponFireMode`, `Weapons/WeaponData/WeaponSystems.h:20`): `FireSingleShot` (cpp:1423),
  `FireSingleBurst` (1456, rounds in `OnSingleBurst` 1503), `FireRandomBurst` (1518, rounds in `OnRandomBurst` 1586,
  burst length rolled at 1538). In all three the magazine `M_CurrentMagCapacity` goes down by one per round
  (cpp:1439, 1507, 1598).
- Timers, all `FTimerManager`, all with an unseeded +-flux roll (`GetTimeWithFlux`, cpp:1822): cooldown between
  shots or bursts `CoolDown` (1690, `FWeaponData::BaseCooldown`), between rounds of a burst (1492, 1552, private
  `M_BurstCooldown`), magazine reload `Reload` (1636, `FWeaponData::ReloadSpeed`), `OnReloadFinished` (1673).
- `FWeaponData` (h:157): `WeaponName`, `DamageType`, `ShellType`, `WeaponCalibre` (mm), `BaseDamage`, `DamageFlux`,
  `Range`, `ArmorPen`, `ArmorPenMaxRange`, `MagCapacity`, `ReloadSpeed`, `BaseCooldown`, `CooldownFlux`, `Accuracy`,
  shrapnel fields, `ProjectileMovementSpeed`. It has **no trace-or-projectile field**: the kind is the class of the
  weapon state (`WeaponHitType` is protected, h:814).
- Who calls `Fire`: `ACPPTurretsMaster::FireAllWeapons` (`Weapons/Turret/CPPTurretsMaster.cpp:2233`),
  `HullWeaponComponent.cpp:815`, `InfantryWeaponMaster.cpp:211/308`, `AircraftWeapon.cpp:766/780`,
  `StandaloneTurret.cpp:1230`, `SovietShrapnelTurret.cpp:331`, `AttachedWeaponAbilityComponent.cpp:714`.

### 1.2 Weapon classes and where each makes its shot

| Class | Header | Shot | Measured as |
| --- | --- | --- | --- |
| `UWeaponStateTrace` | WeaponData.h:1257 | `FireTrace` cpp:2385, async line trace 2429 | small_arms / machine_gun / autocannon_trace |
| `UWeaponStateMultiTrace` | `Weapons/WeaponData/MultiTraceWeapon/WeaponStateMultiTrace.h:50` | one trace per socket, .cpp:75 | as trace |
| `UWeaponStateAircraftStrafeGun` | `Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h:100` | .cpp:56 | as trace |
| `UWeaponStateSniper` | `Weapons/SniperWeapon/WeaponStateSniper.h:31` | `FireAccurateTrace` .cpp:179 | as trace |
| `UWeaponStateProjectile` | WeaponData.h:1539 | `FireProjectile` cpp:2962 -> `AProjectile::SetupProjectileForNewLaunch` | autocannon_shell / tank_at_shell |
| `UWeaponStateMultiProjectile` | `Weapons/WeaponData/MultiProjectileWeapon/UWeaponStateMultiProjectile.h:33` | one shell per socket, .cpp:71 | as projectile |
| `URailgunWeaponState` | WeaponData.h:1657 | cpp:3194, with charge-up fires later | tank_at_shell |
| `UWeaponStateRailwayCannon` | WeaponData.h:1627 | cpp:3080 | artillery_mortar |
| `UWeaponStateArchProjectile` | WeaponData.h:1733 | cpp:3372 | artillery_mortar |
| `UWeaponStateSplitterArchProjectile` | WeaponData.h:1805 | cpp:3529 | artillery_mortar |
| `UWeaponStateRocketProjectile`, `UWeaponStateHomingMissile`, `URailRocketWeaponState` | WeaponData.h:2280, 2393, 2464 | cpp:4237, 4374, 4510 | rocket |
| `UVerticalRocketWeaponState` | WeaponData.h:2545 | cpp:4872 | rocket |
| `UWeaponStateLaser`, `UWeaponStateMultiHitLaser` | `Weapons/LaserWeapon/UWeaponStateLaser.h:13`, `UWeaponStateMultiHitLaser.h:11` | pulses of traces | flame_beam |
| `UWeaponStateFlameThrower` | `Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h:44` | iterations of rays, damage .cpp:657 | flame_beam |
| `UWeaponStateBulletStream` | `Weapons/BulletStream/WeaponStateBulletStream.h:12` | .cpp:60 | flame_beam |
| `UWeaponStateDirectHit` | WeaponData.h:1205 | `FireWeaponSystem` is empty | other |
| `UShrapnelWeaponState` | `Weapons/Turret/StandaloneTurret/SovietShrapnelTurret.h:34` | .cpp:153 | other |

Shots that do **not** go through a weapon state:
- Bombs: `UBombComponent` (`Weapons/BombComponent/BombComponent.h:24`), `ThrowBombFromEntry` cpp:315, `ABombActor`
  (`Weapons/BombComponent/BombActor/BombActor.cpp`, hit 360, damage 386-439). Measured from
  `GetActiveBombCount()` (h:58) going down.
- Grenades: `UGrenadeComponent` (`RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h:406`,
  `ExecuteThrowGrenade` cpp:909), `AGrenadeActor` (h:208, `ThrowAndExplode` cpp:212, `Explode` cpp:672), rifle
  grenades in `RifleGrenade/RifleGrenadeComponent.h:20`. Measured from `AGrenadeActor::GetGrenadeState()` turning
  `Flying`, polled ten times a second.
- Pooled shells without a weapon state: barrage (`GA_Barrage.cpp:210/228`,
  `SetupBarrageProjectileForNewLaunch`, Projectile.cpp:416), attached rockets (`AttachedRockets.cpp:712/722`),
  ICBM (`Weapons/ICBM/ICBMActor/ICBMActor.h:36`). Barrage shells and attached rockets are only seen when they pass
  `SetupProjectileForNewLaunch`; they land in the kind `other`. The ICBM is not seen at all.
- Mortars have no class of their own; the weapon names exist (`WeaponSystems.h:160-163`) and which state they use is
  set in Blueprint (not checked; most likely the arch projectile).

### 1.3 The small arms path
- `UWeaponStateTrace::FireTrace` (cpp:2385): end point with dispersion (2398), `AsyncLineTraceByChannel` (2429).
- Result `OnAsyncTraceComplete` (2691) -> `OnAsyncTraceHitValidActor` (2588) -> `DidTracePen` (2552) ->
  `DidTracePenArmorCalcComponent` (2564, `ArmorCalculation->GetEffectiveArmorOnHit`). **Trace weapons do resolve
  against armour**: penetrate when the effective armour is below the adjusted penetration; an actor without armour
  calculation is always penetrated.
- Damage `FluxDamageHitActor_DidActorDie` (1711), `TakeDamage` at 1720.
- Cosmetic only: tracer `ASmallArmsProjectileManager::FireProjectile`
  (`Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h:40`), batched impacts
  `UTraceImpactVfxBatcher::AddImpact`, batched muzzle flashes `USmallArmsMuzzleVfxBatcher::AddShot`.

### 1.4 Projectile actors
- One class, `AProjectile` (`Weapons/Projectile/Projectile.h:92`), pooled in `FSoA_TankProjectilesPool`
  (`Weapons/SmallArmsProjectileManager/SoA_TankProjectilesPool/SoA_TankProjectilesPool.h:13`, 64 slots growing to
  512), reached with `ASmallArmsProjectileManager::GetTankProjectilesPool()` (h:59).
- Launch `SetupProjectileForNewLaunch` (cpp:303), arched `SetupArcedLaunch` (648). Flight by
  `UProjectileMovementComponent`, with an async sweep every 0.15 s (`PerformAsyncLineTrace`, timer at 532).
- Impact `OnAsyncTraceComplete` (2369) -> `OnHitArmorCalcComponent` (2742) -> `ArmorCalc_KineticProjectile` (2870) /
  `ArmorCalc_FireProjectile` (3024); without armour `HandleHitActorAndClearTimer` (2665) -> `OnHitActor` (1982).
- Bounce (2878-2884, `HandleProjectileBounce` 2618), over-penetration (2841), overmatch and ammunition detonation
  (`GetKineticPenDamageMlt` 2778, unseeded roll 2803), penetration at range `GetArmorPenAtRange` (3608), module
  damage `MakeKineticModuleDamageEvent` (2998), area damage `HandleAoe` (3479, not for AP, APCR and under 45 mm).

### 1.5 Dispersion (`Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.cpp`)
- Trace weapons: `GetTraceEndWithAccuracy` (256), a random disk around the aim point.
- Direct-fire shells: `ApplyAccuracyDeviationForProjectile` (287), random pitch and yaw, called at WeaponData.cpp:2978.
- Arched shells, rockets, railway cannon: `ApplyAccuracyDeviationForArchWeapon` (306), an offset of the target point.
- Also rolled per shot: damage flux (`GetDamageWithFlux`, 327) and penetration flux (WeaponData.cpp:3010-3014).

### 1.6 Attack ground
- `ICommands::AttackGround` (`Interfaces/Commands.h:861`) queues `EAbilityID::IdAttackGround`; a player's order goes
  through `ERTSUnitOrderKind::AttackGround` of the command router (`Player/PlayerCommandRouter/RTSPlayerCommand.h`).
- Tank: `TankMaster.cpp:1277` -> `SetEngageGroundLocation` on every turret and the first hull weapon. Squad:
  `SquadController.cpp:2552` -> `ASquadUnit::ExecuteAttackGroundCommand` (cpp:3600) ->
  `AInfantryWeaponMaster::SetEngageGroundLocation` (cpp:516). Also building expansions (cpp:1096), aircraft
  (`AAircraftMaster` cpp:602), team weapons (cpp:359), standalone turrets (cpp:746).
- **Every weapon state fires at a ground point**, trace weapons included; only `UWeaponStateDirectHit` fires
  nothing. `GetCurrentTargetActor()` is null for ground fire.

What decides the D14 / D15 split: both families resolve against armour and both can be ordered to shell the ground,
so neither property separates them. The code split is "is the shot a pooled `AProjectile` or a trace" (the class of
the weapon state), which is what the measurement uses.

### 1.7 What reports a shot, an impact, damage or a death today

| Hook | Where | Used here |
| --- | --- | --- |
| `UWeaponState::GetCurrentMagCapacity()` | WeaponData.h:745 | rounds fired = the magazine going down, polled every frame (as `URTSNetSmokeSubsystem::TickShots`, `Game/Net/Smoke/RTSNetSmokeSubsystem.cpp:688`, and `RTS_NetSpike/NetSpikeBattleRunner.cpp:60-117` do) |
| `UWeaponState::OnMagConsumed` | h:664 | no: it fires per round in two modes, once per burst in the third, and again on reload |
| `UWeaponState::GetCurrentTargetActor()` | h:722 | target of every weapon, polled ten times a second |
| `UWeaponState::GetRawWeaponData()`, `GetWeaponOwnerObject()`, `GetWeaponMeshComponent()` | h:729, 734, 733 | kind, the thing that aims, the unit |
| `FProjectileMapTestHooks::OnShellLaunched()` | `Weapons/Projectile/Tests/ProjectileMapTestHooks.h:68` | every pooled shell launch |
| `FProjectileMapTestHooks::OnArmorHit()` | :67 | kinetic armour hits and bounces |
| `FDamageMapTestHooks::OnDamageApplied()` | `Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h:36` | every loss of health and every kill, from `UHealthComponent::TakeDamage` (`RTSComponents/HealthComponent.cpp:200-206`) |
| `FSoA_TankProjectilesPool::bIsActive` | SoA_TankProjectilesPool.h | shells in flight, flights ended |

All three map-test hooks exist only with `RTS_WITH_MAP_TESTS` (not in Shipping), like this measurement.
There is no per-shot delegate, no "is firing" or cooldown getter, no damage or death delegate on the health
component (only the parameterless `FOnUnitDies`), and no registry of weapons (`TObjectIterator<UWeaponState>` is the
existing way).

### 1.8 What could not be observed without a new hook
- **Where a trace shot ended** (unit, ground, prop). The trace result is private to the weapon. The measurement only
  knows the damage events that followed. Wanted: a map-test report in `UWeaponStateTrace::OnAsyncTraceComplete`
  (WeaponData.cpp:2691) with the hit actor, the hit kind and the penetration result, next to
  `FProjectileMapTestHooks`.
- **Where a shell ended** when it hit no armour (ground, prop, timed out). Wanted: a report in
  `AProjectile::OnHitActor` / `HandleTimedExplosion` / `OnProjectileDormant` (Projectile.cpp:1982, 1913, 2139).
- **Which weapon a damage event came from.** The damage report names the firing actor, not the weapon; area damage,
  bombs, mines and fire name only a player. The measurement credits the kind of the weapon that last fired from that
  actor. Wanted: the weapon state (or its name) in `FMapTestDamageReport`.
- **Rounds of a burst, the aim state, ground-fire target points**: `M_AmountLeftInBurst`, `M_WeaponAIState` and the
  targeting data have no public getter. A weapon that changes its ground target keeps its firing state here.
  Wanted: `UWeaponState::GetIsOnCooldown()`, and on the owners `GetWeaponAIState()` and the ground location.
- **Who threw a grenade**, and bomb targets: `UBombComponent::M_TargetActor` is private.
- **Per-shot data of lasers and flamethrowers**: one magazine round is a pulse of several damage ticks.

## 2. How a squad places its soldiers (inventory)

- Soldiers: `ASquadController::M_TSquadUnits` (`Units/SquadController.h:970`, protected; read here by reflection, as
  the path adherence measurement does, because `GetSquadUnitsChecked()`, `GetSquadLocation()` and
  `GetSquadUnitIndex()` compact or reorder the array).
- A move order: `ExecuteMoveCommand` (cpp:1915) -> `GeneralMoveToForAbility` (2174) with three outcomes:
  1. a planned move of the player (`TryTakePlannedMove`, `ExecutePlannedMove` cpp:2149): one destination per
     soldier from the squad move preview (`SetPlannedMoveDestinations` h:635, called from
     `Player/PlayerCommandRouter/RTSPlayerCommandRouter.cpp:260`), cover points included. **No offsets at all.**
  2. offset copies of one squad path: `GeneratePathsForSquadUnits` (1950) -> `GenerateBaseSquadPath` (1962, from
     the first soldier) -> `GeneratePaths_Assign` (2077-2108). The first valid soldier walks the squad path itself.
     Soldier number `n` gets `M_SqPath_Offsets[n % 6]` added to every path point, scaled by an unseeded random
     0.8 to 1.2 per point, and `GetFinalPathPointOffset` (2110, twice the offset) at the last point; every point is
     then projected onto the navigation mesh.
  3. the fallback `ExecuteMoveToSelfPathFinding`: every soldier finds its own way to the same point.
- The offsets: `M_SqPath_Offsets` (h:1107, protected, not a UPROPERTY), filled once in the constructor
  (cpp:445-450) with 75 cm steps on the **world** axes: `(75,0) (-75,0) (0,75) (0,-75) (75,75) (-75,-75)`
  (`DeveloperSettings.h:2086`, final spread 150 at 2088). **Never rotated with the move direction, never
  reassigned.** A death (`UnitInSquadDied`, cpp:875) or a reinforcement (`RegisterReinforcedUnit`, cpp:4002) only
  changes which soldier has which place in the list on the next move.
- Public way to rebuild a final slot: `GetPredictedAbilityMoveDestination(SquadPathEnd, UnitOrder)` (h:411).
- Cover: `ASquadUnit::GetCoverRuntimeState()` (`Units/Squads/SquadUnit/SquadUnit.h:366`, states None, Assigned,
  MovingToCover, EnteringCover, Protected, Exposed, LeavingCover at h:80), driven by `URTSCoverFinderWorldSubsystem`
  and by the order `TryEnterNearbyCoverOnOrder` (h:421). A soldier in cover stands where the cover point is, not
  where a formation offset would put it.
- Reinforcement: `Units/Squads/Reinforcement/SquadReinforcementComponent.cpp:644-708`: the new soldier walks to a
  point of the spawn grid (`M_Offsets`, h:1250, 250 cm grid with unseeded jitter), not to a formation slot.
- Team weapon crews: `ATeamWeaponController::GeneratePaths_Assign` (`Units/TeamWeapons/TeamWeaponController.cpp:1013`):
  operators get crew offsets around the gun (`TryGetCrewMemberOffset`, private), the other soldiers the squad
  offsets. A pushed gun gives its crew no paths at all.
- Optimizer: `URTSSquadUnitOptimizer` sets the tick interval of the soldier's `UCharacterMovementComponent`
  (`RTSComponents/RTSOptimizer/RTSSquadUnitOptimizer/RTSSquadUnitOptimizer.cpp:33/48/63`); the measurement skips a
  soldier whose interval is above 0.15 s, as `RTSPathAdherenceMeasurement.cpp:534` detects it.

No accessor exists for: the offsets, the path a soldier was given, the pending planned destinations, the crew
offsets. Wanted for a later, exact version: `ASquadController::GetSquadPathOffsets() const` and a per-squad
"move started" delegate (the measurement infers a move start from the path followers).

## 3. Files

| File | What |
| --- | --- |
| `Game/Net/FireMeasure/RTSFireMeasureSubsystem.h/.cpp` | the one UCLASS; created only with `-FireMeasure`; Shipping stubs |
| `Game/Net/FireMeasure/RTSFireMeasureMeasurement.h/.cpp` | start of the game, timing, log and RESULT line, process exit |
| `Game/Net/FireMeasure/RTSFireMeasureTypes.h` | weapon kinds, byte sizes, `FCountHistogram` |
| `Game/Net/FireMeasure/RTSFireMeasureWeapons.h/.cpp`, `RTSFireMeasureWeaponsLog.cpp` | part 1 |
| `Game/Net/FireMeasure/RTSFireMeasureFormation.h/.cpp` | part 2 (uses `RTSPathAdherence::FHistogram`) |
| `Game/Net/FireMeasure/RTSFireMeasureDriver.h/.cpp` | the fight of `-FireMeasureDrive` |
| `Tools/Multiplayer/run_fire_measure.ps1` | runner |

Everything but the UCLASS shell is inside `#if RTS_WITH_MAP_TESTS`. No `RTS_SURVIVAL_API`, no USTRUCT, no UENUM.

## 4. Switches

| Switch | Effect |
| --- | --- |
| `-FireMeasure` | creates the subsystem; without it nothing of this exists in the world |
| `-FireMeasureSeconds=N` | measure N game seconds, log the final lines, exit the process (0 = until the world ends) |
| `-FireMeasureStartGame` | press the start button and keep the game unpaused |
| `-FireMeasureDrive` | make a fight (implies starting the game) |
| `-FireMeasureAnchorX= -FireMeasureAnchorY=` | middle of the fight instead of the ground under the start camera |
| `-FireMeasureStartTimeout=N` | real seconds the game may take to start (300) |

Without `-FireMeasureDrive` it attaches to whatever the map does: add `-FireMeasure` (and `-FireMeasureSeconds=`) to
any mission or skirmish run.

Runner: `powershell -File Tools/Multiplayer/run_fire_measure.ps1 -Label fire1 -Drive [-Seconds 180] [-Map /Game/...]`
writes `Saved/Multiplayer/<Label>/fire_measure.log` and `results.txt`. From Git Bash `-Map /Game/...` needs
`MSYS_NO_PATHCONV=1` in front.

The driven fight (map `RTS_ToCopySmall`): player 1 gets a Pz IV H, a Panther D, a Pz II Luchs, a PaK 40, an LMG
squad, a Kar98k squad, Panzergrenadiere and an 8 cm mortar 9 m on one side of the ground the start camera looks at;
player 2 gets a T-34/76, a T-26, a BT-7, two Mosin squads and a large mixed squad 9 m on the other side, spawned
again 15 s after they die. The mortar stands 20 m further back and gets no move orders (a turret refuses a target
below its minimum range, `CPPTurretsMaster.h:696`). Player 1's other units get an attack-move across and back every 20 s (team weapons every 60 s),
and every 30 s the first living tank gets an attack-ground order onto the middle of the hostile line and is left
alone for 10 s. A unit type the spawner has no class for is skipped with a `DRIVER skipped` line.

## 5. What the lines mean

All lines start with `RTS_FIRE_MEASURE`; `final=1` marks the lines of the end of the run. Rates are per game second
of the measurement.

### `kind=<weapon kind>`
Kinds: `small_arms_trace` (trace weapons under 19.5 mm with a magazine under 30 rounds), `machine_gun_trace` (trace
under 19.5 mm with 30 rounds or more: machine guns, submachine guns, assault rifles), `autocannon_trace` (trace from
19.5 mm), `autocannon_shell` (direct-fire projectile under 45 mm), `tank_at_shell` (direct-fire projectile from
45 mm, railguns), `artillery_mortar` (arched, splitter, railway cannon), `rocket`, `bomb`, `grenade`, `flame_beam`
(laser, flamethrower, bullet stream), `other` (direct-hit and shrapnel weapons, shells of no known weapon).
`design=` says which design the kind falls under: `d14_replayed_shell` or `d15_firing_state`.

- `shots`: rounds that left a magazine (a bomb bay's bombs, grenades that started to fly).
  `shots_per_firing_weapon_s`: shots divided by the weapon-seconds in which the weapon fired at least once
  (one-second windows).
- `shells_launched`: pooled projectile actors launched, as the projectile reports them; more than `shots` for a
  multi-barrel weapon. `impacts`: one per round (for a D14 kind the larger of shots and shells).
- `bursts`: runs of shots of one weapon with no pause longer than 0.3 s.
- `state_starts`, `state_stops`: **the D15 events.** A firing state is a weapon firing at one target. It starts
  with a shot when the weapon is in no state, or when the target differs from the state's (then no stop is counted:
  the new start says so; `of_which_retargets` counts those starts, so the design can be re-priced with a stop of 3
  bytes on each). It stops when no shot came for 1.5 fire intervals, where the interval is
  `BaseCooldown` (at least 0.1 s). So a magazine reload ends the state. `through_reload_...` is the same with the
  interval taken as the longer of cooldown and reload time: a state that lasts through reloads.
- `targets_acquired / switched / lost`: changes of `GetCurrentTargetActor()` between samples (none to one, one to
  another, one to none). `target_changes_per_weapon_s_with_target` divides by the weapon-seconds with a target.
- `damage_on_units`, `damage_on_others`, `kills`: losses of health credited to this kind (the kind of the weapon
  that last fired from the attacking actor); units are victims a player owns. Area damage gives several events per
  shell. `impacts_without_damage_estimate` = impacts minus damage events, floored at 0: an **estimate** of the
  rounds that hit ground, a prop without health, or nothing.
- `armor_hits`, `armor_bounces`: kinetic shells resolved against an armour plate.
- `naive_bytes_per_s` = rounds x (12 + 10). `design_bytes_per_s` = for a D14 kind shells x (16 + 14); for a D15
  kind starts x 6 + stops x 3 (plus 30 per shell of no known weapon in `other`).

### `kind=overall`
Sums, and: `aiming_things` (turrets, hull mounts, infantry weapons, aircraft weapon components: one per weapon
owner object), `shell_flights_ended` (pool slots that went from active to dormant), `shells_in_flight_*`
(active pool slots per sample), `aim_targets_*` (target changes of the first weapon of each aiming thing: the
events of "send the target id, the client turns the turret"), `damage_events`, `deaths` (every report, credited or
not), `damage_without_known_weapon_kind`, `weapons_firing_in_1s_*` (distinct weapons that fired per one-second
window), `units_in_combat_*` (units that fired or lost health in the last 5 s, counted once a second; a unit is the
soldier, vehicle or building a weapon is attached to), `unit_combat_seconds` (their sum).

### `BYTES`
- `all_naive_bytes_per_s` = every round as shot 12 + impact 10, plus damage events x 6 and deaths x 4.
- `d14_d15_bytes_per_s` = D14 kinds as launch 16 + impact 14 per shell, D15 kinds as start 6 / stop 3, plus the same
  damage and deaths. `d14_d15_states_through_reload_bytes_per_s` uses the longer state rule.
- `..._per_unit_in_combat_s`: the same totals divided by `unit_combat_seconds`.
- `d14_d15_split_*`: where the bytes go. `not_in_any_total_aim_target_bytes_per_s`: aim target changes x 4, shown
  apart.
- No packet, unit id or reliability overhead in any number.

### `FORMATION group=infantry_squad|team_weapon_crew`
A squad is measured from its first move on (before it there are no offsets to compare with). Ten times a second,
for the living soldiers on the ground (not hidden, not attached, with a controller, not in a transport):
- squad centre = mean of their locations; "on the move" = at least one soldier follows a path of an ordered move:
  its path follower is `Moving`, its own command (`ASquadUnit::GetActiveCommand()`) is `IdMove`, `IdPatrol`,
  `IdMarch` or `IdRetreat`, and it holds no cover assignment. A soldier that steps into cover, closer to its target
  (`IdNoAbility_MoveCloserToTarget`) or out of the way does not put its squad on the move and takes no new offsets.
- `on_the_move_soldier_seconds`: measured soldier-time while the squad was on the move or stopped under 2 s ago.
- Offsets are taken (`offset_captures`) when the squad starts to move (`move_start`), when the end of the first
  soldier's path jumps more than 1 m while on the move (`redirect`: a new order), or when the list of living
  soldiers changes (`membership`). `offsets_assigned` = soldiers x captures: the 4-byte messages.
- `throttled_skipped_pct`: soldier-time skipped because the optimizer ticked the soldier's movement slower than
  0.15 s. Throttled soldiers still count in the centre.
- `activity_pct`, first that applies: `cover` (holds a cover assignment), `combat` (the soldier's combat flag),
  then while the squad is on the move or stopped under 2 s ago: `marching` (follows a path, more than 3 m from its
  end) or `arriving`; else `standing`.

### `FORMATION_REF reference=...`
The distance between the soldier and each of four places:
1. `centre_plus_start_offset_rotated`: centre + the soldier's offset at the capture, turned by the angle between
   the squad's direction at the capture (towards the end of the first soldier's path) and the direction the centre
   moves in now (updated while the centre moves faster than 30 cm/s).
2. `centre_plus_start_offset`: the same without the turn.
3. `first_soldier_plus_start_offset`: the first soldier of the squad's list + the soldier's offset from it at the
   capture.
4. `first_soldier_plus_game_table_offset`: the first soldier + the game's own fixed offset for the soldier's place
   in the list (section 2). Extra to the three that were asked for: it needs no offset message, and it is what the
   path copies aim at while marching.

`on_the_move:error_cm_p50/p95/max`, `within_25/50/100cm_pct`: only of the soldier-time in which the squad was on
the move or stopped under 2 s ago (`on_the_move_soldier_seconds`); a standing squad is not in them.
`in_formation_pct_of_activity`: share of each activity's time within 50 cm, over all measured time, so `combat`,
`cover` and `standing` say how well the last offsets still hold after the move.
Bytes: `formation_bytes_per_s` = 74 B/s per squad-second in which a soldier of the squad moved (the squad's stream)
+ 74 B/s per soldier-second moving further than 50 cm from its place + 12 B each time such a soldier stops there
+ 4 B per assigned offset (not for reference 4). `every_soldier_alone_bytes_per_s` = 74 B/s per moving
soldier-second. `formation_pct_of_alone` is the ratio. "Moving" = faster than 10 cm/s.

### `RESULT`
`PASS` when at least one round was fired, `NO_FIRE` otherwise (the runner fails on it), `FAIL` when the game did not
start. It repeats the three byte totals.

## 6. Known limits (read before trusting a number)

- Listening to the three map-test hooks switches on the game's own report work in `UHealthComponent::TakeDamage`
  and `AProjectile` (they skip it when nobody listens), so a run with `-FireMeasure` is not perfectly passive.
- Player 1's units of the driven fight are not spawned again: when they are all dead the fight is over before the
  run is. Reports of the game before the measured time starts are not counted.

- A magazine that is emptied without firing (single-burst weapons with fewer rounds left than a burst,
  WeaponData.cpp:2100-2104) counts as shots. A reload that finishes in the same frame as the last round hides
  rounds.
- One round of a multi-trace weapon is several traces; one round of a laser or flamethrower is several damage
  ticks; a charge-up railgun spends its round before the shell leaves.
- The firing-state rule knows only `BaseCooldown`: a burst weapon whose pause between bursts is its cooldown keeps
  one state across bursts, as intended, but the pause between the rounds of a burst is not readable.
- Damage is credited through the attacking actor, so a vehicle with a gun and a machine gun credits the kind that
  fired last. `damage_without_known_weapon_kind` says how much could not be credited.
- A move that uses the player's planned destinations (every player move of squads only) has no formation by
  design: its soldiers walk to cover points. The driver's orders go through `MoveUnits`, which uses the offset
  copies. A mission's own squads may use either.
- The captured offsets are the soldiers' places when the order arrives, which after a fight are cover places, not
  a formation; reference 4 does not have that problem but only holds while marching.
- The 74 B/s per moving entity is the figure measured for a single soldier; a squad centre moves more smoothly and
  would likely cost less.

## Results of the first run (`fm_drive`, 2026-12-17)

Fight driver on RTS_ToCopySmall, 180 s, 14 units spawned, hostile side respawning. One run; no soldier was tick-throttled. Units in combat: mean 12, p95 39.

### Weapon fire

| Kind | Shots/s | Naive B/s | D14/D15 B/s |
|---|---|---|---|
| Small arms (trace) | 0.89 | 19.6 | 4.6 |
| Machine guns (trace) | 8.59 | 189.1 | 8.7 |
| Autocannon shells | 0.57 | 12.6 | 17.2 |
| Tank and AT shells | 0.57 | 12.5 | 17.0 |
| Artillery and mortar | 0.10 | 2.2 | 3.0 |
| Bombs, grenades, other | 0.10 | 2.1 | 3.0 |
| Damage events (4.2/s) and deaths (0.44/s) | | 27.1 | 27.1 |
| **Total** | 10.8 | **265** | **80** |

- Per unit in combat: 22 B/s naive, 6.8 B/s with D14 and D15. A moving unit costs 74 to 84 B/s for its movement, so weapon fire is a small share in either design.
- The saving of D15 is almost all machine guns (189 to 9 B/s).
- Exact replay of shells (D14) costs slightly MORE than the naive count (larger events), about 40 B/s for the whole fight: 1.3 shells per second, at most 12 in flight.
- Not in any total: turret aim target changes, 6.9 per second, about 27 B/s at 4 bytes each.
- Scaled linearly to 325 units in combat (not measured at that size): about 7 KB/s naive, about 2.2 KB/s with D14 and D15, against the 90 KB/s budget.

### Infantry formation

Squad activity in this fight: marching 0.7 %, arriving 4.7 %, combat 36 %, cover 50 %, standing 9 %.

| Reference for a soldier's place | In place while marching | In place in combat | In place in cover | Bytes vs every soldier alone |
|---|---|---|---|---|
| Squad centre + start offset, rotated | 79 % | 39 % | 19 % | 143 % |
| Squad centre + start offset | 95 % | 51 % | 25 % | 131 % |
| First soldier + start offset | 93 % | 61 % | 41 % | 118 % |
| First soldier + the game's fixed offset table | 20 % | 35 % | 35 % | 130 % |

- While marching, soldiers keep their place (93 to 95 % within 50 cm, offsets not rotated). In combat and in cover they do not: each soldier goes to its own cover or firing position.
- In a fight, "one stream per squad plus soldiers that left formation" costs MORE than a stream per soldier (118 to 163 %), because most soldiers are out of formation most of the time and the squad stream comes on top.
- The game's own fixed offset table does not predict where soldiers are (20 % while marching), because of the random 0.8 to 1.2 factor and the doubled last offset. Offsets would have to be sent.
- Limits: 282 soldier-seconds on the move, one fight, one map. The marching numbers agree with the earlier replay (PathAdherence_KeyframeReplay_Results_Multiplayer.md section 11: about 50 against 74 B/s per soldier while marching).

### Conclusions

1. D14 and D15 stand. Weapon fire is cheap in both; D15 is worth doing for machine guns, D14 costs about 40 B/s per fight for exact shells.
2. Soldiers placed from their squad is a marching-only optimisation. In combat every soldier needs its own stream. Start with a stream per soldier; add the squad stream later for squads on a move order, if the bandwidth measurement asks for it.
3. Movement stays the main cost; the budget work belongs there (tolerance outside the camera view, tick-aligned sends).
