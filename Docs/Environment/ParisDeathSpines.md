# Paris: the spines of the Purple Death (meshes and movement)

What breaks out of the street when the Purple Death attacks, and what it leaves behind. This page is the art; when a spine grows
and whom it hits is in [ParisPurpleDeath.md](ParisPurpleDeath.md). The nests and arteries are in [ParisOrganisms.md](ParisOrganisms.md).

**Assets:** `/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_*`; materials in `Materials/Organisms/` (`M_PD_Spine`, `MI_PD_*`), movement in
`Materials/Functions/` (`MF_PD_SpinePose`, `MF_PD_SpineTurn`).

| Body | Meshes | One idea |
|---|---|---|
| Lancet | `Lancet_A/B/C` | a ring of claws, like a rib cage that closes |
| Tusk | `Tusk`, `TuskStump` | one heavy leaning wedge of ridged horn |
| Scythe | `Scythe`, `ScytheStump` | two long bones with sinew between them and a blade; sweeps low from -60 to +60 degrees round +X |
| Quill | `Quill`, `QuillStump`, `Needle`, `NeedleStuck` | a bent mast with clumps of banded quills; throws towards +X |
| Bulge | `Bulge_S`, `Bulge_L` | skin of the growth over what comes: a low ring that runs into the cover in strands, and 4 or 5 flaps that tear open and fold back. S for the lancet, L for the rest |
| Root cord | `RootCord`, `RootCord_B`, `RootKnot` | spline pieces from nest to spine; a knot hides each open end (the cord enters it from -X). On `M_PD_OrganismWet`; `BeatGlow` runs the beat along the cord as light while the game sets `GlowStrength` to 1.6 or more |
| Mound | `Swallowed_Light/Medium/Heavy` | a tank that is half drowned: gun, bow and tracks still bare steel, the rear gone under skin. On `M_PD_Spine` without movement (`Wither` works; it has no `Morph`) |

Pivots lie on the ground in the middle of the foot, +X is forward. z = 0 of a cord piece is the ground too: lay the spline on the street, not above it.

## How they move
No skeletons. Each mesh has a small picture, `T_PD_<Name>_Pose`: one row per frame (30 a second), one column per place on the body. `UV1.x` of a vertex is its
column number (0 to 47), and the material turns and moves the vertex as that column says. The game sets one number, the frame:

- **Instances:** custom data 0 = `PoseFrame`, 1 = `Wither` (1 = dead and dry), 2 = a second frame, 3 = how much of it (0 to 1). An instance with two floats works as before.
- The clips since 29 Dec are written by `Source/Tools/PurpleDeathGrowth/spines/moves.py` on top of those of `spine_clips.py`. The code has the same numbers in
  `PurpleDeathSpineFrames` (`PurpleDeathSpine.h`): change both. The test `StrikeShows` reads the pictures and fails when they differ.
- The stumps start (frame 0) exactly as the last frame of Die lies.

| Kind | Warning | Strike | After |
|---|---|---|---|
| Lancet | the tips prick through the street during the bulge | the claws slam shut over the place | they grip and tighten for 2.9 s, then pull back |
| Tusk | three thrusts from below on the three knocks of the sound | breaks out, heaves up under the hull | grinds round for 5 s, sinks |
| Scythe | turns to its victim, draws back low | sweeps from -68 to +58 degrees beside the aim; root first, blade last | swings past, settles |
| Quill | turns, crouches, shakes | rears and throws, needles leave its head | kicks back, nods, stands up |

- **Between attacks** (each PC for itself, nothing is sent): an idle of 8 s, turning to the nearest unit (scythe 22 m, quill 42 m), a flinch when it is hit
  (at most one a second, never during an attack). `FPurpleDeathSpineMotion`.
- **Blends:** 0.3 s from idle into the attack, 0.25 s from any pose into death.
- **Damage follows the picture:** the blade hurts each unit when it passes it (1.3 to 1.6 s after the start of the attack; straight ahead 1.4 s as before), a needle when it arrives
  (60 m/s, up to 0.6 s). Who can be hit, how hard and how often is unchanged.

