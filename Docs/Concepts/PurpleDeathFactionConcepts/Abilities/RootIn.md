# Root In (Husk Tank)

## 1. What it does
The Husk Tank's trailing roots anchor. It cannot drive or turn its hull. The turret still turns and fires.
While it stands on the Purple Death growth it heals. Press the button again to pull loose.

| Number | Value |
|---|---|
| Time to root | 2 s (cannot move from the first moment, heals only after) |
| Time to pull loose | 2 s (still held) |
| Cooldown | 8 s, counted from rooting; pulling loose is never held back |
| Healing | 1.5% of max health per second, in steps of 0.5 s, only on growth (about 13 a second) |

Pressing again while the roots are still going in cancels (with the 2 s to pull loose).
Numbers are at the top of `PDAbility_RootIn.cpp`.

## 2. Works now (nothing to set up)
- Any tank with `UPDHuskGrowthComponent` gets the button.
- Hull hold like a dig-in (needs `NEEDS.md`): not pushed aside, weapons do not drive it toward targets.
- Move, Reverse, Rotate and Dig In are hidden from the card with the card's own suppression, and come back after.
- Healing goes through `UHealthComponent::Heal`, so it mends broken vehicle modules too.
- Refused while dug in, carried, stunned or without a Move order. Cleared on death and removal.
- Roots grip at bone `tail_03` of `SK_PD_HuskTank_Hull` (component `HuskHullGrowth`).

## 3. Still to do in Unreal (all optional; the ability works without)
To fill the properties: add the component `PDAbility_RootIn` to
`/Game/RTS_Survival/Units/PurpleDeath/HuskTank/BP_PD_HuskTank`. The game then uses that one.

| Property | What to make |
|---|---|
| `RootsMesh` | Static mesh: plum-black roots dug into soil, ivory tips, about 2.5 m wide. Pivot on the ground at the grip point, X forward. No collision. |
| `RootsBurst` | Niagara: dirt and wet growth, short, one shot. Used going in and coming out. |
| `RootSound` / `UnrootSound` | Wet creak and crunch going in; tearing coming out. Give them 3D attenuation. |
| `AnchorSocket` | Default `tail_03`. Optional: add sockets `Root_L` / `Root_R` on `SKEL_PD_HuskTank_Hull` if two root clumps are wanted (needs a small code change). |

- Animation: none exists for the tail (`tail_01` to `tail_03` under `body`). A dig-down pose over 2 s and back would sell it.
  The growth mesh has no anim Blueprint; it needs one, plus a phase to read (`GetPhase()`).
- Icon: the card button has no own icon. Needs an action button row / icon for ability id `IdPDAbility`, subtype `RootIn`,
  including the on/off look of a toggle.
- Optional decal: torn soil ring under the tail while rooted.

## 4. Still to do in code
- Card: no sign that the toggle is on, except that the move buttons are gone. Also check the button can be clicked while
  its 8 s cooldown still runs (the component allows unrooting then).
- Mixed selection: one press flips each Husk Tank, so rooted ones unroot while free ones root (shared hook behaviour).
- Co-op guest: no button. The host's hull stays put by itself; the guest needs the order, the card state and the effects.
- Saving: the rooted state is not saved.
- Enemy AI does not use it. Simple rule later: root when hurt, on growth, and a target is in range.
- Shift queue: pressing it clears the queue and happens at once.

## 5. To test by playing
- Root while driving: it stops at once and does not slide or sink. Unroot: it drives again, with no jolt.
- Buttons: Move, Reverse, Rotate, Dig In vanish and return to the same places.
- Right-click the ground while rooted: nothing happens. Attack a far target: it does not drive there.
- Turret fires at enemies all round while rooted.
- Health rises on growth, not beside it.
- A tank driving into it does not shove it.
- Kill it while rooted: the wreck falls as normal and no roots are left behind.
- Dig in first: the Root In button does nothing.
