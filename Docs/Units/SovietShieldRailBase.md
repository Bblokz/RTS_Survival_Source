# Soviet Director of Shield: rail base

Design draft, 2026-12-23. What is built, and with which numbers: [ShieldRailBuilt.md](ShieldRailBuilt.md).

## Direction (owner, 2026-12-23)

- Rails stay: the Ring Railway idea from the first round of sketches.
- It must be dynamic, because not every map has room for a circle.
- The player buys regions that attach to the platform they already have.
- Rails between regions are generated procedurally, for the construction cranes.
- Defensive weapons ride on the cranes and on the rails.
- No ring walls. At most slight walling on the outer platforms.

## Sketches

`Saved/Concepts/SovietShieldBase/renders_rail/`: `00_overview.png`, one sheet per system (`01_` to `08_`) and
`09_growth_all.png`. Each sheet has the main sketch, four growth stages and the same system in a narrow gorge (one shared
test map, about 45 m wide). Round 1 ("Crane and Rings") is in `renders/` next to it.

| # | System | How a region attaches | How the track is made | If a rail is cut | Narrow map |
|---|---|---|---|---|---|
| 1 | Honeycomb | Same-size hexes, edge to edge | Piece chosen from the neighbours | Branch lost | Good |
| 2 | Island Line | Free size and angle, within link range | Curve between two platforms | Island alone, unless a loop is closed | Good |
| 3 | Marshalling Spine | Left or right of a main line | Siding off the main line | Everything beyond it stops | Good |
| 4 | Turntable Hubs | Wedges round a turntable | Straight spokes, links between hubs | One spoke or hub lost | Poor: most wedges do not fit |
| 5 | Viaduct | Raised platforms on piers | Deck on piers | Deck falls | Good, also over rock |
| 6 | Growing Loop | Any side of what you own | Always the outer edge; old edges stay as short cuts | Guns go the other way round | About 45 m for small regions, 50 to 57 m for large ones |
| 7 | Survey Lots | Fixed lots on the map | On borders between owned lots | Depends on the lots | Good, lots follow the gorge |
| 8 | Track First | Slots beside the track you draw | Drawn by the player | Everything beyond it stops | Good |

## Decided (owner, 2026-12-23): Growing Loop + islands

Growing Loop (6) is the main rule; Island Line (2) platforms extend it. The owner's reasons:

- Buildings are not all the same size.
- Platforms set off from the base, joined by rail, help on maps where building placement is difficult.

Also decided, same day:

- **Buying:** a building and its region are bought together, with a small surcharge that grows with the track it needs.
- **Crane:** it only speeds construction up. Nothing waits for it.
- **Cut rail:** it disables a building once no track route to the HQ is left. This is **to be tested**, not final. The owner
  of the track sees the missing piece as a red preview with its repair cost; one click pays and the piece repairs itself.
- **Auxiliary tracks:** the player can lay extra track by hand from the Barriers tab. The rules below it are proposals.
- **Preview:** while placing a building, the preview also shows the procedurally generated track.

Everything else below is a proposal until the owner confirms it. That includes every price, cap, range and time.

## Assumed progression (Growing Loop)

1. **Start:** HQ region, a small loop, one crane with its gun tub, one gun car.
2. **Economy:** barracks and power region. The loop stretches; the old edge becomes a short cut.
3. **Production:** war factory region on whichever side has room. Second gun car or flak car.
4. **Late:** research region, then outposts on long links. Low walling only on regions that face outward.

Rule per purchase: pick a spot, see the region and its track as a preview, place it, and the crane drives over to help build.

## What makes it pleasant to play

### The rules that matter most

1. **The player never has to place track.** A building always comes with generated track. Laying extra track by hand is
   optional (see "Auxiliary tracks").
2. **One tool.** Close to the base, a region attaches. Further away, the same click makes an island.
3. **The preview shows the building, its region and the generated track** (decided), and it is exact: what is shown before
   paying is what gets built.
4. **Track goes round what is in the way.** A rock, a sandbag wall or a building bends the track and its preview; it does
   not cancel them. Only when there is no way round, little room gives less track: a full loop becomes three sides, then
   one side, then a dead-end spur.
5. **Rails never block the player's own army.**
6. **A cut rail is always obvious and one click to fix.** A building that is cut off stops working (decided, to be tested).
7. **Rail traffic solves itself.** The player never has to clear a jam.
8. **The railway needs no upkeep while nothing is cut.** Moving cranes and guns by hand is a bonus, never a duty.

### Sizes: the sketches were too small

