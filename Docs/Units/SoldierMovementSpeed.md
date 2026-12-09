# Soldier movement speed

Several systems change how fast a soldier walks. Each one must take out exactly what it put in, in any order. This page says how they do that and what to use for a new effect.

## The bug this prevents

Before 2026-12-07 a soldier could become faster for the rest of the game:

- A squad under fire has the stress bonus (walk speed x1.5). The player orders a retreat. The retreat behaviour stored that boosted speed as "the speed before the retreat". The stress ended during the retreat. When the retreat ended, the behaviour set the stored speed back, so the stress bonus stayed forever. Every retreat under fire multiplied the speed again.
- A retreat order that ran twice added a second retreat behaviour. One stack counted three times (x3.4 instead of x1.5), and the end of the retreat removed only one behaviour.

In the Shipping chaos test on Ger_IntroMission, soldiers were measured at more than 170 m/s and left the map.

## How speed changes work now

| Change | Who | Function on `ASquadUnit` |
| --- | --- | --- |
| Base speed from the squad data and veterancy | `ASquadController::InitSquadData_SetValues` | `SetBaseMovementSpeed` |
| Veterancy walk speed bonus | `ASquadController::ApplyExperienceWalkSpeedMultiplierToSoldiers` | `ScaleBaseWalkSpeed` |
| Retreat, sprint and other `UBehaviourSquadMovement` behaviours | the behaviour, once per soldier | `ScaleMovementSpeed` |
| March | `ApplyMarchSpeed` / `RemoveMarchSpeed` | `ScaleMovementSpeed` |
| Stress | `ApplyStressSpeed` / `RemoveStressSpeed` | `ScaleMovementSpeed` |
| Fixed speed of a crew that pushes its gun | `ATeamWeaponController` | `SetWalkSpeedOverride` / `ClearWalkSpeedOverride` |

- `ScaleMovementSpeed(Walk, Acceleration)` multiplies the speed. The same call with the inverse factors takes the effect out. Effects can overlap and end in any order.
- `SetBaseMovementSpeed` keeps the effects that are active: a squad that is reinforced or promoted while it retreats keeps the retreat bonus, and loses it when the retreat ends.
- A `UBehaviourSquadMovement` changes each soldier once. A stacked instance adds its own multipliers when it is added. On removal it divides its multipliers out. A multiplier below 0.01 is raised to 0.01, because zero can not be divided out.
- `USquadRetreatBehaviour` is exclusive: a squad has at most one.
- `SetWalkSpeedOverride(Speed)` holds the walk speed at one value. Effects and base speed changes that start or end in the meantime do not change the held speed. `ClearWalkSpeedOverride` sets the base speed times the effects that are active at that moment.

## Rules for a new speed effect

1. Do not write `MaxWalkSpeed` or `MaxAcceleration` on a soldier's movement component. Call `ScaleMovementSpeed` on the soldier.
2. Remember the factor you applied and call `ScaleMovementSpeed` with its inverse when the effect ends.
3. Do not store "the speed before" and set it back later. Another effect may have started or ended in between.
4. For a fixed speed that must not depend on the effects, call `SetWalkSpeedOverride` and later `ClearWalkSpeedOverride`.

## Gun crews

Before 2026-12-07 `ATeamWeaponController` wrote the push speed on the crew and set the stored speed back after the push. If the stress on a crew member ended during the push, he kept the stress bonus after it, and the next push under fire multiplied it again. This was found by reading the code. The crew now uses the walk speed override. Stress that starts during a push no longer makes the crew faster than the gun.

## Tests

The chaos runner checks `runaway_speed_soldiers` and `squad_speed_effects_undo_cleanly`. The second one also holds a fixed walk speed while one effect ends and another starts (`error_with_fixed_speed`). See [Shipping map tests](../Testing/RTS_SurvivalShippingMapTests.md).
