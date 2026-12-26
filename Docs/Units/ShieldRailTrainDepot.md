# Shield rail base: armoured train depot

**Design 3, the roundhouse, is built:** see [ShieldRailRoundhouse](ShieldRailRoundhouse.md). Designs 1 and 2 are drawings only. Written 2026-12-25.
Pictures: `Saved/Concepts/ShieldRailTrainDepot/` (`00_ContactSheet.png`, and one picture per design with the whole train from the side).
How the base works today: [ShieldRailBuilt](ShieldRailBuilt.md), [ShieldRailTrackKit](ShieldRailTrackKit.md), [ShieldRailPlates](ShieldRailPlates.md).

**(u)** marks a number that is an unreviewed proposal. Plate sizes, wagon sizes, calibres and gun counts are those of the drawing; they are
proposals too. *Today* marks what the game has now.

## The idea in short

- The depot builds **one large armoured train**. It drives round the outer loop by itself and shoots at what it passes.
- Its price is part of the design: it is expensive, other carts must make room for it, and it only patrols a closed loop.
- Each design is a pair: a depot and its own train.

| | 1 Gantry yard | 2 Drive-through shed | 3 Roundhouse |
|---|---|---|---|
| Depot | Open yard, a gantry over the track | Long closed shed with a door at both ends | Turntable with four stalls |
| Train | **Gun train**: 5 wagons, 4 tank turrets | **Siege train**: 4 wagons, one 203 mm howitzer, flak | **Train of your choice**: motor wagon and 3 wagons you pick |
| Job | Kills tanks near the loop | Hits buildings and groups far away | Whatever the base lacks: rockets, flak, troops |
| Train length | 45.0 m | 39.6 m | 39.6 m |
| Joins the loop | One dead-end track. Backs home the way it came | Out at one end, home at the other. Always the same way round | Couples up outside, then drives off. Two ways out |
| Plate | 54 x 25 m | 59 x 27.5 m | 40 x 40 m |
| Where | Anywhere, also on an island | On the edge of the HQ group, the loop runs round it | On the edge of the HQ group, the loop runs round it |
| Protection in the depot | None | Best | Good, and each wagon on its own |
| When the loop is cut | Drives up and down on what is left | Waits, or backs home slowly | Drives up and down on what is left |
| Main weak point | Open yard | Little use close by; needs the most room | Weakest guns; blocks the loop while it couples up |
| Effort | Medium | Large | Large |

## Recommendation: the gantry yard (1)

- It needs the least new track work: the dead-end track is already designed for the defenses and the plates.
- The train looks the same from both ends, so the rule *cars never turn round* stays true.
- The player sees the train being built wagon by wagon, and the enemy can see and attack it. That fits a unit this strong.
- It is the only one that also works on an island, so it finds room on a narrow map.

Later, the **choice of wagons** from design 3 can be added to this yard without the roundhouse. The gantry can put any turret on any wagon.
Second choice is design 3 if you want the choice of wagons from the start. Design 2 is the best looking building but needs the most room.

## Shared rules

### The wagons and the bends
- **Today's car cannot be coupled closely.** It is 10.1 x 5.3 m with square ends. On a 12 m bend two coupled cars stand about 50 degrees to each
  other, and their inner corners overlap by 1.3 m. They would need a gap of about 2.5 m.
- **New chassis:** 9.0 m long and 5.0 m wide, the ends narrow to 2.8 m, 1.2 m between wagons. The control car of design 1 is 6.6 m long.
  On the tightest bend 0.27 m stays free between the bodies. An S-bend and a full half turn give the same result, so no straight track is
  needed between two bends.
- The wagon stands on the track with its two bogies, 5.4 m apart (3.4 m on the control car). In a bend it reaches 2.6 m to the outside and
  2.8 m to the inside. Today's car reaches 3.2 and 3.0 m. So **it fits everywhere where today's car fits**.
- Weapons stand in the middle of a wagon. Long guns lie along the train in doors and bays. Rocket racks lie across it.

### Length
- At most **45 m** and at most **a quarter of the loop (u)**. The loop round the HQ alone is about 175 m, so it is just too short for the gun
  train. One bought plate solves that.
- Shorter is always possible: the train may leave with fewer wagons.

### Patrol
1. The button *Patrol* works when the loop is closed and long enough. Otherwise it says why not.
2. The depot asks for a free stretch of loop. The signals turn red, carts leave that stretch, the train drives out.
3. It goes round at 3 m/s **(u)**. Today's cars drive 5 to 6 m/s. A loop of 180 to 270 m takes 60 to 90 seconds.
4. It slows down when it sees an enemy, and the player can stop it at a place on the loop.
5. *Home* sends it back to the depot. It also goes home by itself at 35 % health **(u)**.

