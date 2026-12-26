# Shield rail base: plates that connect the railway to the building

**Design only, nothing is built.** Written 2026-12-24.
Pictures: `Saved/Concepts/ShieldRailPlates/` (`overview.png`, `track_shapes.png`, and per building `*_plate.png` and `*_close.png`).
How the base works today: [ShieldRailBuilt](ShieldRailBuilt.md), [ShieldRailTrackKit](ShieldRailTrackKit.md), [ShieldRailHQ](ShieldRailHQ.md).

All sizes are in centimetres in the building's own Unreal axes, unless a metre sign follows. "Track line" is the middle between the rails.

## The idea in short

- Today every plate already has a closed side that is 9.6 m deep, the strip. Only islands use it. In the HQ group it lies empty and
  the loop runs outside the plate.
- New: the track runs **over** that strip, set in the concrete, right past the wall. What stands between track and wall makes it look
  right: a dock, a crane that already stands there, or a grate pit.
- Two track shapes and three connection types cover all nine buildings.
- No design here drives a car into a building; only the HQ does that. A car is 5.3 m wide. The one gate that is wide enough is the
  tank gate of the factory, and that must stay free. The tunnel of the research centre is 2.5 m wide, the passage under the ore bins of the
  refinery 4.5 m.

## Two track shapes

| | Line | Spur |
|---|---|---|
| What | One side of the loop is pulled in over the plate | A dead end that leaves the loop at a right angle and ends at a buffer stop |
| Used by | Barracks, research, assembly yard, construction crane, mortar, air drop, fuel | Factory, refinery |
| New junction | None | One, with a single bend |
| Room needed | Loop at least 24 m across (two bends of 12 m) | 7.5 m of plate for the bend, then 5 to 10 m straight |
| Waiting wagon | Blocks that side of the loop. Other cars go round the other way | Blocks nothing |
| On an island | The link enters at one end of the strip and stops at a buffer stop | The link comes in straight and stops at the same buffer stop |

`track_shapes.png` shows both, and an island.

## Three connection types

| Type | What you see | Why it looks natural |
|---|---|---|
| **Dock** | Concrete platform 1.1 m high along the wall, hazard edge, red and white board, small roof, stairs | A wagon stops, people carry goods in. The car deck is 1.30 m high, so goods move level |
| **Crane bay** | Track inside the reach of the building's own crane, with painted pads | The crane had nothing to lift from; now it has a wagon |
| **Grate pit** | Steel grate between the rails, covered belt up to the bins | Ore falls through the floor of the wagon and goes up the belt |

Every type has a **painted yellow pad**. It marks the free spot that belongs to the connection point (see below).

## The nine buildings

"Plate" is length along X by length along Y.

| Building | Type | Strip side | Track line | Plate now | Plate new | Unit exit |
|---|---|---|---|---|---|---|
| Barracks | Dock | -Y (now -X) | y -850 | 25.6 x 16.0 m | 19.5 x 26.0 m | +X, free |
| Factory | Crane bay | -Y (now -X) | x 1225, ends y -1160 | 37.1 x 36.6 m | 31.5 x 42.7 m | +X, free |
| Refinery | Grate pit | -Y (same) | x 1125, ends y -400 | 49.6 x 34.8 m | same | Harvesters on +Y, free |
| Research centre | Dock | +X (now -Y) | x 1785 | 35.9 x 42.4 m | 42.9 x 36.3 m | none |
| Assembly yard | Dock | -Y (now -X) | y -1905 | 57.1 x 39.5 m | 51.0 x 45.3 m | +X ramp, free |
| Construction crane | Crane bay | +X (now -Y) | x 950 | 20.0 x 30.1 m | 26.0 x 24.0 m | none |
| Cold mortar | Dock | -Y (same) | y -955 | 29.3 x 24.2 m | 29.3 x 26.1 m | none |
| Air drop field | Dock | -Y (same) | y -1455 | 47.0 x 34.2 m | 47.0 x 35.1 m | +X of the pad, free |
| Fuel depot | Crane bay | -X (same) | x -1700 | 34.1 x 31.0 m | 35.0 x 31.0 m | Trucks on +X, free |

Other plates can snap to every side except the strip side. A side with a unit exit also needs a free forecourt, as today.

### 1. Factory: crane bay, spur

