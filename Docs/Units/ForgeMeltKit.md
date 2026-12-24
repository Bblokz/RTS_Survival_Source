# Forge melt channels: kit specification

The contract between the code and the meshes of the melt channels and the Tipping Stair, for the
[Forge base](SovietForgeBase.md). Written 2026-12-23. Change a number here first, then in `ForgeMeltTypes.h` and
`_AssetSource/ForgeMelt/kit_spec.py`. Numbers are starting values.

- Code: `RTS_Survival/Buildings/ForgeMelt/`. Assets: `/Game/RTS_Survival/Blueprints/Buildings/ForgeMelt/`
  (`Meshes`, `Materials`, `Textures`, `DA_ForgeMeltPieceSet`). Sources: `_AssetSource/ForgeMelt/`.
- Look: `Saved/Concepts/SovietForgeBase/renders_lift/05_tipping_stair.png` and `renders_melt/01`, `02`.

## Rules of the system

1. The channels form a tree. Its root is the foundry's tap. There are no loops and channels never cross.
2. Channels only meet at round pools. Joining a channel halfway puts a pool there.
3. Metal never rises, except on a stair. A stair is a straight channel of its own between two pools.
4. A flow channel lies on the ground, or level on piers over a dip.
5. Ground channels and stairs block vehicles and infantry. Lids and channels high on piers do not.
6. The navmesh is `DynamicModifiersOnly`: only nav modifiers change it in play, collision does not.

## Conventions

Centimetres. Mesh +X runs downstream, +Y to the right. **Z 0 of every channel piece is the bed level** given by the planner;
on flat ground that is the ground. Strip pieces ("Spline") run from X 0 to X 400, have at least 8 equal cuts along X, no end
faces, and matching ends. Meshes have no collision; code adds it.

| Dimension | Value |
|---|---|
| Trough: outer half width / inner half width | 250 / 170 |
| Rim top / surface of the metal | 60 / 42 |
| Ground trough: foundation goes down to | -120, half width 270 |
| Raised trough: underside, half width | -70, 210 |
| Piece length / pier spacing | 400 / 800 |
| Smallest bend radius | 1200 |
| Bed above the ground: ground trough up to, raised above that, at most | 60, 1200 |
| Clear height for vehicles below a raised trough | 450 (bed at least 520 above the ground) |
| Pool: outer / inner radius, rim top, metal | 360 / 300, 70, 42 |
| Pool: arm starts at this distance from its centre | 360 |
| Lid: deck top, half width of deck, foot of ramps, length | 74, 260, at +-720 from the centre line, 800 |
| Stair: step spacing / smallest / largest rise per step | 280 / 15 / 120 |
| Stair: base half width, base goes down to | 310, -400 |
| Repairable section of a flow channel | about 800 |

## Vertex colours and UVs

- R = soot and scorch (0 clean, 1 black). G = heat stain near the metal (0 none, 1 strong). B = 1 on worn edges.
  Linear values, default (0, 0, 0).
- UV0 is in world size, 1 unit = 200 cm, for concrete, lining and steel. `Hazard`: U 1 unit = 200 cm, V 0 to 1 across the band.
- Melt surfaces: U 0 to 1 downstream over the piece (0 to 1 per 400 cm for strips; radial pieces use X), V 0 to 1 across.

## Material slots (the slot name is the asset name)

`MI_ForgeMelt_Concrete`, `MI_ForgeMelt_Lining` (dark fire brick), `MI_ForgeMelt_Steel` (dark cast steel),
`MI_ForgeMelt_Oxide` (red-brown paint), `MI_ForgeMelt_Hazard`, `MI_ForgeMelt_Chrome` (rams), `MI_ForgeMelt_Melt`.
Preview: `MI_ForgeMelt_Preview_Planned` (light blue), `MI_ForgeMelt_Preview_Refused` (red).

