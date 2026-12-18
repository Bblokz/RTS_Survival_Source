# Team weapon veterancy camo: painting brief

German team weapons get a veterancy camo when their crew reaches the 3rd veterancy level. The owner approved
the Flak 88 design, **"Eisernes Kreuz"** (F2 refined). Your job is to paint the same look on other guns. You write
PNG textures, preview renders and a short notes file. The lead session imports them into Unreal, captures them in
game and sends you corrections.

## Hard rules

- **Never touch Unreal, `Content/`, git, or another agent's folders.** Do not edit `twcamo.py` or any other shared
  script. If you need different behaviour, copy the function into your own script.
- Write only:
  - your scripts: `Source/Tools/TeamWeaponCamo/make_<Part>_vet.py`, one per part or one per weapon;
  - your outputs: `Saved/TeamWeaponCamo/weapons/<Part>/out/` and `.../<Part>/notes.md`.
- **Drive D: is nearly full** (a few GB free; a full disk broke the build today).
  - Keep outputs small: the final PNGs, a few preview PNGs at 700 px or less, the notes.
  - Delete your scratch files.
  - Never save extra 2048 px intermediates or `.npz` copies.
- Python: `python` (Windows) has numpy, scipy and PIL. Run scripts from `Source/Tools/TeamWeaponCamo` so
  `import twcamo` works.

## Look at the approved design first

- In-game contact sheet: `Saved/TeamWeaponCamo/Flak88_VetCamo_EisernesKreuz.jpg`.
- In-game captures, four views each: `Saved/TeamWeaponCamo/captures/final/EK_Default/`, plus `EK_Blue` and
  `EK_Yellow` for other team colours.
- Its script: `Source/Tools/TeamWeaponCamo/make_flak88_f2_final.py`. Its docstring says why each mark sits where it
  does.
- The vehicles' version of the same family (Panzer III "M1 Eisernes Kreuz"):
  `D:/UE5Projects/RTS_Survival/Saved/PzIIIRankCamo/captures/M1_EisernesKreuz_Default/*.png`.

The Flak 88 design, which is what you reproduce:

1. **Base: "Rangkeile".** Dark grey plates, black splinters, red diagonal bars on some plates, light chipped plate
   edges: `Canvas.rangkeile(seed=40, scale=...)`. Use `scale` below 1 on smaller guns so the pattern doesn't look
   blown up (about 0.6 to 0.8 for a Pak or the mortar).
2. **Gunmetal barrel.** The barrel is plain `DARK * 0.7`, no Rangkeile, from the breech or cradle to the muzzle.
3. **Iron Cross medals.** Use `twcamo.iron_cross_medal()`: a red disc with a gold rim and a silver-bordered black
   cross pattée. On the Flak 88 they are about 0.75 m on the wheel guards (a 7.4 m gun). Put one or two where they
   read from the steep RTS camera and from the side:
   - the gun shield front or the outside faces of the shield wings;
   - large flat plates such as the trail tops, wheel guards or the mortar's base plate.
   Scale them to the gun; 0.35 to 0.6 m suits most of these guns. Keep them upright, with the cross arms aligned to
   the plate.
4. **Gold kill rings.** Two narrow gold rings (`GOLD`, about 3.5 cm wide) on the barrel, at stretches of the barrel
   that no other surface samples.

Keep the palette exactly as in `twcamo.py`. **RED is the team colour key**: the shader recolours exactly that red to
the owner's colour. Never tint, blend or shade RED by hand, and never use another reddish colour. `finish()` adds
grime and wear itself.

## The trap: shared texels

UV islands overlap heavily on these meshes. A texel you paint for one spot can also be sampled by a completely
different surface, so a mark painted on the shield can show up on the trail or the wheel hub.

- `Canvas.texels_seen_outside(intended)` gives the texels some surface outside your intended region also samples.
  Pass `mask=~that` to `stamp()` and `ring()`.
- `Canvas.leak_report({name: (mask, intended)})` prints the area (m²) each mark shows on and how much shows outside
  its spot.
- **Every mark must report 0.000 m² (or under 2 %) outside its spot.** If a spot is too shared to show a whole
  cross, pick another spot. On the Flak 88, the front-right guard never worked.
- For barrel rings, scan along the barrel for stretches whose texels nobody else samples. The Flak 88 docstring
  shows how it found x 2.13 and 2.265.
- For the base pattern, leaks matter less: it is a pattern anyway. Only the marks must stay clean.

## Your data (per part, made by the lead)

`Saved/TeamWeaponCamo/weapons/<Part>/`:

- `weapon.json`: the mesh, material slots, source texture and sibling parts on the same mesh.
- `tris.npz`: the part's triangles.
  - Positions are in metres, in Unreal axes: X forward (towards the muzzle on most guns, check it), Y right, Z up,
    ground near z = 0.
  - Texture UVs are already in texture space, v down (`row = v * N`).
  - Also normals and bones.
- `maps.npz`: per texel position, normal, used and spread, at 2048².
- `out/Z_Debug.png`: a 25 cm 3D checker (magenta stripes = shared texels). It is being verified in game now. The lead
  will tell you if a part's UV mapping turns out wrong.

Toolkit: `Source/Tools/TeamWeaponCamo/twcamo.py`. Read it.

- `Canvas(part)`: painting in 3D per texel.
- `rangkeile`, `stamp`, `ring`, `noise`, `voronoi`, `stripes`.
- Leak tools: `sample_mesh`, `texels_seen_outside`, `where_shown`, `leak_report`.
- `finish(layer, name)` writes `out/<name>.png` (2048, the original texture wherever the gun doesn't sample).
- `Renderer(part or [parts])` software-renders the real triangles through a texture, leaks included. Use it to look
  at the gun:
  - `render(load_texture(png))`: RTS camera (yaw 70, pitch -62);
  - `yaw_deg=90, pitch_deg=-20`: side view;
  - `team=(0.02, 0.1, 0.8)`: the blue team.

Start by rendering `out/Z_Debug.png` from a few angles and printing position ranges, so you know which way the gun
points and where the shield, barrel, trails and wheels are. Use `Canvas.where_shown()` to find out what a texel
mask shows on.

## Deliverables per part

1. `out/EisernesKreuz.png` (2048²).
2. Previews (700 px or less): `out/preview_rts.png`, `out/preview_side.png`, `out/preview_rts_blue.png`. Render a
   multi-part gun with all its parts together.
3. `notes.md`: where each mark sits (metres), the leak report lines, the Rangkeile scale used, and anything doubtful.

When done, reply with:

- the output paths;
- the leak report lines;
- one sentence per part on where the marks are;
- anything the lead should check in game.

Don't open or edit Unreal assets; the lead imports them.
