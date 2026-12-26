# Shield rail base: ten powerful defenses on the track

**Design only, nothing is built.** Written 2026-12-25.
Pictures: `Saved/Concepts/ShieldRailDefenses/` (`00_ContactSheet.png` and one picture per design).
How the base works today: [ShieldRailBuilt](ShieldRailBuilt.md), [ShieldRailTrackKit](ShieldRailTrackKit.md), [ShieldRailPlates](ShieldRailPlates.md).

**(u)** marks a number that is an unreviewed proposal. Nothing here has been balanced. Calibres and gun counts describe the drawing;
they are proposals too.

## Round 2 (2026-12-25): eleven new sketches, pick one per row

The owner chose 1, 2, 5 and 10 from round 1 and gave new rules. The round 1 text further down stays for reference; **where they differ, round 2 counts.**
Pictures: `Saved/Concepts/ShieldRailDefenses2/` (`00_ContactSheet.png`, then one file per sketch). Design only, nothing is built.

**Look, decided by the owner:** Director of Shield. Brown, sand and olive camo, and the red star shield emblem on every building.
The red, white and black camo of round 1 belongs to the Director of Forge and is not used any more.

**The reload rule for the turret and the B-4 (owner):** fire, then the carriage fetches ammunition at the HQ, and only when it is back does the normal reload start.
So the time between shots = **carriage trip + reload**. The trip time depends on the length of the track, so a defense close to the HQ fires faster.
For the Katyushas and the barrels the same rule is a proposal **(u)**.

### 1. Rail turret (2 sketches)

Owner's rules: two enlarged IS-3 guns in veteran camo, 180 mm, strong damage, medium artillery range, own ammunition carriage, 10 s reload after the carriage is back.

| | 1A Armoured turret | 1B IS-3 dome |
|---|---|---|
| Shape | The round 1 building, kept: angular armoured turret on the round base | Same base, but the turret is a giant IS-3 turret |
| Ammunition carriage | Open, shells standing in rows, cartridge cases behind | Armoured box with roof doors |
| Good | Closest to what the owner liked | Recognised at once as "IS-3" |
| Less good | - | The stretched tank turret needs a new, cleaner model |

- **Plate:** both fit the empty plate (32 x 26 m). The barrels reach over the edge.
- **Range in the game data:** `MediumArtilleryRange` = 7480 (about 75 m).
- **Damage:** 180 mm lies between our 152 mm and 203 mm guns. Proposal: per shell a little under the B-4, two shells per salvo **(u)**.
- **Guns:** the real IS-3 gun, 2.7 times longer and 3.5 times thicker. The camo on it is painted for the sketch after the in-game veteran camo; the game has the real texture.

### 2. B-4 pit (3 sketches)

Owner's rules: the real B-4 203 mm with its animations, a new pit in Shield look, lots of sandbags, cheaper than the present pit, normal reload plus waiting for the carriage.

| | 2A Round ring | 2B Square timber fort | 2C Raised mound |
|---|---|---|---|
| Shape | High round ring of sandbags with a lookout nest | Square pit with timber walls and corner posts | Gun stands high on a stepped sandbag mound |
| Shell path | Hand crane, then a cart on a ring rail round the gun | Roller slope through a gate | Winch beam lifts shells up to a roller slope |
| Plate | 30.4 x 22.8 m | 26 x 29 m, pit left of the track | 35.6 x 22.8 m |
| Good | Works for every direction of the gun: the cart always reaches the breech | Cheapest look, most different from the present pits | Clearest gun, very large emblem |
| Less good | The crane is in the way of low shots over the track | Same, and shells arrive at one corner only | Looks least cheap, gun is easy to see and hit |

- **Price now:** `BTX_RusB4HowitzerPit` costs 1600 radixite and 900 metal. Proposal for this one: **1100 and 600 (u)**.
- **Reload now:** 12 s in the pit, 15 s for the towed gun. Proposal: keep the pit's 12 s, started only when the carriage is back **(u)**.
- **Low shots:** the 2.6 m walls of 2A and 2B block the lowest few degrees. Fine for a howitzer.
- **Sandbags:** real bags from the game, laid in new walls. The build needs new wall meshes.
- **Range now:** the pit reaches 12100. Whether the cheaper pit keeps that is open.

### 5. Katyusha battery (3 sketches)

Owner's rules: Katyusha rockets from the project's BM-13 truck, Shield camo instead of Forge camo.

