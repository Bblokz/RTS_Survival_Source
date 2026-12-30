# Settle (Spore Fog)

## What it does
The Spore Fog leaves a fog bank where it is and drifts on. Instant, no target.

| What | Value |
|---|---|
| Cooldown | 45 s |
| Bank lasts | 20 s, stays when the Spore Fog dies |
| Radius | 12 m, the same as the Spore Fog |
| Glass spicules, soldiers | 6 damage a second |
| Glass spicules, vehicles | 3 damage a second |
| Buildings, aircraft | nothing |
| Enemies in it | see less far, like in the Spore Fog |
| Own units in it | hidden until they fire |
| Small Purple Swarms | two, at 5 s and 12 s, each lives 20 s |
| Small swarm health, bite | 35 % and 40 % of a grown swarm |
| Small swarm size | 0.6 (hit ball only, see below) |

Numbers: top of `Units/PurpleDeath/Abilities/Settle/PDAbility_Settle.cpp`.
Test: `RTS.PurpleDeath.Abilities.Settle`.

## Works now
- Button and cooldown from the shared ability hook.
- The bank is its own actor (`APDSettledFogBank`, no Blueprint). It copies the cloud mesh `SM_PD_SporeFog` and its
  materials from the unit, so it is visible with no new art. It settles lower than the body and thins out at the end.
- Area search (`FRTS_AOE`), blindness (`UPDFogBlindBehaviour`), hiding (`UPDFogCoverComponent`), normal damage
  (health and damage reduction apply).
- Small swarms are `BP_PD_PurpleSwarm`, tagged `PDSmallSwarm`. They hunt by themselves.

## Still to do in Unreal
No socket, bone or animation is needed: the unit has no legs or barrel and the bank starts at its cloud.

- **Small swarm size (needs GPU).** The cloud shader ignores actor scale, so a small swarm looks full size.
  In `Source/Tools/PurpleDeathUnits/clouds/cloud_shader.py`, `SWARM`: add scalar input `Spread` (default 1) that
  multiplies `Y.Rest.xy` and the body offset `O`, then run `import_clouds.py`. The code already sets `Spread` = 0.6.
  Or make a smaller mesh `SM_PD_PurpleSwarm_Brood` with fewer bodies (then code must set it).
- **Spicules (needs GPU).** Nothing shows the glass. Idea: small black glass glints falling inside the bank, a
  Niagara system or a second cloth in the fog material. No neon.
- **Settled tint (optional).** A darker instance of `MI_PD_SporeFog_Fog` for the bank.
- **Sounds.** A wet release at the start, a soft glassy tinkle while it lasts, a tear when a swarm comes out.
- **Button.** Icon and card row for `IdPDAbility` / `EPDAbility::Settle`, name "Settle".
- **Voice line.** None wired.

## Still to do in code
- **Effects, sounds:** add soft asset slots to `APDSettledFogBank` when the assets exist (it has no Blueprint).
- **Co-op guest:** the bank is not replicated and a guest has no button. Replicate the actor with body look and
  owner, start the cloud on the guest, keep damage and swarms on the host.
- **Save / load:** a bank in the air and the life time of small swarms are not saved. Check that a saved small swarm
  does not come back as a permanent one.
- **Fog of war:** an enemy bank has no `UFowComp`. It is only darkened by the fog of war picture like other ground
  fog, so a player may make it out where he has no vision.
- **AI:** the enemy AI never presses it.
- **Merging:** if a Purple Swarm ever becomes a gift donor, skip units tagged `PDSmallSwarm` (free units).
- **Stacking:** spicules of several banks add up. Blindness does not.

## To test by playing
1. Spore Fog has the Settle button; pressing it leaves a bank while the unit moves on.
2. Enemy soldiers in it lose health and see less; a squad that stays 20 s is badly hurt but alive.
3. Light vehicles take damage; see whether heavy tanks take none (flat damage reduction) and if that is fine.
4. Own units in it are hidden until they fire.
5. Two small swarms come out, belong to you, can be selected, bite, and vanish after 20 s. Also as the enemy
   (player 2): they must not attack their own side.
6. Kill the Spore Fog right after pressing: the bank and both swarms still appear.
7. The bank does not glow like fire while it settles or fades.