- **Enters** over the -Y edge at x 1225. **Ends** at a buffer stop just in front of the crane tower (its foot starts at y -950).
- **Why there:** the roof crane already lifts guns out of a parked lorry at (1160, -1200). That spot is a flat pad only 12 cm high.
  The guns lie at height 132 on the lorry; the deck of the rail car is at 130. The wagon takes the place of the lorry and the crane
  animation still fits: its hook comes down at (1216, -1415), on the wagon.
- **Change:** hide the lorry, its load and its turret on rail plates. The +X margin grows from 350 to 402 so the corner can stay cut.
- **Watch:** the spot is tight. If the track ended 80 cm closer to the tower, the car would scrape the round wall and the buffer stop would
  stand in the foot of the tower. The field gun on the -Y side fires over the track.

### 2. Refinery: grate pit, spur

- **Enters** over the -Y edge at x 1125. **Ends** at y -400 in the empty slot between the main block (wall at x about 780) and the crane
  platform (x 1715), just in front of the ore bins (y -170).
- **Why there:** it is the only place where a wagon stands next to the bins. The plate does not change.
- **Parts:** grate 7.2 x 5.2 m around the rails, belt housing beside it, covered belt 1.7 m wide that climbs
  along x 1590 to a small head house against the bin wall. The ladder at that corner has to move or end there.
- **Keep:** the +Y side with the harvester dock stays as it is. The slewing crane cannot reach this wagon, so the belt does the work.

### 3. Assembly yard: dock, line

- **Runs** along the whole -Y side. The yard's own deck is the dock: its edge is a clean wall at y -1500, 90 cm high.
- **Why there:** three hinged steel plates bridge the 1.4 m from the wagon to the deck. The stairs (out to y -1590) and floodlights stay.
- **Watch:** the rear jib crane reaches y -1659. That is only the near edge of the wagon. To let it lift from the wagon its animation needs a
  longer reach. Until then people and belts unload it.

### 4. Barracks: dock, line

- **Runs** along the long -Y wall. Dock 8.3 x 1.55 m between the track and the sandbags (at y -381), roof over half of it.
- **Why there:** troops arrive by train and walk round the corner to the door on +X. The rear wall has a chimney in the middle, so the old
  strip side was a poor place.
- **Watch:** the plate is only just deep enough for the loop. It needs 650 behind the building instead of 350.

### 5. Research centre: dock, line

- **Runs** along the front (+X). Two docks of 6.8 m with a gap of 4.4 m in front of the tunnel (opening 2.5 m wide, face at x 1381).
- **Why there:** crates go from the wagon straight into the tunnel. No units leave this building, so the front is free for track.

### 6. Cold mortar: dock, line

- **Runs** beside the carriage on the -Y side, where the rack with shells already stands (x 690 to 940, y -517).
- **Parts:** dock 9.6 x 0.95 m, small hand crane for the shells.
- The mortar stands on its own narrow track (gauge 1.52 m, ours is 3.00 m). Do not join the two: it would look wrong up close.

### 7. Air drop field: dock, line

- **Runs** along the -Y side. Freight dock 13 x 4 m in front of the tower, not beside the landing pad, so the pad stays flat and free.
- **Why there:** loads are packed under the roof and then flown out. Units still walk off the pad on +X.

### 8. Construction crane: crane bay, line

- **Runs** along +X, 9.5 m from the mast. That is the reach of the grab. Two pads beside it for steel and crates.
- **Watch:** at rest the grab hangs to the ground on +Y at y 950. So the track must not go there. The crane only swings about 33 degrees
  today; it needs a new animation of a quarter turn to reach the wagon. The picture shows that new pose.

### 9. Fuel depot: crane bay, line

- **Runs** along -X. The depot crane (mast at (-487, -98)) stacks barrels at (-937, -348), between mast and track.
- **Watch:** the trolley stops at 11.8 m and the track line is 12.3 m from the mast, so it reaches the near half of the wagon. Moving the crane
  50 cm towards the track fixes that, but then the truck side loses 50 cm.
- Trucks keep their bay on +X.

## Connection point (for conveyors and cranes)

One struct per building. The conveyor design should use only this and not the meshes.

| Field | Meaning |
|---|---|
| `Location` | Middle of the waiting wagon, on the track line, at plate top |
| `TrackDirection` | Unit vector along the track |
| `HandoverDirection` | Unit vector from the track to the building, square to the track |
| `WagonHalfLength` | 506. The car is also 266 wide on each side and its deck is 130 high |
| `Pad` | Free box for a crane foot, belt head or stack: centre, size, floor height |
| `ClearHeight` | Free height above the pad and the wagon |
| `Type` | Dock, CraneBay or GratePit |
| `BuildingInlet` | Where goods enter the building, for the end of a belt |