The sketched regions are about 32 x 29 m. These are the footprints the skirmish AI reserves today, plateau and ramps
included (`SkirmishConstructionComponent.cpp`, `Recipes`). In the sketches a loop adds about 7 m per side.

| Building | Footprint today | Narrowest strip, full loop | Narrowest strip, track on one side |
|---|---|---|---|
| Barracks | 20 x 11 m | 25 m | 18 m |
| Research center | 36 x 36 m | 50 m | 43 m |
| War factory | 38 x 36 m | 50 m | 43 m |
| Assembly yard | 61 x 38 m | 52 m | 45 m |
| Refinery | 48 x 43 m | 57 m | 50 m |

So the gorge test (about 45 m) only holds for small regions. In that gorge a war factory gets track on one side.

- A region should **replace** the plateau of its building, not lie under it. That saves space: the factory mesh itself is
  24 x 30 m.
- Each building has its own region size. Small ones (barracks, power) can share a region, as in the sketches.
- The sketches need new regions before they are used as a size reference.

### Buying and placing

| Point | Proposal | Today |
|---|---|---|
| What is bought | Pick a building; its region and track come with it at one price (decided). An empty region can also be bought, for pits and guns. | Buildings have no region |
| Attach or island | Within about 10 m of an owned region the preview snaps to its side. Further out it is an island, up to a link range measured along the track. A key turns snapping off. | Expansions snap to sockets |
| Different sizes | A region may slide along the side it attaches to. The shared track follows the longer side and bends round the offset. | New |
| Rotation | Attached regions take the angle of their neighbour, in 90° steps. Islands turn freely. | Rotate keys, click and turn |
| Where building is allowed | Reach comes from the regions, not only the HQ. The HQ radius is 45 m, and one factory with its loop is already about 50 m across. | `UBuildRadiusComp`, drawn as one merged zone |
| Track surcharge | Decided: small, and larger the more track the purchase adds. Proposal: the first metres are free, so attaching to the base costs little or nothing extra; after that a price per metre. The panel shows it apart from the building price, and it changes live while dragging. | Trench and wire already charge per piece |
| Track in the preview | Decided: the generated track is drawn with the building. It covers new track, junctions, embankments and the old edge that becomes a short cut. It uses the planned look, and red where it cannot be laid. | Trench and wire previews show their pieces |
| Choice of route | The generator picks one. A key steps through up to three alternatives. | New |
| Stable preview | While dragging, the route only changes when the new one is clearly better. Otherwise it flickers. | New |
| Refusals | Reuse the placement panel's lamp and reason. New reasons: *too far for a link*, *no route*, *bend too tight*. The blocked stretch turns red on the ground. | `EConstructionPlacementIssue` |
| Several at once | Shift keeps placing. A planned region counts as owned for the next one. | Shift works for field defenses |

**Uneven ground.** The limit today is 5°. Across a 38 m region that is only 3.3 m of height, so large regions would be
refused often. Proposal: the platform is level and stands on a concrete skirt up to about 2 m high on the low side, with a
ramp for vehicles. The rails climb on an embankment. If it still does not fit, the panel says which side is too steep.

### Islands with two buildings on one track entry (owner picked snapped plates, 2026-12-23)

Sheet: `Saved/Concepts/SovietShieldBase/renders_islands/islands.png`. War factory and barracks meshes at real size.

| # | Form | For | Against |
|---|---|---|---|
| 1 | Shared yard: one large plate, track down the middle | Tidy, crane reaches both | Fixed pairs, needs the most flat ground |
| 2 | Snapped plates: each building brings its own plate, plates that touch are one island | Any pair, any size, grows later | Needs a shared edge |
| 3 | Concrete neck: two plates joined by a short concrete road | Gets round holes and slopes | The crane reaches only one plate |
| 4 | Fork: one link splits before the island | Plates may stand apart | More track, one more junction |
| 5 | Pass-through: track runs through the first plate to the second | Good in a gorge | The second building depends on the first plate's track |
| 6 | Own loop: a small loop round both plates | Guns cover all sides | Needs the most room |

Decided: **snapped plates.** The rule for the player is one sentence: concrete that touches is one island, and one track
entry serves all of it. The concrete neck, for plates that cannot touch, is not built.

Built (`ShieldRailPlates`, no build menu yet):

- A plate held within 10 m of an island snaps flush to its nearest free side, in the island's angle or a quarter turn
  from it. It slides along the side and is drawn to the middle and to lined-up edges.
