# Radixite trees (ruin maps)

Trees mutated by Radixite, for the Berlin ruin maps. They go with the Giftschimmer ground foliage
(GiftschimmerFoliage.md). The owner picked two of the eight concept designs on 2026-12-10, **D3 Giftlaub** and
**D5 Schwarzglut**, with four trees each. The pipeline is a copy of the Ore mineral-flora trees
(OreMineralFloraTrees.md); nothing shared was edited.

## Assets

Everything lives under `/Game/RTS_Survival/Blueprints/Environment/RadixiteTrees/`.

| Blueprint | Look | Crushed by | Nav area |
|---|---|---|---|
| BP_RadTree_Giftlaub_Flaschenbaum | swollen bottle trunk, drooping toxic leaves | medium + heavy tanks | BlockCharLight |
| BP_RadTree_Giftlaub_Haengegift | weeping tree, hanging poison strands | medium + heavy tanks | BlockCharLight |
| BP_RadTree_Giftlaub_Zwillingsbeule | twin trunk with pustules | medium + heavy tanks | BlockCharLight |
| BP_RadTree_Giftlaub_Beulenstrauch | pustule shrub | any tank | BlockChar |
| BP_RadTree_Schwarzglut_Dornkrone | black thorn crown, glowing blight cracks | medium + heavy tanks | BlockCharLight |
| BP_RadTree_Schwarzglut_Glutspitze | narrow black spike | medium + heavy tanks | BlockCharLight |
| BP_RadTree_Schwarzglut_Buckeldorn | hunched thorn tree | medium + heavy tanks | BlockCharLight |
| BP_RadTree_Schwarzglut_Glutdornbusch | glowing thorn bush | any tank | BlockChar |

- **Blueprints:** copies of `BP_OreDeadSpruce_Survivor_9m` (AWpoTree): wind WPO, litter, a nav modifier, crush on
  overlap. Light tanks (Luchs) drive round the trees; medium and heavy tanks (Pz IV) run them over. Every tank crushes
  the two shrubs. Infantry walk round all of them.
- **Meshes:** `Meshes/SM_RadTree_*`, 400-900 tris at LOD0, 3 LODs (screen sizes 1.0 / 0.45 / 0.06), Nanite off. Each
  trunk has one convex `UCX_` hull from the ground to about 3.2 m (Zwillingsbeule 2, the shrubs 5), hugging the bark so
  shell holes land on the trunk.
- **Materials:** one 2048 atlas `T_RadTrees_BC/_N/_RMA/_E`.
  - `M_RadTree_Trunk` and `M_RadTree_Foliage` are copies of the Wpo masters with a RadixiteGlow branch: the emissive
    mask (`_E`.R) × GlowColor × GlowStrength.
  - Each set has instances `MI_RadTree_<Set>_Wood` / `_Cards`.
  - The glow stays well under the harvestable Radixite crystal's glow.
- **Procedural destruction:** each BP has a `WallHoleDamage` component, set up like `BP_Scorch_Dest_DeadTree_Radixite`
  (WallChunkDamage.md, "Dead trees").
  - Holes 0.4 cm per mm of calibre, at most 40 cm, from 20 mm up. No grid.
  - Damaged materials `Materials/Holes/MI_RadTree_<Set>_Wood_WallHoles` (masked copy of the trunk master, dark wood
    inside) plus the card MI.
  - Five bark-shard debris meshes per set: `Meshes/Debris/SM_RadTree_Debris_<Set>_1..5`.
  - No chunk collapse: on death the AWpoTree topples and is removed after 5 s.

## Tools

| Step | Tool |
|---|---|
| Atlas (system python) | `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/RadixiteTrees/Model/rt_atlas.py` |
| Trees (Blender headless) | `.../Model/rt_build.py`, which writes `FBX/` and `RadixiteTrees_pieces.json` |
| Debris (Blender headless) | `.../Model/rt_debris.py` |
| Previews (Blender) | `.../Model/rt_preview.py` |
| UE import (headless) | `Source/Tools/RadixiteTrees/run_ue_cmd.ps1 -Script rt_import.py -NullRhi`; report in `Saved/RadixiteTrees/ue_import_report.json` |
| Engine test (real RHI) | `Source/Tools/RadixiteTrees/run_engine_test.ps1 -Name runN`; output in `Saved/RadixiteTrees/test/runN/` |
| Berlin placement | `Source/Tools/RadixiteTrees/rt_berlin_plan.py`, then `berlin/rt_editor.sh` + `rt_cmd.py` with `rt_berlin_place.py`, `rt_berlin_shots.py`, `rt_berlin_save.py` |

`rt_import.py` can be rerun: it rebuilds the materials, meshes, hole materials, debris and BPs, and rewrites the
WallHoleDamage settings. Under -nullrhi the hole-mask shader check reads 0/0 and is skipped; the engine test measures it.

## Engine test (`rt_engine_test.py`, on RTS_ToCopySmall, never saved)

- **Lineup:** a Radixite crystal, a parked Pz IV and the 8 trees, with game-camera and close-up shots.
- **Holes:** Debug_FireTestHit with 75, 37 and 88 mm on Flaschenbaum and Dornkrone. It checks the hole count and the
  swap of slot 0 to the WallHoles MI.
- **Shells:** a Pz IV AttackActor on Haengegift and Buckeldorn until they die. It records health, holes, material and
  topple over time.
- **Lanes:** 8 lanes, each with a Luchs or Pz IV driving through a tree. The test expects crush or detour and checks
  paths for 4 nav agents before and after.

Run 6 (2026-12-10): **ALL PASSED**.
- The hole master is live: 434 masked vs 315 opaque pixel instructions.
- Debug hits: 3 holes per tree, with the swap to the WallHoles MI.
- All 8 lanes pass: medium tanks crush the trees, Luchs detours about 2.7 m, Luchs crushes both shrubs.
- Pz IV fire holed both shelled trees; they died at 21-26 s, toppled and were removed.

Test traps, all fixed in the script:
- RTS_ToCopySmall spawns two `Rus_PE2_Aircraft_3x250` that bomb the L1 corner, so the test removes aircraft.
- The shooters' overshoot reached the lanes, so the lanes now run before the shelling.
- Tank tracking starts with the first move order.

## Berlin (Ger_Berlin)

14 trees, labels `RADTREE_<area>_<n>_<key>`, outliner folder `Berlin/RadixiteTrees`, placed 2026-12-10. They stand
inside the Giftschimmer zones (`Saved/GroundFoliage/giftschimmer/berlin_plan.json`):
- **Site01 (E1 Boxhagener Trichter):** 3 Giftlaub.
- **Site02 (E2 by the Spree):** 3 Schwarzglut.
- **Site03 (west field):** 3 Giftlaub.
- **Ground-zero ring, 65-120 m from the crater:** 2 Giftlaub, 3 Schwarzglut.
- **Left out:** the start-base crater fields (harvester and building room) and the crater bowl.

Every spot is bare landscape on the Character navmesh, with no blocking actor within 4.5 m, off roads, rail, river,
ruin cores and landmark pads. To clear them, delete the `Berlin/RadixiteTrees` folder, or rerun `rt_berlin_place.py`,
which destroys `RADTREE_*` first. The map's pre-placement backup is in `Saved/RadixiteTrees/berlin/backup/`.
