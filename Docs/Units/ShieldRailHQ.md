# Shield (Rails): headquarters designs

**The owner picked design 1, the Keyhole Shed (2026-12-24), and it is built:** see *The HQ* in
[ShieldRailBuilt.md](ShieldRailBuilt.md). The rest of this page is the design draft it was picked from: the other five
designs are not built, and every number not marked *today* is a proposal.

Pictures: `Saved/Concepts/ShieldRailHQ/` (`overview.png`, then `*_base.png` and `*_doors.png` for each design).
What exists now: [ShieldRailBuilt.md](ShieldRailBuilt.md), [ShieldRailTrackKit.md](ShieldRailTrackKit.md).

## The six designs

All stand on today's 40 x 40 m HQ plate. The base pictures share one camera, so sizes compare directly.

| # | Design | Exits to the loop | Crane | Roof height | Units it can hide | New work |
|---|---|---|---|---|---|---|
| 1 | Keyhole Shed | 1 | Fits as it is | 14 m | Few | Least |
| 2 | **Turntable Roundhouse** | Up to 3 | Fits as it is | 12 m | Few | Medium |
| 3 | Armoured Lift | 1 | Fits as it is | 10 m | Fewest | Medium, needs a hole in the ground |
| 4 | Through Tunnel | 2, opposite sides | Arm must lower | 19 m | Many | Most |
| 5 | Traverser Yard | 1, for 4 bays | Fits as it is | 10 m | Fewest | Medium |
| 6 | Drop Gantry | None, cars are lowered onto the loop | Hall door too low; arm turned sideways on the gantry | 20 m | Many | Medium |

Every design is far bigger than today's HQ, whose hall is about 5 m high with a thin 14 m chimney. A car is 10 m long and the
crane 10 m high, so a building they drive out of cannot be that small.

### 1 Keyhole Shed
- A tall hall. The door has a narrow slot above it, so the crane drives out with its arm up.
- **Cue:** the two leaves slide apart and the lamps turn green; the lit roof windows flicker while a car is being built.
- **Weak point:** one door. If its track is cut, new cars wait inside.

### 2 Turntable Roundhouse
- Three stalls round a turntable: two closed ones for gun cars, one open-topped for the crane.
- **Cue:** the stall door rolls up, the car drives onto the table, the table turns to the chosen exit.
- Three sides can have an exit, the fourth side holds the stalls. An exit is only laid on a side that has a straight loop.
- **If an exit is cut or blocked:** the table turns to another one.
- **Weak point:** one car at a time on the table.

### 3 Armoured Lift
- Two armoured leaves in the plate open and a finished car rises from below.
- **Cue:** the four lamp posts flash, the leaves swing up, the car appears.
- **Weak point:** one exit, and the pit must be cut out of plate and landscape. Maps with a thin or stacked ground need a
  check. A ramp was ruled out: 5 m deep needs about 48 m of track at 6 degrees.

### 4 Through Tunnel
- A bunker under a hill of earth, with a blast door at each end.
- **Cue:** the blast doors swing open and light falls on the track.
- **If one end is cut or blocked:** cars leave at the other end.
- **Weak point:** the crane only fits with its arm lowered, which the game cannot do today. It is the largest building.

### 5 Traverser Yard
- Four numbered bays. A platform slides sideways and carries the car to the exit.
- **Cue:** the bay lamp turns green, the shutter rolls up, the platform slides across.
- Best for showing which cars are ready, and a new kind of car simply takes a bay.
- **Weak point:** one exit. The whole plate is full.

### 6 Drop Gantry
- Cars are built in a hall and a gantry lowers them straight onto the loop.
- **Cue:** the car hangs over the track and comes down.
- Needs no exit track and no junction.
- **Weak point:** it sticks out 5.5 m past the loop, so no neighbour can use that side. It also hides the track below it.
  The hall door shown is too low for the crane, so the crane would be put together outside, under the gantry.

## Recommendation: Turntable Roundhouse (2)

- Every kind of car has its own stall, so the owner's idea is visible from the RTS camera.
- It is the only design that keeps working with two of its exits cut.
- The turning table shows what comes out and where it goes.
- The crane needs no new mesh or animation.
- Price: it is tight. A closed stall leaves 0.3 m beside a car, so the real turrets must be checked in it first.

Cheaper second choice: Keyhole Shed (1). It needs one door animation and one exit.

## How it fits the track

