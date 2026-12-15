# Veterancy camo kit (for texture agents)

Root: `C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/` (below: `ROOT`).

German vehicles get a veterancy camo at their 3rd veterancy level. The approved design is the Panzer III
"M1 Eisernes Kreuz". Look at it before you start:

- Approved in-game pictures: `D:/UE5Projects/RTS_Survival/Saved/PzIIIRankCamo/captures/M1_EisernesKreuz_Default/*.png`.
- Approved texture: `ROOT/out/Panzer_III_DessertCamo_3/Panzer_III_DessertCamo_3_VetMarked.png`. Its plain version
  (no marks) is `..._VetPlain.png` in the same folder.

Your job: for each texture in your package, make the same style on that vehicle's own camo texture. You make PNGs, a
spec file and preview pictures. You never touch Unreal, the game folder or git. The lead session imports your
textures, renders them in game and sends you corrections.

## What every texture gets

Two PNGs per camo texture, same size as the source:

1. `<id>_VetPlain.png`: the D Rangkeile base only. It goes on every mesh that uses the texture, including meshes
   you did not lay out marks for. It must look right anywhere.
2. `<id>_VetMarked.png`: the base plus the M1 marks. It goes only on the meshes you list in `spec.json`.

The base (`vetcamo.Style`) is fixed: dark grey splinter field, black splinters, red diagonal bars in some cells,
light chipped lines along the cell edges. Do not change its colours, pattern or seeds. RED is the team-colour key: the
shader recolours exactly that red to the owner's colour, so never tint or blend RED.

The M1 marks, in this order of importance. Adapt sizes to the vehicle, never the look:

1. **Gold barrel rings**: 10 rings, 2.1 cm pitch, 1.0 cm wide (`barrel_rings`), on the main gun barrel. Start just
   ahead of the mantlet or sleeve and run toward the muzzle. Only the main gun; no rings on MGs or rockets.
2. **Roof sigil**: a red disc with a silver-rimmed black Iron Cross (`m1_roof_sigil`), on the turret roof. On the
   Panzer III it is 72 cm. Scale it to fit the roof (about 60-75% of the roof width) and keep it clear of hatches and
   the cupola. Put a BLACK calm plate under it (`style.calm_under`, radius about 0.47 of the sigil size). Stamped in
   a roof frame, gun pointing up the stamp.
3. **Kill bars**: 15 silver tally bars in groups of five (`kill_bars`). Put them around the commander's cupola
   (`cylinder_frame`) or, without a cupola, on the turret rear or the upper rear of a casemate.
4. **Cheek badges**: the Iron Cross ribbon bar (black-white-red) over three silver tank-destruction strips
   (`m1_cheek`, 44 cm on the Panzer III), upright on BOTH turret sides, front half (`side_frame`).

Vehicle types:

- **Casemate** (StuG, Jagdpanzer, Hetzer, Jagdpanther, Brummbär, Sturmtiger): the casemate is the "turret". Put the
  roof sigil on the casemate roof, the cheeks on the casemate sides and the rings on the gun barrel.
- **Open top** (Wespe, Marder, Panzerjäger, Pz I 15 cm): put the cheeks on the gun shield sides or fighting
  compartment sides, the rings on the barrel, and the sigil on the largest flat top plate (engine deck) if one shows
  from the RTS view. No kill bars if there is no good place.
- **Armoured cars and half-tracks**: turret if there is one. Otherwise put the sigil on the engine deck, the cheeks
  on the fighting compartment sides, the rings on the main gun if there is one, and the kill bars on the rear plate.
- **No gun** (ambulance, ammo carrier, medic, Kettenkrad, Kübelwagen): base, sigil and cheeks only.
- **E-50 and E-75**: they already wear black and red. Do NOT repaint the base. Plain = the source unchanged
  (`write_pair_over_source`). Marked = the source plus the marks.

Readability: the game camera is steep and far (`rts` preview view). Marks must read from there. Do not shrink the
sigil below about 40 cm on a medium tank.

