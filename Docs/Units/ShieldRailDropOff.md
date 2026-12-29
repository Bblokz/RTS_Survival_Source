# Shield rail base: drop-off cart and radixite station

**Built on 2026-12-25: cart 1 (Big-bite grab) and station C (Crane yard), in Director of Shield camo.** The owner chose this pair.
The other designs below are not built. Everything under "Design" is the text from before the choice; its numbers are proposals.

# As built

## Try it

Play as Shield (Rails). Both are in the menu of the HQ: "Crane Yard" under Buildings, "Drop-off Cart" under Rail.

1. Buy the cart. It drives out of the hall to the track nearest to the ore. Select it and order it elsewhere on the track to move its stop.
2. Harvesters go to the nearest place that has room: cart, yard or HQ. The grab empties a full harvester in two bites, 2 to 6 s.
3. The cart leaves with two loads, or after 20 s with one load when no harvester is on its way.
4. It brings radixite to a crane yard with room and everything else to the HQ. Then it returns to its stop.

## Rules

| What | Value (none reviewed by the owner) |
|---|---|
| Cart | 100 radixite + 250 metal, two at most, 10 m/s |
| Crane yard | 300 radixite + 350 metal, 40 s, radixite only, stores 1800 (one full cart) |
| Load on the cart | Two full loads. Not the player's to spend until it lies in a yard or in the HQ |
| Shot cart | All its cargo falls as packs |
| Full stores | The cart gives what fits, waits up to 16 s in the hall for more room and drives back with the rest. The HQ stores were not raised (1000 / 500) |
| Yard cut off from the HQ | Harvesters can still unload. Its ore is locked until the track is repaired |
| Who has it | The player. The Soviet AI does not build or use it |

Settings: `ShieldRailDropOffSettings` and `ShieldRailSettings.cpp` (prices, meshes).

## Code

All in `Buildings/ShieldRail/DropOff/`.

| Part | Work |
|---|---|
| `UShieldRailCartComponent` | The carts of a base: stop, yard, HQ, back. |
| `AShieldRailCartStation` | Portal and grab on the cart, one place for a harvester on each side. |
| `UShieldRailCraneYardComponent`, `AShieldRailCraneYardStation` | Store of the yard; small crane for harvesters, big crane for the cart. |
| `UShieldRailStock` | A store that harvesters use but that does not always count as the player's (`GetHoldsPlayerResources`). |
| `ShieldRailCartRules`, `ShieldRailDropOffLayout`, `ShieldRailGrab` | Rules and movement without actors; unit tests. |

An idle crane car leaves the place of a cart (`UShieldRailTrafficComponent::LeaveCartPlace`). Before, both had the same goal and sent each other away without end.

Tests: `RTS.ShieldRail.DropOff.*`, and one game with `Source/Tools/ShieldRail/run_shield_rail_drop_off_test.ps1` (passed on 2026-12-25).
Measured there: a harvester was emptied 2 s and 6 s after it docked at the cart. The cart left 16 s after both were sent, and was back at its stop 44 s later.
Assets: `_AssetSource/ShieldRailDropOff/` (`build_dropoff.py`, `ue_import.py`, `ue_add_rows.py`, `ue_camo.py`, `ue_yard_health.py`, `ue_grey.py` (run it after any
import of the meshes), `ue_yard_paint.py`, `ue_render.sh`, `ue_neutral.sh`. Menu tiles: `ue_tiles.sh`, then `tiles_sheet.py`, then `ue_icons.py`).
The camouflage texture is the one of the four rail cannons, with a smaller pattern (`DiffuseTilling` .55). `SandStrength` and `Metallic_Multiplier`
are 0 in `MI_ShieldRail_DropCamo` and `MI_ShieldRail_DropConcrete`: the parent adds reddish sand and a metal shine. Judge colours with `ue_neutral.sh`
(white light), not with `ue_render.sh` (orange light). How the paint looks on a real map is not checked.

**Emblem** (owner: "not too large"): material `MI_B4Mound_Emblem`, its ring takes the team colour. Cart: 84 cm high on the sloped lids of two lockers
beside the gun seat; on the side walls the game camera hardly saw it. Yard: 130 cm high on the cabin roof and on both end walls.
Heights: `CART_EMBLEM`, `WALL_EMBLEM`, `ROOF_EMBLEM` in `build_dropoff.py`. Pictures: `ue_emblem.sh`.

## Look (2026-12-29)