| Fact | Value |
|---|---|
| HQ plate (*today*) | 40 x 40 m, corners cut 3 m |
| Loop centre line (*today*) | 24.5 m from the HQ centre |
| Smallest bend (*today*) | 12 m radius |
| Exit | Leaves the middle of a side at a right angle, then splits into two 12 m bends, one each way |
| Straight part ends | 12.5 m from the centre. The door must be at or inside that line |
| Kerb gap needed | About 14 m. Today's `PlatformEntry` gap is 6.6 m and only fits straight track |
| Car (*today*) | 10.1 x 5.3 m |
| Crane arm (*today*) | 10.1 m high, reaches 12.2 m ahead, turns but does not lower |
| Today's HQ building | About 14 x 17 m; hall 5 m high, chimney 14 m. `Rus_HQ_Truck` with the mesh `SM_Ger_Forge_BuildingMeshNew` |

The bends meet the loop 12 m from the middle of the side, and the loop's corners begin at 12.5 m. That leaves half a metre.
**A side with a neighbour or a link has no room for an exit as well**, unless that junction moves. With one side taken by a
link, 2 and 4 still have an exit; 1, 3 and 5 must be turned so that their exit faces a free side.

No design has a fourth exit: one side always holds the building, and at least one side is needed for a link to the base.

### Room at the doors

| # | Opening, width x height | Free on each side of a 5.3 m car |
|---|---|---|
| 1 | 6.6 x 6.6 m, with a 2.8 m wide slot up to 10.9 m | 0.6 m |
| 2 | 5.9 x 5.6 m; crane stall has no roof | 0.3 m |
| 3 | Hatch 7.0 x 18.6 m, open above | 0.8 m |
| 4 | 6.9 x 8.3 m | 0.8 m |
| 5 | 5.6 x 5.5 m; crane bay has no roof | 0.2 m, straight track only |
| 6 | 6.6 x 6.0 m, crane bay not solved: its raised arm is higher than this door | 0.6 m |

In the models a gun car and the crane were moved from bay to loop in steps and tested against the walls. Nothing touched in
designs 1 to 5, at every exit. The limits of that test:

- The guns are stand-ins of about the right length, pointing along the car.
- In 2 the crane's own gun hit the back wall when it pointed straight back. It fits when turned 40 degrees aside.
- In 6 only the gun car's way out of the hall was tested, not the crane and not the lift by the gantry.

Rule for the code: guns and crane arm stay locked along the track until the car is past the door.

## The same for every design

- **Spawn:** a car appears inside, waits for the door, then drives out. Today it appears on a free parking spot near the HQ.
- **Queue:** one car leaves at a time. The lamp is red while the exit is taken.
- **Lost crane:** rebuilt inside, with welding light and a filling bar. Today it returns after 60 s.
- **Exit blocked by a unit or cut:** use another exit, or keep the car inside with a red lamp. A cut exit is repaired like
  other track. The first crane should always get out: if every exit is closed when it is needed, place it on the loop.
- **Truck:** the HQ still arrives as a truck. The existing plate and loop come first, then the building rises, then the exit
  track is laid. The deploy animation is made for the present building and must be made again.
- **Damage:** smoke from the roof at half health, one door hanging at a quarter. Doors never jam from damage alone.
- **Collapse:** the roof falls in onto the bays. In 2 the table stays as a scar, in 3 the leaves fall shut, in 6 the beams fall
  across the loop and cut it.
- **Team colour:** the blue band on the walls, as on the other Soviet buildings, and on the doors so that it is seen from above.
- **Kept from today:** roof Bofors, guards, banner.
- **Later cars:** a repair or ammunition car needs a free stall. 2 has room for one shared stall, 5 has a free bay, the others
  build one kind after another.

## Work needed

**Meshes (all designs):** building, damaged and collapsed versions, new deploy animation, kerb piece with a 14 m gap.

| # | Extra meshes and motion |
|---|---|
| 1 | Two sliding leaves |
| 2 | Turntable, two roller doors |
| 3 | Two leaves, platform, pit with walls |
| 4 | Two pairs of blast doors, crane with a separate arm |
| 5 | Sliding platform, three shutters |
| 6 | Gantry, trolley, cables |

**Code (all designs):**

- `ShieldRailNetwork` and the layout: exits as extra track from the HQ, open only on a side with a straight loop. Every point
  inside the HQ counts as connected to it.
- `UShieldRailTrafficComponent`: `AddCar` and `KeepCrane` put the car in a bay and give it a way out instead of a parking spot.
- A small component on the HQ: queue, door state, lamps, choice of exit.
- `ShieldRailPlateMesh`: the wider gap; for 3 and 5 a hole in the plate, for 3 also in the landscape.
- Co-op: the guest needs the queue and door state.
- `USkirmishShieldRailComponent::StartBase`: turn the HQ so that an exit faces a free side. It is always placed at yaw 0 now.
- Tests: exit on each side, exit cut, all exits cut, blocked exit, crane rebuilt.

**Extra code:** 2 turning the car with the table; 3 raising it; 4 lowering the crane's arm; 5 sliding it; 6 hanging it and putting it
on the loop.

## Open questions for the owner

