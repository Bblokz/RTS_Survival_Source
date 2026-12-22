# M2 package B hand-back

Paths are relative to RTS_Survival. Work is in the shared tree, uncommitted.

## Built

- Weapons/Net/RTSNetWeaponPlayers.cpp RegisterWeapons binds the weapon reader, burst, volley, shell, impact, ability, runtime OneShot, silo Mode and mount players.
- W0 in Weapons/WeaponData/WeaponData.cpp gates UWeaponState::Fire before fire-mode selection and counts blocked calls with NoteOwnFire. Replay bypasses Fire.
- CPPTurretsMaster, StandaloneTurret, HullWeaponComponent, AircraftWeapon, BombComponent and ICBMLaunchComponent gate engagement, acquisition callbacks, firing and launch timers. AttachedRockets, EnemyAirDrop and ability execution also gate decisions. EnemyArtilleryBattery already gated its orders.
- W1 in WeaponData.cpp FireSingleShot, InitSingleBurstMode and InitRandomBurst records the chosen cadence. Weapons/Net/WeaponBurst.cpp NetCopy_PlayBurst skips elapsed rounds and plays muzzle, case, animation, audio and tracer effects.
- UWeaponStateTrace::OnAsyncTraceComplete bypasses shields, penetration and damage on copies. Cosmetic small-arms traces still find surfaces. The existing manager draws tracers and plays flybys.
- W2 in WeaponData.cpp FireProjectileWithShellAdjustedStats and the specialized launch functions calls AProjectile::NetNoteLaunch after setup. GA_Barrage::LaunchSingleShell and AttachedRockets::FireRocket capture their final launch too.
- Weapons/Net/ProjectileEvents.cpp SetFlight records host position, velocity direction, speed, gravity and remaining fuse. Projectile.cpp NetNoteCourse records stage changes under the original ID. Homing uses the host motion type and follows the drawn target.
- W3 in Projectile.cpp records bounce, penetration, overpenetration, wall, shield, HE chip/shatter, timed explosion, actor/ground and dormant results. The flags preserve plate, ammunition detonation and overmatch outcomes.
- Weapons/Net/ProjectileReplay.cpp NetCopy_Launch, NetCopy_Advance and NetCopy_Impact drive the pooled shell without movement sweeps, hit timers or armour rolls. Impact snaps to the host point, plays effects, shake and local feedback, then recycles or redirects the shot.
- Weapons/Net/WeaponFlights.cpp Launch, Impact, Flush and ASmallArmsProjectileManager::NetCopy_AdvanceFlights use render host time, hold unknown impacts for 300 ms, clamp at the fuse, and retire lost shots after one more second. Zero-duration launches have a 60 s safety limit.
- W4 and ?3.5 in Weapons/Net/WeaponMounts.cpp ReadMount and ApplyMount carry actor/point/idle, alignment, loop and relative yaw. Tank, expansion, team gun, embedded, standalone and hull mounts reuse local steering. NetCopy_Snap aligns turret shots. NetCopy_PlayLaunch calls PlayWeaponAnimation for recoil, vehicle feedback and fire audio.
- NetCopy_SetLoopFiring drives flame, laser and bullet stream presentation. WeaponBurst.cpp exposes reload time to A. WeaponModules.cpp exposes module revisions and packed state/health to C.
- A2 in WeaponStateAircraftStrafeGun.cpp PlanVolley and ResolveVolley shares a seed with Weapons/Net/StrafeReplay.cpp NetCopy_Volley. Copy arrivals play tracers, dirt effects and audio without unit search, suppression or splash.
- BombActor and ICBMActor have separate NetCopy_Launch and NetCopy_Impact paths. BombComponent::NetCopy_Release empties the rack. ICBMLaunchComponent::NetCopy_ApplySockets and NetCopy_Fire display up to 15 standing missiles and run prep through terminal without terminal traces.
- G1?G5 in GlobalAbility.cpp NetNoteCast and Weapons/Net/WeaponAbilities.cpp PlayAbility cover markers, local execution audio, warnings, barrage sound, canisters, flares, nuke, Sonnengewehr and freeze visuals. OneShot handles air mine and payload landings. GroundFire uses the cosmetic flame pool without registering damage areas.
- G6 in FieldMine.cpp TriggerMineForActor and HandleMineDetonation sends click and death. FieldMine and StandaloneTurret implement NetCopy_PlayDeath with no late cutoff.

