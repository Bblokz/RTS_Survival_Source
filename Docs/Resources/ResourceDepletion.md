# Resource depletion: radixite and metal break apart as they are harvested (2026-12-04)

QA: radixite and metal fields held a lot but showed nothing until they were empty. Now every resource mesh breaks
from the top down after each harvest trip, roughly in proportion to what was taken and what is left. When the field
is empty, the stump flies off with the collapse sound and VFX, and the actor goes. The full-size geometry collection
collapse no longer plays for chunked meshes.

## How it works

- **Baked chunks.** Each of the 18 resource meshes was cut once in Blender into Voronoi chunks. The chunk id sits in a
  UV channel (2, or 1 for the four ore mounds). The cut geometry went *into the original mesh asset*, so Blueprints,
  random mesh picks, resource attachments and map placements use it without edits. The cut faces have their own last
  slot, `Fracture`. While a mesh is intact, that slot draws an opaque copy of the main material
  (`MI_<Family>_FractureIntact`). The cut faces are inside the solid then, so they are never seen.
- **`UResourceDepletionComponent`** (`Resources/ResourceDepletion`). It sits on every resource Blueprint under
  `ChildBps/Radixite` and `ChildBps/Metal`. On its first tick it collects every visible static mesh of the owner whose
  mesh carries a `UWallChunkLayout`, including resource attachments. It then orders all their chunks in one pool:
  - **Weight** = chunk area × component scale².
  - **Order:** top down by world height, with height noise of `OrderHeightJitter` (default 8%) of the height span.
  - **Stump:** the lowest `StumpShare` (15%) of the weight. It never breaks during harvest.
  - **Break thresholds:** for each other chunk, the cumulative weight share from the top (its middle), plus or minus
    half its own share (`ThresholdJitter`).
- **Proportional and amount-free.** `UResourceComponent::OnAmountChanged` fires after every amount change. The
  component compares the harvested share `1 - TotalAmount / OriginalAmount` with the thresholds. Every passed chunk
  is hidden through the masked material: `WallChunkMask` custom primitive data and `<slot material>_Chunks`, swapped in
  at the first break. It is also thrown as pooled debris (`NS_AddOnArmorPanelDebris`). Only fractions are used, so
  changing resource amounts needs no change here. A rising amount brings chunks back.
- **Empty.**
  - Blueprints that call `CollapseMesh` (all metal ones) are routed through
    `ADestructableEnvActor::TryCollapseMeshWithoutGeometry`. A chunked mesh throws its standing chunks and plays the
    Blueprint's collapse FX (once per mesh), and the owner goes `DestroyDelayAfterCollapse` (4.5 s) later.
  - Radixite crystals and the crater have `bHandleEmptyInsteadOfBlueprint`: their own empty event drove the
    geometry collection by hand. The component throws the stumps itself, with `EmptyCollapseFX`
    (`NS_CrystalCollapse` and `Cue_CollapsingCrystal`). The crater keeps its actor (`bDestroyOwnerWhenEmpty` off).
  - After any Blueprint empty event, chunk meshes still standing (attachments, the crater core) throw their stump.
- **Part collapses mid-harvest are ignored.** The metal tower collapses its sides below 90% and 65%, and the water tank
  its left half below 55%. A collapse that keeps the owner while the resource still holds an amount now does nothing:
  those parts break top down with the rest.
- **Attachments.** `ACPPResourceMaster` no longer removes chunked attachment meshes whole as the amount drops (the old
  "pop"); the component breaks them.

## Meshes

The fracture scripts, previews and notes are in `Source/Tools/ResourceChunks/<Mesh>/out/NOTES.md`. Each mesh folder
also keeps `<Mesh>_Source.fbx`, the mesh as it was before cutting, which is the way back.