## Traps
- The pose pictures must stay HDR, without mips, without streaming and clamped. The meshes need full-precision UVs.
- The bounds have room for every pose. A new clip that reaches further needs a new import, or the spine disappears at the edge of the screen.
- No distance fields: a frozen one would shade the wrong place. Hulls (Scythe 5, Quill 2, Tusk 1) stand in the idle pose and do not follow the movement.
- `TipDelay` stays 0 on the cord, and it has no room in its bounds along X (same reasons as the arteries).
- The alpha of the mask says where bone is, and `MF_PD_Skin` shows it only with `BoneFromAlpha` = 1 on the instance (all of `M_PD_Spine`'s have it). On the mounds
  that alpha is bare steel: `HornDark`, `HornPale` and `HornRough` of the instance make the difference.
- **A function that is built again cuts the wires of every material that calls it** (its pins get new ids), without an error in a run without the graphics card; the game then
  shows default grey. After any save of `MF_PD_Skin`, `MF_PD_SpinePose` or `MF_PD_SpineTurn`: rebuild `M_PD_Spine`, then `sp_wiring.py` and `compile`.
- The fibres in the skin run along the path of a body. On a flat plate that gives parallel ribs, so the swallowed tanks use wandering folds instead (`wreck` in `generate_spines.py`).
- The light in the cracks of the broken ground (`UseCrackLight`, `CrackGlow`; only on `MI_PD_Bulge_L`) is added by `Source/Tools/PurpleDeathGrowth/build_crack_light.py`. An import of `M_PD_Spine` or `Bulge_L` clears it;
  `sp_run.sh` then runs that script by itself. Its map follows the seams of `Bulge_L`: with another seed, flap count or size, draw it again (`crack_map.py`).
- A save fails while any running game has the asset loaded ("unable to move" in the log). The old file stays; repeat the import when that game has ended.
- Needles are thinner than a pixel from 40 m. The vertex shader makes them thicker with the distance (`Widen`), but only columns above `WidenFrom` (quill 23.5; 1000 = off).

## Rebuild
**Only the movement:** `python moves.py`, then `bash apply_moves.sh apply verify compile` in `Source/Tools/PurpleDeathGrowth/spines/`. `plot_moves.py side|game new <png> Scythe:204 Quill:206` draws frames
without Unreal. An import with `sp_import.py` (below) brings the older clips back: run `apply_moves.sh` after it.
**See it attack:** `bash film.sh all gpu` (or one kind; `null` for a dry run) films real spines in Coop_Paris: near and low, then from the camera of a match. One place in the queue for the
graphics card, about 25 minutes for all four. Places, times and cameras are in `film.py`. `edge_scythe` and `edge_quill` film an attack with the foot outside the picture (is the box of the mesh large enough?). In such a script `hold <tag>` stops a unit from shooting, `hold *` all tanks and squads: gun smoke hides the blow. `mend <tag>` heals a squad, `look <player> <x> <y> <radius>` logs which soldiers stand or lie (also on a guest), `falls 1` logs which way the dead went.
The game compiles a material when it is first drawn and shows a grey one until then, so every film begins with an attack that is not filmed.

1. In `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisDeathSpines/`: `blender -b --factory-startup --python generate_spines.py -- Scythe Quill ...`
   (`--draft` = no textures; the stumps need their parent built first), then `validate_spines.py`. `preview_spines.py` renders any frame from the game camera.
2. `bash Source/Tools/ParisMap/spines/sp_run.sh sp_import.py sp_wiring.py sp_check.py compile` (`SP_ONLY=Scythe`, `SP_STEPS=textures,materials,meshes`). It deletes and imports each mesh again.
   `compile` (own log per run: `compile_<number>.log`) compiles all materials here for SM6 without the graphics card; its last line must be `COMPILE_OK`.
   `M_PD_Spine` is left alone unless `SP_MASTER=rebuild SP_STEPS=master` is given, in a run of its own.
3. `SP_TAG=x SP_SHOTS=scythe_cut,kinds bash Source/Tools/ParisMap/spines/sp_look.sh`: every phase from the game camera, in `Saved/Paris/death2/models/look/`.