| Building | Location | Handover | Pad centre, size (X x Y), floor | Inlet | Clear height |
|---|---|---|---|---|---|
| Barracks | (-75, -850) | +Y | (185, -465), 2.4 x 1.1 m, 110 | wall (185, -350) | open sky |
| Factory | (1225, -1670) | +Y | (1700, -1770), 2.6 x 4.4 m, 0 | roof hatch (521, 40, 800) | crane hook above the wagon |
| Refinery | (1125, -910) | +Y | belt housing (1590, -1000), 2.0 x 1.8 m, 0 | bin wall (1450, -100) | open sky up to the bins |
| Research centre | (1785, 0) | -X | (1390, 560), 1.4 x 3.4 m, 110 | tunnel (1350, 0) | open sky |
| Assembly yard | (-300, -1905) | +Y | (460, -1345), 4.2 x 2.4 m, 90 | work bay (-75, 0) | jib about 14 m |
| Construction crane | (950, 0) | -X | (410, 740), 4.0 x 4.4 m, 0 | second pad (250, -660) | under the boom (its top is at 9.3 m) |
| Cold mortar | (480, -955) | +Y | (730, -605), 2.6 x 0.8 m, 110 | shell rack (815, -517) | open sky |
| Air drop field | (250, -1455) | +Y | (-90, -965), 3.6 x 2.6 m, 110 | tower door side (0, -579) | open sky |
| Fuel depot | (-1700, -300) | +X | (-1200, 420), 3.0 x 4.2 m, 0 | barrel stack (-937, -348) | jib 8.4 m |

Rules for whoever uses a point:

1. Nothing solid closer than 300 to the track line on a straight. Where the track bends, the front corner of a car swings out up to
   350 on the outside, so keep 400 there. The docks in the pictures go down to 270 and still pass, but have nothing to spare.
2. A belt meets the track from the building side, or crosses under it. It never crosses on top of the rails.
3. While a crane, hook or hand crane hangs over the track, that track is closed for other cars.
4. A crane car (up to 10.1 m high with its boom) may use a line. It must not enter a spur: with the boom forward it hits the factory
   tower and the ore bins.
5. If the plate has no strip track (see below), there is no connection point. The building works, without conveyor bonus.

## How it becomes part of the track graph

**Line.** The loop generator gets a smaller outline for the plate: the strip side moves in to 450 inside the track line. The rest of the
loop code stays the same: same nodes, same supply, same price. `ShieldRailLoopOutline` already makes S-bends when plates do not line up.

**Spur.** A new track source `Spur` in `EShieldRailTrackSource`, made the same way as the HQ exit (`ShieldRailExit::Update`): straight from the
buffer stop to the loop, one bend, laid again when that loop side changes, free of charge.

| Case | What happens |
|---|---|
| Building is rotated | Everything is in the building's axes, so it turns along |
| Building is mirrored by snapping | Not possible today, plates only turn in quarter turns |
| Plate snapped on a free side | The loop goes round both plates; the strip track stays |
| Plate wants to snap on the strip side | Refused in the first version. Later: it may touch the strip edge, because the track line is 650 from it and a plate needs 450 |
| Obstacle or slope at the strip | The line falls back to the loop outside the plate, as today. The spur is not laid. The dock stays as decoration |
| Island | The link ends on the strip. For a spur building only one entry is possible, so the site search must turn the building towards the HQ |
| Line is cut | Same rule as any loop side: supply holds while another route is left. An island has one route, so it stops |
| Spur is cut | Building keeps supply through the loop. Only the connection point is out until repaired |

Two rules must be added, or a cut goes wrong:

- The end node of a spur lies inside the plate, so `GetRegionNodes` counts it as a node of that building. It must not count as a route to the HQ
  by itself.
- `GetParkingSpots` and guard posts must skip strips and spurs, or a gun car parks on the unloading spot.

## Meshes and materials

| Piece | Source |
|---|---|
| Rails, sleepers, buffer stop, switch stand | Kit, no change |
| Track in concrete | Kit `BedSlab_400`, on straights and bends |
| Plate top, kerb, stripes, cut corners | Same code mesh and textures as now |
| Skewed end of the slab at the plate edge | New. The loop bend crosses the edge at about 39 degrees from square. Best cut by the plate code; `PlatformEntry` only fits square entries |
| Dock 400 long, dock end with stairs | New, 2 meshes, existing concrete and stripe materials |
| Small roof 400 long, lamp post | New, 2 meshes |
| Bridge plate, pad paint, bollard | New, 3 small meshes (paint is a decal or thin plate) |
| Grate 800 long, belt housing, covered belt 400 | New, 3 meshes |
| Hand crane for shells | New, 1 mesh |
| Goods wagon | New: the gun car chassis with loads instead of a turret (crates, barrels, ore, guns, steel, shells) |

