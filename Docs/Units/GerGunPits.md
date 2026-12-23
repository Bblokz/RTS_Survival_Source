# German gun pits (Pak 40, leFH 18, sFH 18, Flak 37)

Four player-built defences of the German faction. Each is a sandbagged pit holding a team-weapon gun on a plank deck, with four crew. The gun and its crew turn together to face any direction. A shell handler passes every round to the loader, then fetches the next one from the ready crate.

They are built from the Field Defenses tab of the German HQ's training menu: the player places a pit and the HQ's training queue builds it there (see [FieldDefenses.md](../UI/FieldDefenses.md)). The leFH 18 and sFH 18 pits need the Communication Center. The B-4 pit was the model; its story is in [B4Howitzer/B4Pit_LessonsLearned.md](B4Howitzer/B4Pit_LessonsLearned.md) (section 8 covers what these pits added).

| Pit | Expansion type | Gun / weapon | Pit | Cost (radixite / metal) | Footprint |
|---|---|---|---|---|---|
| Pak 40 Pit | `BTX_GerPak40Pit` | `Pak40_3_L46_75MM_TW`, direct fire | the low ring (3 courses, inner radius 400) on a raised concrete drum, deck 2.8 m up; fires over trenches and foxholes | 380 / 200 | 1800 |
| leFH 18 Pit | `BTX_GerLeFH18Pit` | `LeFH_18_105MM_TW`, artillery | high ring (5 courses), inner radius 520, posts and camo canvas | 620 / 320 | 1400 |
| sFH 18 Pit | `BTX_GerSFH18Pit` | `sFH18_150MM_TW`, artillery | as the leFH pit | 950 / 520 | 1400 |
| Flak 37 Pit | `BTX_GerFlak37Pit` | `Flak36_37MM_Pit`: anti-aircraft and ground, 6-round clips, 4.5 s clip change | ring like the Pak's (4 courses), inner radius 430, camo drapes | 420 / 220 | 1400 (on a 1 m concrete plinth since 2026-12-15, see "Raised Flak 37 pit") |

Game data (build time, vision, health ×0.9 / 1.1 / 1.25 / 0.9 of the heavy bunker, resistances, abilities) lives in `BxpHelpers::GerBxpData::InitGerGunPitBxpData` ([BxpDataHelpers.h](../../RTS_Survival/Game/GameState/BxpDataHelpers/BxpDataHelpers.h)). Costs are in `DeveloperSettings::GameBalance::UnitCosts::Bxps`.

## Assets

All under `/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/`:

| Folder | Content |
|---|---|
| (root) | `Ger_BXP_GerPit_{Pak40,LeFH18,SFH18,Flak37}`: copies of the German leFH expansion (`Childs/LeFH105/RTS_BP_BXP_LeFH105mm`) |
| `Turrets` | `RTS_BP_EmbTurret_GerPit_*`: the child turret with gun, crew, crate and rounds |
| `Anims` | `AnimBp_GerPit_*` (parent `UGunPitAnimInstance`) and the guns' fire montages |
| `Crew` | handler drill and idle animations, crew montages |
| `Meshes` | `SM_GerPit_Pak`, `SM_GerPit_Howitzer`, `SM_GerPit_Flak`, rounds `SM_GerPit_Shell_75/105/150` and the clip `SM_GerPit_Clip_37` |
| `UI` | option pictures and slate brushes (`DT_Items` rows of the same names as the types) |

The pits use three materials:
- `M_GerCamoConcretePalet_Atlas` for the deck, posts and camo canvas drapes. Every deck board shows a window of the same weathered board, with a thin dark seam along one edge.
- `M_GerSandBagScaffold_Atlas`, the material of every German sandbag wall in the game. The bags are the loose sandbag meshes with their own UVs.
- `M_Ger_AmmoBox` for the crates and rounds.

## How a pit works

