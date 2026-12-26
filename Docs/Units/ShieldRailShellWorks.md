# Shield rail base: shell works

Design 1 is built: [ShieldRailMagazine](ShieldRailMagazine.md). Designs 2 and 3 are only designs. Written 2026-12-25.
Pictures: `Saved/Concepts/ShieldRailShellWorks/` (`00_ContactSheet.png` and one picture per design).
Read with: [ShieldRailDefenses](ShieldRailDefenses.md) (the special cannons), [ShieldRailBuilt](ShieldRailBuilt.md), [ShieldRailPlates](ShieldRailPlates.md).

**(u)** marks a number that is an unreviewed proposal. Nothing here has been balanced or tried in the game.
Plate sizes, heights, shell counts and the way to the cannon describe the drawing; they are unreviewed proposals too.

## The idea in short

- The shell works fills ammo carts with armour-piercing, high-explosive or Radixite shells.
- The player pays **once per cart**. Loads are free, for as long as the works stands.
- A cart does its round by itself: load, drive to a special cannon, unload, drive back.
- The next salvo of that cannon uses the stronger shells. Then it goes back to normal shells until the next cart.
- The works explodes when it is destroyed.

## Comparison

| | 1. Sunken magazine | 2. Filling line | 3. Shell carousel |
|---|---|---|---|
| Picture | `1_SunkenMagazine.png` | `2_FillingLine.png` | `3_ShellCarousel.png` |
| Where shells come from | Deep store under the plate, three lifts | Made on the spot: press, kettles, Radixite filler | Made in the foot, kept in a turning store |
| How they get on the cart | Crane, four at a time | They roll off a sloping table | They slide down a chute, four at a time |
| Shape | Low and wide, three open hatches | Long row of three open bays | Tall round tower |
| Highest part | 12 m (crane) | 11 m (kettles) | 17 m, plus a lightning rod |
| Plate, along the track x across | Own, 33 x 29 m | Own, 43 x 26.5 m | **Empty plate**, 32 x 26 m |
| Loading time | 24 s (u) | 14 s (u) | 8 s (u) |
| Carts it can serve | 2 (u) | 3 (u) | 4 (u) |
| Explosion | Small, goes up | Large, goes out of the open front | Largest, shells land all round |
| Hard to destroy? | Hardest | Middle | Easiest to hit |
| Effort | Medium | Large | Medium |

## Shared rules

### The three shells

Same shapes and colours in all three pictures, on the cart, in the store and on the lamps.

| Kind | Looks like | Effect on the next salvo (u) |
|---|---|---|
| Armour-piercing | Slim, sharp, **white** point | Goes through more armour |
| High-explosive | Thick, blunt, **yellow** | Wider blast |
| Radixite | Cage with **red glowing** core | Leaves a burning field |

### Choosing a kind

- Select the works: three buttons, one kind each. The choice is for all its carts.
- The mast at the works shows it: white, yellow or red lamp.
- A cart that is already loaded delivers what it has. The new kind starts with its next load.
- Later, if wanted: a different kind per cannon.

### The cart

- The body of the gun cars: 10.1 x 5.3 m, deck 1.30 m high. Four rows of four shells, 16 in all. It is the same cart in all three designs.
- **One full cart = one stronger salvo (u).**
- Each cart belongs to one cannon. It waits at the works or at its cannon, never on the loop, where it would block other cars.
- It leaves only when the track end it drives to is free.
- A lost cart is not replaced for free. The player pays for a new one (u).
- Price of a cart: 100 Radixite and 150 metal (u).

### Track

- The track is **one dead end** in all three. It leaves the loop and stops at a buffer stop, so a loading cart never blocks the loop.
- The cart drives in forwards and backs out. One cart at a time.

### How many carts

The loading place decides. The sum below uses 100 m of track to the cannon and the 5 m/s of the gun cars. Loading, unloading (15 s) and
driving in and out are (u).

| | Loading (u) | In and out (u) | Loading place taken (u) | Whole round (u) | Carts that fit (u) |
|---|---|---|---|---|---|
| 1 | 24 s | 10 s | 34 s | 89 s | 2.6, so **2** |
| 2 | 14 s | 14 s | 28 s | 83 s | 3.0, so **3** |
| 3 | 8 s | 10 s | 18 s | 73 s | 4.1, so **4** |

This has no traffic jams and no other cars. A longer way gives room for more carts, a shorter way for fewer.

### The explosion

- It always happens when the works is destroyed, also while a cart is loading. That cart is lost.
- As built, a blast of 60 damage or more hurts track, and a section has 700 health. So the works can cut its own track end.
- In the pictures the loop runs 17.5 m from the plate. **None of the three may cut the loop (u)**, or one lost building stops the whole base.
- The player sees the danger circle while placing the building (u).

### When the track is cut

| What is cut | What happens |
|---|---|
| The dead end of the works | No cart gets in or out. Carts on the way still deliver, then wait at their cannon |
| The way from works to cannon | The cart takes another way round the loop if there is one. If not, it waits where it is. The cannon keeps firing normal shells |
| The dead end of the cannon | The cart waits at the works with its load. It leaves after the repair |
| Every way to the HQ | As built, the works stops, like other buildings (`OutageRule`). See decision 3 |

## 1. Sunken magazine

**Idea:** the shells lie deep under the plate. Only three steel hatches and a crane stand above the ground.

**How a load goes**
1. The hatch of the chosen kind opens and a lift brings up two trays of four shells.
2. The crane picks up one tray, crosses the wall and lowers it on the cart.
3. Four trays fill the cart. The crane lifts its hook and the cart backs out.

**Strong:** hard to hit and hard to destroy. All three kinds lie open to view.
**Weak:** slowest. The crane stands out and is the easy part to shoot; without it nothing is loaded (u).

