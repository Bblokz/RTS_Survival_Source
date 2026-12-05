# Skirmish enemy AI

Use `ASkirmishEnemyController` for an opponent that builds a base, harvests, scouts, and chooses when to attack. It derives from the mission enemy controller and reuses player ownership, training points, building points, the idle-unit blackboard, and unit orders. The skirmish subclass adds construction, scouting, and Strike Division production. Mission maps continue to use their existing controllers. [Controller implementation](../../RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.cpp)

## Set up a map

1. Place one **Skirmish Enemy Controller** at the intended starting base for each AI. Set **Controlled Player** to a unique AI slot from 2 through 4. Count controllers already on the map when assigning slots.
2. Leave **Strike Division** off for a Soviet base, or enable it for a German nomadic HQ. Choose **Personality** and **Build Focus** independently. The defaults are Soviet, Balanced, and Normal.
3. Give each starting position buildable ground, navigable approaches, and room around exits. Place harvestable metal and radixite near the opening bases and at additional sites if players should expand. Scouting and combat use the map's player-team relationships.

For a runtime spawn, call `ConfigureSkirmishPlayer` between `SpawnActorDeferred` and `FinishSpawning`. The controller registers its player during initialization. The duel fixture shows a complete two-player setup on a map that already occupies slot 2. [Duel fixture](../../RTS_Survival/Enemy/Skirmish/Tests/SkirmishDuelSubsystem.cpp)

## Scouting and attack timing

The scouting component sends an idle combat unit to a reachable point, favoring ground away from recent scout destinations. It records hostile structures seen within the vision radius of its own soldiers and vehicles. Attack groups can target a visible structure directly or attack-move toward its last known position. Once the AI has found one opponent, it can keep looking for others when enough idle units remain for its attack group. [Scouting and attack selection](../../RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.cpp)

| Personality | Idle units requested per attack | Cooldown after issuing an attack |
|---|---:|---:|
| Aggressive | 1–4 | 20 game seconds |
| Balanced | 2–6 | 30 game seconds |
| Defensive | 4–8 | 50 game seconds |
| Steamroller | 6–14 | 45 game seconds |

Turtle overrides those attack settings with 5–9 units and a 60-second cooldown. Actual attack timing also depends on discovery and unit availability.

## Build focus

| Focus | Effect |
|---|---|
| Normal | Uses the faction's standard build order and available roster. |
| Infantry and Armored Cars | Soviet training draws from infantry and BA-12, BA-14, and BTR-152A options. Strike Division alternates infantry and armored-car preferences as producers become available. |
| Tank Lover | Favors medium tank training. The Soviet build order includes the assembly yard. |
| Heavy Tank Roller | Raises the Soviet harvester allowance to at least four per refinery, adds the assembly yard, and favors heavy tank training. Strike Division opens with economic buildings, targets four harvesters, and prefers the E-100 once its producer is available. |
| Turtle | The Soviet AI builds an early DShK pit and adds perimeter defenses around its home and expansions. Strike Division spends building points on German weapon pits. |

Personality also affects Soviet construction. Defensive brings the DShK pit forward even with another build focus. Steamroller adds the heavy production chain, so a Balanced Heavy Tank Roller and a Steamroller can pursue similar equipment while launching different-sized attacks. [Soviet build orders](../../RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.cpp)

## Construction and economy

**Soviet.** The planner chooses a missing building from the build order, checks its building-point cost, and searches for a site. It tests terrain slope, footprint clearance, and navigable access around the building. Defense placement considers existing pit coverage and scouted threats. Completed barracks and factories feed the existing building trainer. [Building training](EnemyBuildingTraining.md)

The planner supports two refineries. It ranks candidate sites using remaining yield, distance, and whether both metal and radixite are within hauling range. It skips depleted fields, sites already served, and sites too close to a known hostile structure. The refinery trains and replaces T-34 Breaker harvesters. Delivered radixite feeds training points and metal feeds building points alongside passive income. Unit and building orders spend those point pools directly. [Soviet refinery](SovietRefinery.md)

**Strike Division.** The HQ produces nomadic trucks. The controller checks production prerequisites, finds a reachable deployment site, and orders the truck to deploy. A deployed military producer unlocks its combat roster. Panzer I harvesters use their supported cargo types, and the controller converts deliveries at its own drop-offs into the same strategic point pools. It can expand to an uncovered field with another refinery or metal vault, up to two of each. [Strike Division production and harvesting](../../RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.cpp)

## Run and interpret the tests

Build the **DebugGame Editor** target, then run this from the project root in PowerShell. Use `-Editor` to supply a different editor executable path. [Test runner](../../Tools/SkirmishAI/run_skirmish_ai.ps1)

```powershell
.\Source\Tools\SkirmishAI\run_skirmish_ai.ps1 -Suite All
```

| Suite | Passing condition |
|---|---|
| Units | The Unreal automation group `RTS.Skirmish` passes. It covers profiles, mission-controller isolation, scouting, spending, site selection, and faction production rules. |
| Duel | Soviet and Strike Division controllers on `RTS_ToCopySmall` build, produce combat units, issue attack orders against each other's observed structures, and exchange damage. Strike Division must deploy a military producer. |
| Economy | A Soviet player has separate home and expansion refineries, an owned harvester, and points earned from natural deliveries. |
| StrikeEconomy | Strike Division deploys an economic building near the remote field, manages a harvester, and earns points from delivered stock. |

The runner writes logs and the unit-test report under `Saved/SkirmishAI/<timestamp>/`. The duel ends when both sides meet its combat assertions. Use a longer match to evaluate victory conditions or faction balance.

On December 3, 2026, all 11 automation tests passed, including one with asset-loading warnings. In the verified duel the Soviet side built six structures and issued two attack orders. Strike Division deployed five buildings and issued six attack orders. Both economy scenarios passed. The existing mission barracks and factory regression also passed its training, cancellation, and refund checks. [Mission trainer regression runner](../../Tools/EnemyBuildingTrainer/run_enemy_building_trainer_test.ps1)
