# Horten Ho 229

German flying-wing jet, trained at the German airbase (`EAircraftSubtype::Aircraft_Horten229`; cost, health and the
training slot already existed in C++). It is the first jet in the game: the two jets are its "engines", and it takes off
vertically on four lift fans in the wings like the other aircraft do on their wing rotors.

## Weapons

Two wing-root **MK 108 30 mm** cannons, one weapon state that fires both at once (`UWeaponStateMultiProjectile`, the
Blueprint variable `HortenGunSockets` = `B_Gun_L`, `B_Gun_R`). Weapon entry `EWeaponName::MK108_30MM_Horten` (228),
data next to the MG 151 in `ACPPGameState::InitAllGameLightWeapons`:

| | MK 108 (per gun) | MG 151 for comparison |
|---|---|---|
| Calibre | 30 mm, 25 g TNT | 20 mm, 10 g |
| Damage (stored) | 81 | 42 |
| Rate of fire | 600 rounds a minute, without a pause for the whole dive | 0.2 s cooldown |
| Magazine / reload | 90 / 6 s | 600 / 6 s |
| Pen (close / max range) | 150 / 140 | 24 / 14 |
| Accuracy | 85 | 60 |
| Shell speed | 0.75 x base | 1.0 x base |

AP is loaded by default, HE can be loaded. The burst settings in the Blueprint (3-6 rounds) are replaced in C++
(`UWeaponStateAircraftStrafeGun::ApplyTankKillerFireMode`).

### One run kills a T-34

The cannon is the "tank killer" of the strafe guns (`FindTankKillerCannon`; the Il-2's VYa-23 is a weaker one, see `AircraftStrafeGun.md`; the Yak-3 and MiG-21 share the
strafe gun code and are not affected). What the flag changes:

- `AAircraftMaster_CannonRun.cpp`: the dive starts about 57 m out instead of 25-36 m, so the guns fire for about a
  second. The nearest enemy vehicle within 15 m of the marked point becomes the target: the run-in and the dive follow
  it while it drives, and the guns are held on it. When the other aircraft of the pair has that vehicle, the second one
  takes another within 25 m of the point, on any side, or one further along the strafe.
- Every round is aimed 1.3 m past the middle of the vehicle, into a zone about as wide as a tank.
- A round that goes through a vehicle's armour does 3.1 times its damage (`FTankKillerCannon::VehicleDamageMlt`): 4 rounds
  through the armour kill any T-34, and even a poor run puts that many through. Infantry, aircraft, buildings (also
  nomadic ones such as the HQ, which are `ATankMaster` in the class tree) and the
  splash take the plain 81. Heavier tanks also take more, from the rounds that get through their armour.
- A round whose flight line passes through a vehicle hits it, also when it would come down behind it. The line is the
  gun's own, not one drawn to the ground found under the aim point (which can be the top of a wreck, rock or tree). A
  wreck, wall or hill in front of the tank still stops the round. A round expected
  on the turret that strikes the hull (or the reverse) counts: the turret is an actor of its own, and the other strafe
  guns lose that round.

### Round visual

`UBulletStreamComponent` with the style `AircraftCannon30` (`BulletStreamAircraftCannon.cpp`): see `HQBulletStream.md`.

## Jet exhaust

`UAircraftJetExhaustComponent` plays `HO229/JetExhaust/NS_Ho229_JetExhaust` at both nozzles while the engines run (off
when landed and when shot down). Rebuild: `Source/Tools/Horten229Jet/exhaust_recipe.py`, then
`Source/Tools/ImpactVfx/build_systems.sh` with the json it writes, then `ue_add_exhaust.py` for the two Blueprints.

## Sounds

