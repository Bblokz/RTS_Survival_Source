# Giftschimmer ruin foliage (Radixite-mutated Trümmerflora)

Picked by the owner on 2026-12-10 after two concept rounds (8 ruin sets A-H, then three Radixite variants of set A).
It is one set of 4 plants on one shared 2x2 atlas, plus an emissive mask on the same UVs. The leaves are black-violet with
acid-green glowing tips, veins and spore heads, plus small amber crystal nodules on the fireweed.

## Assets (`/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Giftschimmer`)

| Asset | What |
|---|---|
| `Textures/T_Giftschimmer_Atlas_BC` | 2048 sRGB, alpha = opacity, alpha-coverage mips (threshold 0.5) |
| `Textures/T_Giftschimmer_Atlas_E` | emissive mask, same UVs, sRGB, no alpha, 1024 max in cooks |
| `Meshes/SM_GF_Gift_Fireweed` | Giftröschen, 1.1 m, 3 star cards leaned 18-26 deg |
| `Meshes/SM_GF_Gift_Mugwort` | Schwarzbeifuß, 0.8 m, 3 star cards 18-26 deg |
| `Meshes/SM_GF_Gift_Grass` | Giftquecke, 0.42 m, 3 star cards 32-40 deg |
| `Meshes/SM_GF_Gift_Rosette` | Schimmelrosette, 1.0 m flat dome ground card |
| `Materials/M_GroundFoliageGlow` | copy of `M_GroundFoliage` (masked, two-sided, world-space normals, wind WPO) + `EmissiveMask * EmissiveStrength * pulse` |
| `Materials/MI_Giftschimmer` | Atlas + EmissiveMask set, EmissiveStrength 1.5 |
| `FoliageTypes/FT_Gift_*` | foliage tool / PCG types: no collision, grass and rosette cast no shadow, culled at 70-120 m |

Glow parameters (group Glow): `EmissiveStrength` (1.5), `PulseSpeed` (0.9), `PulseAmount` (0.35, a slow
per-instance dip). Keep the glow below the harvestable Radixite crystals, so players never read the plants as a
resource.

## Placement taste (from the concepts)

The plants only read from the RTS camera through clustering. Put them in rings at wall feet, kerbs and blight edges,
and in drifts. An even scatter reads as dark specks. Put the tall fireweed and mugwort on the wall feet and the grass
in the drifts. The rosettes are the flat filler.

## Pipeline (re-run in this order)

1. Concepts and atlas: `Saved/Berlin/ground_foliage/fol_radix.py atlas R2`, then `fol_a2.py board`. These write
   `final/T_Giftschimmer_Atlas_BC.png`, `_E.png` and `Giftschimmer_cells.json`.
2. Meshes: `D:/Blender/BlenderProjects/BlenderTanks/GroundFoliage/build_giftschimmer.py` (Blender 4.0, `-b -P`).
   It uses the card builders of `build_meshes.py` and writes FBX to `out/giftschimmer/fbx`.
3. Unreal: `run_ue_giftschimmer.sh` runs `ue_giftschimmer.py` headless (pythonscript commandlet, behind memgate).
   To rebuild the emissive branch, delete `M_GroundFoliageGlow` first; the script keeps an existing one.
4. Look check: `run_ue_giftschimmer_look.sh` (throwaway GPU editor, flat unit-test map, nothing saved). It writes
   `Saved/GroundFoliage/giftschimmer/look_*.png`.

Open: the fireweed is still built from a bouncing-bet scan as a stand-in, and the set is not placed on any map yet.

## Placed on Ger_Berlin (2026-12-10)

Owner brief: sparing, not around every ruin; mostly where there is Radixite; plenty in a wide ring round the middle crater, not close to it.

- 8 holder actors `FOL_Gift_Crater`, `FOL_Gift_Site00..06` in outliner folder `Berlin/Giftschimmer`, one HISM per plant type, 48 868 instances (crater ring 31 808). Delete or hide an area by its actor.
- Crater ring: 60-125 m from the crater centre (-2167, -3000), nothing inside 55 m; drifts on 40 m noise with dense 12 m clumps.
- Radixite sites: live `Resource_Radixite_*` actors clustered at 30 m into 7 sites; patchy band 4-24 m out from the outermost crystal, 55% of ring strength.
- Kept off carriageways, rail, river, sinkholes, ruin cores, landmark pads; a point is only kept where a downward trace hits the landscape (no plants on ruins, rubble or props). No collision, no navigation effect.
- Tools: `Source/Tools/BerlinMap/poi/giftschimmer/` — `gift_editor.sh` (throwaway editor), `gift_probe.py`, `gift_plan.py` (system python, writes plan + preview), `gift_place.py` (rerunnable, replaces FOL_Gift_*), `gift_shots.py`, `gift_save.py`. Densities in `gift_plan.py` DENS.
- Backup of the map before the pass: `Saved/GroundFoliage/giftschimmer/backup/Ger_Berlin_pre_giftschimmer.umap`.
