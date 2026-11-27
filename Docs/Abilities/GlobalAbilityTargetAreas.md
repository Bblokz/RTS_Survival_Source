# Global ability target areas

Recon flight, flare curtain, air-dropped minefield and radixite nuke. They differ from the older global abilities in
two ways: a strip is aimed with two clicks, and the target area is a procedural shader that shows what will really
happen rather than a crosshair texture.

## Abilities

| Enum | Class | Aircraft / delivery |
| --- | --- | --- |
| `GA_GerReconFlight`, `GA_SovietReconFlight` | `UGA_ReconFlight` | `Ger_Aircraft_FW189_Recon`, `Rus_PE2_Aircraft_Recon` (no Po-2 exists in Content) |
| `GA_GerFlareCurtain` | `UGA_FlareCurtain` | `Ger_Aircraft_JU390B_AirborneUnarmed` |
| `GA_GerAirMinefield`, `GA_SovietAirMinefield` | `UGA_AirMinefield` | `Ger_Aircraft_ME5_Airbrone_Transport`, `Rus_PE8_Aircraft_Transport` |
| `GA_GerRadixiteNuke`, `GA_SovietRadixiteNuke` | `UGA_RadixiteNuke` | V2 mesh falling on the target (`ARadixiteNuke`) |
| `GA_GerV2Rocket` | `UGA_RadixiteNuke` | V2 rocket on a low arc (`ARadixiteNuke` with `ArcApproachDistance`), no radiation |

The first three derive from `UGA_StripFlight`: it spawns the aircraft on the line of the strip at the map edge, orders
`OrderStraightFlightRun` and reports progress along the strip. A shot-down aircraft ends the run, so what it had not
reached does not happen. Enemy AI and missions only give a point; the strip is then centred on it at its longest length.

The aim settings are the single source of the sizes: `AreaRadius` is the reveal radius, the flare vision radius, the
half width of the minefield or the blast radius, and `ShaderMarkerCount` is the number of flares.

## V2 rocket

`GA_GerV2Rocket` is a template of the nuke class, written by `Source/Tools/GlobalAbilityTargetAreas/setup_v2_rocket.py`
(only its own template; it also builds the fire-coloured `M_TargetArea_V2Rocket` with an impact cross instead of the
radiation sign, and `M_V2RocketShockwave`). With `ArcApproachDistance` above 0, `ARadixiteNuke` flies the warhead on a
quadratic Bezier from 300 m out and 15 m up, peaking at `ArcApexHeight` (40 m) and diving in at about 35 degrees. It
comes across the screen from a random side of the player's camera, a little from its far side. `FallSeconds` equals
`WarningSeconds` (7 s), so the rocket launches on the order and is in the air the whole time. Its exhaust is
`NS_RocketExhaust_Realistic` with smoke from `NS_Rocket_Smoke_1`, both at `WarheadTrailScale` 6 (the pack scales with
its component) and turned by `WarheadTrailRotation` pitch -90 so they leave the tail of the nose-up V2 mesh. The siren
(`S_SirenStart`) plays 2D at launch (`bWarningSound2D`) so the player always hears it. Blast: `NS_Nuke_3` untinted,
core 6000 and blast 2100 (nuke: 4000 and 1400) over the same 45 m / 18 m radii, both sides. `RadiationSeconds` 0
leaves no radiation: the scar is plain burnt ground (`Glow` 0) and the actor stops once the flash has faded. The owner
keeps vision of the blast for at least 8 s after it. Tier IV, 1800 radixite + 450 vehicle parts, 360 s cooldown. It is
in no commander kit yet.

### V2 impact (2026-11-25/26)

Written by `Source/Tools/GlobalAbilityTargetAreas/setup_v2_crater.py` (only the impact fields of the V2's
`m_nuke_visuals`; needs a DLL with `BlastThrow`). Every block is opt-in and empty by default, so the radixite nuke is
unchanged.