Materials, textures and how to rebuild them: `ShieldRailRotunda.md`, section Look.

- Cart body, crane trolleys and the foot of the yard crane wear `MI_ShieldRail_CamoSteel` (steel below the paint). The bins wear `MI_ShieldRail_DropCamo`
  and `MI_ShieldRail_DropConcrete`.
- After an import of these meshes, or after `ShieldRailDropOff/ue_camo.py`, run `_AssetSource/ShieldRail/Look/buildings/ue_apply.py`.

## Not built

- The pit and the belt at the HQ of picture `A_6_HQUnload.png`. The cart empties inside the closed hall.
- The loading plate of the pictures. The cart stops on ordinary track.
- Own sounds, a damaged look and a minimap icon.
- Co-op: a guest does not get the cargo and the crane movement.

# Design

Written 2026-12-25, before the choice.
Pictures: `Saved/Concepts/ShieldRailDropOff/`: `A_00_Carts.png` and `B_00_Stations.png` (contact sheets), one picture per design, and
`A_6_HQUnload.png` (emptying at the HQ).
How the base works today: [ShieldRailBuilt](ShieldRailBuilt.md), [ShieldRailStorage](ShieldRailStorage.md), [ShieldRailPlates](ShieldRailPlates.md).

**Every number outside "Numbers of today" is an unreviewed proposal.** The most important ones carry **(u)**.

## The idea in short

- A cart waits on the track near the ore. A harvester drives past it, loses its load in a few seconds and goes back to the ore.
- When two loads are on board, the cart drives home, empties and comes back.
- The harvester never reverses into a bay and never makes the long trip.
- A radixite station on the network shortens the trip of the cart. Harvesters can also deliver there directly.

**Recommended pair: cart 1, Big-bite grab, with station A, Pit and silos.** Any harvester can use both without a new model, both share one grab,
and the station holds a full cart. Build the cart and the pit at the HQ first, then the station.

## Numbers of today

| What | Value | From |
|---|---|---|
| T-34 Breaker, full load | **900 radixite** or **450 metal** | Blueprint `Rus_Harvester_T34Breaker`: 150 and 75, exact cargo off, times 6 (`HarvesterYield::CargoCapacityMultiplier` in `Harvester.h`) |
| Two full loads | **1800 radixite** or **900 metal** | the row above |
| Speed of the Breaker | 22 km/h, 6.1 m/s | tank data of `Tank_T34_Harvester`, `CPPGameState.cpp` |
| Docking at a crane bay | about 12 s, in reverse | `BayDockingSeconds`, `ResourceUnloadStation.cpp` |
| Unloading a full harvester | about 37 s, three crane trips | `ExpectedUnloadSeconds`, `ResourceUnloadStation.h` |
| Together per visit | about **49 s**, plus waiting for a free bay | the two rows above |
| HQ stores | 1000 radixite, 500 metal, 250 vehicle parts | `HQBaseRadixiteStorage` and the next lines in `DeveloperSettings.h` |
| Soviet refinery stock | 1500 radixite, 1500 metal | `SovietRefinery.md` |
| Cars on the track | gun car 5 m/s, crane car 6 m/s | `FShieldRailCarDesign::Speed`, `ShieldRailSettings.cpp` |
| Car | 10.1 x 5.3 m, deck 1.30 m high | `cars_manifest.json`, `build_cars.py` |

The 37 s is the value the code starts with. The rail HQ has a faster hoist (250 instead of 190 cm/s); its real time was not measured here.

**Watch out: a full cart does not fit in the HQ.** Two loads are 1800 radixite, the HQ stores 1000. Two loads of metal are 900, the HQ stores 500.
Without more storage the cart often stands in the hall with half its cargo. This is question 1 below.

# Part A: five drop-off carts

## The same for all five

- **Body:** 10.1 x 5.3 m, as the gun cars, so it fits the track, the bends and the HQ door. Parts on top fold in to 5.3 m wide and 6.3 m high; the door is
  6.6 m wide and 6.6 m high.
- **Cargo:** two full harvester loads, 1800 radixite or 900 metal. Best kept per load: one load radixite and one load metal is fine.
  Design 3 has one trough and carries one kind at a time.
- **Loading stop:** the cart waits at the end of a track. The player lays that track by hand, as today. The pictures show a small plate of 26 x 18 m (u)
  round it (26 x 20 m for design 4, 26 x 22 m for design 5). A plate is not needed for the idea, but it shows harvesters and the player where to go.
  On an end like this the waiting cart blocks nothing. On a loop it would block the gun cars.