| | 5A Rocket turret | 5B Rocket grandstand | 5C Truck fan |
|---|---|---|---|
| Shape | Six launchers on a turning turret, 96 rockets | Twelve launchers on a concrete stair, 192 rockets | Six whole Katyusha trucks on a raised half ring, 96 rockets |
| Rocket path | Crane swaps complete loaded frames | Winch pulls racks up a slope, crews load each step | Turning table sends carts to each truck |
| Plate | 35 x 27 m | 34 x 31.5 m | 36 x 35 m |
| Good | Fires all round | Biggest salvo | The truck is recognised at once |
| Less good | The carriage shows one frame, a full reload needs six | Fixed direction | Trucks point outward, most ground needed |

- **Game data now:** `Katyusha_M13_132MM` fires 16 rockets, reload 35 s, range 8400. 96 or 192 real rockets would be far too much; proposal: one salvo of 32 to 48 rockets **(u)**.
- **Camo:** the concrete and the trucks have Shield camo. The long launcher rails are plain sand steel in the drawings, because camo made them look like solid boards from the game camera.
- **Real models:** launcher, rocket and truck. They are drawn 1.2 to 1.5 times larger so they can be read from the game camera.

### 10. Fire barrel thrower (3 sketches)

Owner's rules: throws burning barrels, Shield camo and emblems.

| | 10A Steam ramp | 10B Girder trebuchet | 10C Fire wheel |
|---|---|---|---|
| Shape | Curved ramp like a ski jump, driven by a boiler | Very tall trebuchet made of railway girders | Upright wheel, about 13 m across |
| Barrel path | Roll through a door in a fire wall onto a sled | Crane lifts baskets of four over the fire wall | Chain lift fills the wheel |
| Plate | 40 x 26 m | 42 x 28 m | 38 x 26 m |
| Throws | Two barrels, fast and flat | Four at once, far and heavy | Up to twenty, one pair after another |
| Good | Fires most often | Strongest shape on the map | One car load = one full wheel, fits the reload rule best |
| Less good | Turns only a little | Slow, cannot hit close targets | Must spin up, spreads its shots |

- **In the game:** a barrel bursts on landing and leaves burning ground for some seconds **(u)**.
  The project has fire barrel effects made for Paris (`NS_Paris_BarrelFire`, `NS_PAR_LIV2_BarrelFire`); their fit was not tried.

### Suggestion

**1A, 2A, 5A and 10C.** 1A is what the owner already liked. 2A and 5A work in every direction. 10C explains the reload rule by itself.
For pure looks: 10B and 5C.

### Checked and not checked

- **Checked:** every picture was looked at. The parked carriage does not touch anything, except the parts that load it.
- **Not checked:** anything in the game. Costs, damage and reload numbers marked **(u)** are proposals. Whether the larger plates find room in a base is open.
- **Mock-ups:** all buildings, cranes and throwers. Real models: IS-3 gun and turret, B-4, Katyusha parts, track, carriage chassis, sandbags.

### Still open

1. Track cut or carriage lost: does the defense stay silent, or fire very slowly from a small store?
2. Do the Katyushas and the barrel thrower also wait for the carriage?

---

## Round 1: the idea in short

- Every design stands on one concrete plate. One track goes **into** the plate and ends inside the defense.
- **Without a carriage the defense works** with its normal ammunition. A carriage adds a boost for a limited time or number of shots.
- **Bigger designs bring their own plate.** The empty plate you can already buy (`BTX_RusRailPlate`) is 32.1 x 26.0 m. Of that, 19 x 19 m is for the
  building, the track side is a free strip of 9.6 m, and 3.5 m stays free on the other sides. Designs 1, 4 and 8 fit: the car stands on the
  strip, the defense on the 19 x 19 m. Only loose sandbags stand in the free edge.
- They are late and expensive. A limit of one or two per base **(u)** keeps them special.

## Comparison

Size is depth along the track x width.

