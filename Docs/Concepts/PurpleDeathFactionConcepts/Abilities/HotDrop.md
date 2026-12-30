# Hot Drop (Carrier)

## What it does
Instant button on the Carrier. It keeps flying and keeps its order. The Crawlers let go, fall under their claws and
land on navigable ground, hurt.

- Only with a pack aboard, and only while it flies or hangs more than 150 cm above the landscape (over a wall, say).
  Landed, the normal cargo order drops the pack unhurt.
- Cooldown 25 s.
- Each Crawler loses 30 % of the health it has (shot down: 40 %). It cannot die of the landing.
- Fall time follows from the height, 0.4 to 1.2 s. They keep half of the Carrier's speed.
- Each lands under its claw; if that is not navigable, under the Carrier, then up to 12 m round it. If any one of them
  finds nowhere, nothing happens and no cooldown starts.
- Orders given to the pack during the fall wait until it stands.
- Numbers: top of `PDAbility_HotDrop.cpp`.

## Works now
- The pack is found by what hangs on the Carrier and leaves by the cargo code (seats, cards, claws opening).
- Navmesh of the Crawler's own nav agent; landscape trace for ground height (keeps them off roofs).
- Command execution hold, the normal health and damage path.
- Not used: `UParachuteDescentComponent` (reports an error without a parachute mesh, falls at a steady pace, at least
  1 s) and `BeginParachuteDrop` (made for squads that spawn in the air: it hides them).

## Still to do in Unreal
Nothing is needed to play it. No new socket: `Cargo_01` to `Cargo_06` on `claw_01` to `claw_06` of
`/Game/RTS_Survival/Units/PurpleDeath/Carrier/SK_PD_Carrier` are the start places.

For the look, all optional, and each needs a small code hook that does not exist yet:
- Command card icon for `IdPDAbility` subtype `HotDrop` (ability data row of the card).
- Sound at the Carrier when the claws let go (wet snap), sound and small dirt puff at each landing.
- A falling pose for the Crawler (legs tucked, spread just before landing) and a squat on landing, in
  `UPDSquadLegsAnimInstance`, for `SK_PD_Crawler`.
- A quick twitch of the Carrier's bag or claws on release, in `UPDCarrierAnimInstance`.

## Still to do in code
- Art hooks above (nothing to point them at yet).
- AI use: enemy Carriers never press it. Suggested: drop when an enemy squad or soft target is within about 10 m below.
- Co-op guest: no button (the whole ability system is host only). Check that a guest sees the fall smoothly.
- Saving mid-fall: not handled; the fall lasts about a second.
- The card button is not greyed out when there is no pack or the Carrier stands; pressing it then does nothing.
- During the fall a Crawler can be shot. One killed on the way is put on its landing place.
- Merging: no clash. A loaded or forced-moving unit is no donor anyway.

## To test by playing
- Drop while flying over open ground: all six land, lose health, then move and attack.
- Drop over a house, a wall, a river and at the map edge: nobody ends up on a roof, in water or in the air. Over a wide
  river the button should do nothing.
- Carrier keeps flying to its move order; claws open at once.
- Order the pack during the fall: it obeys after landing. Shift-queued orders given before boarding survive sensibly.
- Pack that had just climbed on does not climb back on after landing.
- After landing on an aggressive stance, does the pack look for prey by itself? (If not, `HuntNextPrey` needs a public
  call.)
- Shoot the Carrier down right after the drop: no second damage to the pack.
- Do the Crawler's procedural legs look right in the air?
- Reload the pack and drop again after the cooldown.