- It does not snap onto track, blocked ground or another plate, nor where it would touch the main base.
- Plates that do not touch are separate islands with a link each, also when they stand only 9 m apart.
- On the plate the track runs 6.5 m from the edge that the second plate shares, or that has room for one, and stops 6 m
  before the far side. Buildings need a layout on their plate that leaves this strip free.
- Track dragged on from the open end of that strip leaves the plate on the far side and is a full second entry.

Still open:

- A cut in the strip on the plate also disables the island, so it may need protection from damage.
- The strip counts in the length of new track. The surcharge should probably leave it out, or large plates cost more.
- Snapping does not look at the slope yet; the second plate has to get the height of the first.

- Buying a building next to an island snaps its plate to a free side. It needs no new track, so no surcharge.
- The preview shows whether the plate joins the island or gets its own link.
- One cut of the only entry disables every building on the island. A second entry, generated or laid by hand, protects all
  of them against a single cut.
- The section where the link joins the loop is as weak as the link itself: a cut there also disables the island.
- Limit: two buildings per entry to start with (proposal, `LargestPlateCount`). More would make one cut too costly and long links too cheap.
- Training exits face away from the shared edge and the track.

### Auxiliary tracks (owner's idea and approval, 2026-12-23)

The player may also lay track by hand. It is an option in the **Barriers** tab, only for this faction, next to the barbed
wire. Images: `Saved/Concepts/SovietShieldBase/renders_aux/` (`00_overview.png`, `01_` to `06_`).

What it is for:

- a second link to an island, so one cut no longer disables it;
- a short cut between two sides of the base;
- a dead-end spur that brings a rail gun closer to the front;
- joining two islands directly, without going through the base.

Proposed rules:

- Dragged out like the barbed wire line: pieces along a path, ghosts first, paid and laid one after another.
- Ends snap to open ends, platform edges and any stretch of track. The junction is generated; the player never picks one.
- At least one end must join the player's own network. A free end gets a buffer stop and can be extended later.
- Bends are smoothed. Track goes round obstacles; too tight, too steep or no way round shows red with the reason.
- It counts for the route to the HQ, carries cranes and guns, and is cut and repaired like generated track.
- It never blocks own units, although it sits in the Barriers tab. It is not a barrier.
- The generator leaves hand-laid track alone when the loop grows. If a new region covers it, the preview shows which
  pieces go.
- It is sold per piece, like a trench. Generated track cannot be sold on its own.
- The price per metre should not undercut the building surcharge, or players will lay the links by hand to save money.

Can start from `ARTSBarbedWireLine` and `UBarbedWirePlacementComponent` (drag, snapping to open ends, ghosts, paid pieces).
The Barriers slot itself is saved in `DA_TrainingLayout`.

Questions the images raised, with a proposal for each:

| Question | Proposal |
|---|---|
| Can cars turn at a crossing, or only go straight over? | Turn. The player then never has to think about the difference. |
| Joining close to a corner or another junction | The snap point slides to the nearest spot with room (about 10 to 14 m each side in the drawings), or shows red. |
| How does the track go round an obstacle? | Decided and built: the game searches a way round it and keeps to the dragged line elsewhere. See "Obstacles". |
| There is no way round | The good part up to the obstacle is laid, as with the wire. |
| Which platform edges accept track? | Every edge with room. Low walling opens where the track enters. |
| Joining two networks that both lost the HQ | Allowed. It may be the way to reconnect them. |
| Is hand-laid track marked once built? | Only in sell mode and while placing track. The amber edge in the images is for explanation. |

### Obstacles

Asked for by the owner: a drawn track must not be cancelled because one rock or sandbag wall stood between where the drag
started and ended. This holds for all track: loops, links to islands and hand-laid track.

- **Hand-laid track** keeps to the dragged line and swings round what stands on it. An end that is dragged onto an obstacle
  stops before it. A join with something in front of it slides along the track, up to 30 m. With no way round, the part up
  to the obstacle is laid (`bStopsAtObstacle`, for the panel). It is refused only when nothing useful is left.
- **Links** go round large things as before, and now also bend round small ones close to the way they found.
- **Loop sides** bend aside where they are long enough. Between two corners there is little room to swing out and back, so
  there the whole side is laid up to 13.5 m further out. A corner with a rock in it is cut or taken wider.
- A short cut between two platforms has no room to go round anything. It goes, or keeps a dead end; the outer loop stays closed.
- **Built loop track stays.** It does not move when a rock is blown up or a wreck comes to lie on it.
- Rocks, walls, wire, trenches, wrecks and buildings count. Soldiers and driving vehicles do not, nor what stands on the
  base's own platforms, lies lower than 30 cm or hangs higher than 9 m.