| # | Design | Job | Plate | Size | Carriage brings | Boost | Effort |
|---|---|---|---|---|---|---|---|
| 1 | Naval turret | Heavy anti-tank, long range | Empty plate | 32 x 26 m | Special armour-piercing shells | More penetration | Medium |
| 2 | Siege gun | Very long range against buildings and groups | Own | 41 x 32 m | Radixite or concrete-breaking shells | Burning radixite field, or extra damage to buildings | Large |
| 3 | Flak tower | Anti-air | Own | 33 x 31 m | Proximity-fuzed shells | Shells burst near aircraft: area damage | Medium |
| 4 | Flame furnace | Stops everything close by | Empty plate | 32 x 26 m | Thick fuel or radixite fuel | Longer flame, or ground that keeps burning | Medium |
| 5 | Rocket battery | One huge salvo on an area, then a long pause | Own | 38 x 28 m | Four full racks | Second salvo at once, or incendiary rockets | Large |
| 6 | Radixite arc tower | Several tanks at medium range | Own | 40 x 31 m | Power cells | One more target per arc | Large |
| 7 | Shield projector | Stops shells, does no damage | Own | 37 x 37 m | Charged condensers | Stronger screen, faster recovery | Large |
| 8 | Fire direction tower | Sight and range for guns nearby | Empty plate | 32 x 26 m | Radar van or spare crew | Wider area, or faster reload nearby | Small |
| 9 | Disappearing battery | Anti-infantry, very hard to kill | Own | 32 x 26 m | Cooling water and belts | Fires without pauses | Medium |
| 10 | Steam mine catapult | Closes off ground you choose | Own | 42 x 26 m | Special mines | Anti-tank, jumping or radixite mines | Medium to large |

Effort counts the defense only. The dead-end track and the supply car are shared work, see below.

## Recommendation: build these three first

1. **Naval turret (1).** It fits the empty plate, so it gives that plate a purpose straight away. A turret on a building is known work here,
   and a shell car next to a gun explains the whole carriage idea at a glance.
2. **Flak tower (3).** The clearest picture of a track that goes into a defense, and a job none of the other nine does. It can use the guns we already have.
3. **Fire direction tower (8).** Smallest amount of work, because range auras exist. It makes the pits and gun cars you already have better,
   so it gives a reason to plan the base around it.

Together they cover tanks, aircraft and support, and use both plate types. Next would be the **shield projector (7)**: it suits this
faction best, but the screen is a new rule for every projectile and needs its own design round first.

## Shared by all ten

### Carriage
- The supply car drives in **forwards**, stops at the buffer stop, unloads and **backs out** the same way. No turning circle is needed.
- It uses the car body of the gun cars: 10.1 x 5.3 m, deck 1.30 m high. Only the load on top differs.
- One car at a time. Crane cars do not enter.
- **Two ways to give the boost:** *delivery* (unload, then leave: 1, 2, 3, 5, 10) and *plugged in* (the boost lasts while the car stands there: 4, 6, 7, 8, 9).
  A plugged-in car keeps the track full and can be shot. That is the price of a lasting boost.

### When the track is cut

| What is cut | What happens |
|---|---|
| Only the last piece, from the loop to the plate | The defense keeps its normal ammunition. No new carriage arrives. A car inside is stuck, but a delivery still counts and a plugged-in boost goes on |
| Every route to the HQ | As built now, the building stops (`OutageRule`). For guns that is harsh, see question 1 |

Repair works as for all other track.

### Shared work, needed once
- **Dead-end track into a plate** (`Spur`, designed in [ShieldRailPlates](ShieldRailPlates.md), not built). It needs one junction, a buffer stop, no parking on it,
  and its end must not count as a route to the HQ.
- **Supply car** with changeable loads. The goods car in [ShieldRailConveyors](ShieldRailConveyors.md) is the same car; also not built.
- **Boost with a carriage**: which load fits which defense, how long it lasts, and a lamp or bar that shows it.
- **Own plates** (2, 3, 5, 6, 7, 9 and 10), made the same way as the plates of today's buildings.
- **The first defense can go in before this work**, without its boost, if the plate is laid out for the track from the start.

## The ten designs

Every design leaves the car free room from the plate edge to its stop. In a check of the drawings, only the parts that must
connect to the parked car touch it (hose in 4, cables in 7, hoses in 9). Those have to swing away before the car leaves.

### 1. Naval turret
- **Job:** kills heavy tanks at long range. Slow to turn.
- **Plate:** empty plate. Turret and loading bay fit without a larger plate.
- **Carriage:** stops in a walled bay behind the turret. A hoist on a rail lifts shells to a slope that rolls them into the base.
- **Movement:** the turret turns all round, both barrels recoil in turn, the hoist travels between car and slope.
- **Crew:** inside the turret, two men at the hoist. The hoist parks over the slope, then the car backs out.
- **Track cut:** normal shells only.
- **Reuse:** the game has 130 mm weapon data (`S_26_130MM_ISU130`, `KS30_130MM_TW`) and turret bunkers. **New:** turret, base, hoist.
- **Weak point:** cannot hit what stands right under the barrels. Infantry and flanks.

