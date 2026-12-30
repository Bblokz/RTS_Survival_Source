# Infectious Rounds (Husk Squad)

## What it does
Press the button. For 8 s, an enemy soldier killed by this squad's weapons gets up as a husk 2.5 s later, where he
fell, and takes the place of a lost squad member. Cooldown 45 s. The squad never grows past its full size, and with
nobody lost nothing rises. All numbers are at the top of `PDAbility_InfectiousRounds.cpp`.

Who can rise: living-world enemy infantry. Not: husks, Crawlers or other Purple Death units, bailed-out tank crews,
short-lived ability units, soldiers shot inside a vehicle, friends and neutrals.

## Works now
- The button is added at runtime to every `APDHuskSquad` (needs the NEEDS.md changes).
- The husk is one of the squad's own soldier classes (`BP_PD_Husk_A/B/C`), whichever kind is missing.
- It is a normal squad member: orders, rifle, veterancy camo and bonuses, squad health bar, selection, death.
- It joins the order under way (move), or walks over to the squad.
- A place that a paid reinforcement is already filling is left to the reinforcement.
- The enemy's body is removed when the husk stands up.

## Still to do in Unreal
| What | Where |
|---|---|
| Card button row and icon | `IdPDAbility`, subtype `InfectiousRounds` |
| Rise effect (optional) | `/Game/RTS_Survival/Units/PurpleDeath/Abilities/InfectiousRounds/NS_PD_InfectiousRounds_Rise`, spawned at the husk's middle. Wet flesh and plum-black, no neon. |
| Rise sound (optional) | same folder, `SW_PD_InfectiousRounds_Rise` (needs attenuation on the sound itself) |
| Get-up clip (optional) | a soldier get-up montage; needs the code line below |

No sockets, decals, Blueprint properties or spawner rows.

## Still to do in code
- **Get-up animation:** the husk now appears standing. Play a get-up clip and hold his weapon until it ends.
- **A mark on the squad while the rounds are in** (muzzle flash, tracer or decal); nothing shows it now.
- **Enemy AI** does not use it. **Co-op guests** get no button (the husks themselves reach them like reinforcements).
- **Saving** during the 8 s or before a body rose is not handled.
- During a patrol or retreat (or a move with no husk walking) the new husk only walks to the squad and takes part
  from the next order or patrol leg.

## To test by playing
1. Full Husk Squad shoots Jaegers with the rounds in: nothing rises.
2. Lose two husks, press, kill: two rise, never more, and each enemy body is gone when its husk stands.
3. The squad health bar shows the places still empty.
4. Rise while the squad moves: it arrives, and the move order ends (queue a second move to check).
5. Rise while the squad is selected: the new husk has its ring and follows the next order.
6. Reinforce at a point and press at the same time: still never more than full size.
7. Shoot a tank crew that bailed out, Crawlers and a squad in a half-track: none of them rise.
8. Lose the whole squad just after a kill: nothing rises.