Starting value for the largest detour of hand-laid track: 60% longer than the part it replaces, plus 60 m.

### Moving through the base

A loop runs across every training exit, so this decides whether the base is pleasant or a cage.

- Track is flush with the ground. It adds nothing to the vehicle or infantry navigation.
- Every platform edge that carries vehicles is flush or has a ramp. Low walling leaves gaps at exits.
- The track strip (about 9 m between regions) doubles as the street between buildings.
- Rail cars never park on an exit, a drop-off point, a crossing or a junction. The keep-clear lanes that exist for
  buildings (`VehicleNavFootprints.md`) are the list to check.
- A rail car brakes for a unit; the unit is asked to step aside, as units already are for a new building. Own units are
  never crushed by it.
- Harvesters need the refinery and its dock without crossing the busiest junction. The refinery is a good first island.

### Building with the cranes

- **No dead time** (decided). Construction starts at normal speed when its turn comes. The crane drives over and speeds
  it up while it is there. A blocked or lost crane never stops the player's economy.
- The crane picks its own jobs in placement order. The player can order one to a site, but never has to.
- The existing rules stay: pay per construction second, stall when short, refund what was paid on cancel. Expansions
  already build one at a time per owner. Proposal: one site per crane, so a second crane is a real choice.
- Order of work: slab, track, building. The next region can link up as soon as the slab and track are done.
- If the last crane dies, the HQ builds a replacement for free, slowly.
- The gun on the crane fires on its own. It never pulls the crane away from its job.

### Rail weapons

- **Orders like any unit.** Right-click on the ground sends the car to the nearest track point it can reach. An attack
  order sends it to the nearest point from which it can hit the target.
- **Show the reach.** With a rail gun selected, highlight the track it can reach and the area it covers from there.
  When that does not include the target, say so at the cursor.
- **Guard mode**, on by default: idle guns spread over the outer track and move toward the side under attack. A direct
  order overrides it.
- **No deadlocks.** Cars cannot pass each other on one track:
  - cars reserve the stretch ahead and take the other way round when it is taken;
  - each region has a short parking spur, and idle cars only stand there;
  - a car under player orders goes first, then the crane, then guard-mode cars;
  - after about 5 s without progress, the car with the lower priority backs up to the last junction.
- **A cap on cars that grows with track length**, so a small loop never fills up.
- Rail guns need a dead zone or a slow turn, so pits and infantry still have a job.

### Damage, repair and selling

**A cut disables the building (decided, to be tested).** Proposed rules for the test:

- Decided: a building is disabled when **no track route to the HQ is left**, not when any rail near it breaks. On a loop the first
  cut disables nothing, because there is a second way round. On an island with one link, one cut is enough. This gives the
  loop its value and the island its risk.
- Disabled means: training, income and research pause and keep their progress. Pits and guns keep firing, so a cut-off
  island is not helpless as well.
- The HQ is never disabled.
- A disabled building looks it: lights out, a broken-rail icon over it, and a reason in its training menu.
- Only heavy explosives cut track, one stretch at a time. Rifle fire and passing tanks never do. One stray shell must not
  switch off a factory, so a stretch needs real health.
- A cut gives a minimap ping and one announcer line that names what it disabled, not one line per hit.
- Guns and cranes reroute at once.

**Repair (decided).** The missing piece shows as a red preview with its repair cost, only to the player who owns it.
A click pays and the piece repairs itself; no crane or unit is needed. Proposals:

- Hovering the red piece also outlines the buildings it would switch back on.
- Shift-click, or a button on the disabled building, repairs every cut on its route for the summed price.
- The click area is wider than the rail, and works on the minimap ping as well: clicking the ping jumps to the cut.
- Short of resources: the usual refusal, and the red piece stays.
- The repair takes a few seconds and can be hit again. It cannot start while the stretch is under fire, or the player
  pays over and over.
- Repairing costs less than laying the track did.

**Losing and selling:**

- When a building dies, its region and track stay. Rebuilding on it costs only the building.
- Selling uses the existing sell mode (75%, with a confirm for buildings). The region goes with the building. If a sale
  would cut off other regions, the confirm dialog names the buildings that would be disabled, and still allows it.
- After a sale or a loss the loop closes again round what is left where it can, without new cost.

### Seeing what is going on