`MI_ForgeMelt_Melt` reads heat at the start (index 0) and heat at the end (index 1) of the piece from custom data and blends
along U: 1 glows and flows downstream, 0 is hard dark steel. Spline meshes use custom primitive data, instances use
per-instance custom data; the material adds the two.
The front lies where heat passes 0.5 and values outside 0 to 1 are allowed. With the front at share `f` of a piece: start
`0.5 + 5 f`, end `0.5 - 5 (1 - f)`. `FoundryTap`, `MouldInlet`, `StairFoot` and `StairHead` have a melt slot too and need the
same two numbers, or their metal stays cold.

## Pieces (`SM_ForgeMelt_<name>`)

| Piece | Kind | Maker | What it is |
|---|---|---|---|
| `Trough_400` | Spline | 1 | Ground trough: concrete foundation, lining, steel rim |
| `TroughRaised_400` | Spline | 1 | Same trough inside, steel and concrete beam below |
| `Melt_400` | Spline | 1 | Only the metal surface, half width 172 at Z 42 |
| `TroughJoint` | Instance | 1 | Steel band round the rim, hides a seam between two strips; 40 long, centred on X 0 |
| `TroughEnd` | Instance | 1 | Closed end of an open channel, X 0 to 80 |
| `TroughCutEnd_A`, `_B` | Instance | 1 | Ragged broken end, X 0 to 150 |
| `TroughDebris_A`, `_B` | Instance | 1 | Lumps, bent steel and hard metal for a destroyed stretch, centred, 500 long |
| `PierHead` | Instance | 1 | Cap below the raised trough; Z 0 = bed level, underside at -130 |
| `PierShaft_400` | Instance | 1 | Shaft from Z 0 down to -400; code scales it in Z |
| `PierFoot` | Instance | 1 | Footing; Z 0 = ground, sinks to -80 |
| `PoolBase` | Instance | 2 | Round base and floor, down to -120, without rim or metal |
| `PoolRim_15` | Instance | 2 | Rim over 15 degrees, centred on +X, origin in the pool centre |
| `PoolMouth` | Instance | 2 | Opening for one arm along +X, origin in the pool centre, joins the trough at X 360; its jaws cover 36 degrees to each side |
| `PoolMelt` | Instance | 2 | Round metal surface, radius 302 |
| `PoolPier` | Instance | 2 | Thick column for a raised pool: head at Z -120, shaft down to -520; code scales it in Z |
| `GateFrame` | Instance | 2 | Frame across a trough with winch, centred on X 0, 90 thick |
| `GateLeaf` | Instance | 2 | Sliding plate in the frame, origin at the bed level when closed; opens 110 up |
| `FoundryTap` | Instance | 2 | Spout where the tree starts: +X downstream, joins a trough at X 0, body from X -500 |
| `MouldInlet` | Instance | 2 | Spout that ends a channel over a casting bed: starts at X 0, 260 long |
| `Lid_400` | Spline | 2 | Steel deck over the trough with ramps on both sides, ramps go down to Z -40 |
| `LidEnd` | Instance | 2 | Closes the open side of a lid; X 0 to 50, deck side at X 0 |
| `StairBase_280` | Instance | 3 | One step: stepped concrete base and two guide posts. X -140 to 140, Z 0 = level of this step |
| `StairBasin` | Instance | 3 | Moving basin at rest. **Origin on the tipping hinge at the pouring lip**: X -250 to 0 |
| `StairBasinMelt` | Instance | 3 | Metal in the basin, same origin |
| `StairRam` | Instance | 3 | Moving rod of the rams of one step (left and right), Z 0 to 100; code scales it in Z |
| `StairPour` | Instance | 3 | Falling metal from (0,0,0) to (60,0,-100); code scales it |
| `StairPipe_280` | Instance | 3 | Oil pipes along one step, beside it on +Y; X -140 to 140, follows the slope through a shear by code (pitch) |
| `StairFoot` | Instance | 3 | Lip from the foot pool to the first step: X 0 to 120 |
| `StairHead` | Instance | 3 | Chute from the last basin into the head pool: X 0 to 160 |
| `StairPump` | Instance | 3 | Oil pump house, about 460 x 300 x 380, pipes leave on -Y |
| `StairBaseBroken` | Instance | 3 | Destroyed step, same space as the base |
| `StairBasinBroken` | Instance | 3 | Bent basin lying on it, same space as the base |
| `StairPumpBroken` | Instance | 3 | Burnt-out pump house |