Docks have no moving parts and need collision and a nav blocker. The wagon, the loads and the belt belong to the conveyor work.

## Code that would change

| File | Change |
|---|---|
| `ShieldRailBuildings.h/.cpp` | Per building: shape, track line, strip depth, margins, connection point. New strip sides. Strip margin 960 becomes 1050 for a line (track line 650 from the edge, 400 from the footprint) |
| `ShieldRailTypes.h` | Region carries strip side and track line; source `Spur` |
| `ShieldRailLoopOutline.cpp` | Uses the smaller outline |
| `ShieldRailExit.cpp` | Shared part taken out for spurs, or a new `ShieldRailSpur.cpp` beside it |
| `ShieldRailBaseBuilder.cpp` | Lay spurs after the exit and before the links; rule for spur nodes |
| `ShieldRailLinkGenerator.cpp` | Island entry: fixed spot for spur buildings; `LaneFromEdge` 650 stays |
| `ShieldRailPlates.cpp`, `ShieldRailSites.cpp` | No snapping on the strip side; turn spur islands to the HQ |
| `ShieldRailPlateMesh.cpp` | Wider kerb gap where track crosses at an angle; skewed slab end |
| `ShieldRailLayout*.cpp`, `ShieldRailPieceSet.*` | Slab range on loop track; dock pieces |
| `ShieldRailTravel.cpp`, `ShieldRailTrafficComponent.cpp` | No parking on strips; no crane cars in spurs |
| `ShieldRailWire.cpp` | Co-op sends the new fields, so the protocol number goes up |
| `Tests/` | Each building: alone, snapped, 4 rotations, strip blocked, line cut, spur cut |

## Cost and risk

| Step | Size | Risk |
|---|---|---|
| Lines (7 buildings) | Medium | A loop side that now lies on a plate must still go round obstacles |
| Spurs (2 buildings) | Medium | Little room at the factory |
| New strip sides and sizes | Small | Changes where the AI finds room. The refinery already often finds no place on rails |
| Docks, roof, pads | Small | None |
| Grate and belt | Medium | Belt end at the bin wall needs a detail pass |
| New crane animations (construction crane, rear jib) | Medium | Optional |

## Recommended first set

1. **Barracks** (dock, line): smallest and cheapest, tests the line on a tight loop, and stands in every base.
2. **Factory** (crane bay, spur): the best looking one, because the crane already lifts at that spot.
3. **Refinery** (grate pit, spur): plate unchanged, and it is the best start for conveyors.
4. **Assembly yard** (dock, line): almost no new meshes.

Together they test both shapes and all three types. The other five then only need numbers and dock pieces.

## Decisions for the owner

1. May a waiting wagon block one side of the loop at the seven line buildings? If not, the larger ones (assembly, air drop, research) can get
   a siding instead, which needs about 30 m of straight side.
2. May the factory lorry disappear on rail plates?
3. No plate can snap to the strip side in the first version. Is that fine?
4. New animations for the construction crane and the rear jib of the assembly yard, or unload by hand and belt?
5. The plates of the barracks, factory, research centre and assembly yard change shape. Is that fine for bases that are being tested now?

## What was checked, and what not

- **Checked in Blender** with the real building, track and car meshes: the gun car and the crane car (boom forward and boom back) were moved along the loop
  and the spur of all nine plates in steps of 40 to 50 cm. With cranes at rest nothing touches, except a crane car with its boom forward in the two spurs (rule 4).
- **Stand-ins in the pictures:** dock, roof, pads, belt, grate, hand crane, loads, the ball gun shape and the crane of the fuel depot (drawn at its
  real sizes). Buildings, track, plate textures and cars are the game's own meshes.
- **Not checked:** anything in the engine: loop code with the smaller outline, navigation, AI placement, co-op, frame time.
- **Seen on the way:** the red text board on the -Y side of the barracks is mirrored in the Blender pictures. Check it in the game, because the
  dock makes people look at that wall.
- **Not measured:** how the grab of the construction crane moves in the game; its swing was read from the source animation.
