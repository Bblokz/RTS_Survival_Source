# Squad suppression

A suppressed squad lies flat where it is for 3 seconds. Its soldiers cannot move or fire.
Strafing aircraft cause it: every round that lands near enemy soldiers suppresses their squad, on top of the
round's damage. The effect is a behaviour (`UBehSquadSuppressed`), so any weapon, ability or aura can use it.

## What a suppressed squad does

- Each soldier stops where he stands and goes prone (`ESquadIdleAnimationPose::ProneCover`, the prone cover set of
  `AnimBp_SquadUnit`). A soldier who is still braking lies down as soon as he stands still. The behaviour ticks to
  catch him.
- Each weapon gets one fire restriction per suppression (`SetCoverFireBlocked(Source, true)`). The weapon fires
  again only when every suppression and the cover allow it.
- Stress ends, and new stress cannot start while the soldier is down. Automatic cover search stops. A medic stops
  healing.
- A soldier gives up the cover point he walked to or held, because he goes down where he stands. Two cases are
  different:
  - A soldier in a trench keeps his trench pose. The trench is already the lowest he can get.
  - A crew member of a team weapon keeps the crew pose. He still cannot fire, and neither can the crewed gun: the
    behaviour blocks every weapon of `GetWeaponsOfSquad()`, which includes a team weapon's gun. This has not been
    tested on a crewed gun yet.
- Soldiers seated in a vehicle or a building are left alone.

### Orders

Orders wait. Nothing is rejected, so the player and the enemy AI lose no commands.

- The running command stops when the suppression begins. It starts again when the suppression ends.
- An order given while the squad is down is queued as usual. A move given with "replace" replaces the waiting
  command. When the suppression ends, the squad carries out the newest order.
- This works through a hold on the squad's command queue (`UCommandData::BeginCommandExecutionHold` /
  `EndCommandExecutionHold`). Holds are counted per source, so other systems can also hold a queue.
  - While a hold is active, `ExecuteCommand` marks the active command as waiting and does not start it.
  - A stale "done" report or a terminate call for a waiting command is ignored.
- The enemy formation AI sees its moves accepted, so it does not report movement errors.

### Standing up

- A squad with an order waiting gets up at once (`CancelCoverAnimation`) and moves. It does not slide along the
  ground while it plays the stand-up animation.
- An idle squad plays the prone exit animation (`ExitCover`, Prone_To_Stand).

## Stacking and refresh

- Lifetime: 3 s (`SuppressionSeconds` in `BehSquadSuppressed.cpp`, or change it in a Blueprint child).
- Stack rule: Refresh. A squad that is suppressed again stays down 3 s from the last impact. A strafe that keeps
  landing around a squad keeps it pinned.
- `SuppressSquadOf` skips a refresh if the last one was less than 0.25 s ago. A strafe lands dozens of impacts per
  second, and `AddBehaviour` creates an object each call.
- The behaviour does not suppress a squad that is in a parachute drop, a squad that is not fully loaded, or a squad
  that is inside cargo.
- The behaviour component normally ticks every 2 s, so a timed behaviour could end up to 2 s late. A behaviour can
  now ask for a faster tick (`M_ComponentTickIntervalSeconds` on `UBehaviour`). The component ticks at the fastest
  interval any active behaviour asks for, and goes back to 2 s when that behaviour ends. Suppression asks for 0.1 s,
  so it ends within 0.1 s of its 3 s, and a soldier who is still braking lies down at once.

## Using it from other code

```cpp
// From a weapon or ability that knows which soldier (or squad) its fire landed near:
UBehSquadSuppressed::SuppressSquadOf(SoldierOrSquad);

// With a Blueprint child (another duration, icon or text):
UBehSquadSuppressed::SuppressSquadOf(SoldierOrSquad, MySuppressionClass);

// As any behaviour, on the squad controller's behaviour component:
Squad->GetBehaviourComponentOfSquad()->AddBehaviour(UBehSquadSuppressed::StaticClass());

// Query:
UBehSquadSuppressed::GetIsSquadSuppressed(*Squad);
Soldier->GetIsSuppressed();
```

