# Undermine (Burrower)

## 1. What it does
Click a hostile weapon pit, bunker, standing turret or occupied building. The Burrower goes there under the ground,
the soil boils round the structure, and it erupts against it. Then it stands out of the ground, unable to dive or move,
while it still bites what is near.

| Number | Value |
|---|---|
| Damage (before building armour) | 500 + 30% of the target's max health |
| Cooldown | 45 s, from the click (also when you cancel on the way) |
| Warning under the structure | 1.8 s |
| Damage lands | about 1.3 s rise + the strike's hit moment, after the warning |
| Cannot dive or move | 8 s from the start of the rise |
| Gives up travelling | after 90 s |

Examples: 800 hp basic pit takes 720 (nearly wrecked); 1400 hp reinforced Pak 38 about 620;
4000 hp flak bunker about 1680.

Targets: every expansion with a veterancy class or a gun, unattached standalone turrets, hostile-held garrison
buildings. Not: walls and gates, guns mounted on roofs, trucks or wall decks, trench positions (they have no health),
nomadic base buildings, dug-in tanks.

Before it rises it waits up to 3 s for free room (a tank parked at the wall); after that it comes up anyway, which can
shove what stands there.

It really comes up **beside** the structure, against its wall: vehicle paths do not go under buildings. The soil puffs
across the whole footprint sell "beneath".

The way there is a normal attack order. Any other order before the eruption cancels. After
it, orders are accepted but the Burrower is pinned (no speed, no turning) until it may dive again.

## 2. Works now
The Burrower's travel, ripple, rise, dive and soil burst; attack orders; the bite (damage and kill experience);
mobility restriction; the worm's strike animation; building armour and health.

## 3. Still to do in Unreal
All optional; the ability works without them.
- **Sockets:** none needed. `Mouth` (bone `head`) on `/Game/RTS_Survival/Units/PurpleDeath/Burrower/SK_PD_Burrower`
  exists and is enough.
- **`BP_PD_Burrower` properties** (added by NEEDS.md): `UndermineBurst` (today `NS_PD_SoilBurst` scaled 2.5) and
  `UndermineSound` (none today).
- **Effect to make:** `NS_PD_UndermineEruption`: plum-black and earth clods, paving chunks, a dust column about 6 m wide.
  It is also used small (scale 1) for the warning puffs, so it must read at both sizes, or keep it unset.
- **Decal:** a cracked-earth crater at the eruption, fading after some 30 s.
- **Sounds:** a deep grinding under the structure (1.8 s) and the break-out.
- **Animation:** the worm body is procedural. Possible later: an upward "from below" strike.
- **Material:** while exposed, let the red inside the glass lines of `MI_PD_Burrower_Vein` glow a little stronger, so
  the soft window reads. No neon.
- **Icon:** command card button for PD ability `Undermine` (worm head breaking up under a sandbag ring), and its row in
  the ability button table and card entry of the Burrower.
- **Camera shake** at the eruption.

## 4. Still to do in code
- **AI:** the enemy never uses it. It should pick a player pit or bunker when it has no enemy unit nearby.
- **Co-op guest:** no button (shared hook). The guest sees the rise (deployed part), but not the warning puffs, moved
  ripple, sound or eruption: those are spawned on the host only and need an ability effect message.
- **Target preview:** no cursor feedback for valid structures; an invalid click does nothing.
- **Cooldown at the eruption** instead of at the click, so a cancelled trip costs nothing: needs a hook in the shared
  component.
- **Shift-queue** and **saving** in the middle of a use: not handled; a loaded game has a free Burrower.
- **Merged Burrowers:** nothing in the gift book clashes. Check that a merged body keeps this component.

## 5. To test by playing
- Pak pit, big bunker, occupied house, ball turret: does it arrive beside each one, also with its back to another
  building? (The paths near big footprints are the main risk.)
- Does it come up cleanly, without pushing itself or the structure about?
- Is the warning seen, and is 8 s exposed enough punishment?
- A stop or move order on the way and during the warning cancels and leaves the Burrower normal.
- A move order while exposed: it stays put, then drives off when the 8 s end.
- A map with mesh roads or floors well above the landscape (Berlin): structures on them are refused when more than 2 m
  above it.
- An occupied house: does the attack order take the Burrower to it (the house itself is neutral)?
- Clicking on a pit's gun, not its sandbags, also works.
- Turrets on walls, the HQ platform and the refinery flak stand are refused.
- Kill the Burrower while exposed; destroy the target while it travels.