`/Game/RTS_Survival/Sounds/Aircraft/GerHo229`: flight loop, take-off preparation, take-off, landing, shut-down and six
fly-bys, all mono, set on `AnimBp_Ho229`. Made from jet recordings of `/Game/Aircraft_Sound_Vol1` (not in git) by
`Source/Tools/Horten229Jet/` (`ue_export_sources.py`, `build_sounds.py`, `ue_import_sounds.py`), each at the loudness of
the propeller sound it replaced (the take-off 3 dB below). `FAircraftSoundController` starts a clip so that it ends with
its flight phase, so a clip must be at least as long as its phase. It reads the start of the landing clip off the length
of the *landed* sound: keep those two equally long (26 s).

## Assets

`/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/HO229/`

- `Ger_Aircraft_Horten229` (parked, trained, the spawner row) and `Ger_Aircraft_Horten229_Airborne` (starts in the
  air), copies of the Me 410 Blueprints without bombs. Max speed 4750, acceleration 650 (Me 410: 4250 / 550); VTO
  settings as the Me 410.
- `AnimBp_Ho229`: `AnimBp_Bf109` retargeted; every animation is set in its class defaults. Sounds: see below.
- `Mesh/SK_Ho229` (+ skeleton, physics asset), `Mesh/Anims/` (sequences, `AO_Ho229_Jet`, four montages; the hover
  montage loops), `Materials/` (own copies of the Fab textures: `/Game/Fab` is not in git). The `Anim_Ho229_Jet_*`
  aim-offset samples use the skeleton reference pose as additive base: with the one-frame T-pose as base
  (`ABPT_AnimFrame`, as the Bf 109 does) every bone came out applied twice at runtime and the jets sat metres off.
- `CrashCollections/GC_Crash_SK_Ho229` (built with `RTS.Aircraft.BuildCrashCollections Horten Overwrite`).
- Training: `DT_TrainingOptions` row `Train_Aircraft_Horten229`, icon `T_Ger_Aircraft_Horten229(_Brush)` (a Blender
  render, source `D:/UE_Assets/Icons/TrainingUI/Aircraft/T_Ger_Aircraft_Horten229.png`), spawner row in
  `RTS_BP_RTSAsyncSpawner` `SetupGerAircraft`, airbase slot 4 in `DA_TrainingLayout` (both German factions) and in
  `UTrainingLayoutDataAsset::MakeDefaultAirbaseLayout`.

## Rig

Built from the Fab static mesh by `D:/Blender/BlenderProjects/BlenderTanks/AA_LaptopWork/GerAircraft/HO229/build_ho229.py`
(see the README there). Nose on +X, left wing on UE -Y.

- `B_RMaster` > `B_Rotor1/2`: the intake compressor faces, spun by the prop aim offset. Two `B_Rotor` bones make the
  death component burn a wing engine.
- `B_WRMaster` > `B_WingRotor_L1/L2/R1/R2` (lift fans) and `B_WheelsMaster` > `B_NoseWheel`, `B_LeftWheel`,
  `B_RightWheel`. The gear sits under the wing-rotor branch, so the idle/flying sequences and the VTO montages (which
  only drive that branch in the AnimBP) also fold it: gear down on the ground, up in flight. Retracting gear swings in
  and then shrinks to 1 % inside the wing.
- `B_HorizontalStabilizer_L1/L2/R1/R2`: the four elevons, driven by the stabilizer sequences.
- `B_Gun_L/R`: muzzles (bones double as sockets).

Take-off and landing animations are 20 s: take-off plays at its own speed until the aircraft is airborne (about 16 s
for 18.5 m), landing is rescaled by `UAircraftAnimInstance::OnStartLanding` using the take-off montage's length.

## Strafing global ability