- **Docking:** the harvester drives past the cart and stops beside it. It never reverses. Its hopper is on its **right** side, so it always passes
  with the cart on its right. On the other side of the track it drives the other way.
- **Speed:** 10 m/s (u), faster than the other cars.
- **Leaving:** at two loads, or after 20 s (u) with one load and no harvester on its way.
- **Fill level:** lamps on both sides, red for radixite and pale blue for metal, and the load itself lies open in the bins (drums with a sight glass in design 2).
- **Emptying:** floor hatches between the wheels open over a pit, 4 s (u). At the HQ the pit is **inside the hall** and a covered belt takes the load to the
  stores (`A_6_HQUnload.png`). It must be inside: in front of the door only about 1 m of track is straight. The cranes of the harvester bays do not reach the
  track, and the bays stay as they are. The hall is then taken for about 12 s (u), and no new car can come out.
- **Station (part B):** the same hatches over the pit of the station.

| Case | What happens |
|---|---|
| Cart is full | It leaves. The next harvester waits, or takes another drop-off if that is quicker. That choice exists already (`GetEstimatedSecondsUntilUnloadAt`) |
| Stores are full | The cart empties what fits and waits at the pit with the rest. Harvesters go elsewhere |
| Track home is cut | The cart stays at the stop and still takes loads until it is full. Then harvesters drive to the HQ as today. It leaves when the track is repaired |
| Shot with cargo | The cargo falls beside the track as packs that any harvester can pick up, like the cargo a harvester dumps today. Proposal: all of it (u). Radixite does not explode |
| Harvester leaves early | What is not yet across stays on the harvester, as at the cranes |

## 1. Big-bite grab

- **Idea:** a small portal crane on the car. Its grab takes the whole load in one bite.
- **Docking:** either side, one harvester at a time.
- **Across:** the beam slides out over the hopper, the grab drops, closes and lifts. **Harvester free after 3 s (u)**, cart ready for the next after 6 s (u).
- **Cargo:** two open bins, one load each. The portal runs over both.
- **Reuse:** car body, trolley, grab, crystals and bars of the HQ crane, team-coloured crane paint. The crane code already splits a load in "trips"; this is one trip.
- **New:** portal, sliding beam, two bins.
- **Weak point:** one grab. Two harvesters that come together have to queue.

## 2. Suction car

- **Idea:** a thick trunk sucks the hopper empty into two closed drums.
- **Docking:** either side, one at a time.
- **Across:** the bell drops on the hopper, crystals fly up the trunk. **Free after 4 s (u)**, ready for the next after 5 s (u).
- **Cargo:** one drum per load, with a glowing sight glass.
- **Reuse:** car body, crystals. **New:** drums, pump house, a trunk that bends (the hardest part to animate).
- **Weak point:** metal bars through a hose look odd. It needs a second trick for metal, such as a magnet in the bell. Cargo is hidden in the drums.

## 3. Hopper tipper

- **Idea:** two arms lift the whole hopper off the harvester, turn it over above the trough and put it back, like a dustcart.
- **Docking:** both sides **at the same time**: four pairs of arms.
- **Across:** lift, tip, put back. **Free after 5 s (u)**, two harvesters at once.
- **Cargo:** one long trough, one kind at a time.
- **Reuse:** car body, crystals. **New:** arms, trough, and a harvester whose hopper is a **loose part**. Today it is baked into the hull mesh.
- **Weak point:** needs a changed harvester. Every other harvester type needs that change too.

## 4. Skip swapper

- **Idea:** open steel skips stand at the stop. Harvesters fill them at any time. The cart swaps full skips for empty ones.
- **Docking:** beside the skips, one side, at two places.
- **Across:** a flap in the hopper opens and the load slides down into the skip. **Free after 3 s (u)**, also **while the cart is away**.
- **Cargo:** two skips on the cart and two to four at the stop (u), one load each. The cart needs about 8 s (u) to swap two.
- **Emptying:** the skips have the same floor hatches. The deck below is open.
- **Reuse:** car body, crystals. **New:** skips, lifting arms, chute, a hopper with a flap (can be faked with an effect).
- **Weak point:** full skips at the stop are loot for the enemy. It only works at its own stop, not anywhere on the track. Most rules of the five.

## 5. Drive-over car

