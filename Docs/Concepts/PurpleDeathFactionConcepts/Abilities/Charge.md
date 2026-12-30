# Ram: Charge

Not compiled and not run yet.

## What it does

- Point target. A click further than 14 m makes the Ram walk closer first.
- It drops its current order, turns its bow to the click (at least 0.5 s), then rushes straight at 16 m/s.
  The rush is 5 to 14 m long and ends 3 m past the click. It takes no turns.
- A new order (Stop, Move, Attack) ends the rush where it is. Cooldown 45 s.
- It stops before walls, houses, drops and ground it cannot drive on.
- **Infantry:** hostile soldiers take 45 damage (of 160), are knocked down and thrown aside. Own soldiers are only shoved.
  Gun crews and men in trenches are hurt but not moved.
- **Hostile vehicles:** 169 damage through armour (1.25 medium tank shots). The vehicle is rolled once over its side and
  ends upright. The Ram waits 0.25 s and goes on.

| Weight (from tank subtype) | Push | Roll time |
|---|---|---|
| Armoured car, half-track, truck with a car subtype | 11 m | 1.3 s |
| Light tank, Pz I harvester | 8.5 m | 1.2 s |
| Medium, and everything no list names (tank destroyers in no list, nomadic trucks, T-34 and Pz IV harvesters) | 6 m | 1.1 s |
| Heavy | 4 m | 1.0 s |
| Maus, E 100, E 75, King Tiger, Jagdtiger, KV-5, T-35, trains | not rolled | |

- **Not rolled (damaged, and the Ram stops there):** the last row, dug-in, laying a bridge or standing on supports,
  towing or towed, deployed nomadic buildings, and any vehicle with no valid landing.
- **Aircraft:** only landed ones are hurt; they stop the Ram.
- **Friendly vehicles** are neither hurt nor pushed. The Ram stops short of them. Say if they should be pushed too.

## How the landing is chosen (before anything moves)

Full distance first, then 80, 60 and 45 percent (never under 2.5 m). For each, it tries 65, 90 and 40 degrees off the
rush line to the victim's own side, then the other side, then nearly straight ahead. Places clear of the rest of the rush
come first. A place must be on the victim's own navmesh (middle and four corners), on ground no more than 2.5 m higher or
lower and no steeper than 25 degrees, free of vehicles (also other landings), soldiers, walls and buildings, with no wall
between. Nothing fits: no push. If something drives onto the spot during the roll, it lands on the nearest free navmesh
ground instead.

**One choice to check:** the roll goes about the vehicle's own long axis (over its side), not about the line it travels
along. About the travel line, a tank hit broadside would flip nose over tail. One line in `PDAbility_ChargeWorld.cpp`
(`OutPath.RollAxis`) changes it.

## Tracked movement, avoidance and navmesh

- While rolling (and the Ram while charging): track physics anchored, hull physics off, hull solid parts set to query
  only (weapons still hit it), mobility restricted to zero, mounted weapons locked, order queue held (not cleared), its
  navmesh cut off. All given back afterwards.
- If the rolled vehicle dies, it is first put upright on its landing, then its wreck is made. If the Ram dies, the rolls
  finish on their own.
- Other vehicles' avoidance sees a rolling hull where it is now, not where it will land.
- The crush-infantry check sees no speed (the hulls are placed, not driven), so the Charge does its own infantry hits.
- A vehicle's own "am I on my side" check may run during the roll; the roll writes the transform later in the frame.

## What works now, using what the game has

Command card and cooldown (ability hook), the Ram's drill damage path and kill credit, its lunge animation at each
impact, infantry knockdown, vehicle footprints, navmesh, free-spot search, tow and dig-in states, weight lists.
The Ram Blueprint (`BP_PD_Ram`) and mesh already exist.

## Still to do in Unreal (`/Game/RTS_Survival/Units/PurpleDeath/Ram/`)

Nothing here is needed for it to work. The ability component is added at runtime, so it has no Blueprint properties:
effects and sounds need a small code hook first (a data asset, or properties on `APDRam` that it reads).

- **Card button:** icon for Charge (ability PD, type Charge). No new ability row per unit is needed.
- **Sockets on `SKEL_PD_Ram`** (positions in mesh space):
  - `FX_ChargeDrill`, bone `body`, at (235, 0, 72): sparks and gore at the drill tip.
  - `FX_ChargeWake_L` and `FX_ChargeWake_R`, bone `body`, at (-150, -55, 5) and (-150, 55, 5): ground spray.
- **Animation:** a crouch for the 0.5 s windup (bone `body` back and down), jaws `jaw_01` to `jaw_04` open, and a faster
  cilia wave (`cilia_l_01..14`, `cilia_r_01..14`) during the rush. Without it the Ram slides with its idle legs.
- **Effects:** windup dust; wake spray; impact burst; earth thrown where a rolled vehicle lands; skid decal for the rush.
- **Sounds:** windup snarl, rush rumble, impact (metal and wet), landing crash.
- **Camera shake** on impact and on landing.
- No spawner row, material parameter or mesh change.

## Still to do in code

- AI use: enemy Rams never press it (no AI for abilities yet).
- Co-op guest: no button, and the guest has not been checked for how a roll looks (only transforms replicate).
- Saving a game mid-roll, shift-queueing the ability and a ground preview of the rush line: the hook has none of these.
- The Ram's spiked hull does not break a wall during the rush; it stops before it.
- Towed guns and team weapons are not thrown.
- Buildings are not damaged.

## To test by playing

1. Charge a Kubelwagen, a Pz II, a T-34 and a Tiger: each goes a shorter way, rolls once, stands upright, drives and
   fires again.
2. A tank with its back to a wall, a house, a cliff, water, and in a narrow street: shorter push or none, never through.
3. Kill the victim with the blow and during the roll (wreck upright on the ground). Kill the Ram mid-rush and mid-roll.
4. A moving victim with queued orders: it carries them out after the roll.
5. A column of three tanks, and tanks side by side: no two land in each other.
6. Dug-in tank, King Tiger, a deployed truck, a towing truck: hurt, not moved, Ram stops.
7. Press Stop and Move during windup and rush.
8. Infantry in the open, in cover and crewing a gun.
9. Idle Ram with enemies near: an automatic attack order must not cancel the charge.
10. A merged Ram: cast Breach fan during a charge.