- **Expansion:** the `Howitzer` child actor component holds the turret, raised 4 cm onto the deck. The gun is hidden while the pit is built, as on every BXP.
- **Gun mesh:** the turret's mesh is the team weapon's own skeletal mesh. Its anim blueprint plays the deployed pose, then the `DefaultSlot` (fire montage), then two additive component-space bone rotations:
  - pitch on the elevation bone (`B_Mantlet`, `Cannon_Elevate` on the sFH);
  - yaw on the **root bone**. The whole gun turns, and so do the crew attached to it.
- **`PitOrigin`:** a socket on each gun's root bone that cancels the bone's import scale and rotation (leFH ×71.66, sFH ×100 and yaw −90, Pak rotated). The crew, crate and rounds hang on it at 1:1 scale, in plain gun space (+X = muzzle).
- **The sFH mesh had no fire sockets.** `BulletLaunch0` and `BulletOut0` were added on `SFH18_Gun`; its team weapon uses them too.
- **Crew** (`UGunPitCrewComponent`, components tagged `PitCrew`, kept at their Blueprint offset from `PitOrigin`):

| Crew | Pak 40 | leFH 18 | sFH 18 | Animation |
|---|---|---|---|---|
| Crew1 loader | (−148.6, 76) | (−210, −64) | (−232, −66) | `Anim_GerPit{Pak,LeFH18,SFH18}_Loader_{Idle,Reload}` |
| Crew2 handler | at `PitOrigin` (drill carries his spot) | same | same | `Anim_GerPit{Pak,LeFH18,SFH18}_Handler_{Idle,Reload}` |
| Crew3 spotter | (−163.4, −67.5) | (−241.3, 54.4) | (−250, 54.4) | `AN_TW_Spotter_Crouched` / `AN_TW_Spotter_Standing` |
| Crew4 commander | (−300, −150) | (−430, 20) | (−430, 20) | `AN_Infantry_CommandoCrouched` / `AN_TW_Commander_Standing` |

  All crew animations of the gun pits were rebuilt on 2026-12-23: see [GunPitCrewAnimations.md](GunPitCrewAnimations.md) for the clips, the drill fractions and how to change them. The mesh yaw is −90 for the men with their own spot, so they face the muzzle.
- **Drill:** every reload stretches the crew montages to the reload time minus 0.25 s. The rounds (`PitRound`, two of them) change hands at fixed fractions of the drill:

| | Handover to loader | Handler picks next round | Round rammed (hidden) |
|---|---|---|---|
| Pak 40 | 0.241 | 0.560 | 0.639 |
| leFH 18 | 0.168 | 0.500 | 0.539 |
| sFH 18 | 0.156 | 0.432 | 0.517 |

  A round is attached with KeepWorld to the hand that takes it, so it never jumps. The B-4 pit uses the same component (`UB4HowitzerPitCrewComponent` is a thin subclass).
