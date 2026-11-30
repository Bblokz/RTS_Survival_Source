# Style guide: PBR unit-command icons (blue hex), 2026-11-29

The owner wants the regular command buttons (Move, Attack, Stop ...) as professional PBR renders. For every icon
build THREE genuinely different concepts (A, B, C); the owner picks per icon between the original and A/B/C.

## Hard rules
- Physical objects only: every symbol is a real modelled thing with PBR materials (machined or stamped steel,
  gunmetal, brass, chrome, enamel paint, field-grey/olive paint, leather, canvas, wood). No flat 2D shapes, no
  outlines, no cel shading, no cartoon proportions. Arrows/crosses/signs are thick bevelled metal or enamel plates.
- Same light and render as the barrage icons: pbr_icon_lib (studio rig, Cycles CPU, transparent film, shadow
  catcher on z 0). Camera: lib default perspective, or an ortho top-down "emblem relief" (see
  ../MissionObjectivePlates/build_emblems_blender.py for that look); both are fine per concept.
- Readability first (lesson from the rejected grenade batch: the object came out too small at 72 px):
  the main object fills ~75-85 % of the inner hex, one hero element plus at most two supporting ones, a clear
  silhouette at 64 px, strong rim light. Check every variant downscaled to ~72 px.
- Colour: neutral metals + one accent. Accents: emissive orange (the barrage crosshair material MATS["emit_orange"]),
  enamel red for stop/danger, brass. Avoid blue objects (they vanish on the blue hex). Text only where the old icon
  has it (e.g. "HQ"); use a Blender text object, extruded and bevelled.
- Compose with json {"hex": "blue", "texture": "T_AB_<Icon>_<V>", "cancel_texture": null, "escape_x_min": 2.0,
  "box": [...], "shift": [...]}. Nothing may cross the rim.
- Keep the meaning of the old icon (look at it first); improve how it reads, do not change what it says.
