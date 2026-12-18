# Event stream design: the client sees and hears the fight (milestone M2, multiplayer)

State of this note: DESIGN ONLY. Nothing here is built, compiled or run. Written 2026-12-18 while slice 5 and
slice 6 were still being edited, so line numbers are of that working tree and every site also names its
function. Paths are relative to `Source/RTS_Survival/` unless they start with `Docs/` or `Tools/`.
Blueprints could not be read (editor bridge down); every place where a Blueprint decides is marked **[BP]**.

It answers the owner's question: "How does it work with the infantry animations and them firing on the client?
As well as the sounds?"

Short answer. Today a client soldier only moves. Under this design:

- The host sends each soldier's **combat state** (stance, aim, reload, cover pose, suppression) as a small
  latest-wins record next to its movement.
- The host sends one small **burst event** per trigger pull. The client's own copy of the weapon then runs the
  game's normal fire code (montage, muzzle flash, tracer, impact, launch sound, fly-by) with damage switched off.
- Shells are replayed exactly from a **launch event** and **impact events** (D14).
- Deaths, breaks and ability casts are **must-arrive events** played at host time; what stays afterwards
  (holes, chunks, health, corpse-less removal) is also kept as **state** so a late joiner ends up right.
- No sound is ever sent. Every sound comes out of the client's own presentation code, its own camera and its
  own audio system. Only per-player voice and announcer lines that have no visible cause get a small notice.

Expected cost in the fight model of section 0.3: about 7 KB/s on top of the 15 KB/s of movement (cap 90),
host about 0.05 ms per frame on top of 0.27 ms. Both are estimates until measured.

---

## 0. Ground rules, findings, fight model

### 0.1 Rules this design follows

1. Accuracy of what the player sees and hears first, runtime cost second, ease of building never.
2. Single player: every host hook is `FRTSNetEventNotes::X(...)`, an inline function whose first test is
   `FRTSNetRole::GetIsNetworkedMatch(World)` (one pointer test, `Game/Net/RTSNetRole.h:44`). Client gates are
   `FRTSNetRole::GetIsConnectedClient`. Gates sit on decisions (start a timer, roll a number), not on results.
3. The client decides no gameplay: no damage, no kill, no gameplay roll. Cosmetic rolls are client-local unless
   section 3 says "must match".
4. State versus event. Anything that lasts (aiming at X, health, a hole in a wall) is STATE and must be
   recoverable by a late joiner or after loss. A one-shot (a burst, a shell, a death animation) is an EVENT and
   may be dropped when stale, as long as the state it leaves behind arrives another way.
5. The host sends regardless of the host's own camera. `bIsSeen`, `URTSOptimizer` and
   `GetIsWeaponHiddenInGame` are presentation choices; the client makes them itself with its own camera.

### 0.2 What the code is today (findings the design rests on)

| Finding | Where | Consequence |
|---|---|---|
| Nothing in `Weapons/` replicates; a weapon state is a local `UObject` on each machine | `Weapons/WeaponData/WeaponData.h:646` `UWeaponState` | The client already owns a weapon state per weapon. It can be driven by host events |
| Only `AStandaloneTurret` has a client gate on its engage loop | `Weapons/Turret/StandaloneTurret/StandaloneTurret.cpp:157` `BeginPlay`, `:131` `RemoveWallTurret` | **Unverified: a client tank's turrets may search and fire on their own today.** `ATankMaster::SetUnitToIdleSpecificLogic` (`Units/Tanks/TankMaster.cpp:1226`) calls `SetAutoEngageTargets` (`:1233`) with no gate; whether it runs on a client copy depends on [BP] and on the command system. M2 gates it regardless (W0, section 3.2) |
| A normal soldier's weapon owner set-up and first auto-engage are not in C++ | `AInfantryWeaponMaster::SetupOwner` (`Weapons/InfantryWeapon/InfantryWeaponMaster.cpp:1346`) is only called from swap/switch (`SquadUnit.cpp:4188`, `:4341`) | **[BP] must be checked first by package A**: a puppet's weapon needs `SetupOwner` but must never auto-engage |
| Damage, heal, module damage, death are gated on a client | `RTSComponents/HealthComponent.cpp:165` `TakeDamage`; `HealthComponentModules.cpp:31`; `ArmorCalculationModuleDamage.cpp:131`; `TriggerDestroyActor` gates | The client may run the full fire and impact presentation code: every `TakeDamage` answers 0 |
| Health is not carried in any way | no `Replicated`/RPC outside `Game/Net` | No health bars, no damage smoke, no module icons on a client |
| Ungated apply paths exist | `UHealthComponent::SetCurrentHealth` (`HealthComponent.cpp:213`), `UArmorCalculation::SetModuleHealth` (`ArmorCalculationModules.cpp:1158`) | Health and module state can be applied on the client and drive bar, thresholds, BP smoke, icons |
| A dead soldier's puppet is destroyed without any death look | `FRTSNetClientSquads::RemovePuppet` (`Game/Net/State/RTSNetClientSquads.cpp:339`) -> `ASquadController::RemoveHostDrivenSoldierPuppet` (`Units/SquadController.cpp:4104`) | Section 3.3 |
| A soldier's movement entry has no spare bits | `Game/Net/State/RTSNetMoveEntry.h:62-123` | Combat state gets its own entry kind; slice 5's entry is not touched |
| The client draws at one host time per frame | `FRTSNetClientUnits` `M_RenderHostSeconds = HostClock.GetRenderTime(...)` (`RTSNetClientUnits.cpp:188`) | The event playout queue uses exactly this value, after the units were drawn |
| The send budget already has an unused `Events` class | `Game/Net/State/RTSNetSendBudget.h:13` | Events count against the total (90 KB/s) only; movement cannot take more than 60 |
| A batch of an unknown entry kind is passed over; all batches share one number space and one ack | `RTSNetMoveBatch.h:8`, `RTSNetAckWindow.h` | Events are new entry kinds on the existing unreliable batch; the existing ack tells which arrived |
| Map actors are named by level + actor name strings on the wire | `RTSNetWorldRecords.h` kind `0x02` | A compact map id is needed (section 2.3) |
| Removal of `ADestructableEnvActor` map actors (trees, props, walls, bridges, map resources) is not told | `RTSNetHostWorld.cpp:91` `GetIsClassWhoseMapRemovalIsTold` | Their death becomes event + state in M2 (section 3.4) |
| Voices, announcer and music key on "player 1" and the first controller | `Game/Players/RTSPlayerStates.cpp:27`; list in section 3.6 | Local-player routing is part of M2 |
| Team weapon guns replicate only with `-RTSNetTeamWeaponGuns` | `Game/Net/State/RTSNetHostSquads.cpp:30-84` | Prerequisite P1 (section 5) |
| Host rolls that decide what is seen are unseeded `FMath` | lists in sections 3.2-3.4 | Host sends the outcome, or a seed it rolled ("rolled seed", section 2.9) |

### 0.3 Fight model used for every rate below

300 soldiers and 60 vehicles, all engaged, both players' cameras on it (worst case for relevancy).
Derived from the weapon tables (`Game/GameState/CPPGameState.cpp` ~2740-3240) and the one measured fight
(`Docs/Multiplayer/FireRates_FormationOffsets_Measurement_Multiplayer.md`: 0.9 shots/s per unit in combat,
4.2 damage events/s and 0.44 deaths/s for 12 units). Burst sizes are [BP]; 5 rounds assumed.

| Source | Assumption | Per second |
|---|---|---|
| 240 riflemen (Kar98k/Mosin: cooldown 3.0 s +-30 %, mag 5, reload 6 s) | 5 shots per 21 s | 58 single shots |
| 40 infantry MG/SMG (MG34: mag 50, 0.4 s between bursts, reload 6 s) | 10 bursts per 15 s | 27 bursts (133 rounds) |
| 20 soldiers with AT or special weapons | one shell per 8 s | 2.5 shells |
| 60 vehicle main guns | one shell per 6 s | 10 shells |
| 60 vehicle MGs (coax, hull) | as infantry MG | 40 bursts (200 rounds) |
| Trigger pulls of trace weapons (one event each) | | **125** |
| Rounds the client draws (tracers, impacts) | | about 390 |
| Shells in flight events | launch + 1.3 impacts (bounces) | **12.5 launches, 16 impacts** |
| Damage applications | 0.35 per unit | about 125, coalesced to at most 10 Hz per unit |
| Deaths | peak | 5 (soldiers 4, vehicles 1) |
| Soldier combat-state changes | 1 per soldier | 300 |
| Turret/hull aim goal changes | 0.5 per mount, 90 mounts | 45 |

---

## 1. Inventory

Columns: **Host site** = where the host decides or triggers it. **Today** = what triggers presentation on the
host / what the client shows now. **Carrier**: S = continuous state, E = discrete event, D = derived on the
client from other data, N = not sent. **Class** (section 2.4): `A*` must arrive, `A(n)` resent until acked
but dropped when older than n ms, `U(n)` sent once and dropped when older than n ms, `LW` latest-wins state with
ack, `OS` object state (reliable, versioned, late join). Bytes include the address and the 1-byte type; class A
adds 2 bytes of sequence. Rates are for the fight model.

### 1.1 Infantry

| # | Thing | Host site (function, file:line) | Today: host trigger / client shows | Carrier | Bytes | Rate /s | Class | Ordering |
|---|---|---|---|---|---|---|---|---|
| I1 | Walk/run animation | `ASquadController::UpdateSquadUnitAnimationStates` `Units/SquadController.cpp:1614` | per frame from velocity / **works** (`FRTSNetClientSquads::DrawPuppet` `:502`) | D (velocity of keyframes) | 0 | - | - | - |
| I2 | Stance (stand/crouch/prone) | `USquadUnitAnimInstance::OnStartAimingWhileIdle` `AnimSquadUnit/SquadUnitAnimInstance.cpp:2007` (`RandBool`), `OnStartWalking` `:2025` | host roll / nothing | S: soldier combat state | in I-state: 4-6 per change | 300 total | LW | applied at the batch stamp + render delay |
| I3 | Aim pose and aim yaw | `AInfantryWeaponMaster::GetIsTargetWithinAngleLimitsAndSetAO` `InfantryWeaponMaster.cpp:1488` -> `SetAO_Idle` `:1554`, `SetAO_Walking` `:1573`, `ResetTarget` `:1470` | 0.3 s engage timer / nothing | S: same record (bit + 1 byte yaw) | same | same | LW | same |
| I4 | Cover pose, peek, trench pose | `ASquadUnit::EnterAssignedCover` `SquadUnit.cpp:1245`, `ExposeFromStandingCover` `:2360`, `ReturnToProtectedCover` `:2470`, `ClearCoverStateInternal` `:2502` | cover finder (puppets not registered, `:3111`) / nothing | S: same record (pose nibble) | same | same | LW | same |
| I5 | Fire: montage, muzzle, shell case, tracer, impact, launch sound | `UWeaponState::FireSingleShot` `WeaponData.cpp:1423`, `InitSingleBurstMode` `:1486`, `InitRandomBurst` `:1534` | weapon timer; muzzle gated by `GetIsWeaponHiddenInGame` `:2078`, batchers cap per frame / nothing (or unsynced local fire, see 0.2) | E: `TraceBurst`, client generates the rounds (D15) | 10-11 | 85 infantry | U(250) | played at host time; muzzle is where the puppet is drawn |
| I6 | Reload montage | `UWeaponState::Reload` `WeaponData.cpp:1636` -> `ASquadUnit::OnWeaponReloadStarted` `SquadUnit.cpp:2325` -> `PlayReloadAnim` anim `:812` | weapon timer / nothing | S: same record (bit + 1 byte duration) | +1 | 14 | LW | montage scaled to the remaining time |
| I7 | Weapon switch / weapon handed on at death | `ASquadUnit::OnSecondaryWeaponLoaded` `:4267`, `SwapWeaponsWithUnit` `:4142` | command / nothing | S: object state facet `SoldierWeapon` (class number) + `PlayerNotice`-free | 6 | <1 | OS | before the next burst of that slot (burst is held 300 ms for it) |
| I8 | Grenade throw, flight, explosion | `UGrenadeComponent::StartThrowForThrower` `GrenadeComponent.cpp:1484`, `AGrenadeActor::ThrowAndExplode` `:212`, `Explode` `:672` | ability / nothing | E: `GrenadeThrow` + `GrenadeExplode` | 17 + 12 | <1 | A(4000), A* | throw at host time; explosion snaps to the host's point |
| I9 | Rifle grenade, AT launcher | `URifleGrenadeComponent::OnGrenadeLaunched` `RifleGrenadeComponent.cpp:227`; AT = projectile weapon state | weapon / nothing | E: `ShellLaunch`/`ShellImpact` (3.2) | see P1 | in shells | A | D14 |
| I10 | Suppressed (prone), knocked down | `ASquadUnit::BeginSuppression` `SquadUnitSuppression.cpp:19`, `EndSuppression` `:72`; `UBehSquadKnockedDown::KnockDownSoldier` `BehSquadKnockedDown.cpp:95` | behaviour / nothing | S: bits in I-state; E `Knockdown` for the fall direction | bits; 6 | few | LW; U(400) | - |
| I11 | Working loops: repair weld, shovel, medic, scavenge, march, parachute | `URepairComponent::PlayRepairAnimation` `:145`; `UFieldConstructionAbilityComponent::PlayConstructionAnimation` `:796`; `UMedicComponent::UpdateHealAnimation` `:689`; `ASquadUnit::OnScavengeStart` `:5346`; `ExecuteMarch` `:3733` | command code / nothing | S: activity nibble in I-state; the facing comes from keyframes | same | rare | LW | - |
| I12 | Death look, ragdoll, corpse | `ASquadUnit::UnitDies` `SquadUnit.cpp:4736`, `RecordDeathHit` `SquadUnitStress.cpp:46`, `UnitDies_StartDeathSequence` `:4902`, `StartRagdoll` `SquadUnitRagdoll.cpp:67`, `URTSCorpseSubsystem::TryAddCorpse` `:170` | damage / puppet vanishes | E: `Death` (soldier body); roster removal stays the state | 12 | 4 | A* | puppet outlives its roster slot until the event played (3.3) |
| I13 | Run over: scream, blood | `ASquadUnit::OnRunOverByVehicle` `SquadUnitVehicleCrush.cpp:64` | crush subsystem (host) / nothing | E: flag + drive direction in `Death` | 0 | - | A* | - |
| I14 | Garrison / transport seat | `UCargo::AttachUnitAndDisableMovement` `Cargo.cpp:370`, `DetachUnitEnableMovementAndPlaceNearEntrance` `:433` | command / soldiers follow by world keyframes | S: seat (carrier in squad look, seat index in I-state); movement entries stop while seated | 2 | rare | LW | attach when both carrier and puppet exist |
| I15 | Team weapon crew role loops, pack/deploy | `ATeamWeaponController::SetTeamWeaponState` `TeamWeaponController.cpp:2776`, `ArmCrewAnimationSlot` `:4150`, `StartCrewTransitionMontages` `:4282` | controller tick (off on client) / nothing | S: TW state in squad look, crew role nibble in I-state | 1 + 1 | rare | LW | - |
| I16 | Squad veterancy camo, rank icon | `ASquadController::OnUnitLevelUp` `SquadController.cpp:1728`, `ApplyVeterancyCamoToSquadUnits` `:4024` | XP / nothing (puppet spawn applies no camo, `:4041`) | S: level in squad look | 1 | rare | LW | puppets spawned later read the level |
| I17 | Squad health bar, soldier count | `USquadUnitHealthComponent::NotifySquadOfState` `SquadUnitHealthComponent.cpp:86` | damage / aggregate never seeded on client | S: health per soldier in look record | 5-6 | in 125 | LW | - |
| I18 | Voices: fire, stressed, death, promoted, idle chatter | `ASquadUnit::OnWeaponFire` `:3030`, `DetermineDeathVoiceLine` `:4581`, chatter timer `SquadUnitSpatialVoiceLinePlayer.cpp:72` | local probability rolls / nothing | D: fall out of the client's own fire, death and level code | 0 | - | - | - |
| I19 | Footstep dust | anim notifies `AnimNotifies/FootDownNotifies.cpp:7` | animation / works | D | 0 | - | - | - |
| I20 | Reinforcement arrives, crew escape reveal | `USquadReinforcementComponent::SpawnMissingUnits` `:610`; `UVehicleCrewEscapeSubsystem::RevealEscapee` `:1763` | host / roster adds or shows the slot | S: roster (exists) ; E `CrewEscape` for the climb-out | 0; 11 | rare | exists; A(3000) | - |

### 1.2 Weapons, shells, vehicles, aircraft