Budget: strips under 700 triangles, details under 1500, pump and tap under 3500; LOD1 about 45 percent, LOD2 about 15.
**The game camera mostly shows LOD1**, so LOD1 has to keep the shape.

## Stair layout

A stair has N steps with spacing 280 along a straight line. With the foot pool's centre at 0: `StairFoot` starts at 360, the centre
of step i is at 360 + 120 + 140 + 280 * i, `StairHead` starts after the last step and ends at the head pool's rim. So
stair length between pool centres = 360 + 120 + 280 * N + 160 + 360 = 1000 + 280 * N.
Step i (from 0) has level `foot bed + rise * i`; the head pool's bed is `foot bed + rise * N`. At rest a basin's hinge is at the
step's centre + (125, 0, 40). To pour, a basin rises by (rise + 90), tips 30 degrees over its hinge into the next one, tips back and
sinks. Even and odd steps take turns; one full cycle takes 6 seconds.

- Ram: starts at (125, 0, -60) from the step's centre, Z scale (100 + lift) / 100.
- Pour: at the lifted hinge, not tilted, scale (1.35, 1, 1.18); at the last basin Z 1.04. At the foot: from (118, 0, 42), scale
  (1.4, 1, 0.29).
- An empty basin shows its metal 14 lower. Ground may reach at most 8 over a step's level, or soil shows in empty basins.
- The pump house stands 503 from the centre line, so that its pipes meet those of the stair.

These numbers were tested on the meshes for rises from 15 to 120 (`_AssetSource/ForgeMelt/check/part3_all.sh`).

## Where a stair can start

The first step has the foot pool's level, so the ground may rise at most 8 over that level until 760 from the pool's centre.

- **Tap:** its bed stands 100 over the ground (`ForgeMeltKit::TapLift`), and a channel of at least 1000 comes first. A slope that
  starts right at the tap may be up to about 6 percent. A steeper hill farther away is fine.
- **Pool on the ground:** cannot start a stair on ground that rises right behind it (more than about 1 percent). The line is
  refused as `TooSteep`; draw some flat ground first. Hiding soil in the first basin would lift this limit, see
  `StartStepAllowance` in `ForgeMeltRouteGround.cpp`.
- **Soil in empty channels:** a bed keeps out of the soil where it can choose (`WantedSink`). On rough ground soil can still show
  on about 1 percent of the floor until the metal covers it.
- **Fewer, longer stairs on long slopes:** raise `LookAhead` in `ForgeMeltRouteStairs.cpp`. On 5 percent a two-step stair comes
  about every 30 m now, every 39 m with 3000, every 48 m with 4000, but channels then stand higher on piers.

## Trying it out

Needs a non-shipping build that contains the code (DebugGame was built on 2026-12-24, Development not yet). Console: `RTS.ForgeMelt.Draw` (mouse tool), `RTS.ForgeMelt.ShowSample X Y [planned] [broken] [full]`,
`RTS.ForgeMelt.Clear`. Keys of the mouse tool:

| Key | Does |
|---|---|
| Click | Places the tap, then the start and the corners of a line |
| Wheel or R | Turns the tap |
| Double click or Enter | Builds the line |
| Right click or Esc | Cancels |
| M | Line ends open or in a mould |
| X | Destroys or repairs the part under the mouse |
| G | Opens or closes the gate |

Tests: `Source/Tools/ForgeMelt/run_forge_melt_tests.ps1 [-Configuration DebugGame]`.

## Scope of the first stage

In: planner, tree, flow, breaking and repairing by code, lids, blocked-path warning, display, animation, navigation, vehicle ramps,
a mouse tool to draw channels for testing, tests. Not in: the foundry building, casting and Quench, prices and build menu,
damage from weapons, co-op.
