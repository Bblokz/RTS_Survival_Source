# Shield rail: track kit specification

The contract between the track code and the track meshes for the [rail base](SovietShieldRailBase.md). Written 2026-12-23.
Change a number here first, then in both places. Numbers are starting values.

## Conventions

- Centimetres. Mesh +X runs along the track, +Y to the right, Z 0 is the ground. Repeating meshes start at X 0. Sleepers are
  never baked into a 400 piece, because 400 is not a multiple of their spacing.
- The look is the approved sketches: `Saved/Concepts/SovietShieldBase/renders_rail/` and `renders_aux/`.
- Everything is visual only: no collision, no navigation, no overlap events. Clicking and damage are handled by code.
- A cut on the exact section where a link joins the loop also takes the island's route, like a cut on the link.

State on 2026-12-23: stage one is built; with snapped plates, obstacles and concrete platforms its 39 tests pass (DebugGame). Ten regions take 10 ms to plan and 3 ms to
lay out. Look at it in any map with `RTS.ShieldRail.ShowSampleBase X Y [whole] [planned] [second] [clear]` (not in Shipping);
it puts rocks and sandbag walls in the way, `clear` leaves them out.

Assets: `/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/`. Code: `RTS_Survival/Buildings/ShieldRail/`.

| Dimension | Value |
|---|---|
| Gauge, between rail centres | 300 |
| Rail width / top height | 26 / 40 |
| Sleeper length x width, top height | 460 x 66, 18 |
| Sleeper spacing | 160 |
| Ballast width at ground / at top, top height | 680 / 540, 10 |
| Smallest bend radius (centre line) | 1200 |
| Steepest track | 6 degrees |
| Length of one repeating piece | 400 |
| Repairable stretch | 800 |

**Why 300 cm:** the construction crane stands on a base of about 9 x 8.5 m, and the approved sketches use this width.
The game's other track is 152 to 185 cm wide. The Cold Mortar carriage runs on 152 cm, so its gun can be reused but it
needs new bogies. The cargo train is only a source for the car-following code.

**Platforms** are made to size in code, because a region can have any size (`ShieldRailPlateMesh`, shown by
`AShieldRailPlateActor`). They match the plates under the Soviet barracks and war factory:

- Material: `MI_ShieldRail_PlateTop` and `_PlateKerb` (since 2026-12-29 on `M_ShieldRail_Trim`, see Look), seamless: concrete in 3 m fields and a worn yellow and
  black kerb (50 cm stripes, 30 wide, 10 high). The stripes also run down the outside. The sides below reuse `MI_RusFootprint_Side`.
- No kerb where track comes in (660 wide, it ends in the blocks of `PlatformEntry`), nor where two plates touch.
- Sources: `_AssetSource/ShieldRail/paint_plates.py`, then `ue_make_plates.py`. Sizes in the painter and in
  `ShieldRailPlateMesh.cpp` must stay equal.
- Corners are cut by 300, and the kerb follows the cut. A corner stays square when a second plate or incoming track is
  nearer than that. Planning still counts the whole rectangle as platform.
- Not there yet: a gap for vehicles that leave a building, and a preview look.

## Why layers and not whole track tiles

Track meets at any angle, so fixed curve and switch tiles would not cover it. Track is laid in layers instead: ballast,
sleepers, rails, details. A junction is several routes through one point, and each layer is resolved on its own.