`EGlobalAbility::GA_2xHortentrafing` (the enum's spelling): template `GA_AircraftStrafing_Horten229` in
`DA_GlobalAbilitySystem`, two `Ger_Aircraft_Horten229_Airborne`, icon `T_Ger_Aircraft_Horten229`. In the
`BalancedCommander` loadout (`Config/DefaultGame.ini`, `[/Script/RTS_Survival.CommanderSettings]`) after the Ju 87
strafe. Costs, cooldown (5 s), requirement (`Tech_HarvesterSpeed`), aim (3000) and the strafe pattern are copied from
`GA_3xJu87Strafing`, so both are balanced alike; tune both together. The Bf 109 and Pe-2 strafing enums still have no
template.

## Tests

- `RTS.Weapons.Aircraft.HortenMk108WeaponData`, `RTS.Units.Aircraft.HortenAircraftData` (`HortenWeaponTests.cpp`).
- `-HortenTankKillValidate` (`HortenTankKillTest.cpp`): one Ho 229 makes one run at one T-34, which must be dead after
  that first run: 3 gun versions x 4 facings x strafe / strafe at a driving tank / attack order.
  `-HortenTankKillRepeats=N`, `-HortenTankKillOnly=N`, `-HortenTankKillCapture=<folder>` (rendered pictures). The
  wrecks of earlier trials are removed: they stop the rounds meant for the next tank. The log has one
  `RTS_STRAFE_UNIT_HIT` line per hit (plate, armour) and one `RTS_STRAFE_TANK_KILLER_MISS` line per lost round, with
  what stopped it. 2026-12-23: 108 of 108 killed (`-HortenTankKillRepeats=3`), with 3 to 7 rounds through the armour.
  With the final code (damage times 3.1, choice of a second vehicle): 36 of 36.
- The ability itself, two aircraft against two T-34/85s: `-AircraftStrafeValidate -AircraftStrafeTargetsFirstYaw=<deg>
  -AircraftStrafeTargetClass=TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3485`. The option puts the tanks down before
  the ability is used, in a row 6 and 17 m from the mark in that direction; without it they come after both aircraft
  planned their run, and the second one then often misses on its first dive. 2026-12-23, eight directions: 16 of 16
  killed on the first dives (before the upgrade the pair did no damage to them). `strafe_gun_every_impact_emitter_spawned` always fails without graphics.
- Side effect: two IS-2s each fell to 6 rounds through the armour. An undeployed Soviet HQ truck (1,280 health) takes the
  plain 80 per round and can fall to one use of the ability.
- `-JetExhaustLog` logs the state of the flames. `-AircraftDeathValidate -AircraftDeathOnly=Ho229 (or Ho229Parked)
  -AircraftDeathCapture=<dir>`: picture `-1` is taken before the kill. The very first picture of a program shows no flames
  although the effect runs with all its particles (2026-12-23, uncooked; not checked in a package).
- Infantry (`-AircraftStrafeValidate -AircraftStrafeTargets=Infantry`, two Ho 229s, 12 soldiers), 2026-12-23: 1,014
  and 1,068 damage, 5 and 4 killed (1,582 and 8 on 2026-12-03): the tank killer fire is no stronger against infantry.
- `-AircraftVtoValidate` (new, `AircraftVtoTest.cpp`): parks the Ho 229 on `UT_Nomadics`, checks the anim instance,
  gear down, the MK 108 weapon with two muzzles, orders an attack on the ground (it takes off by itself), checks the
  take-off state and montage, the climb, that it fires, and that the gear is folded in flight.
  `-AircraftVtoClass=<path under Blueprints/Aircraft/>` and `-AircraftVtoGearBone=<bone|none>` test another aircraft.
- `-AircraftDeathValidate -AircraftDeathOnly=Ho229` / `Ho229Parked`: the crash in flight and on the ground.
- `-AircraftStrafeValidate` (`AircraftStrafeTest.cpp`): the `BalancedCommander` loadout lists the strafe; it is built
  from its template (a map started directly has no commander, so the player's manager loads nothing), runs on the
  anchor (bypassing requirement and cooldown), and two Ho 229s arrive and fire.

```
UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -AircraftVtoValidate -log
```

## Not done

- Landing and return to base are not driven by any test.
- The training icon is a Blender render, not an in-game screenshot like the other aircraft icons.