- **Idea:** a low car with ramps. The harvester drives over it and drops its load through a grate. The ramps hinge on the car and fold up before it leaves.
- **Docking:** none. In at one side, out at the other, square to the track.
- **Across:** stop on the grate for 2 s. **Free after 2 s (u)** plus about 3 s on the ramps, ready for the next after 5 s (u).
- **Cargo:** screws push the load from the well into two high bins above the wheels, one load each.
- **Reuse:** wheels, crystals. **New:** a whole new low car, ramps, grate.
- **Weak point:** a tank that drives over another moving actor is hard for pathfinding and co-op. It needs free ground on both sides of the track.

## Comparison of the carts

| # | Cart | Free after (u) | Ready again (u) | At once | Works while cart is away | Harvester model | Effort | Main risk |
|---|---|---|---|---|---|---|---|---|
| 1 | Big-bite grab | 3 s | 6 s | 1 | no | no change | **Small to medium** | none big |
| 2 | Suction car | 4 s | 5 s | 1 | no | no change | Medium | hose animation, metal |
| 3 | Hopper tipper | 5 s | 5 s | **2** | no | loose hopper | Medium | change to every harvester |
| 4 | Skip swapper | 3 s | at once | 2 | **yes** | flap | Large | skips as extra objects in co-op |
| 5 | Drive-over car | **2 s** | 5 s | 1 | no | no change | Large | driving over an actor |

Against today's 49 s every one of them is fast. So the seconds hardly decide it.

### What the timing check says

`source/timetable_check.py` is a simple calculation of one hour. It has no pathfinding and no fights. Assumed: 60 s to fill a harvester, ore 25 m from the stop,
the cart at 10 m/s, enough storage at home. "HQ" is today, with both bays. Loads per minute:

| Harvesters | Way to HQ | HQ today | 1 grab | 2 suction | 3 tipper | 4 skips | 5 drive-over | Two grab carts |
|---|---|---|---|---|---|---|---|---|
| 2 | 120 m | 0.8 | 1.6 | 1.5 | 1.5 | 1.6 | 1.6 | 1.6 |
| 4 | 60 m | 1.8 | 2.7 | 2.8 | 3.0 | 3.0 | 2.8 | 3.1 |
| 4 | 120 m | 1.5 | 2.1 | 2.2 | 2.4 | 2.3 | 2.2 | 3.1 |
| 4 | 200 m | 1.2 | 1.7 | 1.7 | 1.8 | 1.8 | 1.7 | 3.1 |
| 6 | 120 m | 2.2 | 2.1 | 2.2 | 2.4 | 2.3 | 2.2 | **4.3** |

- With two harvesters every cart is about twice as good as today.
- **The trip of the cart is the limit, not the unloading.** The five designs differ by at most 0.3 loads per minute.
- One cart serves about four harvesters. With six at 120 m it brings nothing. A second cart, or a station halfway, does.
- So pick the cart on looks and effort, and let the player buy a second one.
- These gains are large. Prices and limits need your decision before anything is built.

# Part B: three radixite stations

## The same for all three

- Radixite only. A cart with metal drives on to the HQ.
- One track section goes in and ends there. The cart leaves the way it came.
- The harvester lane is 4.5 m wide and goes straight through. No reversing. It does not cross the track or a wall.
- The cart and the harvester have separate places. Neither waits for the other.
- Today at the HQ or refinery: about 12 s to dock and about 37 s to unload.

## A. Pit and silos (`B_A_PitAndSilos.png`)
- **Idea:** everything falls into a pit, and one belt carries it up into two tall silos.
- **Harvester:** drives in on the right, stops beside a low trough, drives out on the left. A small portal with the big-bite grab of cart 1 empties its hopper in one bite into the trough. About 12 s (u) with stopping and leaving.
- **Cart:** stops over the grate between the rails and opens its floor hatches. The drop takes about 4 s. About 7 s (u) with stopping.
- **Carts that fit:** all five. Nothing stands above the track, so tall carts also fit.
- **Store:** two silos, 1000 radixite each, 2000 together (u). A glowing glass strip on two sides of each silo shows the level.
- **Plate:** 27 x 23 m. Highest point 11.9 m.
- **Full:** strips glow to the top, the belt stops, the grab stays up. Harvesters and carts go to the HQ.
- **Track cut:** see decision 10 below.
- **Shot:** one silo can burn out and lose its half (u). The belt is the thin part: without it nothing gets in, but the store stays.
- **Reuse:** track kit (`SM_ShieldRail_...`), plate, HQ crane parts for the grab (`SM_HQUnload_TrolleyBody`, `_GrabHead`, `_Jaw`, `_Rope`), `AResourceUnloadStation` for docking and counting.
- **New:** silo, belt with house, trough, grate. The portal and grab are those of cart 1. The harvester stays as it is.
- **Weak point:** tall, so it is easy to see and hit. The pit is under the cart, so the drop itself is hard to see.
- **Effort:** medium.