### 2. Siege gun
- **Job:** destroys buildings, pits and slow groups from very far. One shell at a time, with a long reload. Much bigger than the B-4 pit.
- **Plate:** its own. The turntable needs a round pit about 20 m across.
- **Carriage:** stops under a tower crane. The crane lifts one shell to the loading platform.
- **Movement:** the gun turns until its breech faces the track, lies flat, is loaded, turns back and rises (small picture). Strong recoil along the carriage.
- **Crew:** on the loading platform and in a control bunker. The crane swings away, then the car backs out.
- **Track cut:** normal shells from the store under the platform.
- **Reuse:** weapon and crater behaviour of `B4_203MM_Pit`. **New:** gun, turntable, crane. The gun in the picture is a mock-up.
- **Weak point:** useless up close. While loading it points away from the enemy, and everybody sees that.

### 3. Flak tower
- **Job:** protects the middle of the base against aircraft. High up, so walls and buildings do not block it. The Bofors pit is one gun on the ground
  with a small area; this is eight barrels and a radar for the whole base.
- **Plate:** its own. The tower stands over the track.
- **Carriage:** drives into a gate in the tower. A lift on the side wall takes the shells to the roof.
- **Movement:** four twin guns turn on their own, the radar turns all the time, the lift goes up and down.
- **Crew:** in the four gun tubs and on the roof. The car backs out through the same gate.
- **Track cut:** normal shells only.
- **Reuse:** our autocannon mesh is in the picture; anti-air targeting exists. **New:** tower, radar, lift.
- **Weak point:** heavy guns from the ground. Tall and easy to see. The guns cannot aim at units close to the wall.

### 4. Flame furnace
- **Job:** nothing gets past it at short range. A blast furnace that was turned into a weapon.
- **Plate:** empty plate. Furnace and tanks fit on it, and a simple plate suits a weapon you want at the edge of the base.
- **Carriage:** a tank car couples to a filling hose.
- **Movement:** the ring with three lances turns, flames sweep over the ground, the top burns brighter while it fires.
- **Crew:** behind the wall of the bay, one man on the hose. The hose is lifted off and the car backs out.
- **Track cut:** the tanks behind the furnace keep the normal flame going.
- **Reuse:** flame weapon code (`FlameThrowerWeapon`), flame turret, the behaviour that changes flame colour. **New:** furnace, ring, tanks.
- **Weak point:** short range. Any gun that outranges it wins. The fuel tanks blow up when it is destroyed.

### 5. Rocket battery
- **Job:** 48 rockets on one area, then a long pause. Breaks up an attack before it arrives.
- **Plate:** its own. The gantry needs room between car and launcher.
- **Carriage:** brings complete racks. A gantry crane swaps an empty rack for a full one over a lift table.
- **Movement:** the launcher turns and tilts, rockets leave in a ripple, then it lowers for loading.
- **Crew:** in a small bunker while it fires, at the gantry while it loads. Empty racks go back with the car.
- **Track cut:** slow reload by hand.
- **Reuse:** `Rocket_300MM_Drilling` (a German 30 cm rocket) as weapon data to start from, several-rockets-at-once code (`UWeaponStateMultiProjectile`). **New:** launcher, racks, gantry.
- **Weak point:** helpless between salvos. Weak against single fast tanks.

### 6. Radixite arc tower
- **Job:** lightning that jumps to the nearest tanks. Always hits, medium range.
- **Plate:** its own. The cooling towers stand beside the main tower.
- **Carriage:** three glowing power cells. A gate over the track lowers red contacts onto them.
- **Movement:** contacts drop, rings light up from bottom to top, the ball glows, the arc strikes. Steam from the cooling towers.
- **Crew:** three men at the gate, well away from the tower. Contacts rise and the car backs out.
- **Track cut:** fires slower on its own power.
- **Reuse:** `UWeaponStateMultiHitLaser` as a base, our cooling towers (in the picture). **New:** tower, arc effect, contact gate.
- **Weak point:** needs warm-up time. Little damage to infantry. If the cooling towers are hit, it has to pause **(u)**.