**Explosion:** the hatches fly off and three columns of fire go straight up. Radius 8 m (u) round each hatch. The cart stands just outside that,
behind the wall, and can survive. The blast stays almost inside its own plate.

**Plate:** own, 33 x 29 m. The track runs along the front, the magazine lies behind it.

**Reuse:** chassis of the gun car, buffer stop, plate parts; the gantry of the HQ stores (`SM_RailStore_Gantry`) as a start for the crane;
`AMissionFuelCrane` as an example for lifting loads off and on. **New:** mound, hatches, lifts, trays.
**Effort:** medium. Crane, hatches and lifts all move.

## 2. Filling line

**Idea:** a real factory in three open bays: forging press, melting kettles, Radixite filler. Shells are made in front of your eyes.

**How a load goes**
1. The cart drives through the bays and stops at the chosen kind.
2. The machine puts new shells on a sloping table.
3. They roll down on the deck, one lane after the other. A hinged plate bridges the gap to the
   cart, and the dividers of the cart lie flat until a lane is full. The plate folds up before the cart leaves.

**Strong:** most to see. You read the chosen kind from where the cart stands.
**Weak:** the biggest plate. The open front has to face away from the enemy. Changing the kind takes longest, because the cart goes to another bay.

**Explosion:** the bays go one after the other, 1 s apart (u). The light roofs fly off, the thick walls stand, and the blast goes out of the
open front: 14 m to the front (u), 5 m to the other sides (u). The player can turn the front to empty ground. Radixite is in the last bay, far
from the loop.

**Plate:** own, 43 x 26.5 m.

**Why not a track that runs through:** the cart would not have to back out, but the plate then needs two connections to the loop and a longer free
strip of ground. That is worth a look only if carts queue here.

**Reuse:** chassis of the gun car, buffer stop, plate parts, Shield camouflage, corrugated roof material. **New:** all three machines, walls, tables.
**Effort:** large. Three machines, each with its own movement.

## 3. Shell carousel

**Idea:** a huge revolver drum on a concrete foot. It turns until the chosen shells are above a chute.

**How a load goes**
1. The drum turns. A sixth of a turn brings another kind.
2. Four shells drop at once and slide down the chute, base first. They lie flat when they reach the cart.
3. After four slides the cart is full. The lip of the chute folds up and the cart backs out.
4. A lift on the side fills the drum again from the shop in the foot.

**Strong:** fastest loading, fastest change of kind, best shape to recognise from far. It fits the empty plate that the player can already buy.
**Weak:** tall, easy to see and to hit. The full store hangs in the open.

**Explosion:** the drum bursts. Radius 14 m (u). After that, single shells land up to 25 m away for some seconds (u). The ring wall round the
foot is 2.5 m high and stops only what flies low. The cart and the end of its track are lost. Put it away from other buildings.

**Plate:** the empty plate (`BTX_RusRailPlate`, 32 x 26 m). The tower stands inside its 19 x 19 m building area.

**Reuse:** empty plate, chassis of the gun car, buffer stop, Shield camouflage. The shells are one mesh per kind, used many times. **New:** foot, drum, chute, lift.
**Effort:** medium. One big turning part and one lift; the sliding shells are a simple path.

## Recommendation: 3, the shell carousel

- You see at once what it is, which kind is chosen and that it is dangerous.
- It needs no plate of its own, and most of its movement is one turning drum.
- Its weak side makes a good choice for the player: fast shells, but a tower you must protect and keep at a distance.

Second choice is the sunken magazine (1), for a player who wants a safe building close to the HQ. It would also work as a later, dearer version.

## In the code (looked up by name, not tried)

- Shell kinds exist: `EWeaponShellType` has `Shell_AP`, `Shell_HE` and `Shell_Radixite`, with a voice line for each.
- `UBehaviourWeaponSetShellType` makes a weapon use one kind while it is active. That is close to "the next salvo uses this shell".
- Still to make, and shared with the ten defenses: the dead-end track into a plate, the cart that drives by itself, and the end of the boost after one salvo.

## Open decisions for the owner

1. **Which design?** Proposal: 3.
2. **One cart or two kinds of carts at a cannon?** The defenses already have a supply carriage of their own, and in round 2 of the sketches it
   comes from the HQ and is needed for every reload. Both cannot stand on one dead end. Proposal: a cart from the works takes the place of that carriage and
   does its job too.
3. **Should the works stop when it has no way to the HQ?** As built it would. Proposal: it keeps working for cannons it can still reach.
4. **One kind for all carts, or one per cannon?** Proposal: one for all in the first version.
5. **Is a lost cart gone?** Proposal: yes, pay again. The goods car design has a free new one after 90 s.
6. **May the blast of the works hurt your own buildings and track?** Proposal: yes, but never the loop.
7. **How many works per base?** Proposal: one (u).
8. **Do the numbers marked (u) feel right?** Above all the price of a cart, the salvo per cart and the blast sizes.

## About the pictures

- **Our own models:** track, buffer stop, body of the cart, plate edges and HQ.
- **Mock-ups:** the three buildings, shells, crane and signs. People show scale.
- **Paint:** brown Shield camouflage and emblem, as in round 2 of the defenses. The notes of round 2 say the red camouflage of the first ten pictures belongs to another director (Forge).
- **Text on the walls:** ВЗРЫВООПАСНО, "danger of explosion".
- **Checked in the drawings:** the cart gets in and out of all three without touching anything, except two parts that fold up first:
  the hinged plate in design 2 and the lip of the chute in design 3.
  Design 3 stays inside the building area of the empty plate.
- **Not checked:** anything in the game, balance, frame rate, room for the larger plates in a real base, co-op.
