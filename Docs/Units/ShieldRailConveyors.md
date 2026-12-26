# Shield (Rails): goods deliveries

Design only. Nothing here is built. Every number marked **(u)** is an unreviewed proposal.
No existing price or unit value changes.

Pictures: `Saved/Concepts/ShieldRailConveyors/`

| File | Shows |
|---|---|
| `0_ideas_overview.png` | the six ideas |
| `1_goods_cars_in_action.png` | the recommended system, factory stocked, barracks almost empty |
| `2_crane_close.png` | the dock and its crane |
| `3_purchase_depot.png` | buying a goods car in the Depot menu |
| `4_dock_states.png` | a dock when full, almost empty, and cut off |

## What "conveyor" means here

| Reading | For the player | Verdict |
|---|---|---|
| Goods cars on the track | You see cars drive to a building and a crane empty them. Cutting track matters more. | **Recommended** |
| Fixed belts between buildings | A steady link. It ignores the track and stands in the way of tanks. | No |
| Both | Cars bring goods to the plate; a short roller belt takes them inside. | The belt is part of the dock, not something to buy |

The request asks for goods that cranes take out, at the places where track meets a building. Only cars need both.

## Six ideas

### 1. Goods cars (recommended)
- **Buy:** Rail tab, *Goods car*, click a building. The price covers one car and the crane on that plate.
- **Boost:** that building works faster while it has crates.
- **Goods:** crates that suit the building: shells, engines, gearboxes.
- **Crane:** a small tower crane on the plate lifts four crates from the car to a roller belt.
- **Cut or raid:** the car takes another way if there is one. If not, the stock runs out. Shooting the car stops the next load.
- **AI:** buys one for its first factory when it has points to spare.
- **Weak point:** more traffic on the loop and through the HQ door.

### 2. Supply train
- **Buy:** one engine, then wagon after wagon.
- **Boost:** every building on its round, a little each. More wagons, more crates per stop.
- **Goods:** each wagon has its own kind.
- **Crane:** each stop has a crane; the train waits until it is done.
- **Cut or raid:** one cut stops all boosts. A great target.
- **AI:** simple, one round and no choices.
- **Weak point:** a 30 m train blocks the loop for gun cars and cranes. It needs a closed loop.

### 3. Belts
- **Buy:** draw a raised belt between two neighbouring buildings, paid per metre.
- **Boost:** constant, for both ends.
- **Goods:** the product of the one for the other.
- **Crane:** a grab crane at the end feeds the building.
- **Cut or raid:** destroy any piece and the boost stops. Track does not matter.
- **AI:** has to find a clear straight line each time.
- **Weak point:** makes the railway less important, blocks tanks, and needs its own placement and repair.

### 4. Magazine wagon
- **Buy:** one large loaded wagon. Right-click a plate to send it there.
- **Boost:** the building where it stands, until you move it.
- **Goods:** one mixed load that never runs out.
- **Crane:** lifts a crate now and then.
- **Cut or raid:** it can be shut in by a cut, but keeps boosting where it is.
- **AI:** parks it at the building with the longest queue.
- **Weak point:** little happens after it is parked.

### 5. Works lines
- **Buy:** pick a source building, then a target building.
- **Boost:** refinery feeds factory, fuel depot feeds mortar, and so on.
- **Goods:** the real product of the source.
- **Crane:** one loads, one unloads.
- **Cut or raid:** losing one building weakens the next ones too.
- **AI:** needs a plan for the whole base.
- **Weak point:** hard to learn, and the refinery often finds no place in a rail base.

### 6. Express load
- **Buy:** pay for one delivery to one building.
- **Boost:** strong and short, for example +50 % for 45 s **(u)**.
- **Goods:** one stack, used at once.
- **Crane:** unloads while the building already speeds up.
- **Cut or raid:** stop the car and the payment is lost.
- **AI:** easy to use badly.
- **Weak point:** many clicks, most of them in the middle of a fight.

## Recommendation: goods cars

It uses the track, the new connections and the cranes. It is one click per building and then runs by itself.
It also gives raiders a target worth shooting at.

**One rule for every boost: goods shorten time. They never give free units, points or resources.**

### The nine buildings