| # | Thing | Host site | Today: host / client | Carrier | Bytes | Rate /s | Class | Ordering |
|---|---|---|---|---|---|---|---|---|
| W1 | Turret yaw and pitch | `ACPPTurretsMaster::RotateTurretToActor` `Weapons/Turret/CPPTurretsMaster.cpp:1923`, `RotateTurret` `:2037` (tick), `UpdateTargetPitchCPP` `:165`; `AStandaloneTurret::UpdateAimSolution` `StandaloneTurret.cpp:962` | 0.3 s engage timer + tick / client turret idle or self-aiming | S: `MountAim` (goal = target address or point; client turns at `RotationSpeed`) | 8-12 | 45 | LW | goal applied at batch stamp; the client aims at the DRAWN target |
| W2 | Hull weapon aim | `UHullWeaponComponent::OnUpdateMeshOrientation` `HullWeaponComponent.cpp:842` (0.33 s timer) | timer / as W1 | S: same record | same | in W1 | LW | - |
| W3 | Vehicle MG / autocannon trace fire | as I5; owners `ACPPTurretsMaster::FireAllWeapons` `:2233`, `UHullWeaponComponent::AllWeaponsFire` `:806` | weapon timer / as I5 | E: `TraceBurst` | 10-11 | 40 | U(250) | as I5 |
| W4 | Continuous weapons: flame, laser beam, bullet stream | `UWeaponStateFlameThrower::FireWeaponSystem` `:359`; `UWeaponStateLaser::FireWeaponSystem` `:52`; `UWeaponStateBulletStream::FireWeaponSystem` `:60`, `OnStopFire` `:52` | timers, looping sound attached / nothing | S: loop-fire bit + aim point in `MountAim` / I-state | 0-7 | rare | LW | a stop can never be lost: it is state |
| P1 | Shell launch: recoil, muzzle, sound, camera shake, shell | `UWeaponStateProjectile::FireProjectileWithShellAdjustedStats` `WeaponData.cpp:3003` -> `AProjectile::SetupProjectileForNewLaunch` `Projectile.cpp:303`; arc `:648`, rocket `:747`, vertical `:791`, railway `:858`, rail rocket `:956`, homing `:1171`, barrage `:416` | weapon / nothing | E: `ShellLaunch` (host's final position and velocity, D14) | 23-30 | 12.5 | A(flight) | launch at host time: the shell leaves where the gun is drawn |
| P2 | Shell hit: penetrate, bounce (new course), over-penetrate, shatter, shield, ground, air burst, wall pass | `AProjectile::OnAsyncTraceComplete` `:2369`, `ArmorCalc_KineticProjectile` `:2870`, `HandleProjectileBounce` `:2618`, `OnOverPenetratingArmorHit` `:2841`, `ContinueThroughWall` `:2527`, `HandleShieldHit` `:2538`, `SpawnExplosionHandleAOE` `:2674`, `HandleTimedExplosion` `:1913` | 0.15 s async trace / nothing | E: `ShellImpact` (point, normal, result, surface, new course) | 16-22 | 16 | A* | must be on the client before host time + render delay; sent twice (2.5) |
| P3 | Incoming whistle, shell trail, landscape crater decal, ground fire | `AProjectile::ScheduleDescentSound` `:1793`, `SetupNiagaraWithPrjVfxSettings` `:3067`, `TryRequestGroundFire` `:2077`, decal `:2689` | projectile / nothing | D: the replayed shell and its impact run the same code | 0 | - | - | - |
| P4 | Damage text popups, "shot connected/bounced" voice | `Projectile.cpp:3328-3477`; `ATankMaster::OnProjectileHit` `TankMaster.cpp:1551` | humans only / nothing | D: from `ShellImpact` (result + shooter) | 0 | - | - | - |
| P5 | HE knockdown of infantry | `FHEShellKnockdown::KnockDown` (`HEShellKnockdown.cpp:87`) | host / nothing | S+E: I10 | - | - | - | - |
| V1 | Fire recoil of hull and gun | `ACPPTurretsMaster::PlayWeaponAnimation` `:774` -> `UVehicleFireFeedbackComponent::NotifyWeaponFired` `VehicleFireFeedbackComponent.cpp:40` | fire / nothing | D: from P1 and W3 (random jitter stays local) | 0 | - | - | - |
| V2 | Tracks, wheels, exhaust | `UTrackedAnimationInstance::SetMovementParameters` `TrackedAnimationInstance.cpp:22` | velocity / **works** (`RTSNetClientUnits.cpp:176`) | D | 0 | - | - | - |
| V3 | Engine loop pitch | `ATrackedTankMaster::UpdateEngineSound` `TrackedTankMaster.cpp:1405` reads bone velocity | timer / likely silent or idle on a client (physics off) | D: read `GetVelocity()` on a host-driven copy | 0 | - | - | fix in package C |
| V4 | Health bar, damage smoke/fire at thresholds, hit decals | `UHealthComponent::TakeDamage` `HealthComponent.cpp:161` -> `UpdateHealthBar` `:704` -> `NotifyHealthLevelChange` `:764` -> `Bp_OnHealthChanged` | damage / nothing | S: `Look` record field Health | 5-6 | <=125 | LW | - |
| V5 | Module damage: icons, popups, voice, engine fire, cook-off, fuel fire, panels shot off | `ATankMaster::OnModuleStateBatchCommitted` `TankMasterModules.cpp:871`; rolls `StartEngineFireChance` `:178`, `StartAmmoCookOffChance` `:213`, `StartFuelFireChance` `:806` | host rolls / nothing | S: `Look` fields Modules + Burning bits | 2-9 | few | LW | - |
| V6 | Shield value, shield hit flash | `UShieldComponent::ApplyShieldDamage` `ShieldComponent.cpp:97`; `AProjectile::SpawnShieldAbsorbedImpact` `:2582` | host / nothing | S: `Look` field Shield; flash D from `ShellImpact` result | 1 | few | LW | - |
| V7 | Vehicle death: explosion, voice, panels, crew bodies | `ATankMaster::UnitDies` `TankMaster.cpp:641`; `BP_OnUnitDies` [BP] -> `DestroyAndSpawnActors` `TankMasterModules.cpp:317` | damage; bodies and debris only when the HOST sees it (`OnUnitDies_GetIsSeen` `:1769`) / pawn vanishes, wreck appears plain | E: `Death` (vehicle body: type, flags, kill direction, seed) | 11 | 1 | A* | the host's pawn lingers hidden so the event can play on the client's (3.3) |
| V8 | Wreck look: pose, char, chain blasts, debris, wheel throw, turret toss, engine-fire death | `MakeWreckSpawnedCallback` `:336`, `FWreckRegularDeath::StartOnWreck` `WreckRegularDeath.cpp:77`, `UWreckTurretTossComponent::StartToss` `WreckTurretTossComponent.cpp:25`, `LaunchTurret` `:151` | host only, unseeded `FMath` / plain wreck | S: slice 6 `Remnant` record gets a dressing block in Extra (variant, flags, seed) + settled part transforms | +7, +12 per part | 1 | OS (slice 6) | the wreck id is given after the death; the dressing rides the wreck's own record |
| V9 | Crew escape | `UVehicleCrewEscapeSubsystem::StartEscape` `VehicleCrewEscapeSubsystem.cpp:303`, `SpawnCrewSquad` `:769` | host; animation only when the host sees it / soldiers pop in | E: `CrewEscape` (squad, seed); the squad itself is roster state | 11 | <1 | A(3000) | - |
| V10 | Dig-in, nomadic deploy/pack, harvest working state | `ATrackedTankMaster::OnStartDigIn` `:1316`; `ANomadicVehicle::ExecuteCreateBuildingCommand` `NomadicVehicle.cpp:724` (gated), `OnFinishedConvertingToBuilding` `:923`; `UHarvester::HarvestAIAction_PlayHarvesterAnimation` `Harvester.cpp:1174` | host / nothing | S: `Look` field Mode (+ progress as predicted timer) | 2-4 | rare | LW | - |
| V11 | Veterancy camo, rank icon, level-up FX | `URTSExperienceComp::OnLevelUpOwner` `ExperienceComponent.cpp:224`; `ATrackedTankMaster::OnUnitLevelUp` `:498` | XP / nothing | S: `Look` field Level; FX D from the change | 1 | rare | LW | - |
| V12 | Repair welding | `URepairComponent::StartRepairTarget` `RepairComponent.cpp:346` (gate before the visuals) | host / nothing | S: I11 activity + target in squad look | - | rare | LW | - |
| A1 | Aircraft state: landed, VTO, landing, bay | `AAircraftMaster::Tick` `AAircraftMaster.cpp:400`, `UpdateLandedState` `:1178` | host tick; **the client copy runs its own state machine** / wrong or none | S: `Look` field Mode = `EAircraftLandingState` | 1 | rare | LW | gate the client's machine |
| A2 | Strafe volley: tracers, ground hits, near-miss, sounds | `UWeaponStateAircraftStrafeGun::FireWeaponSystem` `WeaponStateAircraftStrafeGun.cpp:56`, `PlanVolley` `:219`, `ApplyRoundImpact` `:514` | host / nothing | E: `StrafeVolley` (aim centre + rolled seed) | 16 | <5 | U(400) | - |
| A3 | Bombs: release, fall, explosion | `UBombComponent::ThrowBombFromEntry` `BombComponent.cpp:315`; `ABombActor::OnHitActor` `BombActor.cpp:386` | host / nothing | E: `ShellLaunch` kind Bomb + `ShellImpact` | 23 + 16 | <5 | A | D14 |
| A4 | Aircraft crash: engine fire, spin, break-up, impact | `UAircraftDeathComponent::StartDeath` `AircraftDeathComponent.cpp:386` (seed from `GetUniqueID`, `:404`), `Impact` `:768` | host / wreck appears (slice 6 kind 9) | E: `Death` (aircraft body: seed, velocity) + `OneShot` CrashImpact; position stays keyframe-driven | 15 + 12 | rare | A* | - |
| A5 | Fly-by stingers, engine sound | `FAircraftSoundController::FlyBySound_OnAirborne` `AircraftSoundController.cpp:371` | landed state / wrong state | D: from A1 | 0 | - | - | - |

### 1.3 Abilities, destruction, world, audio, UI

| # | Thing | Host site | Today: host / client | Carrier | Bytes | Rate | Class |
|---|---|---|---|---|---|---|---|
| G1 | Global ability cast: marker, 2D sound, announcer, enemy air warning | `UGlobalAbility::ExecuteAbilityAtLocation` `GlobalAbilities/GlobalAbility.cpp:130`; `UGlobalAbilitiesManager::TryExecuteAbilityAtLocation` `GlobalAbilitiesManager.cpp:1329` (gated) | host / nothing | E: `AbilityCast` | 20-27 | rare | A(5000) |
| G2 | Barrage shells and off-map launch sound | `UGA_Barrage::LaunchSingleShell` `GA_Barrage.cpp:197`, `FireSingleShell` `:176` | host rolls scatter / nothing | E: `ShellLaunch` kind Barrage (+ off-map flag), `ShellImpact` | 25 | bursts | A |
| G3 | Strip-flight drops: incendiary canister, flare, payload, air mine | `UGA_IncendiaryAirStrike::DropCanister` `:91`; `UGA_FlareCurtain::DropFlare` `:25`; `UGA_ResourceDrop::DropPayload` `:161`; `UGA_AirMinefield::DropMine` `:116` | host / payload and mine arrive as slice 6 `Follower`; canister and flare not at all | E: `OneShot` Drop (kind, point); landing FX `OneShot` | 12 | rare | A(3000) |
| G4 | Radixite nuke, Sonnengewehr, freeze strike | `ARadixiteNuke::StartNuke` `RadixiteNuke.cpp:154` (arc uses the LOCAL camera, `:336`); `ASonnengewehrBeam::StartStrike` `:135`; `UFreezeStrikeSubsystem::FireStrikeAt` `:552` | host / nothing | E: `AbilityCast` with the arc direction; the client runs the same actor with damage off | 22 | rare | A* |
| G5 | ICBM | `UICBMLaunchComponent::LaunchReadyRockets` `ICBMLaunchComponent.cpp:242`; `AICBMActor::HandleImpact` `ICBMActor.cpp:324` (no gates) | anybody / unsynced | E: `ShellLaunch` kind ICBM + `ShellImpact` | 23 + 16 | rare | A* |
| G6 | Mines: trigger click, explosion | `AFieldMine::TriggerMineForActor` `FieldMine.cpp:185`, `HandleMineDetonation` `:219` | host / mine copy is removed silently | E: `OneShot` MineTrigger, `Death` of the runtime copy | 7, 8 | rare | A(1500), A* |
| X1 | Prop, tree, wall, bridge, map resource dies (collapse, swap mesh, fall) | `ADestructableEnvActor::TakeDamage` `DestructableEnvActor.cpp:398`, `OnUnitDies` `:560`; crush `HandleBeginOverlap_*` `:679/719/760`; `FVerticalCollapseOnCrushed::ComputeFallDirection` `:187` | host / **nothing: the actor stays standing** | E: `Death` (map body: look, fall direction) + OS facet `Dead` | 8 | 1-3 | A* + OS |
| X2 | Wall shell holes | `UWallHoleDamageComponent::OnOwnerDamaged` `WallHoleDamageComponent.cpp:231` -> `ApplyHit` `:323` | host / nothing | E: `Break` hole + OS facet `Holes` | 15 | ~1 | A(2000) + OS |
| X3 | Wall chunks | `UWallChunkDamageComponent::HideChunksAroundHit` `WallChunkDamageComponent.cpp:259` (roll ~`:287`, must match) | host / nothing | E: `Break` chunk list + OS facet `ChunkMask` (13 B) | 9-14 | ~1 | A(2000) + OS |
| X4 | Tank breaches a wall | `UWallTankBreachComponent::ApplyBreachStep` `WallTankBreachComponent.cpp:690`, `OnTopFallen` `:857`, `SpawnRubble` `:1425` | host (gate `:237`) / nothing | E: `Break` breach step + OS facet `Breaches` | 22 | rare, 10 Hz while crossing | A(2000) + OS |
| X5 | Apartment pieces | `AApartmentDestructibleActor::BreakSlot` `ApartmentDestructibleActor.cpp:804`, `CheckStructure` `:865` (physics marks slots fallen) | host / nothing | E: `Break` slot (+ push velocity) + OS facet `Slots` | 11 | bursts | A(2000) + OS |
| X6 | Instanced destructibles | `AInstancedDestrucablesEnvActor::OnInstanceDestroyed` `:156` | host / nothing | E: `Break` instance + OS facet `Instances` | 8 | rare | A(2000) + OS |
| X7 | Destructible spline pieces (D13) | `ADestructibleSplineActor::DestroySegment` `DestructibleSplineActor.cpp:488` | host (gates `:247`, `:274`) / nothing | E: `Break` segment + OS facet `Segments` | 8 | rare | A(2000) + OS |
| X8 | Bell tower damage stages; ringing | `ABellTower::DropPassedDamageStages` `BellTower.cpp:416`; `ScheduleNextRing` `:136` (ungated roll) | host; ringing local and unsynced | Stage: E `Break` + OS `Stage`. Ringing: D, seeded (D17) | 7 | rare | A(2000) + OS |
| X9 | Frozen lake holes | `UFrozenLakeIceSubsystem::BreakIce` `FrozenLakeIceSubsystem.cpp:458` | host (gate `:438`) / nothing | E: `Break` ice hole + OS facet `IceHoles` (on the lake's map id) | 12 | rare | A* + OS |
| X10 | Crops and visual-only crush props; wall gates | `ACrushableCropFieldActor::CrushPlant` `:726`; gates | local on both sides (D10, D11) | D (unchanged) | 0 | - | - |
| X11 | Crater decals | `ULandscapeImpactDecalSubsystem::RequestImpactDecal` `:129` | impacts / nothing | D: from replayed impacts; cap is the client's own setting | 0 | - | - |
| X12 | Building / expansion death | `ABuildingExpansion::UnitDies` `BuildingExpansion.cpp:872`; `UPitDefenseComponent::HandlePitDeath` `:113` | host / copy removed with no collapse (`NetCopy_PrepareRemoval` `:278`) | E: `Death` (runtime body) | 8 | rare | A* |
| C1 | Supply point capture: flag height, bar | `ASupplyPoint::AdvanceCapture` `SupplyPoint.cpp:392`, `RelaxCapture` `:423` | host timer (gate `:119`) / owner flips at once | S: `Timer` record (value + rate, predicted on the client, D8) | 9 | on rate change | LW |
| C2 | Capture actor progress bar | `ACaptureActor::OnCaptureByPlayer` `CaptureActor.cpp:135` (gate `:143`) | host / nothing | S: `Timer` record | 9 | rare | LW |
| C3 | Construction progress (expansions) | `ABuildingExpansion::StartConstructionAnimation` `:2110` | host / **works** (slice 6 Progress byte, `NetCopy_ShowUnfinished` `:142`) | S (exists) | - | - | - |
| C4 | Resource field depletion steps | `UResourceComponent::HarvestResource` `ResourceComponent.cpp:136` -> `UResourceDepletionComponent::ApplyHarvestedShare` `:247` (thresholds deterministic, `:123`) | host / nothing | S: OS facet `Amount` (1 byte, at most 1 Hz) | 5 | <=1 per field | OS |
| C5 | Unload crane, supply crane | `AResourceUnloadStation::OnHarvesterDocked` `ResourceUnloadStation.cpp:679`; `USupplyPointCraneComponent::OnTruckLoadingStarted` `:223` | host event / nothing | E: `OneShot` Docked / LoadingStarted | 9 | rare | A(3000) |
| C6 | Scavenge progress and reward, pickup taken | `AScavengeableObject::StartScavengeTimerAndProgressBar` `ScavengableObject.cpp:115`, `OnScavengingComplete` `:241`; `AResourcePickup::HandlePickupByPlayerUnit` `:121` | host / removal only | S: `Timer`; E: `OneShot` Reward / PickupTaken (to the owner: text + sound) | 9; 8 | rare | LW; A(3000) |
| U1 | Launch, impact, bounce, explosion, collapse sounds; fly-by; whistle | `UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation` `:278`, `PlayImpactSoundAtLocation` `:357`; `UBulletFlyByAudioSubsystem::OnTracerFired` `:148` | inside presentation code, no camera or FOW gate / missing with their cause | D: never sent | 0 | - | - |
| U2 | Voice lines with a visible cause | list in 3.6 | first controller, "player 1" / nothing | D + local-player routing | 0 | - | - |
| U3 | Voice and announcer lines with no visible cause (unit trained, research done, storage full, base energy, ability ready, reinforcements, mission lines) | list in 3.6 | first controller / nothing | E: `PlayerNotice`, to the owning client only | 4-7 | <1 | A(4000) |
| U4 | Dynamic music intensity | `URTSDynamicMusicSubsystem::HandleUnitEnteredCombat` `:97` | combat flags of player 1 / starved | D: from the client's own fire and health changes | 0 | - | - |
| U5 | UI clicks, placement, order acknowledgements | `ACPPController::CreateVfxAndVoiceLineForIssuedCommand` `:5616` | local input / works | N (local) | 0 | - | - |
| U6 | Host-only: target search, damage numbers, XP, AI, cooldown and reload timers, burst rolls | - | - | N | 0 | - | - |

Ordering for every row of 1.3: events play at their host time on the render clock; an object state never
applies before its event had its chance (2.6, 3.3); `Timer` values are extrapolated on the render clock;
`PlayerNotice` plays on arrival (it has no picture to agree with).

---

## 2. The event channel core

### 2.1 What rides on what

Nothing new is opened. The stream uses the state channel's existing two paths (`ARTSNetStateChannel`,
`Game/Net/State/RTSNetStateChannel.h`):

| Path | Exists as | M2 adds |
|---|---|---|
| Unreliable batch, 900 B at most, 9 B header with the host stamp, numbered, acknowledged by `FRTSNetAckMessage` | `ClientReceiveState`, `TrySendBatch`, `FRTSNetSentBatchRing` | four entry kinds: `Events = 3`, `SoldierState = 4`, `MountAim = 5`, `Look = 6` (`Timer` records are a field group of `Look`) |
| Reliable world message, 900 B at most | `ClientReceiveWorld`, `FRTSNetHostWorldRecords` | one record kind: `0x04 ObjectState` |

Why events do not go over a reliable RPC. A reliable RPC of the channel actor is ordered behind every earlier
one of that actor. One lost packet then holds back every later event, roster and world message for a round
trip plus the engine's resend wait, which is longer than the 100 ms the client draws behind: a death and
everything after it would play late together. The engine also closes a connection whose reliable buffer
overflows (256 bunches), which a burst of some hundred events could reach on a bad line. The batch path has
neither problem and already has numbers and acks; a must-arrive class on top of it is a resend list.

Why persistent state does go over the reliable world message. It is rare, it is not time-critical once its
event was missed, it can be several hundred bytes (a hole list) and a late joiner needs all of it in order.
That is exactly what the world record feed of slice 4 and 6 does.

### 2.2 Batch layout for events

```
bytes 0-8   existing header: clock epoch 1, host stamp ms 4, batch number 2, entry count 1, entry kind 1 (=3)
byte  9     roster generation (as soldier batches have it, FRTSNetRosterGeneration::ToWire)
then        EntryCount events back to back
```

One event:

```
byte 0      type (ERTSNetEventType)
bytes 1-2   sequence, only for class A types (the type says which class it is)
byte        roster generation, only for class A types with a soldier address (see 3.3: a resend travels in a
            later batch than the one whose generation it was made under)
byte        AgoMs: (host stamp of the batch - host time of the event) in 2 ms steps, 0..508 ms;
            255 = escape, a uint16 of whole ms follows (a resend older than half a second)
then        body, fixed layout per type; optional parts are switched by flag bits in the body's first byte
```

No length byte per event: both builds are the same (the engine's handshake and `ServerReportWireMismatch`
keep others apart). An unknown type makes the reader refuse the batch from that event on, count it and, after
three such batches, report a wire mismatch. `FRTSNetWireSetup::CurrentProtocolVersion` goes from 7 to 8
(`RTSNetMoveEntry.h:34`).

The host time of an event is the host's frame time when the hook was called (the value the keyframes of that
frame carry, `ARTSNetStateChannel::GetFrameHostSeconds`), cached once per frame by the host event collector.