### Other carts
- **The train goes first.** A cart that would meet it drives ahead of it to the next side track and waits there.
  A cart behind it follows at a distance.
- It never drives through other carts. Today a cart does that after waiting 5 seconds. That would look wrong for a train.
- The place it needs is longer than one car: today every distance is measured from middle to middle of single cars.
- Vehicles and troops that want to cross the loop wait too. The train takes about 15 seconds to pass a training exit **(u)**.

### What the train needs from the passing tracks
The passing tracks are in [ShieldRailPassing](ShieldRailPassing.md).
- **The carts go aside, not the train.** So a passing track only has to be long enough for one or two carts.
- The middles of the two tracks 6.5 m apart, as proposed there. That is enough beside the train, also in a bend.
- One waiting place about every 60 m of loop **(u)**. A link, or a dead-end track without a cart in it, counts too.
- On a base without any of these the crane and the train get in each other's way. Then the train should wait at home while something is built.

### Cut track, repair, loss
- **Cut ahead:** the train stops 10 m before it **(u)** and keeps shooting. Cut under a wagon: that wagon is damaged and the train stands still
  until the track is repaired. Repair works as today: 40 metal, 6 seconds.
- **Health:** one bar for the whole train. At fixed steps a wagon burns out and its guns stop, but it keeps rolling **(u)**.
  This is much simpler than wagons that uncouple, and it still shows damage well.
- **Repair:** only in the depot, slowly and for metal. Burnt-out wagons get new guns there.
- **Lost train:** the wreck blocks the loop for 20 seconds **(u)**, then sinks as cars do today. The depot builds a new one, wagon by wagon.
- **One train per player (u).** It does not count as one of the four gun cars.
- **Price (u):** depot 800 metal and 400 Radixite, like the war factory today. The train is paid **per wagon**, about 250 metal and 120 Radixite
  each. In one sum it would not work: an HQ can only store 1000 metal and 500 Radixite. A burnt-out wagon costs half.

### When the depot is destroyed
- A train inside is lost with it. Its track inside the plate is destroyed; the loop stays whole.
- A train on patrol drives on, but it can no longer be repaired or replaced. A new depot takes it over.
- When the HQ is lost, the train stops where it stands, like all cars today. It still shoots.

## 1. Gantry yard with the gun train

- **Train, from front to back:** control car, gun wagon, steam engine, gun wagon, control car. Each gun wagon has a T-34-85 turret in
  front and a KV-2 turret behind and above it, so both can fire forward. The engine in the middle pulls one half and pushes the other.
  Real Soviet armoured trains were built this way.
- **Control cars** carry sandbags, a machine gun, spare rails and sleepers. They set off mines first. **Idea (u):** the crew repairs one cut
  per lap for free. The train then also looks after your loop.
- **How it is built:** the gantry travels over the track and lifts turrets, plates and bogies from the store. After each finished wagon the train is
  usable, only shorter.
- **Out and home:** forwards out through the dead-end track, either way round. Home: it passes the junction, stops and backs in.
- **Track cut:** it drives up and down on the part that is left. When its own dead-end track is cut, it cannot get home or out.
- **Strong:** four big guns, armour on all sides. No blind side: both ends are the same.
- **Weak:** nothing protects the train in the yard. No guns against aircraft. Long, so it blocks the loop longest.
- **Reuse:** T-34-85 and KV-2 turrets with their weapons, wheels of the rail cars, track kit, plate. **New:** chassis, engine, armoured bodies, gantry with
  its movement, water tower.

## 2. Drive-through shed with the siege train

- **Train, from front to back:** steam engine, 203 mm howitzer, shell wagon with a crane, flak wagon with two twin autocannons.
- **Fires only while it stands.** It stops, four legs come down, the howitzer turns and rises (small picture). The crane hands over shells.
  Then it drives to another place on the loop, so the enemy cannot simply shoot back at the same spot.
- **Out and home:** out at one end, round the loop, in at the other end. It never has to back up, so the engine is always in front.
- **The shed track joins two sides of the loop.** While the train is out, both doors can stay open and **carts can use the shed as a second way**.
- **Track cut:** the patrol is off. It fires from where it is, or backs home at half speed. With one door blocked it uses the other.
- **Strong:** thick roof against aircraft and artillery. Reaches far beyond the base. Flak protects the train.
- **Weak:** the howitzer cannot hit what is close. Useless while it drives. The shed needs a 59 m wide side of the base, and a long part of
  the loop runs round it, where the enemy can cut it.
