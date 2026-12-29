# Paris: bodies of the Purple Death

Twenty meshes and one material for the catacomb nests, the arteries, the mother nest and the small growths on the
spreading cover. This page is the art; how they are spawned and driven is in [ParisPurpleDeath.md](ParisPurpleDeath.md).

**Assets:** `/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_*`, `Materials/Organisms/` (`M_PD_Organism`,
`MI_PD_*`, `Textures/`). Exact sizes, triangles, sockets, hinges and parameters: `Saved/Paris/organisms/mesh_table.json`.

| Body | Meshes | One idea |
|---|---|---|
| Nest | `NestBud`, `NestBody` + six `NestFlap`, `NestHusk` | a knot under the street, torn open into a wet funnel, then a dry ring |
| Mother nest | `HeartBody` + `HeartCore` + five `HeartShell`, `HeartHusk` | thick vessels wrung round a cavity; the plates open and show the core |
| Artery | `ArterySegment`, `_B`, `ArteryWeakSpot`, `ArteryStump` | a twisted rope of vessels; the weak spot is a swelling with a star-shaped tear |
| Growth | `Boil`, `Pustules_A/B`, `VeinFan_A/B`, `Skirt_A/B`, `Tendril` | outline for the cover; skirts stand against walls (+X = out of the wall) |

The star-shaped, faintly lit tear means "shoot here": weak spot and boil have it, and the core shows the same light.

## Material
Everything uses `M_PD_Organism` (opaque, two textures). The game sets `Morph`, `Wither`, `GrowIn`, `PulseOrigin` and, for a
flare, `GlowStrength`. Four traps:
- `TipDelay` must stay 0 on artery pieces. Otherwise the two sides of a joint beat at different moments and it opens.
- The artery meshes have no bounds slack along X: a spline mesh stretches the bounds, so slack opens a gap at every joint.
- The plates of the mother nest open past -180 degrees. Scale the number; a quaternion blend takes the short way round.
- `SwellRate` multiplies the time, so changing it makes the beat jump. Change it while `SwellAmount` is near 0.
`GlowStrength` 1 is the faint calm value, about 4 a flare. The colours sit on the instances (the
master keeps older, lighter defaults: always use an `MI_PD_*`) and match the cover's own
colours; the haze of the Paris map lifts them a lot, so judge them there and not on a test map.

Vertex colour: R swell weight, G vessel, B occlusion, A growth order (0 root, 1 tip). UV0 is the texture; UV1 and UV2 hold
the second shape in metres. Unreal stores V as 1 - v and its Y is Blender's -Y; the material turns both back.
Instanced growth: custom data 0 = `GrowIn` (give it 1), custom data 1 = `Wither`. The small pieces share one texture.

**Wet copies (Paris):** `M_PD_OrganismWet` is `M_PD_Organism` with the surface of `Functions/MF_PD_Skin`; `MI_PD_<body>Wet` are copies of the
instances. Same parameters. Bone is asked for by the instance (`BoneFromAlpha` 1), because a mask texture without alpha reads as 1 and turns
the whole body white. `BeatGlow` (0 = off) lets the beat run
along the vessels as light: 0.6 on the root cords. When `MF_PD_Skin` is built again its input and output nodes must stay, or every material that calls it loses its wires.

## Collision and sockets
Convex hulls on the bodies, artery pieces, stump, weak spot and boil. None on flaps, plates, bud and small pieces. Hulls
do not follow `Morph` or the beat. The navmesh effect is the actor's choice.

## Rebuild
1. In `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisOrganisms/`:
   `blender --background --factory-startup --python generate_organisms.py -- NestBody ...` (`--draft` = no textures; run two at
   a time at most), then `python make_atlas.py`, then `validate_organisms.py`. `preview_organisms.py` renders the game view.
2. `bash Source/Tools/ParisMap/organisms/po_run.sh po_import.py` (`PO_ONLY=NestBody,Boil`, `PO_STEPS=textures,meshes`;
   colours only: `PO_STEPS=materials`; bounds only: `PO_STEPS=bounds`). It deletes and imports each mesh again, because importing over a mesh with LODs leaves empty LODs.
3. The master is left alone unless `PO_MASTER=rebuild PO_STEPS=master` is given, in a run of its own.
4. `bash Source/Tools/ParisMap/organisms/po_look.sh` (first with `PO_DRY=1`, which needs no graphics card): hull test, pictures from the game camera in `Saved/Paris/organisms/look/`.
