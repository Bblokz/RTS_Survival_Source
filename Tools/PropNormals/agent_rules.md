# Better normal maps for props (Unreal Engine 5.5 RTS game, camera looks down from 20-60 m, sunlit)
You own ONLY your folder `work/<name>/`. Offline work: Python 3.11 with numpy, cv2, PIL, scipy. Do NOT start Unreal, build, use git,
or write anywhere else. Read `items.json` (what, which materials/meshes/maps) and look at every PNG in `src/` before you start.
Reference only: `D:/UE5Projects/RTS_Survival/Source/Tools/PripyatMap/assets/prypyat_pbr_bake.py`.

Deliver in your folder:
- `out/<same file name as the current normal map>.png` (8-bit RGB) for each item; for materials without one: `out/T_<Material name without M_>_N.png`.
- `bake.py`: rebuilds everything in out/ from src/, fixed random seeds, one clear function per item, `python bake.py` from any directory.
- `preview/<item>.jpg`: three panels side by side, same crop and same light: colour lit with the OLD normal (flat if none), colour lit with
  the NEW normal, the new normal map. Light from the upper left, about 40 degrees high, Lambert plus soft specular. Make a full view and a 512 px 1:1 crop.
- `handback.md`: per item what you did, mean slope and p95 slope old/new, anything you are unsure of. At most 40 lines.

Rules
1. Convention is DirectX/Unreal: with height h and image y pointing DOWN, n = normalize(-dh/dx, -dh/dy, 1), rgb = n*0.5+0.5.
   Check it: a raised dome is BRIGHT in green on its lower side (image bottom) and BRIGHT in red on its right side.
2. Paint is not relief. Never emboss printed or painted things: hazard stripes, lettering, signs, colour patches, stains, baked shadows,
   checker patterns. Relief comes from real things: seams, panel edges, rivets, corrugation, cracks, plank gaps, wood grain, stone joints,
   chipped paint edges (very thin step), rust pitting, dents, cast or rolled metal texture, concrete pores.
   Dark gaps and joints go IN. Look at the picture and decide per region what each part is.
3. Work on several scales: large soft form (dents, waviness), medium features (seams, joints, pits), fine grain. At this camera distance the
   medium scale matters most. Pure per-pixel noise only makes sparkle: keep it low.
4. Strength: mean slope sqrt(nx^2+ny^2) about 0.06-0.14 for steel and paint, 0.10-0.22 for wood, stone, concrete, rubble; p95 at most 0.6.
   Smooth sheet metal stays smooth between its features. It must look like the real material, not like crumpled foil or orange peel.
5. Atlases: no gradients across the borders of islands or panels, no wrapping. Where the current normal map already has good detail, keep it
   and add to it. Tileable textures must wrap without a visible seam and without an obvious repeated blob.
6. Same resolution as the current normal map, except where items or your task say otherwise. Mean of nx and ny within 0.01 of zero for
   tileables. Unit length, no NaN, blue always above 0.5.
7. Look at your own previews (open the images), judge them critically, and improve weak ones at least once before you hand back.