| Building | Goods | Boost | Why |
|---|---|---|---|
| Vehicle factory | engines, armour | trains 15 % faster (u) | first version; the most useful boost |
| Barracks | shells, rations | trains 15 % faster (u) | first version |
| Assembly yard | gearboxes, turrets | trains 15 % faster (u) | first version |
| Construction crane | cement, beams | builds defenses 15 % faster (u) | later; the work swings have a fixed length |
| Refinery | coke, chemicals | same output, sooner (u) | later; it often has no place in the base |
| Cold mortar | shells, coolant | a strike every 75 s, not 90 s (u) | **owner decides**; more artillery is felt by the enemy at once |
| Research centre | none | no boost | it does no timed work |
| Air drop field | none | no boost | faster drops are free units |
| Fuel depot | none | no boost | faster fuel is free points, and its crane is busy with trucks |

"15 % faster" means the time is divided by 1.15. The price of the unit stays the same.

### Buying and upgrading

1. Select the HQ and open the **Rail** tab of the Depot menu. *Goods car* stands next to the gun cars.
2. Plates that can take one show their dock. Hover a plate: car, crane and belt appear in green, with the boost and price.
3. Click. The dock is built on the plate, then the car leaves the HQ door.
4. Later: **Heavy load**, a button on the building. Bigger crates, same four lifts: +25 % instead of +15 % **(u)**.

| | Player | AI |
|---|---|---|
| Goods car with dock | 180 metal (u) | 12 points (u) |
| Heavy load | 120 metal (u) | 8 points (u) |

There are no running costs. A plate that cannot take a dock shows red with the reason, as in the placement preview.

### Limits against stacking

- One goods car per building. A second one is refused.
- Four goods cars per base **(u)**, and not more than one per 120 m of track **(u)**.
- Two buildings of the same kind may each have one.
- Loads do not add up. Four crates last 4 minutes **(u)**, and that is the most a dock holds.

### The run

- The building uses one crate per minute **(u)**, but only while it trains. An idle building saves its stock.
- The car fetches a new load 40 s after a full dock, while the first crate is in use **(u)**.
- The boost is fixed when a unit **starts**. A unit that started with goods keeps its time.

**Timetable check.** A small simulation of one hour: 45 to 170 m of track, four gun cars also using the door,
9 s per crate, 6 s loading. Script: `Saved/Concepts/ShieldRailConveyors/source/timetable_check.py`.

| Set-up | Dock empty | HQ door in use |
|---|---|---|
| 4 cars, 4 crates of 60 s, two on the way at once | 0.1 % of the time at most | 53 % |
| 4 cars, same, but only one on the way | 11 to 13 % | 32 % |
| 4 cars, 3 minutes of stock | 8 to 12 % | 45 % |
| 6 cars | up to 2.4 % | 56 % |

So: four crates, two cars on the way, four cars at most. The simulation has no traffic jams, no bends and no cranes
in the way, so the game will do worse.

### Sharing the track

| Order | Who goes first |
|---|---|
| 1 | a car with a player order |
| 2 | the construction crane |
| 3 | a gun car with an enemy to meet |
| 4 | a goods car |
| 5 | a gun car on guard |

- At a **dead-end** dock the car waits in the dock. It blocks nobody there.
- At a **through** dock the loop itself runs past the building. The car may only stop to unload. Then it leaves and parks
  like an idle gun car. Four crates at 9 s close that side of the loop for 36 s in every 240 s (15 %); others go
  the other way round.
- If something with a higher rank needs to pass, the goods car drives off after the crate on the hook.
- Gun cars and the crane never park in a dock. The crane arm of the rail crane is 10.1 m high and would hit the dock crane.
- At most two goods cars are on the way. The others wait for the door.
- Cars never drive back into the HQ hall today. That is new behaviour and the largest risk.

### Cuts, raids and losses

- The rule for the building does not change: it stops only when no route to the HQ is left.
- Cut with another route: the car takes it. The boost goes on.
- No route left: the building stops, as today. Its crates stay and are used after the repair.
- Only the dock spur cut: the building works, but gets no new crates. The lamp goes amber, then red.
- Car destroyed: a new one leaves the HQ after 90 s, free **(u)**. The boost ends if the stock runs out first.
- The dock crane can be destroyed on its own; repair crews restore it **(u)**. It goes with the building.
- Goods cars have no gun and light armour.

### What the player sees