### 2.3 Addresses

One address form for every stream of M2: a varint of `(Id << 2) | Kind`.

| Kind | Names | Id | Bytes | If the client does not know the id |
|---|---|---|---|---|
| 0 Pawn | replicated pawn or squad controller or team weapon gun | `FRTSNetUnitId` (engine net id), as the move stream | 2-3 | hold up to 1 s (the engine's spawn is under way), then drop |
| 1 Soldier | a puppet | `(SquadId << 5) | Slot` (`FRTSNetSquadSlotId`) | 2-3 | the batch's roster generation is ahead of the client's: hold the event until that roster message came (same rule as `FRTSNetHeldSoldierBatches`); behind: look in the departed list (3.3) |
| 2 Runtime | a slice 6 copy (expansion, turret, mine, wreck, pickup) | the ledger's id (counts up, never reused) | 1-3 | id above the largest the client was told: hold up to 1 s; below: it is gone, apply nothing |
| 3 Map | an actor loaded with the map or built from the map on both sides | map id (below) | 1-3 | never unknown; a table mismatch is found at join |

A weapon inside an owner is one more byte where a type needs it: bits 0-2 mount (turret or hull weapon index
of the owner, in the order of `ATankMaster`'s arrays; 0 for a soldier or a standalone turret), bits 3-5 weapon
index inside the mount (`UWeaponState::WeaponIndex`, `WeaponData.h:810`), bits 6-7 free.

A sub-object of a map actor (chunk, hole, slot, ISM instance, spline segment, D13 piece) is an index in the
event body; the facet says what the index counts.

**Map ids (new, core).** `FRTSNetMapIds`, built on both sides at match start, after the seeded spawns of D17
(`ARTSActorProxy`, `ARTSActorSpline::BuildRuntimeActors` `RTSActorSpline.cpp:172`) are done:

1. Collect every startup actor of an addressable class: `ADestructableEnvActor` and its subclasses,
   `AApartmentDestructibleActor`, `ADestructibleSplineActor`, `AHPActorObjectsMaster`, `ASupplyPoint`,
   `ACaptureActor`, `AItemsMaster`, the frozen lake's ice actor. Collect every seeded-spawned actor of those
   classes under the key "parent actor name # ordinal".
2. Sort by (level package name, key). The index + 1 is the map id.
3. Hash the keys into a 32-bit checksum. The host's count and checksum are two new replicated values of the
   channel (next to the wire box). A client whose own values differ reports `ServerReportWireMismatch` with a
   new verdict and reads no events for map actors; the join log says which side has which count.

Cost: once per match, one pass over the level's actors (about 10 ms for 20 000 actors, at load). 2 bytes per
address for up to 16 383 actors, 3 above. The existing string-named records stay as they are.

### 2.4 Delivery classes

| Class | Sent | Resent | Dropped | For |
|---|---|---|---|---|
| `U(n)` | once | never | on the host when it could not be sent within n ms; on the client when it arrives more than n ms after its host time + render delay | bursts, volleys, knockdown direction: a missing one is a missing flash, the state behind it (aim, health) is carried otherwise |
| `A(n)` | at once, and again in the next frame (2.5) | when no ack of a batch that carried it came within the resend time | when older than n ms, on both sides. If it has an object state behind it, the state record goes out instead (2.6) | breaks, grenade throws, casts, shell launches (n = flight time) |
| `A*` | as `A(n)` | until acked | never. The waiting list is bounded: above 4096 unacked events the host stops the event stream to that client, sends a reliable reset and feeds all object state again (the roster's resync pattern, `RTSNetRosterResync.h`) | deaths, shell impacts, nukes |
| `LW` | newest value when dirty, in a batch of its own kind | when the batch that carried the newest value was not acked within the resend time | an older value is never sent again | soldier state, mount aim, look, timers. A new client has every record dirty |
| `OS` | reliable world record | by the engine | never | what stays: holes, chunks, slots, dead props, amounts, soldier weapon classes |

Host bookkeeping for class A, per client (`FRTSNetEventSender`, pure, no clock of its own):

- a ring of 256 slots, one per batch number (the same indexing as `FRTSNetSentBatchRing`), each holding up to
  24 sequences that batch carried (a batch with more class A events is cut there);
- a waiting list of unacked events: sequence, type, host time, expiry, priority, body bytes (inline, 40 B);
- `ARTSNetStateChannel::OnBatchesAcked` (`RTSNetStateChannel.cpp:635`) hands the newly acked batch numbers to
  it, as it does to the two move senders;
- resend time = clamp(1.5 x mean round trip + 30 ms, 60 ms, 400 ms), from `GetMeanRoundTripSeconds`.

Batch rate. M2 adds one events batch in every frame that has events (up to 60 a second, a second one when a
frame's events pass 900 B) and about 20 state batches a second, on top of the 92 movement batches measured in
slice 5: about 170 a second. The ack mask (64 batches, `FRTSNetAckMessage`) then reaches back 0.38 s instead
of 0.64 s and the sent ring (256) 1.5 s instead of 2.5 s. Both are enough as they are: the client
acknowledges once per frame (at most 6 batches per message at 30 fps), and the longest resend time is 0.4 s.
To keep it so, state batches are built at most every second frame, and the core adds an ack test at 250
batches a second. If a later stream pushes past that, widen the mask to 128 bits (+8 B per ack).

Client: a 2048-bit window of sequences seen (dedup; a doubled event is counted and dropped), and the
acknowledgement that already exists. A batch whose events cannot all be read or held is not acknowledged.

### 2.5 The eager second copy

A shell impact must be on the client within the render delay (100 ms on a clean line), or the client's shell
visibly flies through the tank before it is pulled back. A resend after a lost packet takes a round trip and
comes too late. So every class A event is put into the event batch of two successive frames before the
sender waits for acks. At 2 % loss the chance that both are lost is 0.04 %. The cost is the size of the class
A stream once more: about 0.7 KB/s in the fight model. The number of copies is a setting (1 to 3); the render
delay rule (`RTSNetRenderDelayRule.h`) already rises with jitter and gives more room on a bad line.

### 2.6 Object state: what stays (class OS)

Host: `FRTSNetHostObjectStates`, one per match, owned by `URTSNetMatchBootstrap` beside the runtime actor
ledger. A table (address, facet byte) -> (version uint16, bytes up to 800). Gameplay writes it through
`FRTSNetEventNotes::NoteObjectState(Actor, Facet, Bytes)`; a facet's bytes are always the WHOLE state of that
facet (the full chunk mask, the full hole list), never a delta.

Per client a feed, as `FRTSNetRuntimeActorFeed`: for every (address, facet) the version the client is known to
have. A world record `0x04 ObjectState` = address, facet, version, length, bytes goes out when the client's
known version is older AND no class A event that produces the newer version is still waiting for its ack.
When such an event is acked, the feed's known version is set and no record is ever sent. So in the normal
case a break costs its event only; the record is sent to a late joiner (the feed starts empty and walks the
table) and after an expired or reset event.

Client: `FRTSNetClientObjectStates` keeps the applied version per (address, facet). A record with a newer
version waits 300 ms for a `Break`/`Death` event of that version that may still be in the playout queue; if
one is there, the event applies it with its look. Otherwise the facet's handler applies the bytes silently
(no FX, no sound: the client was not there when it happened).

Facets are registered by the gameplay packages (2.10): `Dead`, `Holes`, `ChunkMask`, `Breaches`, `Slots`,
`Instances`, `Segments`, `Stage`, `IceHoles`, `Amount`, `SoldierWeapon`.

### 2.7 Latest-wins state streams (class LW)

Three entry kinds, each sent by an `FRTSNetStateSender` (new, pure; the pattern of `FRTSNetMoveSender` without
keyframes): a record per address with a dirty bit, the batch number that last carried it and whether that
batch was acked. The host reads the values by POLLING inside the passes that already visit every unit every
frame (`FRTSNetHostSquads`, `FRTSNetHostUnits`): one inline getter per unit that returns packed bytes, compared
with the last value sent. No gameplay hook is needed for state, so no site can be forgotten, and single
player never runs it (the passes do not exist without a channel).

- `SoldierState` (kind 4; one roster generation byte before the first entry): address, then the bytes of
  section 3.1. At most one send per soldier per 100 ms; aim yaw is re-sent only when it moved by 6 degrees.
- `MountAim` (kind 5): section 3.5.
- `Look` (kind 6): address, a field mask (uint8, bit 7 = a second mask byte follows), then only the dirty
  fields: Health, MaxHealth, Shield, Modules, Burning, Level, Mode, Carrier, Timer. Section 3.7.

These entries carry no time of their own: they are applied at the batch's host stamp (through the playout
queue, so a soldier does not start aiming 100 ms before he is drawn stopping).

### 2.8 Budget, priority, shedding, relevancy

Everything of M2 on the batch path is `ERTSNetSendClass::Events`: it counts against the 90 KB/s total only.
Movement stays capped at 60, so at least 30 KB/s is always free for M2; the fight model needs about 7.

Order inside the host's frame (`ARTSNetStateChannel::Tick`), with what is shed when the budget or the
connection refuses a send:

| Order | What | When there is no room |
|---|---|---|
| 1 | reliable roster and world messages (existing; object state rides here) | held, as today |
| 2 | P0 events: every class A event, new ones and the second copies and resends | held, never dropped (`A*`), or dropped at their expiry (`A(n)`) |
| 3 | movement (existing, its own cap) | existing waiting line |
| 4 | P1: `SoldierState`, `Look`, `MountAim` | stay dirty; only the newest value is ever sent, so waiting loses nothing but time |
| 5 | P2: `TraceBurst`, `StrafeVolley` (U) | dropped when older than 250 / 400 ms |
| 6 | P3: `Knockdown` direction and other pure cosmetics (U) | dropped when older than 150 ms |

So under saturation the client first loses cosmetic flashes, then single bursts, then state gets slower, and
deaths, breaks and shells still arrive. P0 goes before movement because it is small (about 1.5 KB/s) and
late movement is corrected by the next keyframe while a late death is seen.

Relevancy, per client, from the view the client reports (`M_ClientView`, `RTSNetStateChannel_View.cpp`):

| Sent | To whom | Why |
|---|---|---|
| Class A events, object state, `Look`, `MountAim`, `SoldierState` | always | they change what persists, or a camera jump must find the right state. Small |
| `ShellLaunch`/`ShellImpact` | always | D14; 12 shells a second; craters, holes and kill directions follow from them |
| `TraceBurst`, `StrafeVolley`, `Knockdown` | only when the shooter or the aim point lies within the AUDIBLE radius of the client's ground ear, by weapon size class (far-layer radius of `UFarLaunchAudioSubsystem`, read once per class from the attenuation assets; the largest is used when unknown), with 20 % hysteresis | sound carries further than the view; outside the radius nothing of a burst can be seen or heard. Not filtered by fog in co-op (one team; single player plays launch sounds of fogged units too); 1v1 see Q5 |
| `PlayerNotice` | the owning client only | per-player audio |

A client that moves its camera into a fight hears the next burst (at most one trigger interval later) and
finds every soldier already aiming, because state was never filtered.

### 2.9 Rolled seeds

Where one host decision fans out into many cosmetic rolls that should look the same on both sides (wreck pose,
turret toss, aircraft break-up, strafe volley, crew escape), the host rolls ONE 16-bit seed with `FMath` and
runs the rolls from `FRandomStream(Seed)`; the event carries the seed. The functions are changed to take a
stream. In single player the seed is rolled the same way, so there is one code path; the distribution of every
roll is unchanged, only the sequence of the global generator differs by one call per death.
Rolls that are gameplay (shell dispersion, burst count, survivors) are never seeded: the outcome is sent.

### 2.10 Client: the playout queue

`FRTSNetClientEvents`, member of the client's state channel.

- Arriving events and LW entries are decoded to a small fixed struct (type, address, host time, 40 B body) and
  pushed into a binary heap ordered by host time. Capacity 2048; never allocates after the first frames.
- Once per frame, in `ARTSNetStateChannel::Tick_ClientSide`, AFTER `FRTSNetClientUnits` and
  `FRTSNetClientSquads` moved the copies for this frame's render time: pop every entry whose host time is at or
  before that same render time (`M_RenderHostSeconds`) and hand it to the player registered for its type.
  The channel's tick already runs before the frame is drawn, so the muzzle flash is at the drawn gun.
- Never asks the clock a second time (asking changes it, see `PeekHostTime`): it takes the render time the
  unit pass computed.
- Late entries (host time already behind render time by L when they arrive): L up to the type's grace -> play
  now, and the player gets L so it can skip ahead (a shell starts L along its path, a montage starts at L).
  Beyond the grace: class U is dropped; class A is applied for its end state only (the dead soldier is removed
  without a death look, the hole is cut without debris).
- A clock epoch change (`ConsumeDidReset`) empties the queue: class A entries are applied for their end state.
- An entry whose address is held (2.3) keeps its place in a side list, checked when a roster message, a spawn
  or a runtime record arrives; at most 256 held, each for 1 s.

Players and readers are function tables, so `Game/Net` includes no gameplay header and no two packages edit one
dispatcher:

```cpp
// Game/Net/Events/RTSNetEventPlayers.h (core)
struct FRTSNetEventPlayArgs { UWorld* World; AActor* Target; const uint8* Body; int32 NumBytes;
                              double HostSeconds; float LateSeconds; bool bEndStateOnly; };
using FRTSNetEventPlayer = void (*)(const FRTSNetEventPlayArgs&);
struct FRTSNetEventPlayers { static void Register(ERTSNetEventType Type, ERTSNetAddressKind Kind, FRTSNetEventPlayer Player); };
// likewise: FRTSNetFacetHandlers::Register(Facet, ApplyFn), FRTSNetLookFields::Register(Field, ReadFn, ApplyFn),
// FRTSNetSoldierStateFns::Set(ReadFn, ApplyFn), FRTSNetMountAimFns::Set(ReadFn, ApplyFn)
```

Each package registers its functions from one file of its own, called from the module's startup.

### 2.11 Host: the hooks

```cpp
// Game/Net/Events/RTSNetEventNotes.h (core). Every function: if (!GetIsNetworkedMatch(World)) return;
struct FRTSNetEventNotes
{
    static void NoteTraceBurst(const UWeaponState& Weapon, int32 NumRounds, float RoundIntervalSeconds, const FVector& AimPoint);
    static uint16 NoteShellLaunched(const AProjectile& Shell, const FRTSNetShellLaunch& Launch);   // returns the shot id
    static void NoteShellImpact(uint16 ShotId, const FRTSNetShellImpact& Impact);
    static void NoteDeath(const AActor& Dying, const FRTSNetDeathLook& Look);
    static void NoteBreak(const AActor& MapActor, uint8 Facet, uint16 NewVersion, TConstArrayView<uint8> Delta);
    static void NoteObjectState(const AActor& Actor, uint8 Facet, TConstArrayView<uint8> WholeState);
    static void NoteOneShot(ERTSNetOneShot Kind, const AActor* Target, const FVector& Point, uint8 Param);
    static void NoteAbilityCast(const FRTSNetAbilityCast& Cast);
    static void NotePlayerNotice(uint8 Player, ERTSNetNoticeKind Kind, uint8 Line, const AActor* Source);
    // GrenadeThrow, GrenadeExplode, StrafeVolley, Knockdown, CrewEscape: same shape
};
```

Each call copies a few bytes into the match's collector (`FRTSNetHostEvents`, owned by the bootstrap); the
channel of each client takes from it in its tick, applies relevancy and encodes. Cost per call about 50 to
100 ns; at 300 calls a second that is 0.03 ms per SECOND. The per-frame cost is the channel's event pass:
encode what is new (a few events), walk the waiting list (tens of entries), poll the state getters (360 units:
one compare each): estimated 0.03 to 0.06 ms per frame per client, to be measured with `FRTSNetHostCost`
(`RTSNetPassStats.h`) under a new part "events".

### 2.12 Byte examples

| What | Layout | Bytes |
|---|---|---|
| Rifle shot | type 1, ago 1, shooter 3, weapon+flags 1, rounds 1, aim point 4 (yaw 12 bits, pitch 10, distance 10 x 32 cm, from the shooter) | 11 (10 for a 2-byte address) |
| MG burst of 5 | the same + interval 1 (5 ms steps) | 12 |
| Shell launch, straight | type 1, seq 2, ago 1, shot id 2, owner 3, weapon 1, kind+shell type 1, position 7 (wire grid, as keyframes), direction 4 (yaw 16, pitch 16), speed 2 (2 cm/s steps) | 24 |
| Shell launch, arced | + gravity scale 2 | 26 |
| Shell impact, bounce | type 1, seq 2, ago 1, shot id 2, result+surface 1, position 7, normal 2, target 3, new direction 4 | 23 |
| Shell impact, ground | without target and direction | 16 |
| Soldier death | type 1, seq 2, ago 1, generation 1, soldier 3, flags 1, push yaw 1, pitch+speed 1, damage fraction 1 | 12 |
| Vehicle death | type 1, seq 2, ago 1, pawn 3, flags 1, kill yaw 1, seed 2 | 11 |
| Wall hole | type 1, seq 2, ago 1, map id 2, facet 1, version 2, U 12 bits + Z 12 bits + radii 2x8 bits = 5, shot yaw 1 | 15 |
| Soldier state, aiming | soldier 3, bits 1, aim yaw 1 | 5 |
| Look, health only | address 3, mask 1, health 2 | 6 |
| A frame's event batch in the fight model at 60 fps | header 9 + generation 1 + about 2 bursts + a fraction of a shell | about 40 payload + about 16 RPC overhead |

Totals for the fight model (both cameras on the fight):

| Stream | Per second | KB/s |
|---|---|---|
| `TraceBurst` | 125 x 11 | 1.4 |
| Shells: 12.5 launches x 25 + 16 impacts x 19, sent twice | | 1.2 |
| Deaths, breaks, casts, one-shots, sent twice | about 10 x 12 x 2 | 0.25 |
| `SoldierState` | 300 x 5.5 | 1.7 |
| `Look` | 110 x 6 | 0.7 |
| `MountAim` | 45 x 9 | 0.4 |
| Batch headers and RPC overhead: one events batch per frame + about 20 state batches a second | 80 x 26 | 2.1 |
| **M2 total** | | **about 7.7** |
| Movement (measured, slice 5) | | 15 |
| **Sum against the 90 cap** | | **about 23** |

---

## 3. Per system

Every section: what is carried, host sites, client sites, client gates, cost, unit tests, smoke drive and
checks, limits. "Smoke" means the two-process harness (`Game/Net/Smoke`, `Tools/Multiplayer/run_net_smoke.ps1`);
every drive writes `EVT_H` lines on the host and `EVT_C` lines on the client (core, 4.1) that the compare
script joins by type and sequence or address.

### 3.1 Infantry: states, aim, fire, reload, grenades

**The idea.** The client puppet keeps its own weapon child actor and weapon state (it has them today,
`ASquadUnit::BeginPlay_SetupChildActorWeaponComp` `SquadUnit.cpp:5441`). The weapon never decides to fire.
The host says when a trigger is pulled; the client's weapon state then runs the game's own fire code. Aim,
stance, cover pose and reload are host state, because they are host choices (`RandBool` for crouch, the cover
finder, the reload flux) and they select which fire and death montage plays.

**Soldier state record** (`SoldierState` entry, class LW, polled by `FRTSNetHostSquads` in its per-soldier pass):

```
address          2-3 B  squad << 5 | slot
byte 0           bits 0-1 stance (ESquadAimPosition: Standing, Crouch, Prone)
                 bit 2 aiming (bAimToTarget)       bit 3 reloading
                 bit 4 suppressed                  bit 5 knocked down
                 bit 6 loop firing (flame, stream) bit 7 byte 1 follows
[aim yaw]        1 B when aiming: AimOffsetAngle in 1.41 degree steps (the anim instance uses yaw only)
[reload]         1 B when reloading: time left in 0.1 s steps when the record was read
[byte 1]         bits 0-3 idle pose (ESquadIdleAnimationPose: Regular, CrouchCover, StandingCoverLeft/Right,
                 StandingPeekLeft/Right, TrenchCover, TrenchPeek, ProneCover)
                 bits 4-7 activity (None, Weld, Shovel, MedicCrouch, MedicStand, Scavenge, March, Parachute,
                 CrewLoop, Seated, Throwing)
[byte 2]         when activity is CrewLoop: role 3 bits, subtype 4 bits, right side 1 bit
                 when Seated: seat index (the carrier is in the squad's Look record)
```

Typical 5 B; a soldier in cover as a team weapon crew 7 B.

Host read: `ASquadUnit::NetCopy_ReadCombatState(uint8 Out[5]) const`, inline reads of the anim instance
(`bAimToTarget`, `AimOffsetAngle`, `AimPositionMontages.AimPosition`, `IdleAnimationPose`,
`SquadUnitAnimInstance.h` ~966-1084), `GetIsSuppressed` (`SquadUnitSuppression.cpp:90`), the weapon state's
reload flag and remaining timer (accessor added by package B, 4.3), the activity (set where the loops start:
`PlayWeldingMontage`, `PlayShovellingMontage` anim `:872`, `SetMedicHeal` `:1379`, `StartMarchAnimation`
`:925`, `StartTeamWeaponCrewAnimation` `:2648`, cargo attach).

Client apply: `ASquadUnit::NetCopy_ApplyCombatState(const uint8*, int32, float LateSeconds)`, which calls the
animation entry points the host's logic calls, and nothing else of that logic:

| Change | Client call |
|---|---|
| stance | the anim instance's aim position setter (the transition montages of `AimPositionMontages` play as on the host); the local `RandBool` in `OnStartAimingWhileIdle` (`:2007`) is gated: a puppet takes the host's stance |
| aiming on / yaw | `SetAimOffsetAngle` (`.h:794`) / `StopAiming` (`.h:884`). The puppet's body yaw already comes from keyframes, so `SetAO_Idle`'s own rotate-beyond-90 is not run |
| idle pose | `EnterCover(Pose)` (`:1467`), `StartStandingCoverPeek` (`:1516`), `ReturnToStandingCover` (`:1540`), `ExitCover` (`:1564`) chosen from old pose -> new pose; `ForceCompleteCoverTransition` (`:1702`) when the entry is late |
| reloading on | `PlayReloadAnim(TimeLeft)` (`:812`) |
| suppressed / knocked down | `EnterCover(ProneCover)` / on clear `ExitCover`; with a `Knockdown` event the fall clip of `UBehSquadKnockedDown::KnockDownSoldier` (`BehSquadKnockedDown.cpp:95`) plays first, clip picks local |
| activity | the looped montage of that activity; scavenge also attaches the equipment (`OnScavengeStart` `:5346`, look part) |
| seated | attach to the carrier's `cargo*` socket as `UCargo::AttachUnitAndDisableMovement` (`Cargo.cpp:370`) does; while seated the host sends no movement entries for that soldier (core change in `FRTSNetHostSquads`: a seated soldier counts as standing) |

**Fire: the `TraceBurst` event** (class U(250), P2).

Host hook, one line each, in `Weapons/WeaponData/WeaponData.cpp`, before the launch VFX so that no
presentation gate of the host can skip it:
- `UWeaponState::FireSingleShot` (`:1423`): `NoteTraceBurst(*this, 1, 0, AimPoint)`;
- `UWeaponState::InitSingleBurstMode` (`:1486`): rounds = the burst amount, interval = the timer's period;
- `UWeaponState::InitRandomBurst` (`:1534`): rounds = the count just rolled (`:1538`), interval likewise.

The hook is only taken by trace-type states (`UWeaponStateTrace` and subclasses, not the strafe gun);
projectile states report shells instead (3.2). `AimPoint` is the point `Fire` was called with
(`ExplicitAimPoint`, `:1020`) or the owner's target location.

Client player (package B, `Weapons/Net/RTSNetWeaponPlayers.cpp`): resolve the address to the actor, its
`IWeaponOwner` and the weapon state by the weapon byte, then `UWeaponState::NetCopy_PlayBurst(NumRounds,
Interval, AimPoint, LateSeconds)`:
- sets `ExplicitAimPoint` and the owner's fire direction toward the aim point from the drawn muzzle;
- runs the same sequence as the host's mode function: `CreateLaunchVfx` (`:1889`: launch sound through
  `UFarLaunchAudioSubsystem`, muzzle, shell case), `WeaponOwner->PlayWeaponAnimation` (for a soldier:
  `AInfantryWeaponMaster::PlayWeaponAnimation` `InfantryWeaponMaster.cpp:785` -> `ASquadUnit::OnWeaponFire`
  `:3030` -> `PlaySingleFireAnim`/`PlayBurstAnim` anim `:703`/`:713`), `FireWeaponSystem` (the local async
  trace with the weapon's accuracy disc -> `OnAsyncTraceComplete` `:2691` -> impact or bounce FX and sound,
  `FireTracerProjectile` `:2768` -> tracer and `UBulletFlyByAudioSubsystem::OnTracerFired`);
- further rounds on a looping timer of the host's interval; rounds whose time is already past (late entry)
  are skipped, not bunched;
- does NOT: take from the magazine, start a cooldown or reload, roll a burst count, report a kill.
  `FluxDamageHitActor_DidActorDie` (`:1711`) still runs and deals nothing (gate 3).

So per trigger pull the client shows the right soldier, the right weapon, the right moment, the right number
of rounds toward the right point; where each round lands inside the accuracy disc is the client's own roll
(cosmetic, D15). A kill is never shown by the tracer: it is the `Death` event.

**Grenades.** `GrenadeThrow` (A(4000)): thrower, grenade settings index, target point, montage duration, a
throw id. Host hook in `UGrenadeComponent::StartThrowForThrower` (`GrenadeComponent.cpp:1484`). Client:
`PlayGrenadeThrowMontage` (anim `:836`), a grenade from the puppet squad's pool attached to the hand, after the
duration `AGrenadeActor::ThrowAndExplode` (`:212`) in copy mode: it flies the arc (`SetupFlightArc` `:433`) and
waits. `GrenadeExplode` (A*): throw id, point. Host hook in `AGrenadeActor::Explode` (`:672`). Client: the
grenade snaps to the point and runs `PlayExplosionFX` (`:821`) and the burn area's look; a copy that hears
nothing for fuse + 2 s is put back silently. Rifle grenades and AT launchers are projectile weapon states:
3.2 carries them; `URifleGrenadeComponent::PlayThrowAnimation` (`:145`) is the `Throwing` activity.

**Client gates (package A unless noted).**

| Gate | Site | Why |
|---|---|---|
| no engage timers | `AInfantryWeaponMaster::SetAutoEngageTargets` `:74`, `SetEngageSpecificTarget` `:490`, `SetEngageGroundLocation` `:516`, `InitiateAutoEngageTimers` `:97` | the puppet's weapon looks for nothing |
| no own fire | `UWeaponState::Fire` `WeaponData.cpp:1010` returns on a host-driven state (a member bool set once in `InitWeaponState` `:1345` from `GetIsConnectedClient`: a bool test, no world lookup per shot) - package B | belt and braces (W0) |
| no stance roll | `USquadUnitAnimInstance::OnStartAimingWhileIdle` `:2007` | host's stance |
| no stress, cover search, suppression logic | `ASquadUnit::UpdateAutomaticCover` `:272`, `StartStress` (`SquadUnitStress.cpp:159`), the logic half of `BeginSuppression` | puppets are not registered with the cover finder already (`:3111`); verify none of these is reachable |
| grenade copy | `AGrenadeActor::OnLanded` `:511`: no fuse, no `Explode` by itself; `Explode` deals nothing (its AOE is damage, gate 3) | host's explosion only |
| [BP] soldier and weapon Blueprints | first `SetupOwner` and auto-engage call | must be read with the editor before coding; if the Blueprint starts auto-engage, the C++ gate above already stops it |

**Cost.** Bytes: section 2.12 (1.4 + 1.7 KB/s). Host: one getter per soldier per frame (a 5 byte compare).
Client: the same presentation work a single-player fight costs, under the client's own optimizer.

**Unit tests** (`Game/Net/Events/Tests`, and `Units/Squads/Tests` for the packing): soldier state pack/unpack
round trip against `Tools/Multiplayer/event_wire_model.py`; coalescing (ten changes in 100 ms -> one entry with
the last); aim yaw threshold; reload time left after a late entry; burst round skipping for late entries
(0, 1, all rounds late); generation hold of a burst for a slot the roster has not delivered.

**Smoke `ev_infantry`**: two squads facing each other 40 m apart, one in cover, client camera on them, 60 s.
Checks: per soldier the client's stance/aim/pose bits equal the host's in at least 97 % of the 0.25 s
samples taken at equal host time; `TraceBurst` played >= 98 % of sent on a clean line, lateness p95 <= 20 ms;
rounds drawn on the client = sum of rounds of the played bursts; fire montage starts counted on puppets =
bursts played; client `own_fire_calls` = 0 and `damage_applied` = 0; reload montages = host reloads +-1;
grenade: explosion point within 15 cm of the host's, within 50 ms.

**Limits.** Round dispersion differs per machine. The fire montage variant (random pistol montage) and death
montage are local picks. A soldier's aim yaw is in 1.4 degree steps. Cover transitions on a late entry are
cut short. The weapon mesh after a swap arrives by object state and may lag the first burst by up to 300 ms.

### 3.2 Shells and other projectile actors (D14); bombs, strafes, artillery, global abilities

**Launch.** `ShellLaunch` (class A, expiry = flight time, P0):

```
shot id 2 | owner address 2-3 | weapon byte 1 | kind 4 bits + shell type 4 bits
position 7 (wire grid) | direction yaw 16 + pitch 16 | speed 2
kind extras: Arced: gravity scale 2 | RocketSwing: two swing values 2 | Vertical: apex 2, cone 1, yaw 1 |
RailRocket: scattered target 7 | Homing: target address 3, motion type 1 | Railway: target 7 |
Barrage: descent data 4, off-map sound flag | Bomb: bomb entry 1 | Splitter child: parent shot id 2 | ICBM: target 7
```

Host hook: at the end of each launch path, after dispersion and penetration flux were applied, reading the
values the projectile really got: `UWeaponStateProjectile::FireProjectileWithShellAdjustedStats`
(`WeaponData.cpp:3003`, after `SetupProjectileForNewLaunch` at `:3024`); arch `:3453`+`:3470`; splitter
`:3588`, children `:3864`; rocket `:4310`; homing `:4438`; rail rocket `:4593`; vertical `:4992`; railway
`:3125`; barrage `UGA_Barrage::LaunchSingleShell` (`GA_Barrage.cpp:197`); bombs
`UBombComponent::ThrowBombFromEntry` (`BombComponent.cpp:315`); ICBM `UICBMLaunchComponent::LaunchReadyRockets`
(`:242`). The projectile stores the shot id (`AProjectile` gets one `uint16` member; `OnRestartProjectile`
`:2173` clears it).

Client player (package B): at host time, on the owner's weapon state: `CreateLaunchVfx` +
`PlayWeaponAnimation` (recoil, `UVehicleFireFeedbackComponent`, the camera shake request of
`UWeaponStateProjectile::FireWeaponSystem` `:2874`), then a projectile from the client's own pool
(`ASmallArmsProjectileManager::GetDormantTankProjectile` `SmallArmsProjectileManager.cpp:81`) through
`AProjectile::NetCopy_Launch(const FRTSNetShellLaunch&, UWeaponStateProjectile* Owner, float LateSeconds)`:
the same set-up as `SetupProjectileForNewLaunch` for looks (VFX settings, trail batcher, descent sound) and
the kind's trajectory set-up with the host's values instead of rolls, advanced by `LateSeconds`. The start
point is the host's position, not the local muzzle socket: the mount aim (3.5) has brought the gun onto the
line, and at launch the client snaps the remaining yaw error (at most a few degrees) so barrel and shell
agree. A copy runs **no** hit trace (`StartFlightTimers` `:508` is not called), no timed explosion, no homing
decision (the homing course of `UpdateHomingMissileCourse` `:1244` follows the DRAWN target with the host's
motion type; its random switch is gated).

**Impact.** `ShellImpact` (class A*, P0, sent twice):

```
shot id 2 | result 4 bits + surface 4 bits | position 7 | normal 2 (octahedral)
[target address 3] [new direction 4 when the shell flies on: bounce, over-penetration, wall pass]
[flags: ammo detonation, overmatch, HE shatter, shield absorbed, air burst]
```

Results: `Penetrated`, `Bounced`, `OverPenetrated`, `PassedWall`, `Shattered`, `ShieldAbsorbed`,
`ExplodedGround`, `ExplodedActor`, `AirBurst`, `Faded` (ran out of range, no look).

Host hooks in `Weapons/Projectile/Projectile.cpp`: `HandleProjectileBounce` (`:2618`, after the new velocity
is set; also its HE/HEAT branch `OnBounce_HandleHeHeatModuleDamage` `:3266`), `OnOverPenetratingArmorHit`
(`:2841`), `ContinueThroughWall` (`:2527`), `HandleShieldHit` (`:2538`) on absorb, `OnHitActor` (`:1982`),
`SpawnExplosionHandleAOE` (`:2674`) for hits without an actor, `HandleTimedExplosion` (`:1913`),
`OnProjectileDormant` (`:2139`) when no impact was noted for the shot (`Faded`). Bombs:
`ABombActor::OnHitActor` (`BombActor.cpp:386`). ICBM: `AICBMActor::HandleImpact` (`ICBMActor.cpp:324`).

Client player: find the copy by shot id; set it to the host's position (the copy flew the same arc, so the
correction is the quantisation plus clock error: centimetres); then the presentation of that result and
nothing else: `SpawnBounce` (`:2719`) and the new velocity; `SpawnShieldAbsorbedImpact` (`:2582`);
the look half of `SpawnExplosionHandleAOE` (camera shake, ground fire request, crater decal,
`CreateWeaponImpact` with the host's surface type; `HandleAoe` `:3479` and `FHEShellKnockdown` are skipped);
damage text and the "shot connected / bounced" voice line when the shooter belongs to the local player
(`ProjectileHitPropagateNotification` `:3038`, `ATankMaster::OnProjectileHit` `TankMaster.cpp:1551`). Then the
copy goes dormant, or flies on. An impact whose launch is not known yet is held 300 ms for the launch's
resend; after that the impact look plays alone at the point. A copy with no impact by flight time + 1 s goes
dormant silently.

**Bombs and ICBMs** are not `AProjectile`, so they get their own copy path with the same two events.
Bomb: `ABombActor::NetCopy_Launch` = the look half of `ActivateBomb` (`BombActor.cpp:85`: movement, mesh,
launch sound through `UBombComponent::CreateLaunchSound` `:476`) without the 0.2 s trace timer and without
`ApplyBombScatter` (`:232`; the host's scattered velocity is in the launch); on `ShellImpact`:
`SpawnExplosion` (`:458`) and the bomb crater decal (the `ULandscapeImpactDecalSubsystem` request in the hit path), then `SetBombDormant` (`:291`). The client's
bomb component keeps its own pool; the bomb entry byte says which rack position is emptied.
ICBM: the rockets standing on a silo are spawned by the host's reload (`SpawnRocketAtSocket` `:193`), which a
client never runs, so the silo's `Look` Mode carries which sockets hold a rocket and the client shows display
rockets. On `ShellLaunch` kind ICBM the client's rocket runs `AICBMActor::FireToLocation` (`ICBMActor.cpp:97`)
and its stage machine (`Tick` `:44`: prep, launch, arc, terminal are a fixed timeline from the target) with
`StartTerminalTraceTimer` (`:253`) switched off; on `ShellImpact`: `SpawnImpactEffects` (`:349`), decal,
destroy. `HandleImpact`'s damage half never runs on a copy.

**Strafe.** `StrafeVolley` (U(400)): aircraft, weapon byte, aim centre 7, ground height 2, rolled seed 2.
`PlanVolley` (`WeaponStateAircraftStrafeGun.cpp:219`) takes a stream (2.9). Host hook in `ResolveVolley`
(`:292`). The client runs `PlanVolley` with the seed and the arrival queue for looks only
(`ApplyRoundImpact` `:514` without `ApplyQueuedRoundThroughTracePath`, suppression and splash). The gun audio
(`UAircraftGunAudioPlayer::OnVolleyFired` `:99`, `OnRoundArrived` `:131`) follows by itself.

**Global abilities.** `AbilityCast` (A(5000); A* for nuke, Sonnengewehr, freeze strike): ability index (the
order of the manager's ability list), owning player, point 7, [line end 7], [direction 1], cast id 1.
Host hook: `UGlobalAbility::ExecuteAbilityAtLocation` (`GlobalAbility.cpp:130`) and `ExecuteAbilityAlongLine`.
Client: marker, the owner's 2D sound, the announcer or the enemy air warning
(`UEnemyAirWarningSubsystem::OnEnemyAbilityExecuted` `:15`) by who the local player is. Aircraft of an ability
are units (move stream). What an ability drops:
- shells and bombs: `ShellLaunch`/`ShellImpact`;
- canisters and flares (`AIncendiaryCanister`, `AFlareProjectile`): `OneShot` Drop with kind, point and cast
  id; the client spawns its own falling actor in copy mode (`Burst` `IncendiaryCanister.cpp:76` plays the look,
  `DealImpactDamage` deals nothing);
- payloads, air mines, glider: slice 6 followers already; their landing look (`Land`,
  `ParachutedResourcePayload.cpp:109`, `AirDroppedMine.cpp:79`) is a `OneShot` Landed on the runtime id;
- nuke and Sonnengewehr: the client spawns the same actor in copy mode from the cast (deterministic
  timelines); the nuke's approach direction is in the cast because the host computes it from ITS camera
  (`RadixiteNuke.cpp:336`). Damage, pushes and blast throws are the host's; pushed vehicles arrive by movement.

**Client gates (package B).** W0: no weapon decides on a client. `ACPPTurretsMaster::SetAutoEngageTargets`
(`CPPTurretsMaster.cpp:63`), `SetEngageSpecificTarget` (`:83`), `SetEngageGroundLocation` (`:114`),
`InitiateAutoEngageTimers` (`:266`), `InitiateSpecificTargetTimers` (`:278`); `UHullWeaponComponent`
`InitiateAutoEngageTimers` (`:709`), `InitiateSpecificEngageTimers` (`:722`); `AAircraftWeapon::AllWeaponsFire`
(`:756`), `AllWeaponsFireAtLocation` (`:770`); `UBombComponent::StartThrowingBombs` (`:225`);
`UICBMLaunchComponent::LaunchICBMsAtLocation` (`:81`), `AtActor` (`:93`), `BeginReloadForSocket` (`:127`);
`UWeaponState::Fire` (`:1010`); `UGlobalAbility::TryStartClickedExecution` (`:74`) and
`Enemy/AirDrop/EnemyAirDrop.cpp:467`; `AEnemyArtilleryBattery` is gated already (`:239`). A copy projectile
never reaches `OnAsyncTraceComplete`. Each gate is a return at the top; in single player it is the pointer test.

**Cost.** About 1.2 KB/s in the fight model. Host: a few hooks per shell. Client: one pooled projectile per
shell, no traces (cheaper than the host's).

**Unit tests.** Launch and impact encode/decode per kind against the python model; position and direction
quantisation error bounds (position <= half a grid step, direction <= 0.006 degrees, speed <= 1 cm/s);
arc replay: samples of a simulated `UProjectileMovementComponent` arc against the copy's arc started late by
0, 30, 120 ms (<= 5 cm at impact time); impact-before-launch hold; copy time-out; a bounce chain of 3.

**Smoke `ev_shells`**: a Panther and a T-34 duel at 60 m with attack-ground on a hull plate (forces bounces),
one mortar, one rocket launcher, one bomber run, one barrage. Checks: every host shot id is launched and
ended on the client (100 %); impact position error <= 15 cm p99; impact lateness p95 <= 20 ms; result enum
equal for every impact; distance between the launch position and the client's drawn muzzle socket <= 30 cm
p95; copies alive at the end = 0; the client ran 0 projectile traces.

**Limits.** Homing missiles follow the drawn target, so their path differs slightly between impacts; the
impact point is the host's. A shell whose impact arrives later than the render delay flies on for that long
and is pulled back (2.5 makes this rare). Splitter children are separate launches (bursts of events).

### 3.3 Deaths

**One event type, `Death`** (class A*, P0), with a body per address kind. The roster (soldiers), the engine
(pawns), the runtime ledger and the object state facet `Dead` (map actors) stay the STATE that says the thing
is gone; the event is the look. Two ordering problems are solved the same way for every kind:

1. *The removal can reach the client before the event is due* (the event plays render delay later). So a
   removal never destroys at once: the copy is handed to `FRTSNetClientDeaths` (core), which keeps it up to
   `render delay + 400 ms` for its event. With an event (already queued or arriving in that time) the look
   plays and the class's own death code ends the actor. Without one the actor is destroyed quietly, as today.
2. *The event can arrive first.* Then it waits in the playout queue like any other; when it plays, the actor
   is marked dying, and the later removal finds a dying actor and leaves it alone.

**Who ends the actor.** Today the game's death code does not destroy on a client what "leaves on the host's
word" (`FRTSNetWorldRules::GetIsTakenAwayOnHostsWord`, `Game/Net/State/RTSNetHostWorld.cpp:40`, asked at
`FRTS_Collapse.cpp:319` and `:470`). With M2 those two sites, when the rule says yes, call
`FRTSNetClientDeaths::EndActor(Actor)` instead of doing nothing. For an actor whose death look is playing it
does what the host's code would do at that moment, by kind: a puppet, a host-driven copy or a map actor is
destroyed; a pawn the engine replicates is hidden, loses collision and tick, and the engine takes it away a
little later (below). For an actor with no look playing it does nothing, as today. So the look always ends,
and nothing but the look or a time-out ends an actor.

**A soldier event carries its own roster generation.** The batch's generation byte is the generation of the
batch, and a class A event is sent again in later batches. The host frees the slot in the frame of the death
(`ASquadController::UnitInSquadDied` `SquadController.cpp:875`), so a second copy or a resend travels under a
newer generation and would find the slot empty, or a reinforcement in it. Every class A event with a soldier
address therefore has one more byte: the generation at the moment of the hook. The client matches the puppet
that stood in the slot under THAT generation (in the slot, or in the departed list).

**A reliable record never shows the effect before its cause played.** Reliable records are applied when they
arrive, a render delay before the event of the same host moment plays. Rules:

| Record | Waits for | At most |
|---|---|---|
| roster slot removed, runtime `Removed`, map removal | the `Death` of that address (this section) | render delay + 400 ms |
| object state of a break | its `Break`/`Death` event (2.6) | 300 ms |
| remnant `Spawned` with a dressing block | the `Death` of the source pawn named in the block has played: the wreck is spawned hidden and shown, dressed, at that moment | render delay + 400 ms |
| roster shows the hidden soldiers of a crew squad | the client's own escape animation of that soldier has ended (`CrewEscape` marks the squad; the show request is kept until then) | 3 s |
| soldier weapon class | nothing (applied at once; the next burst uses it) | - |

Rejected for now: stamping every reliable message with host time and applying all of them on the render clock.
It is the cleaner rule, but it changes the roster and world formats of slices 3 and 6 and the rule by which a
soldier batch waits for its roster message; it is listed as Q12.

**Soldier.**

```
address 3 | flags 1: death type 2 bits (ERTSDeathType), blast, run over, may scream, crouched, ragdoll at once
push yaw 1 | push pitch 4 bits + throw speed 4 bits | damage fraction 1
with type 1, sequence 2, ago 1, generation 1                                                -> 12 B
```

Host hook: `ASquadUnit::UnitDies` (`SquadUnit.cpp:4736`), first lines, from `M_DeathHit`
(`RecordDeathHit` `SquadUnitStress.cpp:46`) and the crouched choice (`UnitDies_GetShouldUseCrouchedDeathMontage`
`:4877`). Also covers the consumed soldier (`ERTSDeathType::Scavenging`: hidden at once, no look).

Client (package A): `ASquadUnit::NetCopy_PlayDeath(const FRTSNetDeathLook&, float Late)` runs the look half of
`UnitDies`: `SetUnitDying`, selection removal, `DetermineDeathVoiceLine` (`:4581`, local-player routed),
`UnitDies_NotifyAnimInstance` (`:4866`), weapon destroyed, run-over scream and blood (`RunOver_PlayScream`,
`RunOver_SpawnBlood`), then the same branch as the host: ragdoll at once when the client's own ragdoll budget
allows (`URTSRagdollSubsystem::GetCanStartRagdoll`), else `UnitDies_StartDeathSequence` (`:4902`) ->
`UnitDies_OnDeathMontageFinished` (`:4927`) -> `StartRagdoll` (`SquadUnitRagdoll.cpp:67`) with the host's push
-> `UnitDies_TryLeaveCorpse` (`:5033`) with the client's own corpse cap -> `Destroy`. Not run: squad
bookkeeping (`UnitDies_RemoveFromSquadController` `:4846`, the roster does it), weapon hand-over (object state
`SoldierWeapon`), AI controller, the `OnUnitDies` broadcast to gameplay listeners.

Core change in `FRTSNetClientSquads::RemovePuppet` (`RTSNetClientSquads.cpp:339`) and
`ASquadController::RemoveHostDrivenSoldierPuppet` (`SquadController.cpp:4104`): the puppet leaves the slot
(the slot is free for a reinforcement at once) and goes to the departed list keyed by (squad, slot, roster
generation of the removal). A `Death` whose batch generation is older than that removal finds its puppet
there. Squad copies that are destroyed (`RemoveMapSquads` `:236`) hand their puppets over the same way.

**Vehicle.**

```
address 3 | flags 1: death type 2, cooking off, engine burning, blast toss, toss enabled | kill-shot yaw 1 | seed 2   -> 11 B
```

Host hooks in `ATankMaster::UnitDies` (`TankMaster.cpp:641`), after the snapshot of its first step:
`NoteDeath`. The second host change is the **linger**: where the host's death code destroys a replicated
pawn (`FRTS_Collapse::HandleDestroyOwner` `FRTS_Collapse.cpp:465`, the base `UnitDies` `HpPawnMaster.h:117`),
it calls `FRTSNetEventNotes::DestroyOrLinger(Actor)`. In a standalone game that is `Destroy()` after one
pointer test. In a networked match the host hides the pawn, switches its collision and tick off and gives it
a life span of 0.7 s (the largest render delay, 0.3 s, plus the 0.4 s of the death wait); it is already
deregistered and dying, so no rule of the game sees it. The engine's destroy therefore reaches the client
after the client's look has reached the same point, and the client never loses the pawn under a running look.
Why not `TearOff()`: the engine closes the channel with reason Destroyed when the host destroys the actor
(`UNetDriver::NotifyActorDestroyed`, engine `NetDriver.cpp`), and that destroys the client's actor even if a
tear-off was set but not yet replicated; a death and a destroy in the same frame (delay 0) would lose the
look. Client: the pawn stays in the unit table and on its timeline until the look starts (a moving tank does
not freeze early); the player calls `ATankMaster::NetCopy_PlayDeath`: the look
half of `UnitDies` (radio and announcer line for the owner `:1822`, `OnUnitDies_DisableWeapons` `:2284`,
`BlowOffIntactPanelsOnDeath`, `OnUnitDies_ThrowCrewBodies` `:1791` with `bIsSeen` from the CLIENT's camera),
then `OnUnitDies_CallBpWithWreckCapture` (`:679`) -> [BP] `BP_OnUnitDies` -> `DestroyAndSpawnActors`
(`TankMasterModules.cpp:317`) -> `FRTS_Collapse::SpawnActorsFromContext` client branch (`:420`): collapse VFX
and SFX, no remnant; after the same delay `EndActor` hides the pawn and the engine removes it. Not run: `OnUnitDies_DeathBlast`
(gated already), cargo bail-out, the crew escape request, deregistration from the unit manager's rules.

**Wreck dressing (coordination with slice 6).** The wreck gets its runtime id a frame or more after the
death (async class load, then the ledger's next pass), so the death event cannot name it. Instead the wreck's
own `Spawned` record carries a dressing block in its Extra:

```
variant 1 (None, Standard, ChainReaction, Debris, HeavyDebris, WheelThrow, TurretToss, EngineFireDeath)
flags 1 | seed 2 | kill-shot yaw 1 | source pawn's address 3                      -> 8 B
later, in State records while the remnant settles (slice 6 reads it every 0.25 s for 8 s):
per tossed part: part index 1, position 6 (cm from the wreck), rotation 5          -> 12 B, once, when it settled
```

Host: `ATankMaster::MakeWreckSpawnedCallback` (`:336`) stores the block on the wreck
(`FRTSNetRemnantDressing::Set(Wreck, Block)`, core header; the ledger's Remnant reader asks for it); the
variant comes from `DrawRegularDeathVariant` (`:398`, the host's shuffle bag); all rolls of
`FWreckRegularDeath::StartOnWreck` (`WreckRegularDeath.cpp:77`: `VaryPose` `:127`, `ApplyChar` `:148`,
`StartChainReaction` `:187`, `StartWheelThrow` `:268`), `UWreckTurretTossComponent::LaunchTurret` (`:151`),
`UWreckEngineFireDeathComponent` (`:216-237`) and `FWreckWheelToss` run from `FRandomStream(seed)`.
Client: the Remnant kind's settle step (`FRTSNetRuntimeActorKinds`, slice 6) calls the registered
`FRTSNetRemnantDressing::Apply(Copy, Block)`, which calls the SAME static dressing functions with the same
seed; `bIsSeen` is the client's. The turret flies the same launch (`UWreckPartFlightComponent::Launch` `:72`);
where it comes to rest can differ by local ground traces, so the host's settled transform is applied with a
0.2 s blend when it arrives (the turret can block and give cover: it must match).

**Crew escape.** `CrewEscape` (A(3000)): source pawn or wreck address, squad address, seed, survivors.
Host hook in `UVehicleCrewEscapeSubsystem::StartEscape` (`:303`) after `RollSurvivors` (`:453`). Client: runs
`AssignEscapees` and the proxy animation (`ACrewEscapeProxy::SpawnForSquadUnit` `:1081`) from the seed; the
squad itself and the reveal of its hidden soldiers come by the roster (hidden mask). Lost event: the soldiers
appear without the climb-out.

**Aircraft.** The dying aircraft stays in the move stream until impact (the host keeps flying it:
`TickCrashFlight` `AircraftDeathComponent.cpp:551`), so the crash path is exact. `Death` aircraft body: flags
(parked), seed 2, velocity 6. Host hook in `UAircraftDeathComponent::StartDeath` (`:386`); in a networked
match the stream's seed is the rolled one instead of `GetUniqueID` (`:404`), which differs per process.
Client: `StartEngineFire` (`:436`), smoke puffs, break-up pieces from the seed, all looks. `OneShot`
CrashImpact (A*): point; client `Impact_SpawnEffects` (`:819`); the wreck is slice 6 kind 9 already. The pawn
lingers from the impact (its trail fades on the client meanwhile), not from the death. Package C must check that the pawn registry keeps a dying aircraft
(`DeregisterFromGameState` in `AAircraftMaster::UnitDies` `:226` must not take it out of
`FRTSNetHostPawnRegistry`).

**Other HP actors, expansions, turrets, mines (runtime and map kinds).** `Death` runtime/map body: flags
(death type), [fall or push yaw 1], seed 2. Host hook in the three base `UnitDies` (`HpPawnMaster.h:117`,
`HPActorObjectsMaster.h:96`, `HpCharacterObjectsMaster.h:99`) and in `ABuildingExpansion::UnitDies`
(`BuildingExpansion.cpp:872`), `AFieldMine::HandleMineDetonation` (`FieldMine.cpp:219`). Client: the class
implements `IRTSNetDeathLook` (core interface, one function `NetCopy_PlayDeath`), which runs its look:
`BP_OnUnitDies` / `HandlePitDeath` (`PitDefenseComponent.cpp:113`) / `SpawnCollapseFx` (`FieldMine.cpp:382`).
`FRTSNetClientRuntimeActors` removal and `FRTSNetClientWorld::RemoveMapActor` (`:210`) defer to
`FRTSNetClientDeaths` as above.

**Client gates.** All death DECISIONS are gated already (gate 3, `TriggerDestroyActor`). New: the
`NetCopy_PlayDeath` functions are only reachable from the players; `UCargo::OnOwnerDies` (`Cargo.cpp:121`,
`HasAuthority`, which is TRUE on a locally spawned copy) needs `GetIsConnectedClient`; the same
for `:198` and `:983`.

**Cost.** 5 deaths a second x 11 B x 2 copies = 0.1 KB/s. Client: the game's own death cost under the
client's own ragdoll and corpse budgets.

**Unit tests.** Departed list: event before removal, after removal, never (time-out), slot reused by a
reinforcement before the event arrives, squad destroyed first; death body pack; dressing block pack; seeded
dressing gives equal poses for equal seeds (pure test on the pose math); `FRTSNetClientDeaths` time-outs.

**Smoke `ev_deaths`**: a squad shot down by an MG, a squad hit by HE (blast throws), a soldier run over, three
tanks killed (one cooking off for a turret toss, one with engine fire, one plain), an aircraft shot down, an
expansion and a mine destroyed. Checks: every host death has a client death look start (100 %), at host time
+-20 ms p95; ragdoll push direction equal within 3 degrees; no puppet destroyed without a look (0 on a clean
line); wreck variant and seed equal; tossed turret rest transform equal within 5 cm / 2 degrees after
settling; crew squad shown; no actor left in `FRTSNetClientDeaths` at the end; with 10 % loss the same counts
and lateness p95 <= 150 ms.

**Limits.** No corpses and no transient wreck fires for a late joiner (they are 30 s looks). The death
montage, the corpse pose and ragdoll motion differ per machine. [BP] `BP_OnUnitDies` graphs must be free of
gameplay (spawns other than through `DestroyAndSpawnActors`, damage): to be audited per vehicle family.

### 3.4 Destruction (D12, D13)

**Pattern.** Every break is: host decides -> `NoteObjectState` (whole new state of the facet, new version) and
`NoteBreak` (the delta, with the look parameters, class A(2000)). The client plays the delta at host time
with debris, dust and sound, and ends in the facet's state. Late joiner or expired event: the state record
alone, applied silently (2.6). Addresses are map ids (2.3); a seeded-spawned piece has its own map id or is
an index inside its spline actor.

| Kind | Host site | State facet (whole) | Break delta | Client play site |
|---|---|---|---|---|
| Prop / tree / wall / bridge / gate / map resource dies | `ADestructableEnvActor::OnUnitDies` `DestructableEnvActor.cpp:560`; crush `HandleBeginOverlap_*` `:679/719/760`; `TriggerDestroyActor` `:64` | `Dead`: look 1 B (None, Collapse, Swap, Vertical, Impulse) + fall yaw 1 | it is the `Death` event (3.3) with crush mode, fall yaw (from `FVerticalCollapseOnCrushed::ComputeFallDirection` `:187` or the roll at `:125`), crusher velocity 2 | `NetCopy_PlayDeath`: `BP_OnUnitDies` [BP] -> `CollapseMesh` `:436` / `CollapseMeshWithSwapping` `:465` / `VerticalDestruction` `:522` with the host's direction; wires `OnUnitDies_NotifyConnectionComponents` `:619`. Silent: remove, or show the swapped / fallen end pose |
| Wall shell hole | `UWallHoleDamageComponent::ApplyHit` `WallHoleDamageComponent.cpp:323` | `Holes`: count + per hole U 12 bits, Z 12 bits, front radius 8, back radius 8 (5 B); field mode up to 160 holes = 801 B (a second facet id above 150); slot mode: the 60 cell bits + 6 slots | hole index, the 5 B, shot yaw | the look path of `ApplyHit` with the host's values (`CutFieldHole` `:1154`; the polygon is seeded from U,Z `WallHoleField.cpp:276`), `ThrowDebrisPieces` `WallDamageShared.cpp:182`. Silent: rebuild the field from the list, `Upload` |
| Wall chunks | `UWallChunkDamageComponent::HideChunksAroundHit` `:259` (its roll must match -> the result is sent) | `ChunkMask`: 100 bits = 13 B | count + chunk indices | `WriteHiddenChunkMask` `:329`, `ThrowChunkDebris` `:418`; a heal (`OnOwnerHealed` `:197`) is a new version of the mask, silent |
| Tank breach | `UWallTankBreachComponent::ApplyBreachStep` `:690`, `OnTopStartsFalling` `:850`, `OnTopFallen` `:857` | `Breaches`: per breach `FWallHoleFieldBreach` as 8 x 2 B + state byte | breach index + struct, at most 10 a second while a tank crosses | `M_HoleDamage->ApplyBreach` (`WallHoleDamageComponent.cpp:1343`), `PlayBreachEffects` `:1405`, `SpawnRubble` `:1425` seeded from map id + breach index, nav and weapon blocks rebuilt (`BuildWallNav` `:1618`, `RebuildWeaponCollision` `:886`) |
| Apartment slot | `AApartmentDestructibleActor::BreakSlot` `ApartmentDestructibleActor.cpp:804`; `CheckStructure` `:865` (host physics marks fallen slots: also noted) | `Slots`: bitmask of broken slots | slot index 2, push velocity 3, world point 6 | `BreakSlot` on the copy (unanchor, strain, push); the client's own `CheckStructure` marks nothing (gate): the host's list is the truth; cover sockets refresh from the mask (`RefreshCoverSocketsIfNeeded` `:588`) |
| Instanced destructible | `AInstancedDestrucablesEnvActor::OnInstanceDestroyed` `:156` | `Instances`: sorted list of destroyed instance indices (varint deltas) | instance index | `OnInstanceDestroyed(Index)` (FX `:194`, sound `:199`); silent: move the instances |
| Destructible spline piece (D13) | `ADestructibleSplineActor::DestroySegment` `:488` | `Segments`: bitmask | segment index + crusher direction | `RemovePieceComponent` `:550`, `SpawnCollapseProxy` `:568`, nav block removed |
| Bell tower stage | `ABellTower::DropPassedDamageStages` `:416` | `Stage`: 1 B | stage | `DropStagePieces` `:428`, `PlayBreakEffects` `:516` |
| Ice hole | `UFrozenLakeIceSubsystem::BreakIce` `:458` | `IceHoles` on the lake's map id: per hole centre 2 x int16 (quarter metres), radius 1 | the hole | `SpawnHoleActor` `:562`, mask redraw `:624`, nav area |
| Resource amount | `UResourceComponent::HarvestResource` `ResourceComponent.cpp:136` | `Amount`: 1 B fraction left, noted at most once a second per field | none (state only; the steps are small) | `UResourceDepletionComponent::ApplyHarvestedShare` `:247`, with debris when the client sees it |

D10/D11 stay as decided: gates, crops and visual-only crush props run locally.

**Client gates (package D).** The decision sites are gated already (`DestructableEnvActor.cpp:67`, `:403`,
`:691`, `:731`, `:772`; apartments `:627`, `:736`; instanced `:106`; spline `:247`, `:274`; breach `:237`; bell
`:389`; ice `:438`). New: `AApartmentDestructibleActor::CheckStructure` marks nothing on a client;
`ABellTower::ScheduleNextRing` (`:136`) takes its delay from `FRTSSeededMapRoll` (match seed + place + ring
count) in a networked match so both sides ring together (D17; cosmetic). The vertical-collapse remnant spawned
at `DestructableEnvActor.cpp:546` gets `NoteRemnantSpawned` (it is missing today).

**Cost.** Rare events; a hit wall costs 15 B per shell. Late join with 2000 fallen trees: 2000 x 6 B = 12 KB
= 14 world messages, about a quarter second. A fully holed wall: 800 B once per late joiner.

**Unit tests.** Each facet's whole-state pack/unpack, and "delta applied to old state equals new state" (pure
functions per facet); feed rules "event acked => no record", "event expired => record", "late join => record,
silent"; version order (state v5 arrives before event v4: the event is a no-op); map id table: the same
actors in another order give the same ids; one actor more gives another checksum.

**Smoke `ev_destruction`**: shells into a wall with chunks and into one with the hole field; a tank through a
wall; a tank over 20 trees and a fence spline; HE into an apartment. The harness has two processes, so the
late-join path is driven by a switch `-RTSNetEventsDropBreaks` that makes the host skip the events and send
state only. Checks: per map id and facet the client's state bytes equal the host's at the end (checksums in
`OBJ` lines); every break event played once, at host time +-20 ms p95; tree fall yaw equal within 2 degrees;
with the switch: the same end state and zero break FX spawned.

**Limits.** Debris, Chaos collapse and rubble detail differ per machine (D12). An apartment's secondary
collapse is told when the host's physics marks the slot, so it can lag the visual fall on the client by the
host's check interval. Hole lists above 160 widen holes on both sides by the same rule.

### 3.5 Turret and hull aim; vehicle fire presentation

**`MountAim` record** (class LW, polled per vehicle in `FRTSNetHostUnits`' pass and per standalone turret /
team weapon gun in the runtime pass):

```
owner address 2-3 | byte: mount index 3 bits, goal kind 2 bits (Idle, Actor, Point, Hold), on target 1 bit,
loop firing 1 bit, has yaw 1 bit
[goal: target address 3 | point 7]   [current yaw 1 B in 1.41 degree steps, hull-relative]
```

The host sends the GOAL, not the motion: the client's turret runs the game's own turning
(`ACPPTurretsMaster::RotateTurret` `CPPTurretsMaster.cpp:2037`, `FixedTurn` at `RotationSpeed`, pitch through
`UpdateTargetPitchCPP` `:165`; `AStandaloneTurret::AdvanceAimState` `StandaloneTurret.cpp:1009`) toward the
target as the CLIENT draws it, every frame, so a turret tracks a moving target smoothly with no stream at
all while the goal stands. The current yaw is sent with every goal change; the client corrects only when it
is more than 8 degrees off (blend). Host read: `ACPPTurretsMaster::NetCopy_ReadAim` (target actor of
`SetTarget` `:1881`, ground point, `M_WeaponAIState`, `bM_IsRotatedToEngage` `.h:668`);
`UHullWeaponComponent` likewise (`ComputeDesiredAim` `:1210`). Client: `NetCopy_ApplyAim` sets the steering
state (`SteeringState.M_TargetRotator` `.h:107`) and lets `Tick` (`:155`) turn; Idle lets the local idle
animation run (`PickIdleYaw` `:408`, cosmetic).

Fire presentation needs nothing more: `ShellLaunch` and `TraceBurst` (3.1, 3.2) call
`ACPPTurretsMaster::PlayWeaponAnimation` (`:774`: `BP_PlayWeaponAnimation` recoil,
`UVehicleFireFeedbackComponent::NotifyWeaponFired`, `OnFireWeapon` -> the "Fire" voice line and combat flag,
`ATankMaster::OnFireWeapon` `TankMaster.cpp:1515`). Continuous weapons follow the loop-firing bit:
on -> the weapon state's `CreateLaunchVfx` + its iteration schedule in copy mode (looks only) toward the
goal; off -> `StopFire` (`WeaponData.cpp:1067`).

**Client gates (package B).** W0 of 3.2. `ACPPTurretsMaster::AutoEngage` (`:1704`), `SpecificEngage`
(`:1742`), `GetClosestTarget` (`:1441`) are never reached because the timers never start.

**Cost.** 45 goal changes a second x 9 B = 0.4 KB/s. Host: one compare per mount per frame.

**Unit tests.** Record pack; goal change coalescing; yaw correction threshold; turning toward a moving target
reaches "on target" within one frame of the host for a scripted target path.

**Smoke `ev_turrets`**: four tanks tracking a vehicle that drives a circle, then firing. Checks: turret world
yaw on client vs host at equal host time: p95 <= 3 degrees, max <= 8; at each `ShellLaunch` the client's
barrel yaw within 2 degrees of the launch direction; MG loop bit on/off counts equal.

**Limits.** The aim point ON the target (weak-plate choice, `FWeaponTargetingData` re-roll) is not in the
goal; the barrel points at the target's aim centre until the launch snaps it. Idle turret sway differs.

### 3.6 Audio

**Rule: no sound is sent.** Every positional sound is made by presentation code that M2 runs on the client
from an event or a state change, at the client's host-time playout, heard through the client's own ground
ear (`URTSAudioMixSubsystem::UpdateGroundEar` `RTSAudioMixSubsystem.cpp:173`, per machine already), its own
far-layer culling (`GetIsFarLayerSilentForListeners` `FarLaunchAudioSubsystem.cpp:175`), concurrency and mix.

| Sound | Follows on the client from | Kind |
|---|---|---|
| Launch (near + far layer), with the once-per-burst rule | `TraceBurst`, `ShellLaunch` -> `CreateLaunchVfx` | 3D |
| Bullet fly-by | the client's tracers -> `UBulletFlyByAudioSubsystem::OnTracerFired` (own camera) | 3D |
| Impact, bounce, explosion, shield | the client's trace impacts; `ShellImpact` result | 3D |
| Incoming whistle | the copy shell's `ScheduleDescentSound` | 3D attached |
| Flame, stream, laser loops | loop-firing state bit (a lost stop is impossible) | 3D attached |
| Aircraft guns, fire and impact tails | `StrafeVolley` -> `UAircraftGunAudioPlayer` | 3D |
| Off-map barrage launch | `ShellLaunch` barrage flag -> `PlayOffMapAbilitySound` (`PlayerAudioController.cpp:116`) | fake source per listener |
| Death, collapse, wall, tree, mine, canister | `Death`, `Break`, `OneShot` | 3D |
| Engine loops, tracks | velocity of keyframes (fix V3: read `GetVelocity` on a copy) | 3D attached |
| Aircraft engine, VTO, fly-by stingers | `Look` Mode (landed state) | 3D attached |
| Engine fire, cook-off loops | `Look` Burning bits -> look-only behaviours | 3D attached |
| Unit chatter, "fire", "stressed", death cry | the puppet's own fire/death/idle code with local probability rolls | 3D, pooled |
| Ambience, music tracks, UI | local | 2D |
| Dynamic music intensity | the client's own `SetUnitInCombat` calls (from played fire) + health drops applied by `Look` | 2D |

**Per-player audio.** Three things make it right on both machines:

1. *Who is local.* `FRTSPlayerStates::GetLocalPlayer(WorldContext)` (`Game/Players/RTSPlayerStates.cpp:27`)
   still returns the constant `RTSPlayers::HumanPlayer`; the function and `IsLocalPlayer(WorldContext, Player)`
   (`:32`) were put there in phase 1 for exactly this. Its body must return the slot of this machine's local
   controller (from `URTSPlayerStatesSubsystem`). Every "== 1" audio test moves to `IsLocalPlayer`:
   `Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.cpp:227`, `SpatialVoiceLinePlayer.cpp:46`,
   `ATankMaster::OnUnitDies_AnnouncerDeathVoiceLine` (`TankMaster.cpp:~1830`),
   `ASquadController::UnitInSquadDied` (`SquadController.cpp:~914`), `ANomadicVehicle::AnnounceConversion`
   (`NomadicVehicle.cpp:~1707`), `URTSDynamicMusicSubsystem` (`PlayerOwnerIndex`,
   `RTSDynamicMusicSubsystem.cpp:16`), the Player/Enemy attenuation picks (`SpatialVoiceLinePlayer.cpp:384`,
   `SquadUnitSpatialVoiceLinePlayer.cpp:65`: "player" means the local player's side). In single player the
   local slot is 1: no change.
2. *Lines with a visible cause* play from the client's own copy code, which asks the local controller: fire,
   contact, shot bounced/connected (`ShellImpact`), unit lost (death look), promoted (`Look` Level), module
   lost (`Look` Modules -> `AnnounceModuleTransitions` `TankMasterModules.cpp:1031`), command completed for
   dig-in (`Look` Mode).
3. *Lines without one* are `PlayerNotice` events (A(4000)), sent to the owning client only, and on the host
   played only when the owner is the host's local player: unit trained
   (`UTrainerComponent::PlayTrainingCompletedVoiceLine` `TrainerComponent.cpp:~1790`), research complete
   (`TryPlayCompletedAnnouncerVoiceLine` `:~255`), storage full and base energy
   (`PlayerResourceManager.cpp:~141`, `:~890`), reinforcements (`SquadReinforcementComponent.cpp:~133`), squad
   fully reinforced (`SquadController.cpp:4152`), crew repair done (`TankMasterCrewRepair.cpp:361`),
   scavenging done and its reward text (`SquadController.cpp:~2748`, `ScavengableObject.cpp:411`), enemy
   destroyed with the killer (`ATankMaster::OnTankKilledAnyActor` `:1568`, `ASquadUnit::OnWeaponKilledTarget`
   `:3007`), mission announcer lines (`UMissionBase::PlayPlayerAnnouncerLine` `:~1050`). Body: notice kind 1,
   line enum 1, [source address 3]. The client calls `ACPPController::PlayAnnouncerVoiceLine` (`:1737`),
   `PlayVoiceLine` (`:1727`) or the spatial one, so cooldowns and queues are the client's own.

**What must not play twice.**

| Risk | Rule |
|---|---|
| The host's speakers play the client's units' radio lines (today every unit caches controller 0) | host sites test `IsLocalPlayer(Owner)`; the line goes out as a notice or follows from the client's copy |
| A client plays an order acknowledgement at the click and again when the order runs | acknowledgements stay local at input (`CreateVfxAndVoiceLineForIssuedCommand` `CPPController.cpp:5616`); there is no notice kind for them |
| Collapse sound from the old client branch and from the death look | one path only: the look calls `DestroyAndSpawnActors`, whose client branch plays it; `FRTSNetClientDeaths` never plays a sound itself |
| A resent event | sequence window (2.4) |
| Launch sound from a self-firing client weapon and from the event | W0 gates; smoke counts `own_fire_calls` |
| The mine's trigger sound length sets the host's detonation delay (`FieldMine.cpp:197`) | host only; the client's `OneShot` MineTrigger plays the sound, the explosion comes by `Death` |

**Unit tests.** Local-player resolution table (host, client, standalone); notice routing (the owner's client
gets it, the other does not, a host-local owner puts none on the wire); pack.

**Smoke `ev_audio`**. Headless runs have no audio device, so sounds are counted, not heard: the audio entry
points get counters behind the smoke switch (`PlayLaunchSoundAtLocation`, `PlayImpactSoundAtLocation`, fly-by,
`PlayVoiceLine`, `PlayAnnouncerVoiceLine`, spatial). Checks on the client for the `ev_infantry` and `ev_shells`
drives: launch sounds = bursts and shells played (once-per-burst rule applied); impact sounds >= impacts
played minus what the batcher caps dropped; radio and announcer lines on the host for client-owned units = 0;
notices sent = notices played; no line of a host-owned unit on the client's radio. The owner should also
listen once on two machines: counting proves triggers, not the mix.

**Limits.** Which random cue variant plays, voice-line probability and chatter timing differ per machine by
design. A burst outside the audible radius table is not heard even if the assets would carry further: the
table must be generated from the attenuation assets (open question Q6).

### 3.7 The smaller states

All ride the `Look` record (2.7) of a pawn, a squad controller or a runtime copy, or a soldier address for
soldier health. Field layouts:

| Field (mask bit) | Bytes | Host read | Client apply | Sent when |
|---|---|---|---|---|
| Health (0) | 2: current health in whole points (3 with the top bit set above 32 767) | `UHealthComponent` current health | `UHealthComponent::SetCurrentHealth` (`HealthComponent.cpp:213`) -> `UpdateHealthBar` `:704` -> bar, selected-unit panel (`M_ActionUIManager->UpdateHealthBar`), thresholds -> `Bp_OnHealthChanged` (smoke, fire, decals); a drop also calls `OnUnitInCombat` `:1247` (music, combat flag) | changed, at most 10 Hz per unit |
| MaxHealth (1) | 2-3 | max health | `SetMaxHealth` `:219` | changed (tech, veterancy) |
| Shield (2) | 1 (share) | `UShieldComponent` values | `UpdateShieldBarValues` `ShieldComponent.cpp:577` | changed, 5 Hz |
| Modules (3) | 1 count + 1 per module: state 2 bits, health 6 bits | `UArmorCalculation` module table | `SetModuleHealth` (`ArmorCalculationModules.cpp:1158`) -> `DispatchModuleChangesAfterMutation` `:1233` -> popups, icons (`PublishModuleIconChanges` `TankMasterModules.cpp:998`), voice, BP events; the three chance rolls (`:178`, `:213`, `:806`) are gated on a client | changed |
| Burning (4) | 1: engine fire, cook-off, fuel fire, fuel leak | which damage behaviours the unit has | add / remove the behaviour in look-only mode (`UTankEngineFireBehaviour::StartFireEffect` `:130`, sound `:198`; `UAmmoCookOffBehaviour` `:42`); their damage ticks deal nothing (gate 3) | changed |
| Level (5) | 1 | `URTSExperienceComp` level | the look half of `OnUnitLevelUp`: `OnLevelUp_UpdateHealthbarRankIcon` (`TrackedTankMaster.cpp:1513`, `SquadController.cpp:4725`), `FRTS_VeterancyCamo::ApplyForLevel` (`FRTS_VeterancyCamo.cpp:24`), `TryPlayVeterancyFX` (`ExperienceComponent.cpp:236`) only when the level ROSE while the client watched, the promoted line for the owner; puppets spawned later read the squad's level in `SpawnHostDrivenSoldierPuppet` (`SquadController.cpp:4041`) | changed |
| Mode (6) | 1-2, per class. Tank: dig-in phase. Nomadic: deploy/pack status + progress. Aircraft: `EAircraftLandingState`. Harvester: harvesting. Squad: `ETeamWeaponState` (4 bits) + suppressed-icon, capturing, repairing bits | the class's getter | the class's look functions: the looks of `OnStartDigIn`/`OnDigInCompleted` (`TrackedTankMaster.cpp:1316`, `:1341`); `BeginBuildingTruckAnimationMontage` [BP] / `BP_OnFinishedConvertingToBuilding` / `BP_OnStartedConvertingToVehicle` (`NomadicVehicle.cpp:844-1365`); `FAircraftSoundController::PlaySoundForAircraftState` `:184`, VTOL boosters, VTO/landing montages; `Execute_PlayHarvesterAnimation`; team weapon `PlayPackingMontage`/`PlayDeployingMontage` (`TeamWeapon.cpp:448`, `:459`), crew transitions; behaviour icon | changed |
| Carrier (7) | 3: address of the vehicle or building a squad sits in, 0 = none | `UCargoSquad` | seats in 3.1 | changed |
| Timer (second mask byte, bit 0) | 1 kind (Capture, Scavenge, CrewRepair, Construction, FlagHeight) + 1 player + 1 value (0..255) + 2 rate (signed, thousandths of the range per second); the value's time is the batch stamp | `ASupplyPoint::M_CaptureState` (`SupplyPoint.h:32`), capture and scavenge timers, crew repair | the client extrapolates value + rate x elapsed host time every frame (D8) and feeds `ApplyShownFlagProgress` (`SupplyPoint.cpp:565`), the bars of `URTSTimedProgressBarWorldSubsystem` (`CaptureActor.cpp:297`, `ScavengableObject.cpp:115`), `SyncCrewRepairProgressBar` (`TankMasterCrewRepair.cpp:410`); the owner change itself stays `MapActorOwner` (slice 6) | the rate or the player changes, and once a second as a check |

Soldier health: the same Health field on a soldier address; on the client the puppet's
`USquadUnitHealthComponent` gets it, and the squad's aggregate (`USquadHealthComponent`, never seeded on a
client today) is seeded when a puppet is spawned (`ASquadController::SpawnHostDrivenSoldierPuppet`: register
max/current as `InitSquadData_SetupSquadHealthAggregation` `SquadController.cpp:1676` does) and updated through
`NotifySquadOfState` (`SquadUnitHealthComponent.cpp:86`). The soldier count comes from the roster.

What the client's UI needs for health, in one line: current and maximum health per unit and per soldier, by
the `Look` record, at most 10 times a second per unit, about 0.7 KB/s in the fight model, applied through the
game's own setter so every bar, icon, threshold effect and panel behaves as in single player.

**Client gates.** The aircraft's own state machine on a copy (`AAircraftMaster::Tick` `:400`: only `UpdateAnim`
runs) - package C. `ATankMaster::StartEngineFireChance` and its two siblings. The nomadic deploy code stays
gated (`:724`, `:1116`); only its look functions are called. `ASupplyPoint::Tick` (`:194`) keeps running for
the flag visuals, fed by the timer.

**Cost.** 0.7 KB/s health + rare others. Host: one float compare per unit per frame, plus a module compare
when the module table's change counter moved.

**Unit tests.** Field mask pack with every pair of fields; health coalescing and the 10 Hz cap; timer
extrapolation across a rate change and a pause (the host clock stands still, `PausedFrames`); late join: every
unit's full look is dirty.

**Smoke `ev_states`**: damage a tank to 30 %, break its engine, level it up, dig it in; capture a supply
point half way and leave; garrison a squad; deploy and pack a team weapon and a nomadic truck. Checks at the
end and at 1 s samples: health equal within 1 point for every unit and soldier; module states equal; level
equal and the camo material applied (material name on the copy); flag height within 3 % at every sample;
seated soldiers attached to the right socket; team weapon state equal; aircraft landed state equal.

**Limits.** Health between two records is not interpolated (bars step at up to 10 Hz, as damage does). The
fire-threshold bar (`CanTolerateFireDamage` `:628`) is not carried in M2. Experience points are not carried,
only the level.

---

## 4. Work split

One core implementer first, then four in parallel on disjoint files. Rule for everybody: **a file has one
owner.** Nobody but the core implementer edits anything under `Game/Net` except the files the core created
empty for them (named below). Nobody edits another package's gameplay file; what a package needs from
another's class is in the interface list (4.3), written by the owner of that class.

### 4.1 Core (one implementer, first; small)

Owns: all of `Game/Net/**` and `Tools/Multiplayer/**`.

New, in `Game/Net/Events/`:

| File | Content |
|---|---|
| `RTSNetEventTypes.h` | `ERTSNetEventType`, class and priority per type, `ERTSNetOneShot`, `ERTSNetNoticeKind`, facet ids, the plain structs (`FRTSNetShellLaunch`, `FRTSNetShellImpact`, `FRTSNetDeathLook`, `FRTSNetAbilityCast`) |
| `RTSNetAddress.h` | the address varint, weapon byte |
| `RTSNetEventWire.h/.cpp` | encode/decode of every event body and of the three state entries; pure |
| `RTSNetEventSender.h/.cpp` | per client: waiting list, per-batch sequence ring, resend, second copy, expiry, priorities; pure, time passed in |
| `RTSNetStateSender.h/.cpp` | latest-wins records with ack tracking; pure |
| `RTSNetEventNotes.h`, `RTSNetHostEvents.h/.cpp` | the hooks (2.11) and the match's collector; relevancy |
| `RTSNetClientEvents.h/.cpp` | dedup window, holds, playout queue, late rules |
| `RTSNetEventPlayers.h/.cpp` | the function tables (players, facet handlers, look fields, soldier state, mount aim, remnant dressing, `IRTSNetDeathLook`) |
| `RTSNetObjectStates.h/.cpp` | host table, per-client feed, client table (2.6) |
| `RTSNetMapIds.h/.cpp` | map id table and checksum (2.3) |
| `RTSNetClientDeaths.h/.cpp` | actors waiting for or playing their death (3.3) |
| `Tests/*.cpp` | the unit tests of section 2 |

Edits to existing net files: `RTSNetMoveBatch.h` (entry kinds 3-6), `RTSNetMoveEntry.h` (protocol 8),
`RTSNetStateChannel.h/.cpp` and `_Passes.cpp` (tick order of 2.8, `OnBatchesAcked`, client tick, two
replicated map-id values), `RTSNetWorldRecords.*` (record `0x04`), `RTSNetHostSquads.*` (poll the soldier
state getter, seated soldiers), `RTSNetHostUnits.*` (poll look and mount aim), `RTSNetClientSquads.*`
(departed list), `RTSNetClientUnits.*` (a dying pawn stays on its timeline; `EndActor`), `RTSNetClientRuntimeActors.*` and
`RTSNetRuntimeActorKinds.cpp` (removal defers to deaths; Remnant Extra asks `FRTSNetRemnantDressing`),
`RTSNetClientWorld.cpp` (map removal defers), `RTSNetPassStats.h` (cost part "events", byte counters per
type), `RTSNetMatchBootstrap.*` (owns the collector, object states, map ids).

Harness: `Smoke/RTSNetSmokeEventLines.*` (`EVT_H`, `EVT_C`, `OBJ`, `SND` lines and counters), one EMPTY drive
file per package that the package then owns (`RTSNetSmokeEvInfantryDrive.*`, `...EvWeaponsDrive.*`,
`...EvDeathsStatesDrive.*`, `...EvWorldAudioDrive.*`), their registration in `RTSNetSmokeSubsystem.cpp`,
`Tools/Multiplayer/event_wire_model.py` (byte model the tests are checked against),
`compare_net_smoke_events.py`, the `ev_*` cases in `run_net_smoke.ps1`, switches `-RTSNetEventsOff`
(M2 silent: today's behaviour, for A/B), `-RTSNetEventsDropBreaks`, `-RTSNetEventCopies=N`.

The core is not small as a whole, so it is built in two stages by the same implementer:

- **Stage 1 (small, about a third):** types, address, wire, event sender, client queue with holds and late
  rules, notes and collector, player tables, batch kinds and tick order, smoke lines, python model, `ev_core`.
  Package B can start on its interfaces after stage 1.
- **Stage 2:** state sender and the three polls, object states and world record `0x04`, map ids, client
  deaths with `EndActor` and `DestroyOrLinger`, the departed list, the remnant hold and dressing hook, the
  per-package empty smoke drives. A, C and D need stage 2.

Done when: the unit tests pass; a core-only smoke `ev_core` sends synthetic events of every class through a
10 % loss line and shows 100 % of class A played once, class U >= 85 %, playout lateness as in 3.x, zero
events in a standalone run, and the slice 5 scale run is unchanged in bytes and host cost with
`-RTSNetEventsOff` and within +0.02 ms with events on and no fight.

Slice 5 and 6 are still being edited: the core starts when both have landed, and takes over their files.

### 4.2 The four packages

| | A: Infantry | B: Weapons and projectiles | C: Vehicles, aircraft, deaths, health | D: World, destruction, audio routing |
|---|---|---|---|---|
| Sections | 3.1, soldier part of 3.3, crew and seats of 3.7 | 3.2, 3.5, weapon side of 3.1 | 3.3 (vehicle, aircraft, HP actors, expansions), 3.7 (health, modules, level, mode) | 3.4, 3.6, timers and world one-shots of 3.7 |
| Owns | `Units/Squads/**`, `Units/SquadController.*`, `Units/SquadControllerDataCallback/**`, `Units/Ragdoll/**`, `Units/TeamWeapons/**`, `Weapons/InfantryWeapon/**`, `Behaviours/**` except `Behaviours/Derived/Damage/**` (so: suppression, knockdown, `InfantryKnockdown.cpp`), `RTSComponents/AbilityComponents/GrenadeComponent/**`, `.../RifleGrenade/**`, `RTSComponents/CargoMechanic/**`, `RTSComponents/MedicComponent/**` | `Weapons/**` except `InfantryWeapon`, `RTSComponents/ArmorCalculationComponent/**` (read sites of shot results only), `GlobalAbilitySystem/**`, `Enemy/ArtilleryBattery/**`, `Enemy/FreezeStrike/**`, `Enemy/AirDrop/**`, `RTSComponents/AbilityComponents/**` not listed under A (field mine, attached rockets, aim abilities) | `Units/Tanks/**`, `Units/Aircraft/**`, `MasterObjects/**`, `RTSComponents/HealthComponent*`, `ShieldComponent/**`, `ExperienceComponent/**`, `RepairComponent/**`, `Behaviours/Derived/Damage/**` (engine fire, cook-off), `Collapse/**`, `Buildings/**`, `Resources/Harvester/**` | `Environment/**`, `CaptureMechanic/**`, `SupplyPoints/**`, `Scavenging/**`, `PickupItems/**`, `Resources/` except `Harvester`, `Audio/**`, `Music/**`, `Player/PlayerAudioController/**`, `Game/Players/**`, `Utils/RTS_Statics/**` (voice helpers), `GameUI/TrainingUI/**`, `Player/` resource and tech managers (notice sites), `Missions/**` (notice sites) |
| Registration file (own) | `Units/Squads/Net/RTSNetInfantryPlayers.cpp` | `Weapons/Net/RTSNetWeaponPlayers.cpp` | `Units/Tanks/Net/RTSNetUnitPlayers.cpp` | `Environment/Net/RTSNetWorldPlayers.cpp` |
| Smoke drive (own) | `ev_infantry` | `ev_shells`, `ev_turrets` | `ev_deaths`, `ev_states` | `ev_destruction`, `ev_audio` |

### 4.3 Narrow interfaces between packages (the only cross-package calls)

| Provided by | Symbol | Used by | For |
|---|---|---|---|
| B | `UWeaponState::NetCopy_PlayBurst(int32 NumRounds, float Interval, const FVector& AimPoint, float Late)`, `NetCopy_SetLoopFiring(bool, const FVector& AimPoint)` | B's own player only | A needs no call: the weapon state reaches the soldier through the existing `IWeaponOwner::PlayWeaponAnimation` |
| B | `bool UWeaponState::GetIsReloading() const`, `float GetReloadSecondsLeft() const` (inline, read-only) | A (`NetCopy_ReadCombatState`) | reload bit and time |
| B | `ACPPTurretsMaster::NetCopy_ReadAim/ApplyAim`, `UHullWeaponComponent::NetCopy_ReadAim/ApplyAim` registered with `FRTSNetMountAimFns` | core's poll in `FRTSNetHostUnits` | C writes no turret code |
| A | `ASquadUnit::NetCopy_ReadCombatState`, `NetCopy_ApplyCombatState`, `NetCopy_PlayDeath`; `ASquadController::NetCopy_ReadSquadMode`, `NetCopy_ApplySquadMode` | core's poll and players; C's `Look` field table calls the squad mode pair through the registered field functions | squads are pawns of the look stream, but their file is A's |
| C | `IRTSNetDeathLook` implemented on `AHpPawnMaster`, `AHPActorObjectsMaster`, `ACharacterObjectsMaster` (default: quiet removal), overridden by `ATankMaster`, `AAircraftMaster`, `ABuildingExpansion` (C), `ASquadUnit` (A), `ADestructableEnvActor`, `AApartmentDestructibleActor` (D), `AFieldMine`, `AStandaloneTurret` (B) | core's `Death` player | one dispatch, no class list in the net code |
| C | `FRTSNetRemnantDressing` set/apply functions for tank wrecks | core (slice 6 Remnant kind) | wreck dressing |
| D | `FRTSPlayerStates::IsLocalPlayer(int32 Owner)`, `GetLocalPlayer()` made true per machine | A and C replace their own "== 1" audio tests (sites listed in 3.6) in THEIR files | local routing |
| D | `FRTSNetEventNotes::NotePlayerNotice` call pattern + the client player | A, B, C add the one-line notes at their sites (listed in 3.6) | per-player lines |
| core | everything in `Game/Net/Events/*.h` | all | - |

### 4.4 Every file two packages want, and who gets it

| File | Wanted by | Owner | How the other gets what it needs |
|---|---|---|---|
| `Weapons/WeaponData/WeaponData.cpp/.h` | A (reload state, fire on puppets), B, C (recoil on vehicles) | **B** | accessors and `NetCopy_PlayBurst` of 4.3; A and C add nothing there |
| `Weapons/Projectile/Projectile.cpp` | B, C (kill-shot direction, hit voice lines), D (wall holes read by shots) | **B** | C reads the direction where it does today (`ATankMaster::TakeDamage`); D's hole component is called by B's existing code unchanged |
| `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp` | A, B (W0 gates) | **A** | A adds the engage gates of 3.1; B's `Fire` gate covers the rest |
| `Units/Squads/SquadUnit/SquadUnit*.cpp` | A, C (health apply, death base), D (voice routing) | **A** | C applies health through `UHealthComponent` only; A replaces the "== 1" tests with D's function |
| `Units/SquadController.cpp` | A, C (level, squad health), D (announcer routing) | **A** | A registers the squad's `Look` field functions (level, mode, carrier) with the table C fills for pawns; A seeds the squad health aggregate at puppet spawn |
| `Units/Tanks/TankMaster*.cpp` | C, B (turret arrays, `OnFireWeapon`), D (voice routing) | **C** | B needs no edit (mount index = array order, read through existing getters); C replaces the "== 1" tests |
| `RTSComponents/HealthComponent*.cpp` | C, A (soldier and squad health) | **C** | A touches only `Units/Squads/SquadUnitHpComp` and `SquadControllerHpComp` |
| `MasterObjects/HealthBase/*` (`UnitDies`, `DestroyOrLinger` call, `IRTSNetDeathLook` defaults) | C, A, B, D | **C** | the others override in their own classes |
| `Collapse/FRTS_Collapse/FRTS_Collapse.cpp` | C, D | **C** | D calls it unchanged; D reports what it needs changed to C before the split starts (known: none) |
| `Weapons/Turret/StandaloneTurret/**`, `RTSComponents/.../FieldMine.cpp` deaths | B, C | **B** | B implements `IRTSNetDeathLook` there |
| `Buildings/BuildingExpansion/*` | C, core (slice 6 `NetCopy_*`) | **C** | the core's slice 6 functions in `BuildingExpansionNetCopy.cpp` are frozen for the duration; C adds `NetCopy_PlayDeath` beside them |
| `Game/Net/State/RTSNetRuntimeActorKinds.cpp` | core, C (wreck Extra) | **core** | the dressing hook of 4.3 |
| `Player/PlayerController` (`CPPController.cpp`) | D (notice players call it), everyone reads | **nobody edits** | it already has the play functions; local-player routing is in `Game/Players` |
| `DeveloperSettings.h`, `RTS_Survival.Build.cs` | maybe several | **core** | requests go to the core implementer before the split |
| `Behaviours/**` | A (suppression, knockdown), C (engine fire, cook-off looks for the Burning field) | split by folder: `Behaviours/Derived/Damage/**` is **C**'s, the rest **A**'s | no shared file |
| `RTSComponents/RepairComponent/RepairComponent.cpp` | C, A (the weld activity needs the torch and equipment) | **C** | C adds `URepairComponent::NetCopy_ShowRepairLook(bool)` (the look half of `AddRepairEquipment` `:93` / `RemoveRepairEquipment` `:180`) in its first commit; A's activity apply calls it |
| `RTSComponents/ArmorCalculationComponent/**` | B (shot results), C (module table for the Modules field) | **B** | B adds `UArmorCalculation::GetModuleChangeCounter()` and a packed read of the module table in its first commit; `SetModuleHealth` exists |
| `Weapons/Projectile/HEShellKnockdown/HEShellKnockdown.cpp` | B (owner by folder), A (knockdown) | **B** | it only calls A's `FInfantryKnockdown`, unchanged |
| `Units/Tanks/CrewEscape/**` | C, A (hold the roster's show request while the escape plays) | **C** | C's `CrewEscape` player marks the squad through a core call (`FRTSNetClientSquads::HoldShowUntil`), no edit in A's files |
| `Audio/RTSVoiceLineHelpers/**`, `Audio/SpacialVoiceLinePlayer/**` | D, A, C (their "== 1" tests) | **D** | A and C only change tests inside their own files |
| `RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/**` (mine, shovel loop) | B (mine death and trigger), A (shovel activity) | **B** | A's activity apply calls the anim instance only (`PlayShovellingMontage`), which is A's |

### 4.5 Order of integration

1. Core lands on main (after slice 5 and 6). `-RTSNetEventsOff` is the default until step 6.
2. A, B, C, D work in their own worktrees from that commit. Each compiles against the core headers alone:
   the interfaces of 4.3 are declared by their owners in the FIRST commit of each package (empty bodies), and
   those four first commits are merged at once, before any real work, so every package sees every symbol.
3. Merge **B** (weapons fire and shells play; gates W0). Run `ev_shells`, `ev_turrets`, and the single-player
   baseline (`-RTSSpBaseline`, one run per scenario, no other editor running).
4. Merge **C** (deaths, health, wrecks). Run `ev_deaths`, `ev_states`.
5. Merge **A** (soldier states, soldier deaths; needs B's reload accessors at runtime). Run `ev_infantry`.
6. Merge **D** (destruction, routing, notices). Run `ev_destruction`, `ev_audio`. Events on by default.
7. Combined run (4.6), then the slice 5 scale run again for bytes and host cost.

Each merge is one headless build and one run per suite (batch the fixes, never Development and DebugGame at
once).

### 4.6 The single combined smoke run at the end (`ev_fight`)

Drive: the slice 5 scale site with 300 soldiers and 60 vehicles in two forces that attack each other across a
wall line with trees and one apartment block, one air strike and one barrage per side, 120 s; the client's
camera on the fight for 60 s, then away for 30 s, then back. A second run on the 10 % loss line.

It must show:

| Check | Pass |
|---|---|
| Bytes | peak second of the connection <= 90 KB/s; movement <= 60; M2 streams reported per type; M2 mean <= 12 KB/s |
| Host cost | events part <= 0.08 ms per frame mean; total net pass <= 0.40 ms |
| Class A | 100 % played exactly once; 0 left waiting at the end; lateness p95 <= 20 ms clean, <= 150 ms at 10 % loss |
| Class U | >= 97 % of the relevant bursts played (clean); 0 played while the camera was outside the audible radius |
| Client decides nothing | `own_fire_calls` = 0, `damage_applied` = 0, kills = 0, gameplay rolls counted behind the smoke switch = 0 |
| End state | every unit and soldier: alive/dead equal, health within 1 point, level and modules equal; every map id + facet equal; wreck count and dressing equal; no actor left in `FRTSNetClientDeaths`, no copy shell alive |
| Camera away and back | on return within 0.5 s: every soldier's state bits equal the host's; breaks that happened meanwhile are present; no burst older than 250 ms was played |
| Single player | the same drive standalone: 0 events collected, 0 M2 allocations, baseline frame cost within the noise of the recorded baseline |
| Sounds (counted) | launch and impact sound counts on the client within 5 % of the host's for the time the camera watched; host radio lines for client units = 0 |

---

## 5. Prerequisites, risks, open questions, decisions

### 5.1 Prerequisites outside M2

| # | What | Why |
|---|---|---|
| P1 | Team weapon guns replicate by default (today only with `-RTSNetTeamWeaponGuns`, `RTSNetHostSquads.cpp:30-84`) | a gun needs a pawn address for aim, fire, state, death (D19 says they replicate) |
| P2 | Orders reach the host (command router RPCs) | without them a client cannot start a fight; the smoke drives order on the host, so M2 can be built and tested first |
| P3 | Editor bridge up for a Blueprint audit: soldier and weapon set-up, `BP_OnUnitDies` graphs of vehicles and props, `Bp_OnHealthChanged` graphs, turret pitch animation | every [BP] mark in this note |
| P4 | Slice 5 and 6 landed | the core edits their files |

### 5.2 Biggest risks

1. **Blueprint death and health graphs contain gameplay.** A `BP_OnUnitDies` that spawns or damages directly
   would run on the client. Mitigation: audit (P3); the gates of steps 5 and 6 already stop spawning and
   damage; anything else is fixed in the Blueprint.
2. **Dying pawns linger 0.7 s on the host** (hidden, no collision) in a networked match so the client's look
   can finish on the pawn. Anything on the host that finds actors without asking "is it dying" (overlap
   queries by class, the optimizer, selection boxes) could still see it; package C must check those. The
   client side depends on the two `GetIsTakenAwayOnHostsWord` sites being the only places a look ends its
   actor; a Blueprint that calls `DestroyActor` itself bypasses them.
3. **Map id table disagreement** (a seeded spawn that is not deterministic, a streaming level loaded late).
   Found at join by count and checksum, but then no destruction events work. Mitigation: the join log lists
   the first differing key; `ev_core` checks the table on every smoke map.
4. **Impact after the render delay on a bad line**: the shell overshoots and is pulled back. The second copy
   and the adaptive render delay reduce it; it cannot be removed without drawing further behind.
5. **Client weapons that fire by themselves today** (0.2): if a gate is missed, the client shows shots the
   host never fired. The `own_fire_calls` counter in every smoke run is the guard.
6. **Wreck dressing through slice 6's Extra** while slice 6 is new: the block is small and versioned, but the
   remnant's settle timing (8 s of reads) was sized without it.
7. **Client CPU in a big fight** equals single player's presentation cost plus the queue; a weaker client
   machine has no host-side relief except its own optimizer and VFX settings.
8. **Seeded dressing changes the single-player random sequence** (not the distribution). If the owner wants
   bit-identical single player, the seeded path must be networked-only (two code paths; Q4).

### 5.3 Open questions for the owner (recommended answer first)

| # | Question | Recommendation | Why |
|---|---|---|---|
| Q1 | Small arms: one event per trigger pull with client-rolled dispersion (this design, D15), or one event per ROUND with the host's exact end point and result (about +3 KB/s in the fight model, still far under the cap)? | Stay with per trigger pull for M2; revisit after the owner has watched a fight | The client then shows a tracer hitting plate where the host's missed, never the reverse of a kill. Per-round is more exact and affordable, but it makes every MG round an event the client must receive in time; D15 was the owner's choice |
| Q2 | May a death look be skipped when its event comes later than 400 ms after the removal (the soldier then vanishes as today)? | Yes | Only on a very bad line; playing a death half a second after the body should be gone looks worse |
| Q3 | Late joiner: no corpses, no burning-wreck fires, no craters from before the join? | Accept | They are short-lived looks; wrecks, holes, breaks, health and levels are all there |
| Q4 | Seeded death dressing in single player too (one code path, same distribution, another random sequence)? | Yes | One path is tested by every single-player session; two paths rot |
| Q5 | Fog of war. Decided already (HostModel section 7): in co-op both humans are one team and nothing is filtered; in 1v1 the client only receives enemies its team can see. Open for 1v1 only: a burst or shell of an enemy the client was never sent has no owner on the client. Play it without owner (a shell out of the fog with a neutral launch sound at its start point), or drop it until the owner is seen? | Co-op: send everything (as single player, which plays launch sounds of fogged units). 1v1: shells and their impacts always, with owner address 0 when unseen, launch look only for a seen owner; bursts of unseen owners are not sent | A shell that hits the client's tank must be seen coming; a tracer from an unseen rifleman would give his place away, which the 1v1 fog rule exists to prevent |
| Q6 | Audible radius per weapon class: generate from the attenuation assets (needs the editor) or start with one generous radius (300 m) for everything? | Generate; until then one radius | Accuracy: far layers of heavy guns carry further than small arms |
| Q7 | Fire-threshold bar and experience points on the client's UI in M2? | Not in M2 | Neither is seen in a fight; both fit the `Look` record later (1 and 2 bytes) |
| Q8 | Crops crushed locally (D11) also change the client's local nav area. Leave? | Leave | The client paths nothing that matters; noted so nobody is surprised |
| Q9 | The bell tower rings by a seeded schedule in a networked match (both hear it together) | Yes | D17 covers it; otherwise two players on voice chat hear different bells |
| Q10 | Copies of class A events: 2 by default? | 2, and measure 1 and 3 in `ev_fight` at 10 % loss | 0.7 KB/s buys on-time impacts at ordinary loss |
| Q11 | P1 (team weapon guns replicated by default) before M2 package A starts? | Yes | Otherwise team weapons stay silent and unanimated on the client |
| Q12 | Later: stamp every reliable roster and world message with host time and apply it on the render clock, instead of the per-record waiting rules of 3.3? | Not in M2; decide after `ev_fight` shows how often the waiting rules are hit | Cleaner (everything the client applies, it applies at host time), but it reopens the wire formats and hold rules of slices 3 and 6 |
| Q13 | The core is two stages and larger than "small" (4.1). Accept, or move map ids and object states into package D? | Accept the two stages | Map ids and object state are used by B (mines), C (expansions) and D; in one package they would block the others |

### 5.4 Decisions made in this design (decision / why / rejected)

| # | Decision | Why | Rejected |
|---|---|---|---|
| 1 | Events are new entry kinds on the existing unreliable batch, with their own must-arrive class on the existing ack | no head-of-line blocking, timely, budgeted, already numbered | reliable RPC per event (one loss delays everything behind it past the render delay; reliable buffer overflow closes the connection); a second channel actor (a second clock, ack and budget) |
| 2 | What persists is object STATE on the reliable world message; its event only adds the look; "event acked means state known" | late join and loss end right without sending anything twice in the normal case | events only (late join wrong); state only (no look at the right time, or a look for things that happened long ago) |
| 3 | Events play at their host time from one queue, after the units were drawn for that same render time | a shell leaves the barrel where the tank is drawn; one clock for everything | play on arrival (100 ms early against the units, jitter visible) |
| 4 | Small arms: the client's own weapon state runs the game's real fire code per host trigger pull | same looks and sounds as single player by construction; D15 | synthesising shots from a "firing" bit (shot timing is a host roll: the client would fire when the host does not); a separate lightweight client effect path (a second implementation of every weapon look) |
| 5 | Soldier stance, aim, cover pose, reload are host state bits in an own entry kind | they are host choices that pick the fire and death montage; the move entry has no spare bit and belongs to slice 5 | deriving them on the client (local `RandBool`, no cover finder); widening the move entry |
| 6 | State is polled in the passes that already visit every unit; only events are hooks | no site can be forgotten, zero single-player cost, about one compare per unit per frame | a hook at every place a state changes (dozens of sites, easy to miss one) |
| 7 | Shells: launch with the host's final position and velocity, impact with result and new course; the copy flies without traces | D14; exact, and cheaper on the client than on the host | client-side hit detection (decides gameplay looks: bounce versus penetration); sending shell positions as a stream |
| 8 | Every class A event is sent in two successive frames | an impact must arrive inside the render delay; a resend after loss cannot | resend only (late by a round trip); forward error correction (complexity for 0.7 KB/s) |
| 9 | A dying replicated pawn lingers hidden for 0.7 s on the host (networked match only); puppets and copies outlive their removal until the death look played or timed out; one function (`EndActor`) ends an actor on the client | the removal and the look travel by different paths and times | `TearOff()` (the engine's destroy overtakes a tear-off that was not replicated yet); holding back the roster (changes slice 3); a death look that needs no actor (loses pose, decals, attachments) |
| 10 | Wreck dressing rides the wreck's own slice 6 record as variant + rolled seed; settled parts as transforms | the wreck's id does not exist at death time; a tossed turret blocks and gives cover | putting it in the death event (cannot address the wreck); sending every roll (dozens of floats) |
| 11 | Rolled seeds for multi-roll cosmetics; outcomes for gameplay rolls | matching looks for 2 bytes; never a shared random stream (D17) | shared stream (order of asking differs); all cosmetics local (wreck pose and tossed turret would differ in place) |
| 12 | Turrets: the host sends the aim goal, the client turns the turret itself toward the drawn target | no stream while the goal stands; smooth against the client's own picture | a yaw/pitch stream per turret (10 Hz x 90 mounts x 5 B = 4.5 KB/s and still steppy) |
| 13 | Map actors get compact ids from a sorted table with a checksum | 2 bytes instead of a path per break | names on the wire (60+ bytes per hole); engine net ids for map actors (needs them replicated) |
| 14 | No sound on the wire; per-player lines without a visible cause as notices to the owner only | the client's camera and mix decide what is heard; D-rule "client's own audio system" | sound events (double play, wrong attenuation, more bytes) |
| 15 | Relevancy only for class U, by audible radius; fog filtering only where HostModel section 7 already withholds the unit itself (1v1, Q5) | everything that persists must always arrive; sound carries past the view | view-frustum filter (silences a fight just off screen); fog filter (differs from single player) |
| 16 | Shedding order: cosmetics, then bursts, then state gets slower; deaths, breaks, shells never | a missing flash is not noticed, a missing death is | proportional shedding |
| 17 | Timers (capture, flag, repair, scavenge) as value + rate, extrapolated on the client | D8; smooth and nearly free | progress samples at 10 Hz |
| 18 | No length byte per event; unknown type refuses the batch | one build on both sides is already enforced; 1 byte per event saved (about 10 %) | self-describing events |
| 19 | Health through the game's own `SetCurrentHealth` at up to 10 Hz per unit | every bar, threshold effect and icon behaves as in single player | a separate client health-bar path; damage events (the client would sum them and drift) |
| 20 | One owner per file, function tables instead of a dispatcher, empty-bodied interface commits first | four implementers cannot collide and can compile from day one | splitting by feature across shared files |


## Owner rulings after the design (binding for implementers)

- **Q2 (owner, 2026-12-18): a late death look is NOT skipped.** Wherever this document says a death look arriving more than 400 ms late is dropped and the unit simply removed, do the opposite: the client plays the full death look late ("late death"), then the corpse/wreck state follows. Deaths are mostly cosmetic, so a late one is better than a unit that vanishes. Consequences for the design: the removal of a unit never overtakes its death look - the removal waits for the death event (it is class A, must arrive) and the look plays from the moment it arrives; only if the death event can never arrive (unit unknown on the client, e.g. never spawned there) is the unit removed without a look. The 400 ms figure no longer acts as a cut-off anywhere.
