# Paris Haussmann ruin kit

21 destructible ruins, a rubble skirt for each, 3 cover heaps. They make Coop_Paris read as Paris: cream limestone, iron
balconies on the 2nd and 5th floor, zinc mansards, shopfronts, papered party walls. The Berlin ruin kit is the model for
everything that is not looks; read [BerlinRuinKit.md](BerlinRuinKit.md) for holes, death and navigation.

Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/`
(`Blueprints/BP_ParisHaus_*`, `Footprints/SM_ParisFoot_*`, `Cover/BP_ParisHeap_*`, `Meshes`, `Debris`, `Materials`).

## Placing
- `Saved/Paris/haussmann/kit_table.json` has footprint, height, height class, ruin grade, weight and street sides per piece.
- The pivot is the centre of the ground footprint. The street front is local **+X**, the length runs along Y. Corner
  houses (`C1`, `C2`) have a second street front on local **-Y**. `P1`, `P2` and `Y1` belong on the yard side.
- Put `SM_ParisFoot_<name>` at the same transform as a plain mesh actor. It has no collision and stays when the ruin dies.
- Fronts with the same number (`F1`, `F1B`; `F2`, `F2B`, `F2C`; `F3`, `F3B`, `F3C`) fit the same plot. Mix them.
- Scale 1.0 to 1.15, never negative. Rebuild the navmesh after placing.
- Tall pieces (19 to 22 m: `F1*`, `F2`, `F2B`, `C1`, `P1`) hide units behind them from the camera. Keep them on the far side
  of fighting ground; use low pieces (under 8.5 m) on the near side.

## How it works
- One mesh, one Blueprint, two material slots, 0.5k to 6.6k triangles, LODs above 900 triangles, Nanite off.
- `BP_ParisHaus_Base` is a copy of `BP_BerlinRuin_Base`. Only the two heap classes in its `SpawnDeathHeaps` graph differ.
- All wall surfaces share one 2048 picture with horizontal bands: iron, wood, room, zinc, ashlar (`paris_atlas.py`). The mesh UVs
  are folded into the band they need, so a balcony or a zinc roof costs no extra material slot.
- `M_ParisRuin` is the Berlin graph with Paris textures. The Berlin master has fixed textures, so an instance could not
  swap them. Shader cost is equal to Berlin (292 / 423 / 286 pixel instructions for wall / holes / rubble).

## Rebuilding
Close every editor that has a map with these ruins open first, or the saves fail (the script lists what was not saved).
1. Model: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/` `sh go.sh gen` (pictures: `sh go.sh sheet NAME F1,F2`).
2. Textures: `Source/Tools/ParisMap/haussmann/paris_textures_gen.py`, then `haussmann_material_build.py` with `MAT_MODE=textures`.
3. Import and Blueprints: `haussmann_kit_build.py`, then `haussmann_verify.py` (loads everything from disk and writes the ready file).
4. Tests: `haussmann_test.sh holes|death|death2|death3|street`. They run the Berlin tests on this kit.

Start each through `run_locked.py`; the exact line is at the top of every script.

**Trap:** Unreal stores the V coordinate as 1 - V. `export_fbx` adds one unit to V, or every band lands half a picture off and the
fronts show wallpaper.
