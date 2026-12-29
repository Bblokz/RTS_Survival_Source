# Paris: Arc de Triomphe and Les Invalides

Two ruined landmarks for the Paris co-op map. Both are capture places: they take shell holes but never collapse.

**Assets:** `/Game/RTS_Survival/Blueprints/Environment/Paris/ArcInvalides/`
(`BP_Paris_*` in the root, then `Meshes`, `Materials`, `Textures`)

| Blueprint | Size (m, N-S x E-W x height) | Notes |
|---|---|---|
| `BP_Paris_ArcDeTriomphe` | 27 x 13 x 27.6, rubble to 34 x 21 | main passage 8.6 m wide, along Y; south-east top corner shot away |
| `BP_Paris_InvalidesDome` | 20 x 26 x 32, rubble to 23 x 28 | columned front to the south; dome broken open to the south-east; not enterable |
| `BP_Paris_InvalidesWing_W`, `_E` | 30 x 7 x 8 | arcade faces the court at yaw 0; one 3 m bay is a gap for infantry |
| `BP_Paris_Inv_*` | small | column drums A/B, headless statues A/B, cannon row, fallen cannons. No health, not a target |

All pivots are at the footprint centre on the ground. Yaw 0 is the map orientation.

## Holes, no collapse
The four landmarks are children of `BP_BerlinRuin_Base` with the shell-hole component ([BerlinRuinKit.md](BerlinRuinKit.md)).
`SinkOnDeath` is off, so the shared death graph does nothing: at zero health the landmark stays, solid, and takes no new holes.
Stone and lead get holes; rubble and gold leaf do not. Health: 40,000 (Arc, dome), 18,000 (wings).

## Navigation
The meshes do not touch the navmesh. `NavBlock_NN` boxes block it: four piers and the fallen corner at the Arc, the whole
church block, each standing wall run of the wings. To change them, edit `nav_box` calls in the generator, not the Blueprint.

## Materials
`M_ParisStone` has the graph of `M_BerlinRuin` with limestone textures (the Berlin master has its red-brick textures built
in, so an instance was not possible). Vertex colour: R soot, G lost facing, B dust. Instances: `MI_ParisStone_Wall`,
`_Lead`, `_Rubble`, and `_Holes` versions for wall and lead. Gold and bronze are instances of `M_BG_BronzePatina`.

## Rebuild
1. Textures: `python Source/Tools/ParisMap/arcinvalides/pai_textures_gen.py`
2. Models: run `gen_arc.py` and `gen_invalides.py` in
   `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisArcInvalides/` with Blender, then
   `validate_arcinvalides.py`. `preview.py` renders game-camera pictures.
   After the Invalides props: `blender -b SM_Paris_Inv_Props.blend --python statue_uv.py -- <FBX folder> --save`. It lays the picture flat on
   every triangle of the columns and statues; without it the picture is drawn out up to 2 to 1.
3. Import: `run_locked.py ue <owner> --debuggame -- sh Source/Tools/ParisMap/arcinvalides/pai_ue.sh <log>`. Part runs:
   `PAI_STEPS=materials`, `metals`, `meshes` or `blueprints`; some meshes: `PAI_ONLY=ArcDeTriomphe,Inv_Statue` (parts of names). Saves fail (error 32)
   while another editor has the mesh loaded: check for `PAI RESULT OK` and run it again.
4. Test: `run_locked.py gpu <owner> --debuggame -- sh .../pai_test.sh <log>` (pictures, navigation, holes, zero health).
   Without pictures, in the `ue` lane: add `PAI_PICS=0 PAI_ARGS=-nullrhi`.
5. Placement: `pai_placement.py` writes `Saved/Paris/arcinvalides/placement.json`.