1. Which design?
2. Is this only for the enemy, or also for a player who gets the Rails faction later?
3. Keep the 40 x 40 m plate? 44 x 44 m would give the exits more room, but the HQ needs more space on narrow maps.
4. When every exit is cut, should new gun cars wait inside, or appear on the loop as they do now?
5. Should destroying a door stop production, or only destroying the HQ?
6. Which cars come next: repair, ammunition, flak?
7. Is it fine that the HQ no longer looks like the ordinary Soviet HQ from the start of the match?

# Round 2: a large crane, more shape, repair and med bay (2026-12-25)

The built HQ (Keyhole Shed) was found a bit boring. Six new shapes, all with the drop-off exactly as built, the same 40 x 40 m plate,
the same loop and the same door in the front. The Rotunda is built: [ShieldRailRotunda.md](ShieldRailRotunda.md). Pictures and scripts: `Saved/Concepts/ShieldRailHQ2/`.
Everything below about behaviour, sizes and effort is a proposal.

**OWNER PICKED:** HQ 3 Rotunda, repair bay R1 Roll-over rings (first pick was R2, changed 12-26), med bay M1 Folding hood. Picture: `HQ_Picked_Rotunda_R1_M1.png`. Built 12-26.

| # | Name | Shape | Large crane | Strong | Weak |
|---|---|---|---|---|---|
| 1 | Hammerhead | barrel hall, leaning pier, eight-sided gun tower | turning T-arm on the pier | strongest crane outline, one-sided | crane arm hangs over the roof and hides part of it |
| 2 | Goliath | sawtooth hall, square tower, domed tanks | gantry that rolls over the hall | the whole crane moves | closest to a normal factory hall |
| 3 | Rotunda | round engine house, two round towers | derrick on the dome | only round base | softest outline |
| 4 | Bastion | stepped fortress, leaning walls | luffing arm on the summit | heaviest look, Bofors low at the front | right side partly in shadow, few openings |
| 5 | A-Frame | steep concrete tent, open front | harbour crane beside the ridge | bold triangle, few parts | long slopes with little on them |
| 6 | Shukhov | ribbed curved hall, lattice tower | arm on the lattice tower | most Soviet landmark | most fine steel, needs a simpler far version |

**Recommendation:** 1. It changes the outline most for the least new motion. Second: 6, if the landmark matters most.

**In every design**

- **Bofors:** the real animated gun: `SM_Bofors_Base` with wheels, frame and outriggers under the 40 mm gun.
- **Hatch:** a ring of sandbags with four hazmat soldiers, three with SVT-40 and one with a bazooka.
- **Places for the two expansions:** repair bay 11 x 12 m at the front right, med bay 8 x 9 m on the right side. Both open to the right
  edge of the plate. Vehicles and squads cross the loop track to reach them.
- **Crane (proposal):** decoration that works while the HQ builds or repairs a car; no game effect.
- **Checked:** a box of the size of a car and the crane car's arm (10.1 m high) leave the hall without touching anything, in all six.
  In the picked mix (3, R1, M1) the bays touch only floor paint and, at one spot, the kerb; the other mixes were only looked at in the pictures. Not checked: the large crane's turning circle against the bays.

## Repair bay, four designs

| # | Name | What moves | Strong | Weak | Effort |
|---|---|---|---|---|---|
| R1 | Roll-over rings | two hoops roll the clamped tank, a work stand rolls in | most striking | vehicles of 3.6 m wide do not fit; hoops dip 0.6 m into the plate | large |
| R2 | Turntable dome | dome leaves slide over, the table turns, two arms weld | clearest shape and sign from above | dome hides the vehicle from behind | medium |
| R3 | Shear legs | two legs and a winch lift the turret off | reads as repair at once | second crane beside the HQ crane; needs a separate turret per vehicle | medium |
| R4 | Repair train | two small trains leave a shed and work along both sides | fits the rail theme, never covers the vehicle | small parts, weakest from far | medium |

**Recommendation:** R2. Only a T-34/85 was tried in the bays; the harvester and wider vehicles were not.

## Med bay, four designs

| # | Name | What moves | Strong | Weak | Effort |
|---|---|---|---|---|---|
| M1 | Folding hood | canvas hood closes over the squad | biggest movement, soft shape | hides the healing | medium |
| M2 | Hospital carriage | bunk racks roll out of an old rail wagon | fits the rail theme, largest cross | looks most like a building | medium |
| M3 | Wash gantry | spray arch rolls over the squad | healing is visible, no lying pose needed | reads as washing first | small to medium |
| M4 | Star ward | lamps dip over five stretchers | one bed per man | much red light, needs a lying pose | medium |

**Recommendation:** M3.

## Questions for the owner

1. Are the bays bought as expansions on the HQ (as drawn), and what do they cost?
2. Do the four men in the hatch count as a squad that can die and be replaced, or as part of the building?