## B. Roll-over tippler (`B_B_RollOverTippler.png`)
- **Idea:** a blue cradle rolls the whole cart up inside two fixed hoops and pours it into an open bunker.
- **How it turns:** the cradle turns about an axle beside the track, not about the middle of the cart. So the whole machine stays above the ground and the player sees the ore fall. A normal car dumper needs a deep pit.
- **Harvester:** drives past the other side of the bunker. A side flap opens, the load slides into a trough, and a bucket elevator lifts it over the wall. About 14 s (u).
- **Cart:** drives in level, clamps close, the cradle rolls 124 degrees, pours, rolls back. About 20 s (u).
- **Carts that fit:**
  - 3 and 5: yes. The arms of cart 3 must be folded and locked.
  - 4: loose skips would fall out. It stays level and opens its floor hatches. A flat scraper under the cradle takes the ore to the bunker. About 12 s (u).
  - 1 and 2: not as drawn. They are taller (about 6 m) than the opening of the cradle (4.5 m). Their crane or trunk must fold down first. Then they also stay level and use the hatches. Cart 2 has closed drums, so it can never be poured.
- **Store:** one open bunker, 1000 radixite (u). The heap rises and falls. Lamps on two walls show the level.
- **Plate:** 20 x 24 m, the smallest. Highest point 11.7 m.
- **Full:** heap at the rim, all lamps on, the cradle stays level.
- **Track cut:** see decision 10 below.
- **Shot:** a hit on the cradle stops the cart side; harvesters can still deliver (u).
- **Reuse:** track kit, plate, bucket elevator of the metal depot (`SM_DepotElevator_Frame`, `_Bucket`, `_Pulley`) and its code (`ABucketElevatorUnloadStation`).
- **New:** hoops, cradle, bunker with a heap that changes height, side flap on the harvester, so the harvester model must change. The game must turn a cart with its load.
- **Weak point:** most moving parts, and only two of the five carts use the main show.
- **Effort:** large.

## C. Crane yard (`B_C_CraneYard.png`)
- **Idea:** a wide portal crane over an open yard with four walled bays.
- **Harvester:** drives through under the crane on the side away from the track. A small grab empties the hopper in one bite. About 15 s (u).
- **Cart:** a big grab takes two bites from each bin. About 40 s (u) for a full cart.
- **Two trolleys** on one portal: one for the track side, one for the lane side. They never cross. But the portal is one piece: when it moves along the yard, both grabs must be up.
- **Carts that fit:** 3, 4 and 5 with the grab. 1 and 2 open their floor hatches over a flat tray between the rails; the grab cleans it after the cart has left. The tray is not drawn. The portal must stand aside when a tall cart (1, 2) comes in.
- **Store:** four bays of 400, 1600 together (u). The player counts full bays. Each bay also has lamps.
- **Plate:** 26 x 24 m. Highest point 11.9 m.
- **Full:** four red bays, both grabs parked up.
- **Track cut:** see decision 10 below.
- **Shot:** open yard, so shells can throw ore out of a bay (u). If the portal falls, both ways in stop.
- **Reuse:** HQ crane parts for the small grab (`SM_HQUnload_TrolleyBody`, `_GrabHead`, `_Jaw`, `_Rope`), `AResourceUnloadStation` with two trolleys, track kit, plate.
- **New:** portal, big grab, yard walls, heaps with some fill steps.
- **Weak point:** slowest for the cart. It is the closest to the HQ crane in the way it moves.
- **Effort:** medium.

## Comparison of the stations

| | Station | Harvester (u) | Cart (u) | Store (u) | Plate | Carts that fit | Harvester model | Effort | Main risk |
|---|---|---|---|---|---|---|---|---|---|
| A | Pit and silos | **12 s** | **7 s** | **2000** | 27 x 23 m | **all five** | no change | Medium | tall, easy to hit |
| B | Roll-over tippler | 14 s | 20 s | 1000 | 20 x 24 m | 3 and 5; the others only with hatches, 1 and 2 must fold | flap | Large | the game must turn a loaded cart |
| C | Crane yard | 15 s | 40 s | 1600 | 26 x 24 m | 3, 4, 5; 1 and 2 with an extra tray | no change | Medium | slow for the cart |

