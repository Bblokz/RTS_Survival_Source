# Disintegrate (Rust Swarm): wiring

## 1. What it does
Button on the Rust Swarm, then click a metal field with at least 250 metal left. The swarm flies to it, tears out 250
(gone, nobody gets it), pours over the field for 2 s and comes away plated: it takes 25% less damage for the rest of its
life. Once per swarm, no cooldown. Fire damage is reduced too.

| Number | Value | Where |
|---|---|---|
| Metal taken | 250 | `PDAbility_Disintegrate.cpp`, `MetalCost` |
| Damage felt once plated | 0.75 | `DamageFeltPlated` (the two card texts and the behaviour text say 25%) |
| Reach from the field's middle | 450 cm + field half width (max 350) | `RangeCm`, `MaxFieldRadiusCm` |
| Pouring over the field (look only) | 2 s, let go beyond 10 m | `FeedSeconds`, `FeedLeashCm` |

## 2. Works now
- Ability hook: button added at runtime to every `APDRustSwarm`, walk into reach, actor target.
- `UResourceComponent::HarvestResource` takes the metal, so chunks break off, an emptied field collapses, harvesters
  see the new amount and a co-op guest gets it, as with a harvest.
- A behaviour (`UPDAbilityDisintegrateBehaviour`) holds the plating: buff icon on the unit (borrowed: in-cover
  resistance), damage share through `UHealthComponent`. `BP_PD_RustSwarm` already has its BehaviourComp.
- Look without new art: the cloud's own material gets `IronColor`, `OilColor`, `RustColor`, `Swell`, `BuzzCm` changed
  (cold steel, little rust, packed tighter, no glow). The pouring is the swarm's existing dive.

## 3. Still to do in Unreal
Nothing is required. No sockets (the swarm has no skeleton to hang things on), no animation, no Blueprint property, no
data table or spawner row, no decal.

Optional:
- Effect `/Game/RTS_Survival/Units/PurpleDeath/RustSwarm/NS_PD_Disintegrate`: one-shot, spawned at the field's actor
  location, 2 to 3 s, rust flakes and dull iron filings streaming to the user parameter `User.Target` (Position, the
  swarm at the start). Dust and matte metal, no sparks that glow.
- Sound `/Game/RTS_Survival/Units/PurpleDeath/RustSwarm/S_PD_Disintegrate`: tearing, grinding metal, about 2 s, with
  attenuation and concurrency set on the asset (the code passes none).
- Both are found by path only: check that the cooker includes them (folder in "Additional Asset Directories to Cook",
  or a hard reference from `BP_PD_RustSwarm`).
- Own icons: a new `EBehaviourIcon` entry plus its style row for the plating; a card button icon for
  `IdPDAbility` subtype `Disintegrate` in whatever row the lead's card setup uses.
- Tune the plated colours by eye (top of the .cpp); they were chosen from the numbers in
  `Tools/PurpleDeathUnits/clouds/cloud_shader.py` and have not been seen rendered.

## 4. Still to do in code
- AI use: the enemy AI never presses it. A simple rule: an unplated swarm with a metal field of 250+ near it.
- Co-op guest: no button (the hook is host only). Plating colours should reach the guest through the behaviour (not
  tested); the pouring, intake effect and sound do not.
- Saving: the plating is not saved. Merging: a merged unit is a new actor and does not inherit it.
- No feedback when the clicked thing does not qualify (not metal, under 250, swarm already plated): nothing happens.
- The button stays and looks ready on a plated swarm; only its text says "Already plated". A greyed state needs UI work.
- Shift-queue: not supported by the hook.
- Selected swarms: one click sends one swarm (the first unplated one).

## 5. To test by playing
- Click scrap piles of several sizes and the metal tower: does the swarm get there? The hook orders a move to the
  field's middle; a tall, wide field may have no navmesh within 4 m of it, then the order ends at once.
- The field loses 250, breaks chunks, collapses when it hits 0; harvesters on it carry on or move on.
- Metal in the top bar does not change.
- The plated swarm reads as steel from normal camera height, against city and snow ground.
- Health drops a quarter slower under the same fire.
- A second use does nothing, also on a second field.
- Order the swarm away during the 2 s of pouring: its bodies should not stretch across the map.