- **Loading elevation:** the two howitzers lower or raise the barrel to 42° (leFH) and 45° (sFH) during the drill, because the loader's hands meet the breech only there, and return to the aim after the ram (`bHoldLoadingPitch`, `LoadingPitchDegrees` on the crew component). Only the shown barrel moves; aiming and firing do not change.
- **Ready crate** (`ReadyCrate`, `SM_TankAmmoCrates_A`): it lies under the round the handler picks up, at the drill's crate spot (`CrateRound`).
  - Scaled ×1.173, so its top is at the drill's 44 cm and the round lies on it. It is then 51 × 69 cm.
  - Its long side runs along the round and its narrow side faces the handler. The near edge is 20 cm in front of his feet (he picks up from 46 cm behind the round).
  - The crate turns with the gun, so its far corner must stay inside the wall: 389 cm in the Pak pit (ring 400), 509 cm in the howitzer pits (ring 520; the posts' inner face is at 508, so it may just touch one) and 355 cm in the Flak pit (ring 430).
  - [pit_crate.py](../../Tools/GunPits/pit_crate.py) places it. It reads the mesh bounds through the bridge, because a mesh pivot is seldom the box centre.
  - **Fixed 2026-10-15.** The pits used `SM_Ger_Ammobox` at half size, and the scripts assumed the wrong centre for it. The crate sat 65 cm off its spot, so the handler picked the next round out of the air beside it. That box (83 × 109 cm) also cannot cover the round inside the Pak pit's 4 m ring, so the pits now use the smaller crate of the 53-K sector pit.

## The Flak 37 pit

The 3.7 cm Flak 37 team weapon gun (`Squads/TeamWeapons/Flak37mm/Mesh/SK_TW_Flak37MM`) is the fourth gun. Its turret `RTS_BP_EmbTurret_GerPit_Flak37` is built from the existing 37 mm Flak turret (`Turrets/EmbeddedTurrets/37mmFlak`), so it engages aircraft as well as ground targets:
- traverse 45°/s;
- pitch −5° to +85°;
- fires from the team weapon mesh's `Launch` and `Out` sockets.

**Gun:**
- The deployed pose `Anim_TW_Flak37_Base` is additive on `Anim_TW_Flak37_TPose`, as on the leFH. The fire animation is the deployed pose with 28 cm of barrel recoil.
- `PitOrigin` sits on the root bone `37mmFlak` at scale 1.25, which cancels the root's 0.8 import scale.

**Crew:**

| Crew | Spot | Animation |
|---|---|---|
| Crew1 loader | (84, −120), yaw 42, on the ground at the right of the gun | `Anim_GerPitFlak_Loader_GroundIdle`, `Anim_GerPitFlak_Loader_Reload` |
| Crew2 handler | at `PitOrigin` (drill carries his spot) | `Anim_GerPitFlak_Handler_{Idle,Reload}` |
| Crew3 spotter | (−240, −90), behind the left leg | `AN_TW_Spotter_CrouchedFlak` |
| Crew4 commander | (−320, 60), at the back | `AN_TW_Commander_Standing` |

`Anim_GerPitFlak_Loader_Idle` and `Montage_GerPit_LoadFlak` are the old clips of the loader on the platform. The Sd.Kfz. 140 and the HQ truck still use them: do not overwrite them.

**The clip.** The rounds that change hands are `SM_GerPit_Clip_37`: six rounds side by side on a strip, held by its ends.

**Drill timing:**

| | Handover to loader | Clip pushed into the feed (hidden) | Handler picks next clip |
|---|---|---|---|
| Flak 37 | 0.237 | 0.635 | 0.523 |

`UGunPitCrewComponent` also allows a pick after the ram: the pick then takes the clip now in flight.

**Fire feedback.** A light, quick kick on `B_Root`: 2.2 cm at 9 Hz. The kicks of a burst add up. The crew brace at half strength (`CrewFireFlinchStrength` 0.5) and hold the brace through the burst; see [GunPitFireFeedback.md](GunPitFireFeedback.md).

**Rebuilding the Flak pit:**
1. Export the sources (commandlet, `-AllowCommandletRendering`): `Tools/GerPits/ue_flakpit_export_sources.py`.
2. Blender:
   - `gerpit_build.py -- <Exports> SM_GerPit_Flak,SM_GerPit_Clip_37`;
   - `gerpit_crew.py -- <Source> <Exports> flak`;
   - `gerpit_icons.py -- <Exports/Icons> Flak37` (Blender 5).
3. Unreal:
   - `ue_flakpit_import.py`, then add the `PitOrigin` socket with the printed scale;
   - `build_gerpit_animbps.py guns Flak37` and `build_gerpit_animbps.py crew`;
   - `build_gerpit_turrets.py Flak37`;
   - `build_gerpit_bxps.py Flak37`;
   - `GunPits/build_fire_feedback.py guns,flak Flak37`;
   - `ue_flakpit_register.py` (spawner) and `ue_gerpit_icons.py` (build menu).

## Rebuilding

Scripts, in the order they run. The Blender ones are in `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerDefenses/Scripts`; the UE ones are in [Tools/GerPits](../../Tools/GerPits) and run through the editor bridge.

1. `ue_gerpit_export_sources.py` (commandlet, `-AllowCommandletRendering`): gun, soldier and animation FBXs into `GerDefenses/Source`.
2. `gerpit_build.py` (Blender 5): pit meshes and rounds into `GerDefenses/Exports`.
3. `gerpit_crew.py` (Blender 4.0, uses `b4_pit_crew`): handler drills plus the carry JSONs into `Exports/Crew`.
4. `ue_gerpit_import.py`: meshes and handler animations.
5. `build_gerpit_animbps.py`: anim blueprints and montages.
6. `build_gerpit_turrets.py`: turrets. Reads the carry JSONs for the drill fractions and round poses. `build_gerpit_turrets.py Pak40,LeFH18,SFH18,Flak37 crate` only re-places the ready crates. It keeps later edits, such as the fire feedback.
7. `build_gerpit_bxps.py`: expansions. The spawner entries in `RTS_BP_RTSAsyncSpawner` were added by hand-run Python.
8. `gerpit_icons.py` (Blender 5), then `ue_gerpit_icons.py`: option pictures, brushes and `DT_Items` rows.

Steps 3 to 6 give the old crew animations and spots. After them, apply the current ones again: [GunPitCrewAnimations.md](GunPitCrewAnimations.md).

## Testing

`-GerPitValidate` on TestCover spawns the three pits as the player's and orders each to attack the ground 60° off its forward. It then checks that:
- the crew, crate and rounds sit on `PitOrigin` at scale 1;
- the gun turns to the target and the loader stays at his spot in gun space;
- the gun fires twice;
- one drill passes the round handler → loader → breech while the handler picks the next one, with each hand within 70 cm of the round's centre.

```bash
MSYS_NO_PATHCONV=1 UnrealEditor-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/TestCover/TestCover -game -unattended -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -benchmark -fps=30 -DisablePlugins=Fab -GerPitValidate -GerPitCapture=<folder> -CaptureExposureBias=1 -ExecCmds="r.TextureStreaming 0"
```

Grep the log for `RTS_GERPIT_TEST`. With `-GerPitCapture` it saves four views per pit: idle, every second of the first drill, and at the handover, pick and ram. Turn texture streaming off for pictures, or the atlas shows its lowest mips (flat dark bags, blurred planks). The scenario is in [GunPitTestScenario.cpp](../../RTS_Survival/Buildings/BuildingExpansion/GunPit/Tests/GunPitTestScenario.cpp).

## Not done

- The pits keep the leFH expansion's death behaviour (no pit-specific wrecks).
- The enemy AI does not build them (no `SatteliteBuildingsForBase` entry).

## Fire feedback

On every shot the gun bucks and the crew brace. See [GunPitFireFeedback.md](GunPitFireFeedback.md).

## Raised Pak 40 pit

Since 2026-12-15 the Pak 40 pit stands on a concrete drum (concept C1 of `Saved/GerPakRaised/Concepts/v02`): the old ring is lifted 280 cm onto the drum
(radius 650 → 590, coping at 280), braced by five radial concrete slab feet on pads (reach to about 880 cm), with a caged ladder at the crew entrance (180°).
The gun shoots over friendly trenches and Panzerschreck foxholes. It uses only existing materials: slots `GerPit_Atlas`, `GerPit_Ammo`, `GerPit_Sandbag` and `GerPit_Steel`.

- Mesh: `Source/Tools/GerPakRaised/pr_production.py` (Blender; reads `GerDefenses/Exports/SM_GerPit_Pak_Opt.fbx`), then `pr_import.py` (headless, legacy FBX importer for the 26 UCX hulls; it deletes the mesh and imports a fresh one at the same path).
- Expansion: `pr_bxp.py`. `Howitzer` at z 284, the selection box on the drum, the progress bar at z 630, and no `TrenchAnchors` component (the mesh has no trench port).
- Capture object: `pr_capture.py` (`PR_CAPTURE_APPLY=1`) lifts the gun, the props and the aim points by 280 and widens the border ring.
- `pr_capture2.py` meant to scale the hidden `CapturePoints` component ×10 and the expansion's selection box, decal, progress bar and nav modifier, but they are inherited components: those edits went to the parent Blueprint's template and were lost. `Source/Tools/GerFlakRaised/fr_inherited_fix.py` sets them on the child's override (`SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint`) since 2026-12-15. The dirt decals (class defaults) did move to the ground behind the drum, at 9.6 m.
- `pr_lods.py` pins the LOD screen sizes to `SM_GerPit_Flak`'s (the automatic values changed between imports).
- Survival POI and start-content radius 900 for `BP_CaptureGerPit_Pak40`; the Strike Division skirmish AI's `PitFootprintClearance` is 900.
- Live fire (`-GerPitValidate`, 2026-12-15): the shell leaves at z 398 (the deck is at 284) at 137 m/s, is already 11.5 m out at the first sample, and passes 9 cm from the ground target 36 m away. The close-range dead zone is not measured.

## Raised Flak 37 pit

Since 2026-12-15 the Flak 37 pit stands with its sandbags on 1 m of German concrete (concept FL_D "Kasemattensockel_Einschnitt" of
`Saved/GerFlakRaised/Concepts/v01`): a 12.9 m square plinth with chamfered corners, steel ammunition hatches in both flanks, and a
concrete-lined cut in its rear face. The field trench runs into the cut; a short stair at its inner end climbs to the deck.
The trench port stays functional: `TrenchPort_Rear` moved from (-558, 0, 0) to the plinth face (-645, 0, 0), still at ground level and the same
rotation, so the trench kit and `SM_GerPit_Flak_TrenchNeck_Rear` join as before. Slots `GerPit_Atlas`, `GerPit_Ammo`, `GerPit_Sandbag` and `GerPit_Steel`.

- Mesh: `Source/Tools/GerFlakRaised/fr_export_pit.py` exports the old asset's LOD0 (the source FBX is under `GerDefenses/Exports/TrenchAnchors/Flak`), `fr_production.py` (Blender) lifts it 1 m and builds the plinth and 21 UCX hulls, `fr_import.py` imports a fresh asset, adds the socket and pins the old LOD screen sizes.
- Expansion: `Howitzer` at z 104 (`fr_bxp_fix.py`); selection box, decal, progress bar (z 410) and nav modifier by `fr_inherited_fix.py`. `TrenchAnchors` stays.
- Capture object: gun, props and aim points +100 (`fr_bxp_capture.py`), capture spots 8.2 m out, border ring 8 m, dirt on the ground beside the trench.
- Construction footprint 1400 × 1400; survival POI and start-content radius 820 for `BP_CaptureGerPit_Flak37`.
- `-GerPitValidate` checks `flak37_gun_at_pit_height` (104); the trench anchor and trench mouse tests expect the port at -645.
- `GunPitProjectileFlightWatch`: the launch search reach now grows with the shell's speed times the time since the counted shot. The Pak shell was never tracked before, with the old pit too.
- A lit render of the built pit with a trench and a Panzerschreck foxhole: `Saved/GerPakRaised/scenes/BUILT.json` through `pr_render.py` (`PR_ONLY=BUILT`).
- Footprint rule 1800 × 1800.
- The trench anchor and trench mouse map tests build the Flak 37 pit since this change.

## Rail Pak bunker

The breakthrough doctrine's concrete pillbox with a rail Pak 40 in this pit on its roof: see [GerRailPakBunker.md](GerRailPakBunker.md).