- **Reuse:** the B-4 howitzer that is in the game, the twin autocannon, camouflage and roof style of the HQ shed, doors and signals. **New:** shed, engine, wagons,
  legs, a junction with one bend instead of two.

## 3. Roundhouse with the train of your choice

**Built 2026-12-25**, with wagons made from the Soviet train that was in the game already. What differs: [ShieldRailRoundhouse](ShieldRailRoundhouse.md).

- **Train:** an armoured motor wagon with a cab at both ends and a T-34-85 turret, and up to three wagons.
  The picture shows rockets, flak and troops. Others that fit the same chassis: flame thrower, mine layer, repair **(u)**.
- **Each stall builds one wagon.** Click a stall to choose what it makes. A burnt-out wagon goes back to its own stall and only that one is paid.
- **How it couples up:** the turntable takes a wagon from its stall and turns it to the exit, the train backs up to it, and so on. This takes about
  30 seconds **(u)** and blocks a piece of the loop all that time.
- **Out and home:** two exits on two sides of the plate. If one is cut, the table turns to the other. Coming home, the wagons are put away one by one.
- **Track cut:** like design 1, because the motor wagon drives both ways.
- **Strong:** fits what the base lacks. Smallest plate, as big as that of the HQ. Four stalls mean that one bomb does not destroy the whole train.
- **Weak:** the lightest guns of the three. Slow to get going. Everything depends on the table: when it is hit, nothing comes out **(u)**.
- **Reuse:** Katyusha launcher, twin autocannon, T-34-85 turret, and the roundhouse idea and track plan that were not picked for the HQ
  ([ShieldRailHQ](ShieldRailHQ.md), design 2). **New:** building, moving table, wagons, a menu for the wagons.

## Work needed

| Part | What the game has | What is missing |
|---|---|---|
| A train as one unit | `ATrainUnit`: selection, orders, turrets and wagons on one spline; howitzer and T-34 trains use it | It clamps at the ends of the line, so it cannot go round a loop. It takes a road spline, not the rail network |
| Wagons in bends | `ASovietCargoTrain` seats every car on two bogie points | Take that over |
| The way to drive | `ShieldRailTravel::FindRoute` and `FShieldRailWay` | A way that goes round; the tail must follow the same way as the head |
| Meetings | `UShieldRailTrafficComponent` keeps single cars apart | Length of a train, right of way, sending carts to a side track |
| Dead-end track | HQ exit; `Spur` is designed, not built | Needed for 1. Shared with defenses, factory and refinery |
| Track through a plate | - | Needed for 2 |
| Building, menu, prices | Same as the other rail buildings | New entries, icons, own plates |
| Enemy AI, co-op | Cars are sent to the guest | When to buy it; the wagons of the train |

The train meshes in the game (`SM_SovietTrain_Locomotive` and its wagons) are **not usable here**: the engine is 19.5 m long and only 3.3 m wide.
It cannot take a 12 m bend.

**Order to build (u):** chassis and one gun wagon that drives behind a gun car, then right of way, then the dead-end track with the yard.

## Decisions for the owner

1. Which depot and which train? They can be swapped, except that the one-way siege train without backing up needs the shed.
2. Does the train patrol by itself, or only on order? Proposal: by itself after one click, and it can be stopped anywhere.
3. One health bar for the train, or one for each wagon? Proposal: one bar.
4. May the control car repair cut track by itself (design 1)?
5. When the depot is lost, does the train drive on? Proposal: yes.
6. One train per player, or more on a very large base? Proposal: one.
7. Is the loop allowed to be closed for vehicles for about 15 seconds each lap? If not, the train must wait at training exits.
8. ~~Which camouflage?~~ **Decided by the owner:** Director of Shield: brown, sand and olive, with the red star shield emblem
   (see [ShieldRailDefenses](ShieldRailDefenses.md), round 2). All pictures here use it.

## Checked and not checked

- **Calculated:** wagons on bends of 90 and 180 degrees and on S-bends of 12 m radius (`source/bends.py`).
- **Checked in the drawings:** the bodies of all wagons were moved in steps of 0.5 m out of the depot, over the junction and along the loop,
  and for design 2 also home. They touch nothing except the closed door of design 2, which rolls up. In this check guns,
  cranes and people are not included. In the roundhouse the way from the table to the loop was checked, not the turning table.
- **Real models in the pictures:** T-34-85, KV-2 and Katyusha, B-4 howitzer and twin autocannon (some are drawn larger or smaller than in the game), rail car wheels,
  track, plate textures, HQ, gun car. **Mock-ups:** depots, wagon bodies, engine, gantry, cranes.
- **Not checked:** anything in the game: balance, prices, frame rate, whether the plates find room on real maps, the AI, co-op.