These times are for the whole visit, with stopping and leaving. Compare them with the 49 s of today. The 2 to 5 s of the carts in part A count only the
unloading. The grab of cart 1 and of station A is equally fast: 3 s for the bite, the rest is driving in and out.

## Why cart 1 with station A

- **Any harvester works.** No harvester model has to change.
- **One grab for both.** The same portal, grab and one-bite unloading serve the cart and the harvester lane of the station.
- **The cart is empty in 7 s (u)** and never waits for a harvester. It fits: nothing stands above the track.
- **2000 radixite (u)** takes a full cart of 1800. The HQ does not.
- The other carts gain at most 0.3 loads per minute. That does not pay for their extra work.
- Weak point of the pair: the cart serves one harvester at a time. A second cart solves that.

# What it needs

Nothing below exists yet unless it says so.

## Code

- **A cart without a gun.** Health and selection of a rail car live in its turret today (`AShieldRailCar`). The cart has no turret, so it needs its own.
- **A new job for the track traffic:** stop, home, empty, back. With its own waiting place, so it never parks on a loop.
- **A dead-end track.** The `Spur` in [ShieldRailPlates](ShieldRailPlates.md) is designed, not built. Its end must not count as a way to the HQ.
- **The cart as a drop-off.** Harvesters must be able to pick a waiting cart, reserve a load on it and skip it while it drives.
- **Unloading in one trip**, driving past instead of reversing in.
- **Cargo per load** on the cart, with radixite and metal apart. It does not count as player money until it is in a store.
- **HQ:** a pit in the hall and a covered belt to the stores. The door rules must keep the hall taken while the cart empties.
- **Station:** a building on its own plate with a track through it, a radixite store that counts for the player, and a separate waiting place for carts and for harvesters.
- **Shot or cut off:** drop the cargo as packs; hold and go on after a repair.
- **Co-op:** cart position, cargo, crane and station store must reach the guest. That needs a protocol bump.

## Assets

- Cart body, crane and bins (a new Blender model from the existing car parts), a damaged look and a wreck.
- Pit cover and belt for the HQ. The HQ model changes a little inside the hall.
- Station with plate, damage states, construction, icon, minimap icon.
- Sounds: grab, crystals falling, belt.

# Decisions for the owner

1. **Storage.** A full cart is 1800 radixite or 900 metal, the HQ stores 1000 and 500. Raise the HQ stores (proposal: 2000 and 1000 (u)), or make the cart
   smaller than two loads, or accept that it waits.
2. **Which cart?** Proposal: 1, Big-bite grab.
3. **Which station?** Proposal: A, Pit and silos.
4. **How many carts, and at what price?** One cart can double the income of two harvesters. Proposal: at most two (u), price open.
5. **Loading stop:** a small plate as drawn, or any end of a track. Proposal: the plate.
6. **Cargo of a shot cart:** all falls as packs (proposal), half, or all lost.
7. **May the harvester model change?** Only carts 3 and 4 and station B need that.
8. **Metal at the station?** You asked for radixite. Metal then goes on to the HQ, by cart or harvester.
9. **Player only, or also the Soviet AI?** Proposal: player first.
10. **Track to the station cut.** Today a building without a track to the HQ is off. Proposal (u): harvesters can still deliver, and the ore stays locked in the
    store until the track is repaired.

# Checked and not checked

- **Checked:** every picture at full size and at 720p. Cart width against the rail kit, crane height against the HQ door, distance between harvester and cart.
  The harvester load was read from the Blueprint. The timing table is a calculation.
- **Stations:** the space for the car and for the harvester lane was measured in all three. Nothing fixed stands in the way.
- **Not checked:** anything in the game: driving, pathfinding, queues, bends with the real cart, co-op, balance, sounds.
  Cart 1 with its portal was not drawn inside the HQ hall; its height against the door is checked by numbers only. The HQ picture shows a plain two-bin cart.
- **Real models in the pictures:** the T-34 Breaker, the rail car body, track, HQ and its stores, crates and crystals. **Mock-ups:** everything on top of the carts,
  the loading stop, the skips and ramps, the pit and belt at the HQ, and the three station buildings.
  The pits are drawn on the plate, not as real holes. The tunnel from the pit to the belt of station A is not drawn.