| Mesh | Chunks | Triangles before → after | Chunk UV | Notes |
|---|---|---|---|---|
| SM_Crystal1 | 20 | 108 → 1218 | 2 | open base closed with Fracture faces |
| SM_Crystals1 | 22 | 660 → 3204 | 2 | |
| SM_Crystals2 | 80 | 2961 → 13595 | 2 | about half the height goes in the first 25% |
| SM_Crystals3 / 4 / 5 | 24 / 22 / 32 | 540 → 2770 / 2836 / 3858 | 2 | |
| SM_RadixiteCore_1 | 16 | 2182 → 6524 | 2 | starburst: low arms outlast the centre |
| SM_OreMetal_Blutbarren / Gelbguss / Glaskopf / Katzengold | 60 / 50 / 60 / 50 | 3.4k → 17.3k, 6.8k → 27.2k, 8.1k → 31.4k, 3.3k → 22.3k | 1 | lightmap UV now channel 0 |
| SM_MetalResource_BarrelSet1 / barrelset2 | 70 / 70 | 3348 → 7452, 3672 → 8734 | 2 | cut without caps (hollow drums), no Fracture slot |
| SM_MetalResource_rails | 50 | 468 → 17308 | 2 | flat pile: thins in gaps along its length |
| SM_MetalResource_broken_water_tank | 70 | 682 → 3294 | 2 | thin shell, two-sided chunk material |
| SM_SM_MetalResource_Ruin1 | 75 | 8437 → 21653 | 2 | two small hanging remnants at 90% |
| SM_MetalResouce_Tower / SideTower | 95 / 50 | 11612 → 24858, 3096 → 8645 | 2 | towers use `OrderHeightJitter` 0.04 |

Materials (`resource_chunk_materials.py`): the masters `MM_Crystal_Emissive_WallChunks_UV2` (with
`WallChunkEmissiveAdd`, so cut radixite has a warm core), `M_RTS_MetalResource_Ore_WallChunks_UV1` and
`M_RTS_MetalResource_WallChunks_UV2` (two-sided for scrap), with instances in each family's `Chunks` folder.
`MI_Crystal_Fracture` uses tint (1.25, 0.6, 0.45) and emissive add (0.45, 0.07, 0.02). The first values,
emissive 3.0, blew out to a flat peach without shading.
Each ore has its own `MI_OreMetal_<Ore>_Fracture`, a copy of its `_Chunks` instance, and its own main material on the
intact Fracture slot. A single shared Blutbarren fracture showed red cut faces on the yellow Gelbguss.

## Re-cutting a mesh

1. Cut in Blender with the script copy named in that mesh's `out/NOTES.md`. The shared `fracture_resource_chunks.py`
   has two known bugs: caps are filled only after all cuts, and custom normals get garbled. Each agent fixed them in
   its own copy.
2. In the editor: `exec(open('.../Tools/ResourceChunks/resource_chunks_ue.py').read())`, then
   `install_chunks('<original path>', '<out folder>', '<Crystal|OreMetal|MetalScrap>')`. One mesh per call: the
   editor bridge refuses a script that loads more than 40 assets.
3. Check that the `RTS_WALL_CHUNK_AUTHORING layout RESULT DONE … chunks=N` line has the expected N. The script renames
   the copied polygon groups to the target's slot names; without that, the layout misses the chunks.

## Test

`Resources/ResourceDepletion/Tests/run_resource_depletion_test.ps1` (`-ResourceDepletionValidate`, RTS_ToCopySmall,
DebugGame). It spawns every class, drains in 10% steps of harvester-sized cuts, then empties each class. It checks:

- each class has chunks and a stump, and starts intact;
- hidden chunks only grow, and the broken share stays within 0.2 of the harvested share;
- no part collapses mid-harvest, and the stump stands until empty;
- after empty, no chunk mesh is visible, no geometry collection simulates, and the owner goes (the crater stays).

`-Shots` runs it rendered and saves pictures of 10 showcase classes at 0, 50 and 90% to `<output>\shots`. It turns
off post-process materials (`ShowFlag.PostProcessMaterial 0`), because the fog of war blacks out the field. Textures
may still be streaming in the 0% pictures.

Result on 2026-12-04: PASS, 18 classes, 0 failed checks. The broken share stays within 0.045 of the harvested
share, for example tower 0.503 at 0.50 and crystals 0.88 at 0.90.

## Known limits

- **Prop placements.** SM_Crystal1 and SM_Crystals1 are also placed as plain props on many maps, and through the
  foliage type `SM_Foliage_Crystal`. They now draw 5–11× the triangles there, with the same look. If that costs too
  much, give the props a copy of the original from `<Mesh>_Source.fbx`.
- **Death.** A crystal killed by weapons (`BP_OnUnitDies` → `VerticalDestruction`) still runs its old death on the
  part-broken mesh.
- A rising amount (a refill) brings hidden chunks back in code, but the test only drains, so that path is untested.
- Chunk weight is surface area, so a tall thin spire loses height faster than its share of the amount.