## Inputs per texture

Read `ROOT/packages/<your package>.json`. Per texture id it gives the source texture path, its users (vehicle
Blueprints), its materials and its meshes with their material slots.

- `ROOT/sources/<id>.png`: the source camo (export of the in-game texture).
- `ROOT/texelmaps/<id>/<mesh>.npz`, loaded with `vetcamo.MeshMap`. Per texel it holds COUNT (how many triangles of
  that mesh show it), POS (mesh-local cm: +X forward, +Y right, +Z up), NRM and PX_PER_CM. Texels near an island
  edge are padded by 3 px.
  The maps already apply the UV scale each material samples the camo with: `MM_Ger_PostApoTank*` and `M_Puma`
  sample at UV0 × 2 (wrapping), the other masters at UV0 × 1 (`materials[...].uv_scale` in the package). Never read
  raw mesh UVs to place marks; use the texel maps.
- `ROOT/texelmaps/<id>/islands.png`: each mesh's UV islands in its colour, white where meshes overlap.
- `ROOT/texelmaps/<id>/info.json`: per mesh its slots, texel density, bounds and how many texels it maps more than
  once.
- `ROOT/meshdump/<mesh>.txt`: the triangles, if you need them. `meshes.load_mesh(name)` reads them.

Pitfalls:

- **Mirrored or reused UVs.** Where `COUNT > 1`, one texel shows on several faces, usually left and right. A mark
  there appears on both, mirrored on one side. That is fine for symmetric marks (the sigil, the ribbon bar). Text
  and facing tank silhouettes mirror, so avoid them there or accept the mirror. The Panzer III roof shows its
  texture twice (rotated 180°), which is why the roof sigil is point-symmetric.
- **One texture, several meshes, different layouts.** Variants often share the texture but lay it out differently
  (the Panzer III J and M turrets do). A marked texture can serve only meshes whose layouts agree where the marks
  are. For a family whose layout conflicts, make another marked PNG (`<id>_VetMarked2.png`, ...) and list its meshes
  separately. Meshes you cannot mark well get the plain texture: leave them out of `spec.json`.
- **Units.** Some skeletal meshes are in metres (bounds of a few units, PX_PER_CM over 50). Their Blueprint scales
  them by 100. Multiply their POS by 100 before you use cm sizes.
- **Skeletal meshes** are in their reference pose. Parts that bones move in game (barrels in recoil housings,
  hatches) can sit elsewhere in game. Check the in-game pictures the lead sends back.
- **Paint mask.** `Source(png)` finds the paint by chroma; that suits desert three-tone camo. On grey or one-tone
  paint (Puma, 234/3, 250 grey-yellow, Sturmtiger, some winter or green textures) use `paint="luma"` with a
  `luma_range` that fits, or build your own 0-1 mask. Always run `src.save_analysis(...)` and check that PAINT
  covers the painted plates and leaves tracks, tools, bare steel and existing markings alone. Use `bands=` to name
  the old camo band colours, so they do not ghost through.
- **Texel density.** Pass the main hull or turret `px_per_cm` to `Style(src, px_per_cm)`, so the base pattern has
  the same size in the world as on the Panzer III. Use the larger mesh when the meshes disagree.

## Overlapping texels: use kit/vetcamo_parts.py

On the UV x2 (wrapping) masters one texel often shows on up to four places of a mesh, and a texel map keeps the
position of only the LAST triangle that wrote it, so `MeshMap.region()` can miss or mislocate a part. To place a mark,
use `vetcamo_parts.PartMap(tid, mesh, tri_mask)`: it bakes a texel map of just the triangles you select (for example
the turret-roof triangles), so every texel gets that part's own position. Afterwards run
`vetcamo_parts.leak_report(...)` to list every other triangle that shows texels your mark covers, and keep that leak
small: it is how stray marks end up on hulls, fenders or other variants. The Pz IV package
(`out/Panzer_IV_G_DesertCamo_1/make_*.py`) is a worked example. Import it from the kit folder; don't copy it.

