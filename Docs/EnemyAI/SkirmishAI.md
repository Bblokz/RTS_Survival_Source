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

**Construction crane (Soviet).** Every profile builds one construction crane (`Rus_Bxp_ConstructionCrane`, the Soviet grab crane on its camo concrete pedestal) once its refinery runs: defensive profiles (Turtle focus or Defensive personality) right after the first refinery, the rest after the research center and assembly yard. While a finished crane stands, the planner runs a second construction queue next to the base queue. The crane queue builds only defenses, choosing the pit type the base has fewest of, up to seven per perimeter like the Turtle profile, for every personality. The base queue spends first: when it is saving for its next building, the crane queue only spends points above that cost. The crane plays its work cycles while its queue builds and returns to rest afterwards. A crane destroyed mid-build does not stop the pit it started; the planner rebuilds the crane through the base queue. [Animated crane component](../../RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h)

**Supply crane (Strike Division).** Once its HQ and Gamma Facility are deployed, the Strike Division builds the German supply crane (`Ger_Bxp_SupplyCrane`) in place for 20 building points, before the rest of its build order. The crane stands on a ring around the HQ, clear of the trucks and their deployment sites. Later trucks also keep clear of the crane and the pits. While the crane stands, a second queue builds pits on an outer ring around the HQ for every build focus. It cycles through twin MG 42, Pak 40, mortar, and Flak 37 pits, up to eight, and always leaves 12 points for the next truck. The crane's procedural rig works while its queue builds. The AI owner has no trainer, so the planner drives the rig through `UBxpCraneRigComponent::SetExternalWork`. If the crane is destroyed, the planner builds a new one.

**Strike Division.** The HQ produces nomadic trucks. The controller checks production prerequisites, finds a reachable deployment site, and orders the truck to deploy. A deployed military producer unlocks its combat roster. Panzer I harvesters use their supported cargo types, and the controller converts deliveries at its own drop-offs into the same strategic point pools. It can expand to an uncovered field with another refinery or metal vault, up to two of each. [Strike Division production and harvesting](../../RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.cpp)

## Defense lines (Soviet)

The Soviet skirmish AI digs short trench lines across the routes enemies would use to reach a base. Later, it builds pits on the ends of those lines and joins each pit to its trench. For a Soviet player the skirmish controller turns off the mission trench digging, which digs a trench out of every pit and an arc that faces the human HQ. [Defense line planner](../../RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.cpp)

**When.** The home base plans its lines once its barracks, factory and refinery stand. If the base never gets all three, it plans them after 5 minutes, once two buildings stand. An expansion plans its lines once its refinery stands. The AI digs one line every 12 seconds.

**Where.** The planner finds the routes into the base:
1. It collects threat points: scouted hostile structures, the start positions of hostile skirmish controllers, and the human HQ when the human is hostile.
2. For each threat point, it asks for a navigation path from the base. The approach is the point where that path crosses a ring outside the base.
3. The ring radius is the reach of the farthest building plus 13 m. At home it stays between 46 and 70 m; at an expansion, between 30 and 52 m.
4. Approaches less than 40° apart are merged. Nearer threats rank first.

The home base takes at most two approaches and an expansion one. The planner looks again every 45 seconds in case scouting reveals a new direction.

**Shape.** Each approach gets two lines, one on each side of the road. A line starts in a 4.5 m spur that runs inward from a pit slot, then follows the ring away from the road for 18 m. The slot sits 13 m from the road; if that spot does not work, the planner tries 18 m, then 24 m. Before it plans a line, it checks that the biggest slot pit (BS-3) fits on the slot. Trench pieces stay clear of:
- building footprints, with 7 m around production buildings and an 18 m exit apron on their +Y side;
- resource nodes and the lanes from each refinery to its nodes;
- the approach roads;
- destructible props such as fences and pipes.

A line shorter than 9 m is removed. The home base digs at most 100 m of trench and an expansion 50 m. The base planner keeps other buildings off planned lines, dug trenches and free slots.

**Pits on lines.** When the construction planner needs a pit, from either queue, it tries the free line slots before the ring around the base. It poses the pit so that the pit's `TrenchPort_` socket lies on the line's start cap. The socket is read from the pit mesh. The pit must face within 50° of outward:
- The DShK, 53-K and BS-3 pits have rear ports, so they fit.
- The mortar pit's port is in its side wall, so it would face along the line. The mortar always goes to the ring.

When the pit finishes, the trench removes its start cap and claims the pit's anchor (`ARTSFieldTrench::TryJoinStartToAnchor`). If the pit is destroyed, the trench closes its start with a cap again, and the slot becomes free for a new pit. Slot pits count toward the normal defense limits.

**Not covered.** Strike Division gets no lines: its base is made of nomadic trucks with German pits. It keeps the mission trench digging.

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
| Crane | A Balanced Soviet player with extra building points builds the construction crane. The crane animates, its queue finishes at least two defenses, and more pits stand than the build order alone places (`-SkirmishCrane`). |
| StrikeCrane | A Strike Division player on the Normal focus, with extra building points, builds the supply crane. The rig must leave its idle pose, and the crane queue must finish at least two pits (`-SkirmishStrikeCrane`). |
| Trench | A Balanced Soviet player that faces a hostile human digs at least one line of 9 m or more. It builds a pit on a slot, and that pit's anchor is held by the line's trench. No piece lies within 3 m of a production building, home trench stays at or under 100 m, and a navigation path still runs from the factory exit to outside the ring (`-SkirmishTrench`). RTS_ToCopySmall has no human HQ, so the fixture spawns a deployed `Ger_HQ_Truck` about 160 m away for the lines to face. |

The runner writes logs and the unit-test report under `Saved/SkirmishAI/<timestamp>/`. The duel ends when both sides meet its combat assertions. Use a longer match to evaluate victory conditions or faction balance.

On December 3, 2026, all 11 automation tests passed, including one with asset-loading warnings. In the verified duel the Soviet side built six structures and issued two attack orders. Strike Division deployed five buildings and issued six attack orders. Both economy scenarios passed. The existing mission barracks and factory regression also passed its training, cancellation, and refund checks. [Mission trainer regression runner](../../Tools/EnemyBuildingTrainer/run_enemy_building_trainer_test.ps1)
