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
- One mesh, one Blueprint, two material slots, 0.5k to 6.6k triangles, Nanite off. LODs of houses and heaps are made in Blender by
  leaving parts out (`parislook.make_lods`); only the skirts use Unreal's reduction, because it bends pictures over the atlas bands.
- `BP_ParisHaus_Base` is a copy of `BP_BerlinRuin_Base`. Only the two heap classes in its `SpawnDeathHeaps` graph differ.
- All wall surfaces share one 2048 picture with horizontal bands: iron, wood, room, zinc, ashlar (`paris_atlas.py`); the broken half of the iron band is the picture of cut wall tops. The mesh UVs
  are folded into the band they need, so a balcony or a zinc roof costs no extra material slot.
- UVs have true scale on every face (`parislook.py`): 1 unit = 4 m, no face stretched more than 1.4 to 1. `break_uv` and `break_colour`
  do the same for faces that a break exposes.
- Vertex colour: R soot, G lost facing, B dust, **A how open the spot is** (baked in Blender; 1 = open, 0 = closed in). Rooms, reveals and
  walls under balconies get dark through A. A mesh without vertex colours reads 1.
- **Third UV layer `BigUV`** (index 2): every outer wall of the houses has its own place in `T_ParisRelief_Big` (4 cm a pixel): soot over windows, damp foot,
  lost facing, 1 to 4 m tone, shadow under ledges. Vertex alpha 0 means "read this picture"; every other face has 0.1 or more. Keep the
  layer and the alpha when you cut or export a piece. `look_big.py` paints it, `big_layout.json` holds the places.
- `M_ParisRuinRelief` (and `_WallHoles`) is the material of all Paris stone: `MI_ParisRuin_*`, `MI_ParisStone_*` (Arc, Invalides) and the stone of
  `MI_ParisLmk_*`. Normals, joints, roughness and cavities come from `T_ParisRelief_*` / `T_ParisStoneRelief_*`, made from the same heights as the colours.
- `M_ParisRuin` and `M_ParisRuin_WallHoles` are the old flat masters. **Warsaw's houses hang on them: do not change or save them.** A Paris
  instance copied for Warsaw would hang on the relief master instead.
- Purple Death coat: static switch in the relief master, `MF_PurpleDeathCoat`, driven by custom primitive data 5 (world Z + 100000), 6 amount,
  7 dryness, 35 yaw. Without a value it costs one branch and reads no picture. Slots 0-4 and 8-34 are tint, soot and shell holes.

## Rebuilding
Running Paris games and editors hold the files, and an import over held files fails: `ruinlook/held_files.ps1` counts them. `ruinlook/look_live.sh` does steps 2 to 4 in one
go with that check, a full backup and a table before and after; run it with `run_locked.py build` (no Development game beside it).
1. Model: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/` `sh go.sh gen`; after a change to an outer wall `sh go.sh big`, which also paints `T_ParisRelief_Big` (pictures: `sh go.sh sheet NAME F1,F2`).
2. Textures: `Source/Tools/ParisMap/ruinlook/look_textures.py` and `look_stone_textures.py`, then `look_material_build.py` (test copies in
   `Haussmann/_Look`; `LOOK_STEPS=live,liveothers` for the real ones). The old `haussmann_material_build.py` refuses to run without `MAT_OLD=1`.
   Quick look without Unreal: `ruinlook/cpu.sh`. Before and after on the map, nothing saved: `ruinlook/look_pair.sh`.
3. Import and Blueprints: `haussmann_kit_build.py`, then `haussmann_verify.py` (loads everything from disk and writes the ready file).
4. After an import: `ruinlook/mesh_table.py` compares bounds, slots, hulls and sockets with the table made before it.
5. Tests: `haussmann_test.sh holes|death|death2|death3|street`. They run the Berlin tests on this kit.

Start each through `run_locked.py`; the exact line is at the top of every script.

**Trap:** Unreal stores the V coordinate as 1 - V. `export_fbx` adds one unit to V, or every band lands half a picture off and the
fronts show wallpaper.