## Decisions and interface differences

- Used the built protocol 8 layout including flightMs, the explicit impact flags and six weapon bits. Rejected changing core wire widths during parallel work.
- Used spare weapon bits for course updates (64), attached rockets (128) and additional muzzle sockets (192). Stage boundaries carry real host solutions instead of replaying random transitions. This costs an additional launch record per transition.
- Used kind extras for half-float gravity, homing motion, rack or barrage settings as applicable. Split children have independent IDs. No parent ID is needed to play them.
- Used EGlobalAbility values and live world settings because copies can use a different manager. CastId distinguishes normal casts, two-point drops and off-map audio. OneShot lacks a second point. Freeze uses ability 255. Nuke direction follows in an assured cast when the host actually chooses it.
- Reused the visual tracer manager and gated damage at the trace decision. Rejected a second local firing simulation. Only blocked UWeaponState::Fire attempts increment own_fire_calls.

## Not built or unverified

- No Unreal invocation, build, automation execution or live smoke drive. No new ev_shells or ev_turrets scenario driver or runtime measurement instrumentation. The Python checks do not establish C++ compilation, timing or visual parity.
- Orphans get a generic surface effect without the lost gun?s audio. A missing manager, launcher or loaded ability can suppress presentation. A missing aim actor can leave a mount idle until the next goal update.
- Strafe ground uses the transmitted height and a flat dirt plane. Continuous fire cadence uses local weapon settings. Cosmetic ground flames do not reproduce the host fire manager?s area merging. Timed airburst terrain probing stays host-only.
- No separate charge-up cue for railguns, custom shrapnel fan replay, individual rocket reload state, or extra ability announcer event. Homing paths depend on drawn target motion. Late bombs and ICBMs use their own movement timelines.
- [BP] Weapon/socket and pool setup, recoil graphs, embedded pitch/pose, standalone turret death cleanup and ability assets were not inspected. Native Soviet turret variants explicitly end their copies.

## REQUESTS TO OTHER OWNERS

- A, Weapons/InfantryWeapon/InfantryWeaponMaster.cpp, AInfantryWeaponMaster::SetOwningPlayer. Replace `M_TargetingData.InitTargetStruct(M_OwningPlayer);` with `M_TargetingData.InitTargetStruct(M_OwningPlayer, GetWorld());` so joined infantry skip the aim-switch roll. Keep infantry engagement gates in A.

## Checks and smoke expectations

- Python events_model.py --check and compare_net_smoke_events.py --self-test passed. Read-only diff checks, file limits, include paths, reflected function and export checks passed. An independent numerical sample gave 2.04 cm endpoint error at 0, 30 and 120 ms late.
- Weapons/Net/Tests/WeaponReplayTests.cpp adds RTS.Net.Weapons.Flight, Course, BurstAndAim, LateLaunch and Mount. Compile risks include UE header processing, new cross-file member definitions, and concurrent death and state interfaces.
- ev_shells should show one muzzle sequence per volley, matching shot IDs and results, three successive redirects when forced, no client projectile traces, no orphaned copies at rest and own_fire_calls=0. Check impact error p99 ?15 cm, lateness p95 ?20 ms and muzzle gap p95 ?30 cm.
- ev_turrets should show four tanks tracking a circling vehicle, yaw error p95 ?3?, maximum ?8?, launch error ?2? and equal loop transitions. Repeat under packet loss. Late mine and turret deaths must still play.

## Ability looks when the players have different commanders (2026-12-22)

A guest loads only the abilities of its own commander, so `RTSWeaponReplay::Ability` found no settings for most casts of
the other player and showed nothing: no marker smoke, flares, canisters, nuke, Sonnengewehr or barrage sound.
`UNetAbilityLooks` (Weapons/Net/NetAbilityLooks) now supplies a copy of the template and keeps it until the world ends.
A destroyed ability removes its markers, so do not replace that by a temporary copy.

Check: play_coop_berlin.ps1 with `-GameArguments "-NetSmokeFlareCheck -BerlinHostCommander=RadixiteHerald
-BerlinGuestCommander=LightBringer"`, then `compare_flares.py host.log guest.log`. Use different commanders; with equal
ones the old fault does not show. The check covers the marker smoke only, not the other looks.