### 7. Shield projector
- **Job:** a screen that stops shells and bombs over part of the base. It does no damage. The faction is called Shield, so this could be its best-known building.
- **Plate:** its own, 37 x 37 m, because the track ends in the middle of the ring.
- **Carriage:** condensers. Two plugs come in from the sides.
- **Movement:** six horns light up one after the other, the screen closes from the ground to the top, rings show where a shell hits.
- **Crew:** at the two plug stations. The plugs pull back and the car leaves through the gap in the ring.
- **Track cut:** a weaker screen that recovers slowly.
- **Reuse:** material settings of existing glow effects. No screen that stops shells was found in the game. **New:** almost everything.
- **Weak point:** troops and tanks walk straight through. Enough fire breaks it. The horns stand in the open.
- **Radius in the picture:** 27 m **(u)**.

### 8. Fire direction tower
- **Job:** support. Guns, pits and gun cars in its area see and shoot further. No weapon of its own.
- **Plate:** empty plate. The tower is only 9 to 12 m wide, and you can choose a plate in the middle of your guns.
- **Carriage:** a radar van or a van with spare crew docks at a platform.
- **Movement:** the head with rangefinder and horns turns slowly, searchlights sweep and lock on a target.
- **Crew:** in the head, at the lights and on the platform. The van unplugs and backs out.
- **Track cut:** normal range bonus only.
- **Reuse:** `RadiusImprovedRangeAura`, `RadiusCommandAura`, searchlights from the Sd.Kfz. 7. **New:** tower and head.
- **Weak point:** cannot defend itself, and is a target the enemy wants to hit first. Several towers must not add up.

### 9. Disappearing battery
- **Job:** machine cannons against infantry. When hit hard, the guns drop into the floor and the lids close.
  The DShK pit is cheap and open; this one is made to survive artillery.
- **Plate:** its own, although it is as big as the empty plate. The fort stands in a U round the track and is 23 m wide, so it needs the edge that
  the empty plate keeps free.
- **Carriage:** drives between the guns. Water hoses and belts are connected.
- **Movement:** five armoured domes rise, turn and fire, and drop again under steel lids (small picture).
- **Crew:** entirely inside, the best protected of all ten. Hoses off, then the car backs out.
- **Track cut:** the guns overheat and must pause.
- **Reuse:** `VYa_23MM_Il2` as an example for 23 mm data. **New:** fort, domes, rise and drop movement.
- **Weak point:** does not fire while it is closed, so artillery can keep it silent. Weak against heavy tanks.

### 10. Steam mine catapult
- **Job:** throws mines onto ground that you choose. Slows an attack and steers it to your guns.
- **Plate:** its own, 42 m deep, because the parts stand in one line.
- **Carriage:** mine cassettes. A roller bed moves them to a revolving store.
- **Movement:** the store turns, a mine drops on the slide, steam throws it, the catapult turns to the next spot. White steam at each throw.
- **Crew:** at the rollers and the store, one man in the boiler house. Empty cassettes go back.
- **Track cut:** simple mines, slowly.
- **Reuse:** mines and scatter pattern of `GA_AirMinefield`. **New:** catapult, store, boiler house.
- **Weak point:** no direct fire at all. Mines can be cleared. Needs a limit on mines on the map for speed **(u)**.

## What in the pictures is real

- **Our own models:** the autocannons on the flak tower, the cooling towers at the arc tower and the sandbags.
- **From the earlier shield rail concept pictures:** track, plate, HQ parts, camouflage and materials.
- **Mock-ups:** all other guns, towers, cranes, searchlights and loads.
- **The people** show scale and where the crew stands.

## Checked and not checked

- **Checked in the drawings:** car clearance, and that 1, 4 and 8 fit the empty plate. Designs other than 2 and 4 were checked for clearance
  before the last small changes to lights, cameras and effects.
- **Checked in the code by name:** the classes and weapon names above exist. How well each one fits was not tried out.
- **Not checked:** anything in the game, balance, cost, frame rate, whether the larger plates find room in a real base, and co-op.

## Questions for the owner

1. **All track cut: should these defenses stop?** As built now they would go silent. Proposal: they keep firing slowly with normal ammunition, and only the boost is lost.
2. **Does a carriage come by itself or by order?** Proposal: you order it, because then the choice of ammunition is a decision.
3. **How many per base?** Proposal: one of 2, 5, 6 and 7 each, two of the others **(u)**.
4. **Is a screen that stops shells wanted (7)?** It changes how artillery and aircraft work against this faction.
5. **Does the enemy AI get them too, or only the player?**
6. **Which three do you want first?**