- Track shows on the minimap: the base outline, plus red for a cut.
- Rail cars and cranes get a button in the factory quick access panel: click selects, right click jumps to the next one.
- Crane booms and the siege gun are tall. They must not hide units behind them at normal camera height.
- Three looks for track: planned (preview), being built, and cut (red preview with a price). A cut must not look like a
  placement that is refused, which is red too: the price tag and the broken rail ends set it apart. Check at 720p.
- The first purchase explains the system by showing it: the ghost track moves as the region moves. No text wall.

### Pace

- The first region should be affordable at once, so the player sees the railway grow in the first minute.
- The surcharge stays small. It should make the player think about a long link, not stop them on a map that needs one.
- Islands trade safety for position: more surcharge, and one cut disables them. If they are cheaper **and** better placed than attaching, nobody builds the loop.
- Compare build speed and total cost with the German base before balancing. No existing prices change for this.

## What it needs technically

Track pieces, measurements and code parts: [ShieldRailTrackKit.md](ShieldRailTrackKit.md).

| Need | Can start from | New |
|---|---|---|
| Previews, refusals, tiles | `ACPPConstructionPreview`, placement panel, `FPlacementTileReservation` | Region + track as one footprint |
| Laying pieces in order, paid per piece | `ARTSBarbedWireLine`, `ARTSFieldTrench` | Track pieces |
| Track mesh along a curve | `ARoadSplineActor` | Junction pieces, embankment |
| Cars that follow the track | `ASovietCargoTrain` (two-bogie placement) | Selectable units, reversing, reservations |
| Crane movement | `UBxpCraneRigComponent` (slew, hoist, swing) | Driving along the track |
| A gun on rails | Cold Mortar rail carriage (mesh only) | Turret, orders, guard mode |
| Rail network | None found | Graph of stretches and junctions, route search, loop generator, "still linked to the HQ" check |
| Cut and repair | Sell mode (hover, price at the cursor, click) | Stretch health, red repair preview, disabled state on buildings |

- Spline points stay evenly spaced, about one mesh length apart (owner's rule). Straight track uses instances.
- Generating the track preview must fit in a frame while the mouse moves.
- **Co-op:** the host checks and generates the track and sends the result. The guest shows its own preview, but never
  builds from it. Rail cars, cuts, disabled buildings and crane jobs also need to reach the guest. Each player sees only their own repair previews.
- Skirmish AI keeps its current base builder. An AI Shield base on rails is a separate job.

## Test first: a grey-box prototype

Boxes for regions, plain track, one crane, two guns, cuts and paid repair, no art. It should answer what a document cannot:

1. Does dragging a region feel good, or does the track jump around?
2. How often is a region refused on the existing skirmish maps, using the real footprints?
3. Do tanks and harvesters move freely through a base of six regions?
4. Do three or more cars on one loop ever jam?
5. Is a disabled building tense or just annoying? Compare with the softer rule, where a cut only takes reach from cranes
   and guns. Watch how often a player fails to notice why a factory stopped. Keep a switch for both rules.
6. Is driving a gun to the threatened side quicker and more fun than building a second pit there?

Questions 2 and 4 can be measured headless. The others need the owner to play it.

## Limits of the sketches

- Junctions, bends, ramps and embankments were generated from layout data. The regions and the route points were placed
  by hand, so automatic routing round obstacles is not proven.
- The HQ block, platforms, wagons and siege gun are mock-ups. The crane, war factory, barracks, cooling towers, research
  center, bunker, tower, pits and guns are exported game meshes.
- War factory and research center are drawn at 72 to 92% to fit. See "Sizes" above for the real footprints.

## Open

To confirm, needed for the prototype:

- Whether cut-off pits and guns keep firing. Proposal: yes.
- What the surcharge counts. Proposal: the track this purchase adds, not the length of the whole network.

Later:

- Whether auxiliary tracks may reach outside the build zone, as wire and trenches do (1.33x).
- Prices, surcharge per metre, repair cost, link range, number of cranes and gun cars.
- Whether enemy vehicles may drive over the track (proposal: yes, the same as own units).
- Troika Council seats 1 and 4 for Shield are about walls and wall gun platforms (`SovietCustomization.md`). The ring walls
  are dropped here, so those seats may need new bonuses. Rail guns are a candidate for seat 4.
- The playable Soviet faction itself comes first (`SovietCustomization.md`, section 3).

## Tools

`Saved/Concepts/SovietShieldBase/scripts/`: `railkit.py` (pads, track, junctions, wagons), `rails.py` (the eight layouts),
`draft.sh` (render), `compose_rails.py` (sheets).