## Kit

`ROOT/kit/vetcamo.py` (patterns, marks, output), `meshes.py` (mesh data), `render.py` (software previews).
Run Python from `ROOT/kit` (`sys.path` must include it). Typical script, saved as `ROOT/out/<id>/make_<id>.py`:

```python
import sys; sys.path.insert(0, "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/kit")
import numpy as np, vetcamo as vc
from render import render_views
ROOT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/"
ID = "Panzer_IV_G_DesertCamo_1"
src = vc.Source(ROOT + "sources/" + ID + ".png")
src.save_analysis(ROOT + "out/" + ID + "/analysis.png")
turret = vc.MeshMap(ROOT + "texelmaps/" + ID + "/SK_PanzerIV_Turret.npz")
style = vc.Style(src, turret.px_per_cm, seed_shift=100)
base = style.base_layer()
marks, cover = vc.new_marks(src)
# roof sigil
roof = turret.region(z=(60, 140), normal=(0, 0, 1), min_dot=0.8, unique=False)
u, v = vc.roof_frame(turret, centre_xy=(10, 0))
sigil = vc.m1_roof_sigil(60)
marked_base = style.calm_under(base, roof & (np.hypot(u, v) < 0.47 * 60), vc.BLACK)
vc.apply_stamp(marks, cover, sigil, roof, u, v)
# ... rings, bars, cheeks ...
vc.write_pair(style, base, marked_base, marks, cover, ROOT + "out/" + ID, ID)
render_views([{"mesh": "SK_PanzerIV_Turret", "slots": [0], "texture": ROOT + "out/" + ID + "/" + ID + "_VetMarked.png"}],
             ROOT + "out/" + ID + "/preview_turret.png")
```

`region(...)` selects texels by position and normal. With `unique=True` it keeps only texels shown once. Frames
(`roof_frame`, `side_frame`, `cylinder_frame`, `planar_frame`) return the stamp coordinates (u, v) in cm for every
texel. `apply_stamp` paints a stamp on the texels in the mask. `barrel_rings` takes each texel's distance along the
barrel. `stamp_sheet` draws stamps flat for shape checks.

## Outputs per texture (in `ROOT/out/<id>/`)

- `<id>_VetPlain.png`, `<id>_VetMarked.png` (plus `_VetMarked2.png`, ... if needed), RGBA, the same size as the source.
- `spec.json`:
  ```json
  {"texture": "<source texture path from the package>",
   "plain": "ROOT/out/<id>/<id>_VetPlain.png",
   "marked": [{"name": "VetMarked", "png": "ROOT/out/<id>/<id>_VetMarked.png",
               "meshes": ["<mesh object path from the package>", "..."]}]}
  ```
  Use the full paths from the package. Leave `marked` empty if no mesh can carry marks.
- `make_<id>.py`: the script that makes them, so the lead can rerun it.
- `preview_*.png`: software previews of each marked mesh (`render_views`). Check every view: no marks torn across
  seams, none on tracks or wheels, none floating on the wrong part, none mirrored where it matters.
- `notes.md`: 5-15 lines. Which meshes are marked and with which PNG, where each mark sits (cm), what you left out
  and why, and anything the lead must check in game.

Work one texture at a time; finish and check it before the next. Most scripts run in a few minutes; run long ones
in the background. Do not edit `kit/*.py`; if the kit lacks something, put a helper in your own script and mention it
in `notes.md`.

## Where this copy came from
This is a snapshot of the scratch kit (2026-12-15) that built the German M1 veterancy camo. specs/<texture id>.json are the import specs. Their "png" and "plain" fields and ROOT in ue_apply_vetcamo.py point at the original scratch folder, which no longer exists. The painted PNGs live on as the imported textures in Content/.../MasterMaterials/VeterancyCamo/<texture id>/, so re-point ROOT and the PNG paths before re-importing.