| Block | What it does |
|---|---|
| `Crater` | 60 m parallax pit decal (`MI_V2RocketCraterPit`, a child of the pack's `MI_Decal_Crater_Scorched_Dirt_04` with deeper parallax and `BaseColour_Brightness` 6 plus a brown tint, because the pack texture is scorched almost black (about 0.015 albedo) and the bowl read as a black hole; rim crest at 0.6 of its half size) and a 36 m earth rim (`RadixiteNukeCraterRim`, procedural mesh, `MI_V2RocketCraterRim` on the trench-bank material) built at the blast on the landscape heights under every vertex. The landscape cannot be cut, so the pit is painted; nav never sees it. The rim is a physics-only vehicle ramp like the trench banks; infantry walk through it. A crater replaces the burnt `ScarMaterial` disc, which is twice its size and near black and painted over the pit and the rim. |
| `DetonationLayers` | Extra Niagara at the blast: debris ring (x3.5; at x6 its sprites cut flat into the ground), fiery ground burst, 10 earth bursts along the rim (x1.6; at x2.5 their sprites showed cut off by the ground), 6 later explosions. Each copy picks a delay and distance. `NS_DestructionSmoke_Large` was tried and dropped: its dithered smoke went black and hid the crater for over 10 s. |
| `FlashFadeSeconds`, `BlastShakePulses` | Brighter, longer flash; 4 shake pulses (one shake is capped by the shake system at 60 mm calibre). |
| `AfterBlastSounds` | A V2 outran its sound: siren at launch, silence, the boom (plus a deep rumble), then 1.1 s later the roar of the incoming rocket (`Sus4_F18Fly_By_Fast_1_Cue`, pitch 0.6). |
| `ImpactFeel` | Only for a blast on screen within 300 m of the camera: hit-stop (game speed x0.08 for 0.13 real s, the previous speed restored unless something else changed it), white flash (+3.5 exposure, bloom) and colour fringing fading over 0.7 s (unbound post process on the actor). |
| `DebrisRain` | `ARadixiteNukeDebrisRain`: 40 ground stones on solved ballistic arcs out of the crater (1.8-4.8 s flights, up to ~25 m high) landing 29-56 m out with a dust puff, 14 with a clatter; they stay. |
| `BlastThrow` | Registered in `URTSBlastThrowSubsystem` for 3 s by epicentre: blast-killed soldiers fly 1.8x as fast (`FSquadUnitDeathHit::ThrowSpeedScale`), killed tanks toss their turret away from the blast at 1.4x speed (`FTankBlastTurretToss` -> `FWreckTurretTossSettings::ForcedSideDirection`), surviving simulating vehicles get up to 15 m/s out, 4.5 m/s up at ground zero (tanks only survive the outer part: about 4.8 m/s out at 0.8 of the radius) and a slew 0.2 s after the blast, with their tracks let go for 1.3 s (`UTrackPhysicsMovement::StartKnockback`). |

Test: `-GlobalAbilityAreaValidate -GlobalAbilityV2Only` goes straight to the V2, checks `v2_leaves_a_crater` and
`v2_hit_stop_slows_time`, `v2_hit_stop_gives_speed_back`, `v2_pushes_surviving_vehicles` (a T-34 at 0.8 of the blast
radius has to live and move at least 1 m outward), keeps taking pictures every 2 s for 16 s after the blast is spent (the smoke has thinned
by then), and ends with `V2Crater_PitOnly` and `V2Crater_RimOnly`, each crater part on its own.

Material instance gotcha: after `set_material_instance_parent`, call `update_material_instance` before setting
parameters, and read values back; the setters' return values are not reliable and the pit's textures once silently
stayed at the parent's defaults.

## Aiming

- `FGlobalAbilityAimSettings::AreaAim.Shape`: `Reticle` is the old crosshair path, `Circle` one click, `Strip` two clicks.
- `ACPPController::TryHandleActiveGlobalAbilityPrimaryClick`: the first click anchors the strip in `APlayerAimAbility`,
  the second calls `UGlobalAbility::OnClickedAbilityLine`. Right click cancels at any time.
- `APlayerAimAbility` shows areas on its own plane (`M_AreaMeshComponent`), with the actor at scale 1. Drop points come
  from `UGlobalAbility::GetStripDropPoints` and are drawn as instanced ghosts, so the preview cannot disagree with the
  drop: the mine scatter is seeded, and spots off the navmesh are skipped in both.

## Shaders

`Source/Tools/GlobalAbilityTargetAreas/build_target_area_materials.py` rebuilds every material in
`/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/`; the HLSL lives in that script. Parameters are in cm:
`PlaneLength`, `PlaneWidth`, `StripLength`, `AreaRadius`, `InnerRadius`, `MarkerCount`, `IsDrawing`. They are unlit,
alpha composite and depth test off like `M_AimCrosshair`. `M_RadixiteNukeShockwave` reads `Progress`; the
`M_RadixiteNukeScar` decal reads `Glow`. `M_DropPointGhost` needs Used With Instanced Static Meshes.

`NS_RadixiteNuke` is a copy of `/Game/BigExplosions/Niagara/NS_Nuke_3`, turned green with Scale Color on each emitter.

## Data

`Source/Tools/GlobalAbilityTargetAreas/setup_target_area_abilities.py` writes the templates in
`DA_GlobalAbilitySystem`. Run it on a build that has these classes; `Source/Tools/GlobalAbilityIcons` has their icons.
Costs are empty like every other template. The first balance is: nuke core 4000, blast 1400 out to 45 m, radiation 60
per 2 s for 30 s, hitting both sides (`AffectedUnits`), after an 8 s warning.

The player gets the German four through `CommanderSettingsByType` in `DefaultGame.ini`; the panel has 8 slots. The enemy
loadout is per placed `AEnemyController` (`M_EnemyGlobalAbilityLoadout`). `UEnemyStrategicAIComponent` already picks the
Soviet versions when they are in it: the minefield with the reinforcement abilities, recon with the light air strikes,
the nuke with heavy carpet bombing.

## Testing

```bash
UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -GlobalAbilityAreaValidate -GlobalAbilityAreaCapture=<folder> -CaptureExposureBias=1.5
```

`UGlobalAbilityAreaTestSubsystem` logs `RTS_ABILITY_TEST`. It clicks through the controller, kills a recon aircraft
halfway, compares mines with the preview, checks enemy mines are hidden and that the nuke kills its core and spares
what is outside. After the nuke's radiation ends it fires the V2 on the same spot and checks that it comes from far
away on a low arc, kills its core, spares what is outside and leaves no radiation; its pictures follow the rocket in
flight. It holds each aim stage two seconds and finishes shader compilation first: a picture in the frame the
area appears shows nothing. Flares and mines of earlier steps stay in later pictures.

`cmd.exe /c Build.bat` can report exit 0 after compile errors. Check the log and the DLL time.