- **Crates on the belt** are the stock. No bar is needed to read it from the normal camera.
- **Lamp on the dock:** green = stocked, amber = last minute, red = empty.
- **Crane and belt** move only during a delivery.
- **Tag** with crate, +15 % and time left: only while the HQ, a rail car or that building is selected.
- **Training queue:** a small crate on the unit in training if it started with goods.
- **Quick access buttons:** an amber or red lamp on the building. Nothing while all is well.

### The AI

- Buys the first car after its first factory, only with points nothing else waits for. Order: factory, assembly yard, barracks.
- Never buys one before the first gun car, or while track waits for repair.
- Heavy load after Tier 2.
- Never moves a car to another building.

### Co-op

- `AShieldRailCar` is already copied to the guest. It needs one more byte for the crates on the car.
- Each dock sends: plate, crates left, lamp, crane position. The guest sees everything and needs no simulation.
- A new field means a new protocol number. Buying as a guest needs a new order message.
- Today a guest is not told that a building is cut off. The lamp would show it.

### Performance

- At most 4 more cars and 4 cranes per base. The crane ticks only while it unloads.
- Crates are fixed places that are shown or hidden, not new actors.
- No physics and no lights; the lamp only glows.

## What a connection must offer

| Need | Size |
|---|---|
| Dock point | position on the track centre line, direction, dead end or through |
| Straight track | 14 m for a 10.1 x 5.3 m car |
| Crane foot | 4 x 4 m of clear plate, middle 5 to 8 m from the middle of the track |
| Belt or drop place | about 10 x 3 m along the track, or 3 x 3 m if there is no room for a belt |
| Clear air | 12 m around the crane, up to 9 m high, above the car and belt |
| Keep off | vehicle exits, harvester lanes, the outer strip that other track shares |

The plate design was still being made when this was written. Its draft has a dead end at the factory and refinery, and the loop
running through the plate at the other seven. Two things to settle together:

- **Through docks** (barracks and assembly yard in the first version) close a side of the loop during unloading. A short
  dead end would be better where the plate has room.
- **Barracks:** the draft leaves about 4 m between track and building. The crane foot does not fit there; it must stand at the end of
  the building or on the outer side.

## Where it goes in the code

| Part | Place |
|---|---|
| Faster training, enemy base | `UEnemyBuildingTrainerComponent`: the job time is set from `TrainingTimeMlt`; divide it by the boost when the job starts |
| Faster training, player | `UTrainerComponent`: shorten `TotalTrainingTime` when an item starts; the cost is spread over that time, so the price stays |
| Car | new `EShieldRailCarKind::Goods` in `UShieldRailTrafficComponent`; needs "drive back into the hall" |
| Health of the car | today the turret carries it; a small stowed turret can do that for a car without a gun |
| Docks and stock | new component beside `UShieldRailSupplyComponent`; use its `GetIsCutOff` and `OnSupplyChanged` |
| Crane | `AMissionFuelCrane::StartUnloadingTruckOnce` lifts pieces named `Cargo*` from an actor; reach 1.6 to 11.8 m |
| Track kind | a dock mark like `Exit`, so parking and guard places skip it |
| Settings, prices | `UShieldRailSettings` |
| AI buying | `USkirmishShieldRailComponent`, next to `ThinkGunCars` |
| Co-op | `ShieldRailWire`, `AShieldRailNetPart`, `RTSNetRuntimeActorKinds.cpp` |

## Assets

- Goods car: chassis of the gun car with a cargo deck and side rails (new mesh, existing materials).
- Crates: one wooden case, one shell case, one engine case. Same size, so the crane does not care.
- Dock: roller belt, end housing, lamp (new meshes, existing materials).
- Crane: child Blueprint of the fuel crane.
- Icon and portrait for the goods car.

## Steps

1. **First version:** factory, barracks, assembly yard. One level, +15 %. AI only. Existing fuel crane. Lamp and crates.
2. The player's Depot button, tag and queue mark; co-op.
3. Heavy load; construction crane; sending a car to another plate.
4. If the owner wants it: cold mortar, refinery.

## Open choices for the owner

1. Goods cars as the meaning of "conveyor"?
2. May the cold mortar fire more often?
3. Lost car: free after 90 s, or paid again?
4. Prices and percentages marked (u).
5. Can the dock crane be destroyed on its own, or only with the building?
6. First version for the AI, or the player's menu at the same time?
