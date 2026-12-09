# Footprint decals (scorched-city ruins)

Two 1024 x 1024 decal atlases with 4 cells each that make ruined buildings read as standing on a plot: a slab with a
kerb lip, kerb outlines, paved yards, soot along the wall bases, floor-plan traces, broken burnt slabs and grit aprons.
Built 2026-12-09 for Field_DesertFelsentor (owner request: "decals that establish the footprints of the scorch
buildings", after the RTS-city look where every building stands on a pale plot).

## Assets

`/Game/RTS_Survival/Materials/Decals/Footprint/`

| Asset | What |
|---|---|
| `T_RTS_FootprintDecal_A_BCO`, `_B_BCO` | RGB albedo (sRGB), A opacity (BC3), never streamed |
| `T_RTS_FootprintDecal_A_NRS`, `_B_NRS` | R/G normal (DirectX, +G = image down), B roughness, A solid mask (1 = slab, kerb, footing, chunk; 0 = soot, grit, sand) (BC3, masks), never streamed |
| `M_RTS_FootprintDecal` | deferred decal, translucent (DBuffer colour, normal, roughness): the Berlin rubble decal graph on a 2 x 2 atlas |
| `MI_RTS_FootprintDecal_<S><c>_<Name>` | the 8 decals; each sets the scalar `Cell` (0..3) and the two textures `FootBCO` / `FootNRS` (sheet A or B) |

| Decal | Cell content | Placing |
|---|---|---|
| A0 FoundationSlab | jointed concrete slab, raised kerb lip round the edge (chipped, gaps), soot ring, sand fingers; slab edge 7.5 % in from the cell edge | under a ruin, stretched to the building rect + 3.3 m; keep the aspect <= 1.5 |
| A1 KerbStrip | kerb lip running left-right at 44 % from the top; above it a paving band 1-2.6 m deep with a stepped edge, below it the dark contact line and grit. Seamless left-right | plot edges; image top = inside the plot; lay end to end with 0.6 m overlap |
| A2 KerbCorner | the L of the kerb: lip corner at (44 %, 44 %), paving inside the top-left quadrant, grit outside | plot corners; image right and down both point out of the plot; never mirrored |
| A3 PavedYard | 0.8 m flags, joints filled with grit, some flags missing, stepped outline | yards inside the lots |
| B0 WallBaseSoot | soot and ash streaks starting at a wall line at 30 % from the top, concrete chunks near the wall. Seamless left-right | along wall bases; image top = the wall |
| B1 FloorPlanTrace | footings of the outer walls (10 % in from the cell edge) and 2-3 inner walls, burnt floor, rubble along the footings | under gutted shells (footings under the walls, so missing bays still read) and on empty plots (a building that is gone) |
| B2 BrokenBurntSlab | slab cracked into tilted, charred plates, some gone | yards, empty plots |
| B3 GritApron | dark grit, ash and fine rubble, densest at the top-left corner | slab corners; image right and down point outward; never mirrored |

Decal Color per placed decal: G = brightness (0 = 15 % darker), B < 0.5 mirrors the cell left-right, A = opacity.
MI parameters as the rubble decal: `BedTint` (soft parts), `PieceTint` (solid parts), `BedOpacity`, `Desaturate`,
`NormalStrength`, `RoughnessMul`, `Opacity`, `SlopeFadeStart/End`.

## Colours

Palette pass 2 (owner, 2026-12-09: the decals looked very different from the city ground). Measured in linear captures:
under the map's warm sun the city ground renders from an effective albedo of about sRGB 0.354 / 0.310 / 0.286, a muted
pinkish brown; the first, neutral grey palette rendered paler and greyer. All colours now sit in the ground's hue
family: slab concrete 0.42 / 0.37 / 0.34 (a little lighter than the ground), kerb lip 0.55 / 0.48 / 0.44 (pale like the
ground's joint lines), grit, ash and soot as warm dark browns, blown sand in the ground's own tone. Surface grain and
cracks are calmer than in pass 1. The ground's square tile pattern is deliberately not copied.

## Placing one by hand

A plain DecalActor, rotation roll 0, pitch -90, yaw Y: the image right edge points along bearing Y and the image bottom
along Y + 90. Decal Size = (depth half, size along image-down, size along image-right). Keep the box shallow (relief +
80 cm) so it does not paint wreck tops or rubble heaps. Meshes that must not take the slab (the rubble skirts) get
Receives Decals off.

## Rebuilding

Scripts in `Source/Tools/FieldMaps/footdecals/`:

1. `foot_atlas.py` (plain python, numpy + OpenCV, about 20 s): draws all 8 cells procedurally at 1024 px and packs the
   two atlases and `preview_A/B.png`. Surface grain comes from the map's own `T_ScorchConcrete_color` (exported PNGs in
   `Saved/FieldMaps/DesertFelsentor/footdecals/src`; without them it falls back to noise).

   ```bash
   python foot_atlas.py --out D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/footdecals/final
   ```
2. `foot_ue_build.py` (in the editor): imports the four PNGs from `.../footdecals/final`, builds the material (only
   when missing, or with `REBUILD_MATERIAL = True`) and the 8 MIs.

## On Field_DesertFelsentor (round 6, pass 8)

`dfs_r6_dress.city_footprint_decals()` (own random stream 8081) writes `foot_decals` into `DFS_r6.json`;
`dfs_r6.foot_decals()` spawns them as `DFS_R6_FootDecal_<kind>_<n>` in folder `R6/FootDecals/<kind>`. 430 decals:
25 slabs (buildings and Tanklager pieces), 6 shell traces + 3 empty-plot traces (with 1-2 concrete lumps on the
footing line), 116 soot strips, 39 grit aprons, 146 kerb strips and 76 corners round the 18 fenced lots (sides moved
out of the streets first), 15 yard decals, 4 broken slabs. Sort order: yard 1, slab and trace 2, kerb 3, corner 4,
broken 5, soot 6, apron 7. The Berlin rubble skirts under the ruins take no decals.

Pictures: `Saved/FieldMaps/DesertFelsentor/r6/shots/r8b/` (`top_city` = ortho of the city, `g_city_n/s` = game
camera). A throwaway editor shows the decals blurred until the atlases are resident; they are `never_stream` for that
reason (four small textures).