The behaviour lives on the squad controller (`GetBehaviourComponentOfSquad()`), not on the soldiers. The soldier
side is in `ASquadUnit::BeginSuppression`, `MaintainSuppression`, and `EndSuppression`
(`SquadUnitSuppression.cpp`). These functions take a source object, so a soldier can be suppressed by more than one
source at a time.

## Strafe aircraft

- `UWeaponStateAircraftStrafeGun::ApplySuppression` runs for every round that lands, on the ground or on a unit.
- It suppresses the squad of every enemy soldier within 300 cm x (calibre / 7.92)^0.6 of the impact or one of its
  extra spurts. That is 3 m for the MG 15, about 5.2 m for 20 mm and about 6.7 m for the 30 mm MK 108.
- The eligibility and height checks are the same as for near-miss damage. Dead soldiers, seated soldiers,
  soldiers without collision, and soldiers more than 3 m above or below the impact are skipped.
- Machine guns and cannons both suppress. Suppression itself deals no damage. Strafe damage against infantry was
  raised separately (see "Infantry damage raised" in [AircraftStrafeGun.md](../Aircraft/AircraftStrafeGun.md)).
- Tuning: `SuppressionRadiusAtReferenceCalibreCm` in `AircraftStrafeGunSettings`.

## Known limits

- A soldier who joins the squad (reinforcement) while it is suppressed stays up.
- The icon is a stand-in (`EBehaviourIcon::SuppresiveShockline`).
- Cover and trenches do not protect against suppression.

## Test

The strafe test with infantry targets checks suppression twice:

```
-AircraftStrafeValidate -AircraftStrafeTargets=Infantry [-AircraftStrafeAbility=GA_2xBf110Strafing -AircraftStrafeClassMarker=BF110Airborne]
```

1. **Probe squad** (`SUPPRESSION_PROBE` lines). A player Mosin squad, 60 m south of the anchor and away from the
   strafe, walks, gets suppressed, and receives a move order while down. The checks:
   - Before: the squad walks.
   - While down:
     - the soldiers are suppressed and lie prone (ProneCover pose with the Prone aim set);
     - the weapons are blocked;
     - no soldier drifts more than 40 cm;
     - the new order is accepted and waiting.
   - After 3 s: the suppression ends, the weapons are free, the order starts, the squad walks at least 150 cm toward
     it, and no soldier is still prone.
2. **Strafe** (`STRAFE_SUPPRESSION` line). The enemy Mosin squads under the strafe must be suppressed. While a
   soldier is suppressed he must have his weapon blocked, lie prone (95 % of samples) and stay within 60 cm.

### Results 2026-12-03

Final code, one run each:

| Run | Checks | Impacts that suppressed | Suppressed samples with fire unblocked | Lying samples prone | Max drift lying |
| --- | --- | --- | --- | --- | --- |
| 2x Bf 110 (MG 15) | 42 / 42 PASS | 367 | 0 of 9,749 | 2,613 of 2,613 | 0 cm |
| 2x Ho 229 (MK 108) | 43 / 43 PASS | 217 | 0 of 15,650 | 5,592 of 5,592 | 0 cm |

- Before the tick fix, the three probe timing checks failed in both runs, because the squad was still down at
  3.5 s (2 s component tick).
- Damage is unchanged: Bf 110 1,254 damage and 55 near misses; Ho 229 895 damage, splashes only, 0 near misses.
- The rendered shots (`Saved/AircraftStrafeQA/strafe_gun_shot*.png`) show both squads flat on the ground with their
  rifles forward 2-3 s into the strafe, and standing again after it.
- The probe squad is far from the camera. Its prone-enter montage stays at position 0 there, because the optimizer
  stops skeletal ticks off screen. Gameplay does not wait on that montage, and normal cover behaves the same.