- **Straights:** instances. **Bends:** spline meshes, points evenly spaced, about one piece length apart (owner's rule).
- **Ballast** uses a world-aligned material, so overlapping beds in a junction show no seam. Each route gets a small
  height offset against flicker.
- **Sleepers** are instances. In a junction the main route keeps its sleepers and takes longer ones that also carry the
  branch. The branch gets its own sleepers only where it has left the main route.
- **Rails** are spline meshes per route. A frog piece covers each point where two rails cross.

## Pieces

Names start with `SM_ShieldRail_`. "Spline" means the mesh must bend: enough cross cuts along X and matching ends.

| Piece | Kind | What it is |
|---|---|---|
| `Bed_400` | Spline | Gravel bed |
| `BedEnd` | Instance | Rounded gravel end for a dead end |
| `BedPaved_400` | Spline | Concrete plates between and beside the rails, sloped sides: vehicle crossings and training exits |
| `BedPavedEnd` | Instance | Transition from plates to gravel |
| `BedSlab_400` | Spline | Track set in a platform: shallow concrete strip |
| `PlatformEntry` | Instance | Concrete threshold where track runs onto a platform |
| `Embankment_400` | Spline | Side slopes for raised track, 100 high, stretched in Z |
| `EmbankmentWall_400` | Spline | Concrete retaining version for tight places |
| `RailPair_400` | Spline | Both rails, for plain track |
| `RailSingle_400` | Spline | One rail, for junctions |
| `Sleeper_460_A/B/C` | Instance | Three worn versions |
| `Sleeper_560/_660/_760/_860` | Instance | Long sleepers for junctions |
| `TiePlate` | Instance | Steel plate and bolts under a rail |
| `JointBar` | Instance | Bolted joint between rail lengths |
| `Frog`, `Frog_45`, `Frog_30`, `Frog_20` | Instance | Crossing plate for acute angles of 60 to 90, 35 to 60, 22 to 35 and 15 to 22 degrees; +X halves the angle |
| `GuardRail_300` | Instance | Short inner rail beside a frog |
| `SwitchStand` | Instance | Lever, rod and lamp beside a switch |
| `BufferStop` | Instance | Timber and steel stop, painted stripes |
| `CutEnd_A/B` | Instance | Broken end: bent rails, splintered sleepers |
| `CutDebris_A/B` | Instance | Thrown sleepers, rail scraps, scorched gravel for a cut stretch |
| `Signal` | Instance | Small lamp post for junctions |

Materials: reuse the game's Soviet concrete (`M_RusFootprint` family), wood and steel. New ones: world-aligned gravel bed,
rail steel with a shiny running top, and one translucent preview material with a colour parameter (amber planned, red
cut or refused). It must work on spline meshes and on instances.

Budget per piece: spline pieces under 600 triangles, sleepers under 60, details under 1500. LODs or Nanite as the
neighbouring Soviet base meshes do it; spline meshes need normal LODs.

## Look (2026-12-29)

The rail materials got new masters with real metal, varied roughness and corrected normal maps. The old masters
(`M_ShieldRail_Steel`, `_Concrete`, `_Gravel`, `_Wood`, `_Team`) are unchanged and no longer used by the instances below.

| New master | Instances (`MI_ShieldRail_`) | Textures (`T_ShieldRail_`) |
|---|---|---|
| `M_ShieldRail_Metal` | `Steel`, `Rail`, `DropYellow`, `DerrickYellow`, `Team` | `Steel`, `Rail` or `Paint`: `_BC`, `_N`, `_ORM` |
| `M_ShieldRail_Trim` | `Plates`, `Wall`, `PlateTop`, `PlateKerb` | `Trim`, `Wall`, `PlateTopWorn`, `PlateKerbWorn`: `_BC`, `_N`, `_ORM` |
| `M_ShieldRail_Ballast` | `Gravel` | `Ballast_BC`, `_N` |
| `M_ShieldRail_Timber` | `Wood` | `Timber_BC`, `_N` |

- `MI_ShieldRail_Plates` is a **concrete** trim sheet with painted steel bands, not steel plate. Its bands are those of `kit_spec.py`.
- `MI_ShieldRail_Rail` is new and sits on `RailPair_400` and `RailSingle_400`. Its picture is made for the 73 cm round the
  rail profile (`TilingV` 5.48), so only the running surface is bright. Other profiles must use `MI_ShieldRail_Steel`.
- Base colour alpha of `Steel`, `Paint` and `Rail` tells where `Tint` works, so chips and rust keep their own colour.
  Old `Tint` values give about the old colour. In `Ballast` and `Timber` that alpha is the roughness.
- Steel is one calm grey-brown oxide coat with small bare spots (base colour .15 to .215, metallic 1, roughness about .6). Smoother bare spots
  (.35) mirror the bright sky and turn into white blotches; a darker colour does not cure that. Large spots look like granite.
- `ue_look.py` says `FAILED, not saved: ...` when another editor holds a file. Run the step again.
- Vertex colour R = rubbed by wheels, G = dirt. On timber, G below 1 means tar: darker and glossier.
- `WorldVariation` on the metal master varies tone over the map. Only for things that never move: on a car it would swim.
- Ballast stays world aligned, so junctions show no seam. Rust beside the rails and oil in the middle come from the UV of the beds.
- `never_stream` is set on the `Ballast`, `Paint` and `Rail` textures (about 31 MB in all): no density is stored for them, so the streamer
  picks mips that are too low. Set it again with step `stay` of `ue_look.py`.
- Picture scripts: start the editor with `-NoTextureStreaming`. `r.TextureStreaming 0` inside the script can leave a texture stuck at 64 px
  for the whole run (blurred ballast, 2026-12-29).
- Every sleeper takes its own stretch of plank and tone from `PerInstanceRandom`. Only the planks shift (U below .5), not the end grain.

**Build again** (sources in `_AssetSource/ShieldRail/Look/track/`): `python metal.py`, `stone.py`, `wood.py` paint the textures;
`check_maps.py` prints the normal-map numbers; `ue_run.sh ue_look.py <steps>` (through `run_locked.py`) imports and builds.
Steps: `textures`, `stay`, `masters`, `switch`, `check`, `users` (lists child instances). A second argument `1` gives the four new masters a new graph in place; they are live,
so change values on the instances instead, or patch the graph step by step as `patch` does. `preview.py` shows the textures on the kit meshes in Blender, without the graphics card.
Checks: `Saved/ShieldRailPbr/track/checks.md`. Pixel instructions went from 306-331 to 325-355, samplers from 4-7 to 5-7.

**Traps:** `ue_make_plates.py` sets `PlateTop` and `PlateKerb` back to `M_RusFootprint` with the old textures, whose normal maps
were upside down (`paint_plates.py` wrote green for OpenGL). After it, run `ue_look.py` with `switch`. The same goes for
`ue_import_kit.py` when it makes the rail meshes or materials again.

## Fitting rules found while building

- Origins: strip pieces, `BedEnd`, `BedPavedEnd` and `CutEnd` start at X 0; `CutDebris`, sleepers and frogs are centred;
  `PlatformEntry` has Z 0 on the platform top and its ground side on -X.
- No strip piece crosses from a straight into an arc. Arc tangent length is `4 * R * tan(angle / 4)`.
- `CutEnd` brings its own ragged gravel, so the normal bed is left out in a cut.
- Two rails never lie on top of each other: a bend's rail starts one rail width beside the rail that is already there.
- The preview has four materials: planned and refused, each for the bed and for the track on it.
- **Platform corners need a chamfer** (built: 300) of at least 285 cm for a loop with its centre line at 450 cm and a 1200 cm bend;
  130 cm clears the sleepers but not the gravel. Neighbouring platforms should share at least 1500 cm of edge, or the loop
  can get a bend that is too tight (flagged, not refused yet).
- Ground height inside a platform must be the platform top.
- Still missing: a tapered switch blade where a bend's rail begins, and a rule for the switch stand beside a platform.

Assets: `/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/`, sources `_AssetSource/ShieldRail/`. Tests:
`Tools/ShieldRail/run_shield_rail_tests.ps1 -Configuration DebugGame`.

## Code parts, first stage

1. **Network:** nodes and stretches; add, split, remove, join; cut and repair per 800 cm; "is there a route to the HQ".
2. **Paths:** smooth a dragged or given line into straights and arcs with the smallest radius; report where it fails and why.
3. **Layout:** network in, list of pieces with transforms out. Pure function: the same input gives the same output, and
   an added stretch only changes the pieces near it.
4. **Track actor:** shows a layout with instances and spline meshes; planned, built and cut looks. Meshes come from one
   data asset, and missing meshes fall back to engine shapes.
5. **Generators:** loop round a set of regions, with fallback to fewer sides; link from an island to the network, round
   obstacles.
6. **Obstacles:** `ShieldRailObstacles::AddFromWorld` collects what stands on the map into the terrain, once per preview.
   `ShieldRailDetour` bends a curve round it; dragged track, links and loop sides all use it.
7. **Plates:** snaps a new plate to an island; plates that touch share their entries (`ShieldRailPlates`). `AShieldRailPlateActor`
   shows them; give it all regions after every change.

Not in the first stage: faction, build menu, prices, rail cars, damage, co-op messages. The network result must be plain
data, so a host can send it later.
