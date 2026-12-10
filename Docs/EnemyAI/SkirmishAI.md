# Skirmish enemy AI

Use `ASkirmishEnemyController` for an opponent that builds a base, harvests, scouts, and chooses when to attack. It derives from the mission enemy controller and reuses player ownership, training points, building points, the idle-unit blackboard, and unit orders. The skirmish subclass adds construction, scouting, and Strike Division production. Mission maps continue to use their existing controllers. [Controller implementation](../../RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.cpp)

## Set up a map

1. Place one **Skirmish Enemy Controller** at the intended starting base for each AI. Set **Controlled Player** to a unique AI slot from 2 through 4. Count controllers already on the map when assigning slots.
2. Leave **Strike Division** off for a Soviet base, or enable it for a German nomadic HQ. Choose **Personality** and **Build Focus** independently. The defaults are Soviet, Balanced, and Normal.
3. Give each starting position buildable ground, navigable approaches, and room around exits. Place harvestable metal and radixite near the opening bases and at additional sites if players should expand. Scouting and combat use the map's player-team relationships.

## Enemy director (Soviet)

A Soviet AI plays either the **Director of Shield** or the **Director of Forge**. Both run the same AI. The Forge director spawns the Forge class of every unit that has one in the enemy director unit overrides asset (Project Settings > Game > Enemy Director Unit Overrides), and the base class of every other unit. Costs and training points stay those of the shared unit type, as for unit variants.

- **Lobby:** the faction dropdown lists *Shield Director*, *Forge Director*, *Strike Division* and *Random*. The labels are short so they fit the side column; the descriptions give the full names. Random is a 50/50 split between Soviets and the Strike Division, and the Soviet half splits 50/50 between Shield and Forge. `FSkirmishMatchSetup::Resolve` writes the roll into `FSkirmishResolvedPlayer::EnemyDirector`. [Lobby types](../../RTS_Survival/Skirmish/SkirmishSetupTypes.cpp)
- **Placed controllers:** set **Enemy Director** on the controller. Runtime spawns pass it as the last argument of `ConfigureSkirmishPlayer`, which defaults to Shield.
- **Per player:** at BeginPlay the controller registers its director with `UEnemyDirectorPlayersSubsystem`. The Strike Division always registers Shield. Each AI player has its own entry, so a Shield AI and a Forge AI can play in the same match while sharing one async spawner. [Director registry](../../RTS_Survival/Enemy/EnemyDirector/EnemyDirectorPlayersSubsystem.cpp)
- **Spawning:** AI spawn sites call `ARTSAsyncSpawner::AsyncSpawnOptionForPlayer` with the unit's player: building trainers, strategic-AI batches, field construction, refinery harvesters, paratroopers, and aircraft drops (vehicles and cargo squads). A spawn site that still calls `AsyncSpawnOptionAtLocation` gets the Shield class. Use `GetTrainingOptionClassForPlayer` when a caller spawns by exact class. [Spawner lookup](../../RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner_EnemyDirectorOverrides.cpp)
- **Missions** are unchanged. They still apply `AMissionManager`'s director to the whole spawner map once, through `ARTSAsyncSpawner::ApplyEnemyDirectorUnitOverrides`.

The match log line `RTS_SKIRMISH_MATCH` prints `director=` for each AI. `RTS_ENEMY_DIRECTOR` prints how many replacement classes each non-Shield player registered.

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

**The pool.** Attack groups, scouts, capturers and defenders all come from the side's direct-control pool (the blackboard's idle units). A unit taken for an order leaves the pool and comes back by itself: its order is followed by a queued `RegisterAsBlackboardIdle`, which finds the side's controller through `UEnemyControllerSubsystem`. A controller that is not registered there never gets a unit back, and trained units never join its pool. Until December 10, 2026 that was the case in every lobby match: the placed template controller held the player's slot while the match controller spawned, so the match controller was refused ("Two enemy controllers play player 2") and the AI sent its starting units out once and never attacked again. `USkirmishMatchSubsystem::ReplaceAIControllers` now frees the placed controllers' slots first (`ClearEnemyController`) and reports a match controller that is not registered. [Shared unit orders](../../RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.cpp)

- **Free units.** A group takes only pool units that are idle or just walking (to a stand spot or a defense position), can attack, and are not on a repair retreat. Hazmat Engineers go last. A wave waits until the personality's minimum number of free units is there.
- **Wave saving** is rolled once per wave that could go. Before, it was rolled every 4 seconds while the side was short of units, so nearly every wave turned into a saved one.
- **Refused orders are logged.** `RTS_SKIRMISH_ATTACK ... refused= <unit>:<reason>` names each unit that did not take its order: `busy`, `cannot_attack`, `off_navmesh` (no navmesh of the unit's own agent near the target) or `command_refused`.
- No wave, scout or new supply capturer leaves while the base is under attack (see Base defence).

## Base defence

`USkirmishBaseDefenseComponent` checks every 2 seconds for hostile ground units within 65 m of one of the side's buildings (expansions, deployed trucks, the base anchor). While there are any, the base is on alert: every combat unit of the side within 90 m of a building or of the threat attack-moves at the hostile unit closest to a building. That includes units waiting in the pool and units on their way out with a wave. A defender leaves the pool, and rejoins it by itself when its order ends. [Base defence](../../RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.cpp)

- Left alone: units already in combat, units already answering the alert, harvesters and their escorts, trucks, team weapons, damaged vehicles on a repair retreat, and a unit capturing a supply point.
- The alert ends 8 seconds after the last hostile unit near the base is gone.
- Aircraft raise no alert: only ground units count.
- Log: `RTS_SKIRMISH_BASE_DEFENSE player=N alert|defend|clear`.

## Supply points

`USkirmishSupplyCaptureComponent` looks for `ASupplyPoint` actors every 30 seconds; a map without any costs nothing more. Every 5 seconds (first 6 seconds into the match, before the first scout and search patrol leave), when fewer than two units are out capturing, it sends the free pool unit nearest to the closest point the side (or an ally) does not hold: a squad before a vehicle. The unit attack-moves into the capture radius and stands there. Once the side's flag is up the unit goes back to the pool. A capture that takes longer than 240 seconds, or whose unit dies, is dropped and the point is tried again after 60 seconds. [Supply capture](../../RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.cpp)

- Supply points let only the human capture by default (`bEnemyCanCapture` off). The component turns it on for every point it finds, so this applies only on maps with a skirmish AI.
- An AI that holds a point denies it to the human. It gets no supply trucks and no resources from it: `USupplyPointSubsystem` has no base and no payout for AI players yet.
- Log: `RTS_SKIRMISH_SUPPLY player=N found|capture|captured|capturer_lost|gave_up`.

## Personality core and options (DA_SkirmishAIPersonalities)

Every personality has a **fixed core in code** that the data asset cannot change, so a personality always stays itself. On top of the core it has several **options**, and at BeginPlay every skirmish AI picks one at random by weight. An Aggressive AI therefore always plays aggressively, but not the same way every match. [Core and default options](../../RTS_Survival/Enemy/Skirmish/SkirmishDecisionTree.cpp)

In skirmish the scouting component gives the combat orders (direct control by the tree is off). The decision tree therefore sets the **training pressure**: each sub-action asks for a unit family (Focus Pressure) and a role (Specialty Pressure), weighted by its score. Pressure = score × base amount × an age bonus that grows while the sub-action waits.

**Fixed core (code only):** strategic behaviour (`ApplySkirmishProfile`), the main actions, the attack-versus-defend balance, and the attack tempo range.

| Personality | Core actions (score) | Attack tempo range: min units / max units / cooldown |
|---|---|---|
| Balanced | Attack HQ with medium tanks 2, attack units with infantry 1.5; defend base with infantry 2 | 2–4 / 5–9 / 25–40 s |
| Aggressive | Light tank raid 2, attack units with infantry 2; defend base 1 (low) | 1–3 / 3–6 / 10–25 s |
| Defensive | Flank heavies with anti-tank mediums 1.5; defend base with infantry 3 and anti-tank mediums 2 | 4–6 / 7–12 / 45–80 s |
| Steamroller | Heavy push 3, attack HQ with medium special weapons 2; defend base 1 | 5–8 / 10–16 / 35–60 s |

**Options (in `/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAIPersonalities`, [USkirmishPersonalitySettings](../../RTS_Survival/Enemy/Skirmish/SkirmishPersonalitySettings.h)):**

- **Extra Attack Actions / Extra Defend Actions**: sub-actions added to the core's Attack and Defend actions (any `USubAction_*` class, with its score, focus and specialty).
- **Only Train / Never Train** squads and tanks: an empty Only list means the whole roster of that kind. The Infantry And Armored Cars build focus restriction wins.
- **Attack style**: optional. The idle units per attack and the cooldown, clamped to the personality's tempo range. The Turtle build focus still wins.
- **Weight**: the relative chance against the personality's other options; 0 = never picked.

| Personality | Default options (attack style when set) |
|---|---|
| Balanced | Combined arms (core + these = the survival tree used before 2026-12-10); Armoured core (3–7 / 35 s); Infantry screen (3–8 / 30 s) |
| Aggressive | Light tank raids; Infantry rush (2–5 / 15 s); Harvester hunters (2–4 / 20 s) |
| Defensive | Hold the line; Tank destroyer reserve (4–8 / 55 s); Counterpunch (6–12 / 75 s) |
| Steamroller | Heavy spearhead; Medium tide (8–16 / 60 s); Siege column (5–12 / 40 s) |

The asset's **Reset To Default Options** button refills it from code. The same code defaults are used when the asset is missing or has no usable option for a personality. Build focus still adds its own pressure every 15 seconds. The match log prints `RTS_SKIRMISH_PERSONALITY_OPTION` (picked option, source, attack style after clamping) and `RTS_SKIRMISH_TREE` (pressure per unit family).

On a placed controller, **Personality Option Index** forces one option (−1 = random). **Use Authored Decision Tree** keeps the controller's own tree in place of core plus extras (a map-level escape hatch); the option's units and attack style still apply. When that controller is the lobby's spawn template, every AI of the match gets a copy of its tree.

## Build focus

| Focus | Effect |
|---|---|
| Normal | Uses the faction's standard build order and available roster. |
| Infantry and Armored Cars | Soviet training draws from infantry and BA-12, BA-14, and BTR-152A options. Strike Division alternates infantry and armored-car preferences as producers become available. |
| Tank Lover | Favors medium tank training. The Soviet build order includes the assembly yard. |
| Heavy Tank Roller | Raises the Soviet harvester allowance to at least four per refinery, adds the assembly yard, and favors heavy tank training. Strike Division opens with economic buildings, targets four harvesters, and prefers the E-100 once its producer is available. |
| Turtle | The Soviet AI builds an early DShK pit and adds perimeter defenses around its home and expansions. Strike Division spends building points on German weapon pits. |

Personality also affects Soviet construction. Defensive brings the DShK pit forward even with another build focus. Steamroller adds the heavy production chain, so a Balanced Heavy Tank Roller and a Steamroller can pursue similar equipment while launching different-sized attacks. [Soviet build orders](../../RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.cpp)

## Fuel deliveries and base layout

Soviet factories and refineries and the Strike Division supply crane establish a fuel route when construction finishes. The planner looks for level ground beside a wall for a destructible barrel stack, never on the side the building's units leave by (the factory's training exit, the refinery's +Y dock), with truck parking beside it and a reachable departure point about 50 metres away. It retries if the site is crowded. The truck adds **4 building points** to the owning AI when it parks, then returns empty. The next loaded truck sets off 120 game seconds after the previous truck gets home. A destroyed truck takes 180 game seconds to replace.

Soviet production buildings share a yard: the barracks and workshops prefer opposite flanks, away from resource traffic. Each building's footprint is the box of its mesh, offset from the actor origin where the mesh is (`FRecipe::FootprintOffset`). The factory, refinery (with its 4 m crane platform), research center and assembly yard boxes were too small before 2026-12-09, so neighbours were built into them. A training building (barracks, factory, assembly yard) turns its exit to open ground. The planner reads the exit (`AITrainingExit`) from the Blueprint (`SkirmishSiteChecks::FindTrainingExitPose`). Units leave along the exit's forward, which is +X on the barracks and the factory. It tries the exit pointing away from the base centre first, then each way along the ring, then inwards. The lane in front of the exit (15 m by 7.6 m for vehicles, 9 m by 5 m for squads) must be free of buildings, props, deposits and planned trench, with navmesh where units come out. Later buildings, ring pits, defense line pits and trench lines all keep off every standing exit lane. Buildings that train nothing keep the old rule: their +Y side (the refinery's dock) faces the anchor and stays clear. Before 2026-12-09 the planner assumed every exit was on +Y. Pits and trench were built across the real factory exit on every map tested, and fuel barrels were stacked in front of it.

The planner also tests each site against:
- **Its own buildings:** the footprints the planner itself gave its buildings, including ones still under construction. A refinery being built has parts (the crane platform) that block nothing yet, and a bunker was once built into one.
- **Approach roads:** no building or bunker goes on a defense line's approach road. Before 2026-12-09 only bunkers were kept off, and on SK_Leitungsbruch the crane was built on one. Pits flank the roads by design.
- **Harvest lanes:** the straight lanes from each refinery to the deposits it serves. Nothing may be built across them, and a new refinery's own lanes must be clear of what already stands.
- **Hostile starts:** no outpost, refinery or building goes within 90 m of where a hostile side began (other skirmish controllers, the human HQ). Deposits that close are not expansion targets. Start positions are no secret in a skirmish. On SK_Leitungsbruch the AI expanded 25 m from the human HQ and lost a pit there every minute.
- **Early losses:** a structure lost within 180 game seconds of standing marks its spot if it belonged to an outpost (it stood nearer an outpost than home). Nothing is built within 40 m of that spot for 8 minutes. On RTS_ToCopySmall the AI's west outpost stands near the map's placed German Flak pits, which its scouts had not reported. It rebuilt the same pit there nine times, each dying within half a minute. Losses at home are attacks the base answers, so it rebuilds there. A structure an outpost loses also reveals the hostile structures within 50 m of it, because it saw what shot it. For 15 minutes those count as known hostile structures: nothing is built within 60 m of them, deposits near them are not targets, and pits face them. Two refineries had been lost 35 m from a placed Flak 88 the AI kept building beside. The reveal uses the hostile structures' true positions, as if the lost structure had reported them.

**Grid-square core (2026-12-10).** Soviet buildings that are neither defenses nor refineries stand square to one base grid (world axes, `BaseGridYaw`): the facing toward or away from the base centre is snapped to the nearest 90 degrees, and the other three grid turns are tried when it does not fit. Training buildings snap the outward exit the same way. Before this every building turned to face the base centre at its own angle, and the base looked strewn about. Refineries keep their dock aimed at the anchor, and defenses keep their aimed facing. The AI builds the barracks on its concrete plateau (`Rus_Building_Barracks_Concrete`). Its footprint covers the whole plateau with the drill square in front of the door (x -759..1199 cm), because the plateau has no collision and neighbours would otherwise be built onto it.

An aimed defense (a pit or bunker that faces a threat or an approach) searches the arc of the ring on the side it faces first (100 degrees either way). Only when that arc is full does it stand elsewhere, and then it faces outward. Before this, bunkers that faced the approach with the fewest bunkers were often placed on the far side of the base, firing across it. Strike Division military producers prefer the side of headquarters opposite the deployed refinery.

## Attack routes (Soviet)

Since 2026-12-10 the Soviet base planner plans its base around the routes attacks will take, not only around scouted structures.

**Tracing.** Every defense site (home and each outpost) traces one route from each hostile start: every other skirmish AI the player is hostile to, and the human HQ when the human is hostile (`USkirmishDefenseLineComponent::UpdateRoutes`).
- Each route is a path on the `MediumTank` navmesh, the one attacking tanks drive on.
- Both ends are first moved onto that navmesh, within 30 m. An HQ or outpost bunker stands in its own navmesh hole, and a path from inside one fails.
- The search runs in stages (`SkirmishSiteChecks::FindStagedPath`), so a long route is not cut off by the 4096-node path budget.
- Routes are traced as soon as the site exists, before any line is planned, and again every 60 seconds and right before the site plans its lines. A hostile start that appears later, such as the human HQ on a placed map, is picked up then.
- Each new origin is logged as `SKIRMISH_THREAT_ROUTE`.
- A route weighs 1 / its length, so the shortest attack counts most.

**Approaches.** The defense lines take their approaches from these routes first, where each crosses the line ring, at 4x the weight of a scouted structure. Scouted structures still add approaches of their own. A scouted structure within the merge distance of a route's origin adds nothing, because that route already covers it.

**Defenses.** Each pit or bunker guards a route:
- **Which route.** At its perimeter, the defense takes the route with the fewest defenses within 26 m of its last 90 m before the base; on a tie, the shortest (`FindRouteTarget`). Bunkers count only bunkers.
- **Where.** It first looks for a site within 26 m of that stretch of road, about 12 m off it, preferring sites further out so an attack meets it before the core. This band may reach 80 m from the base, past the all-round ring. A mortar may stand up to 55 m off the road.
- **Facing.** It faces 30 m up the road from the road point nearest it, toward where the attack comes from. If that would point back over its own perimeter by more than 100°, it faces straight out.
- **When the band is full.** It falls back to the front arc and then the ring, as before. On the front arc it still faces up the road.
- **Which perimeter.** A defense never stands nearer another perimeter (home or outpost) than the one it was placed for.
- **Line slots.** Free slots are tried nearest a route first.

Each placement is logged as `SKIRMISH_DEFENSE_PLACED`, with its source (`route`, `front`, `ring`, `line`, or `outpost_*`) and its distance to the nearest route.

**Shelter.** Research center, air drop field, crane, cold mortar and the other non-production buildings start their search on the side of home away from the routes. That side is the opposite of the routes' entry directions, weighted toward the shorter routes. Each such building tries that half (100° either way, at every radius) before the side facing the routes. Barracks, factory and refinery keep their yard and field rules. Routes that come in from opposite sides cancel out, and then nothing is sheltered. Each placement is logged as `SKIRMISH_BUILDING_PLACED`, with its `shelter_yaw` (999 when there is none).

**A/B switch.** `-SkirmishRoutePlanningOff` turns off route approaches, route guards, shelter, the two-way search order and the route ordering of line slots. It is not the planner from before 2026-12-10: tracing, the navmesh fixes and the facing rules stay on.

**Bugs found on the way.**
- Route weights are about 1e-5, and the first shelter code treated their sum as zero. No building was sheltered until the check compared against the weights' own sum.
- A straight route segment that passed through the entry ring with both ends outside it was missed.
- Defenses first faced the point where the route crosses the 45 m ring. Sites further out faced back over the base, so they now face up the road instead.

## Construction and economy

**Soviet.** The planner chooses a missing building from the build order, checks its building-point cost, and searches for a site. It tests terrain slope, footprint clearance, and navigable access around the building. Defense placement considers existing pit coverage and scouted threats. Completed barracks and factories feed the existing building trainer. [Building training](EnemyBuildingTraining.md)

The Soviet AI can build its opening refinery near home. For a remote field, it spends 10 building points on a ZIL expansion truck. The truck drives from home to a reachable, level site near the deposit and converts there into a camouflaged outpost over 12 game seconds. Destroying the truck interrupts the expansion. A standing outpost allows refineries within 60 metres and gives the defense planner a new perimeter. The AI can dispatch another truck for a different unserved field. It ranks candidate sites using remaining yield, distance, and whether both metal and radixite are within hauling range. It skips depleted fields, sites already served, and sites too close to a known hostile structure. The refinery trains and replaces T-34 Breaker harvesters. Delivered radixite feeds training points and metal feeds building points alongside passive income. Unit and building orders spend those point pools directly. [Soviet refinery](SovietRefinery.md)

**Construction crane (Soviet).** Every profile builds one construction crane (`Rus_Bxp_ConstructionCrane`, the Soviet grab crane on its camo concrete pedestal) once its refinery runs: defensive profiles (Turtle focus or Defensive personality) right after the first refinery, the rest after the research center and assembly yard. While a finished crane stands, the planner runs a second construction queue next to the base queue. The crane queue builds only defenses, for every personality. A free defense line slot comes first: the pit type the base has fewest of that fits the slot. With no slot waiting, it builds a bunker while the base has fewer than three per perimeter and at least two pits for every bunker: the MG bunker (`Rus_BXP_MGBunker`, 12 points) or, once the research center stands, the dome bunker (`Rus_BXP_DomeBunker`, 22 points), whichever it has fewer of. Otherwise it builds the pit type the base has fewest of on the ring. While the crane stands, a perimeter holds up to twelve defenses instead of seven. Bunkers have no trench port: they stand on the ring behind the lines, facing the approach with the fewest bunkers on it (the closest scouted hostile structure while the lines know no approach), and never on an approach road. Only the crane queue builds bunkers; the base queue builds pits only. The base queue spends first: when it is saving for its next building, the crane queue only spends points above that cost. The crane plays its work cycles while its queue builds and returns to rest afterwards. A crane destroyed mid-build does not stop the pit it started; the planner rebuilds the crane through the base queue. [Animated crane component](../../RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h)

**Air drop field (Soviet).** Every profile builds one air drop field (`RusBuildings/AirDropField/Rus_Bxp_AirDropField`, 30 points) right after its research center. The field is the air control tower with the 21 m Soviet landing pad from the intro landing field beside it, 21 m along the tower's +X. While the field stands and an AI player owns it, `UAirDropFieldComponent` on the Blueprint brings one transport to the pad every so often:
- **Paratroopers:** squads jump from the paratrooper transport over the pad.
- **Vehicle on chains:** one vehicle hangs under the cargo transport and is lowered onto the pad. The transport comes in from beyond the pad, on the side away from the tower, and leaves the same way.

Each drop picks one package by weight. The landed units go to the AI's idle pool like its other air drops. A unit still standing idle on the pad 4 seconds after it landed walks or drives 23 m off the pad's far side, so the next drop has room. The next drop never starts while the previous transport is still flying. When the field is destroyed, no new drop starts; a transport already on its way still delivers. The AI rebuilds a destroyed field like its other buildings, and the new one starts again from its first-drop delay. The pad is decoration: sunk so about 7 cm shows, with no collision. Runtime navigation ignores it, so drops set units down at ground height, and a colliding pad would trap them inside it. The tuning lives in `/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAirDropField` (`USkirmishAirDropFieldSettings`). For each difficulty it sets the first-drop delay, the interval and its random extra, and the packages: squad options and count for paratroopers (up to 6 in one transport), vehicle options for the chains. The aircraft abilities are `GA_SovietParatroopers` and `GA_SovietT34Drop` from the global ability data asset. The construction planner centres the field's footprint between tower and pad (`FootprintOffset`), and the defense lines keep off the pad as well as the tower. A map can place the Blueprint for player 2 to 4 too; it then drops for that player. [Air drop field component](../../RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h)

**Supply crane (Strike Division).** Once its HQ and Gamma Facility are deployed, the Strike Division builds the German supply crane (`Ger_Bxp_SupplyCrane`) in place for 20 building points, before the rest of its build order. The crane stands on a ring around the HQ, clear of the trucks and their deployment sites. Later trucks also keep clear of the crane and the pits. While the crane stands, a second queue builds pits on an outer ring around the HQ for every build focus. It cycles through twin MG 42, Pak 40, mortar, and Flak 37 pits, up to eight, and always leaves 12 points for the next truck. The crane's procedural rig works while its queue builds. The AI owner has no trainer, so the planner drives the rig through `UBxpCraneRigComponent::SetExternalWork`. If the crane is destroyed, the planner builds a new one. The crane ring lies 39 m from the HQ and a site must be 24 m from every truck. A base that has grown around that ring has no free site on it, so the planner then tries a ring at 59 m and one at 79 m. Before 2026-12-07 it tried only the first ring: in the break test a grown base stayed without a crane, and without its pit queue, until the test destroyed another building. Sites for the crane and for pits must also lie on the landscape, like truck sites: navmesh on a rock, a platform or past the map border is refused.

**Strike Division.** The HQ produces nomadic trucks. The controller checks production prerequisites, finds a reachable deployment site, and orders the truck to deploy. A site must lie on the landscape: the planner skips navmesh that is more than 35 cm above the landscape (the top of a raised prop) and sites with no landscape under their corners (past the map border), because a truck sent there never arrives. A deployed military producer unlocks its combat roster. Panzer I harvesters use their supported cargo types, and the controller converts deliveries at its own drop-offs into the same strategic point pools. It can expand to an uncovered field with another refinery or metal vault, up to two of each. [Strike Division production and harvesting](../../RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.cpp)

## Defense lines (Soviet)

The Soviet skirmish AI digs short trench lines across the routes enemies would use to reach a base. Later, it builds pits on the ends of those lines and joins each pit to its trench. For a Soviet player the skirmish controller turns off the mission trench digging, which digs a trench out of every pit and an arc that faces the human HQ. [Defense line planner](../../RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.cpp)

**When.** The home base plans its lines once its barracks, factory and refinery stand. If the base never gets all three, it plans them after 5 minutes, once two buildings stand. An expansion plans its lines once its outpost stands. The AI digs one line every 12 seconds.

**Where.** The planner finds the routes into the base:
1. It collects threat points: scouted hostile structures, the start positions of hostile skirmish controllers, and the human HQ when the human is hostile.
2. For each threat point, it asks for a navigation path from the base. Since 2026-12-10 the hostile starts' traced attack routes come first (see [Attack routes](#attack-routes-soviet)). The approach is the point where that path crosses a ring outside the base. If the path does not cross the ring (no path, or a partial path that ends inside it), the straight line from the base to the threat is used instead. If no threat gives an approach, the planner logs `SKIRMISH_DEFENSE_LINE_NO_APPROACH` once for that site.
3. The ring radius is the reach of the farthest building plus 13 m. At home it stays between 46 and 70 m; at an expansion, between 30 and 52 m.
4. Approaches less than 40° apart are merged. Nearer threats rank first.

The home base takes at most two approaches and an expansion one. The planner looks again every 45 seconds in case scouting reveals a new direction.

**Shape.** Each approach gets two lines, one on each side of the road. A line starts in a 4.5 m spur that runs inward from a pit slot, then follows the ring away from the road for 18 m. The slot sits 13 m from the road; if that spot does not work, the planner tries 18 m, then 24 m. Before it plans a line, it checks that the biggest slot pit (BS-3) fits on the slot. Trench pieces stay clear of:
- building footprints, with 7 m around production buildings and an 18 m exit apron on their +Y side;
- resource nodes and the lanes from each refinery to its nodes;
- the approach roads;
- destructible props such as fences and pipes.

A line shorter than 9 m is removed. The home base digs at most 100 m of trench and an expansion 50 m. The base planner keeps other buildings off planned lines, dug trenches and free slots. A planned line whose path comes within 6 m of another line is dropped, so lines of neighbouring approaches do not dig into each other.

**With a construction crane.** While a finished crane of the player stands, every site takes one more approach (home three, expansion two), and every approach gets a second, outer line on each side: its slot 43 m from the road (49 m, then 55 m if that does not work), past where the first line's 18 m section ends, so the defence runs on along the ring. The cap grows to 180 m at home and 90 m at an expansion, and the crane queue fills the new slots with pits. Lines planned this way are logged as `SKIRMISH_DEFENSE_LINE_CRANE_EXTENDED`. Trench dug while the crane stood stays when it is destroyed, but nothing more is dug past the normal cap until a crane stands again.

**Pits on lines.** When the construction planner needs a pit, from either queue, it tries the free line slots before the ring around the base. It poses the pit so that the pit's `TrenchPort_` socket lies on the line's start cap. The socket is read from the pit mesh. The pit must face within 50° of outward:
- The DShK, 53-K and BS-3 pits have rear ports, so they fit.
- The mortar pit's port is in its side wall, so it would face along the line. The mortar always goes to the ring.

**Which pit is next.** Both queues build the pit type the base has least of. While a line slot is free, they choose only among the types that fit a free slot now (socket, facing and site checks all pass), so the line gets its pit first (`ChooseNextDefense`). Before 2026-12-07 the choice ignored the lines: when an enemy killed the same pit type again and again, the base rebuilt that type on the ring each time and a line could stay empty for the rest of the match. A slot can refuse a pit type that fits in general. On RTS_ToCopySmall the ground under the BS-3's footprint on both slots, and under the DShK's on one, fails the seat check, and only the 53-K fits. The line planner's own check for the BS-3 does not catch this. To see refused slots, run with `-LogCmds="LogSkirmishConstruction Verbose"` and look for `SKIRMISH_DEFENSE_SLOT_REFUSED`; the line names the check that failed. The break test turns this logging on itself.

When the pit finishes, the trench removes its start cap and claims the pit's anchor (`ARTSFieldTrench::TryJoinStartToAnchor`). If the pit is destroyed, the trench closes its start with a cap again, and the slot becomes free for a new pit. For up to 30 seconds after the death, both defense queues build nothing unless a pit fits a free slot: the wreck may still stand, the cap may not be back, or what the pit left behind may still lie on the site. Before, a pit that was due in that time was built on the ring; when it took the base's last defense room, the line stayed empty. Slot pits count toward the normal defense limits.

**Trench positions.** The Soviet AI sets DShK positions onto its finished lines and pays 2 building points for each; see [../UI/TrenchPositions.md](../UI/TrenchPositions.md#ai).

**Strike Division.** It gets no planned lines: its base is made of nomadic trucks with German pits. Its own component digs one German trench line of 15 m beside the base, facing the nearest hostile base truck, or the nearest hostile skirmish AI's start when the enemy has no trucks (the Soviets) (three for the Turtle personality, 6 building points a line), and sets MG 42 and Panzerschreck positions onto it (`UStrikeDivisionSkirmishComponent::PlanTrenches`). The line waits until a military building stands and 18 building points are free (6 for the line, 12 kept for the build order); the log names what it waits for once per reason (`SKIRMISH_STRIKE_TRENCH_WAIT waits_for=military_building|building_points|enemy_base|free_site`). It varies from duel to duel: in two plain duels of about 1.5 minutes the Strike Division had 5 or 6 points to spare and dug nothing; in one of about 2.3 minutes it reached 18, dug the line and set an MG 42 and a Panzerschreck. The thresholds wait for Bas.

## Harvester escorts (Soviet)

Every harvester of a Soviet skirmish AI gets one small escort vehicle (`USkirmishHarvesterEscortComponent` on the
controller). A cargo transport lowers it on chains just behind the harvester (a runtime `AEnemyAirDrop`), and from
then on it follows the harvester, attack-moving to a spot behind and beside it. It fights what comes within the leash
and drives straight back once it is dragged further away.

- The vehicle is picked at random from the difficulty's list in `DA_SkirmishHarvesterEscorts`
  (`/Game/RTS_Survival/Blueprints/Player/EnemySkirmish`, class `USkirmishHarvesterEscortData`). Ironman uses the
  Brutal list. The same asset holds the follow, leash and re-drop tuning.
- A destroyed escort is replaced after `RedropDelaySeconds`. When its harvester is lost, the escort guards another
  unescorted harvester or joins the army.
- Escorts carry the `SkirmishHarvesterEscort` tag, so attack groups, direct control and damaged-tank retreats leave
  them alone (`FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools`).
- The Strike Division side has no escort list and gets no escorts.
- Create or refresh the asset with `Source/Tools/SkirmishAI/HarvesterEscort/run_harvester_escort_data_build.sh`.
  Test: `run_skirmish_ai.ps1 -Suite HarvesterEscort` (`-SkirmishHarvesterEscort`).

## Perception: what the enemy does changes what the AI builds

Every skirmish AI controller has a `USkirmishPerceptionComponent`. It keeps a small record, per hostile player, of what that player did to this AI, and turns it into needs. It changes only what is built and trained. It gives no unit orders, picks no targets and does not touch attack timing or the direct-control blackboard. [Perception component](../../RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.h)

**What it perceives.** Only things this AI saw or suffered:
- **Air strike abilities.** The human's strafing run, carpet bombing, incendiary strike and air minefield, when aimed within 60 m of one of the AI's structures (full evidence, 1.0) or within 35 m of one of its units only (half). It listens to `UGlobalAbilitiesManager::OnPlayerAbilityAimed`, the same event missions use.
- **Attacking aircraft overhead.** Every 2 seconds, each airborne aircraft of a hostile player that is on an attack order within the same distances adds 0.5 (1.0 in its attack dive), and again every 20 seconds it keeps attacking there. An aircraft within 90 m and 40 seconds of a counted air strike is that strike and adds nothing. Aircraft that only fly past never count, and neither do aircraft with no owner or a friendly one. This matters for the AI's own transports: in the Perception test the PE-8 transport of player 3 reported owner 2, and its Blueprint has a gun setup (`Setup4xMG`; whether the guns are set up on a transport was not checked), so the attack order is what tells an attacker from a transport.
- **Barrages.** The human's barrage ability aimed at the AI adds artillery evidence.
- **The hostile army in view.** Hostile tanks and squads inside the vision of the AI's own units and buildings: armour points (light 0.5, medium and tank destroyers 1, heavy 2), heavy tanks, infantry squads and artillery pieces. A sighting holds its highest value; it does not add up.

**Decay.** Each score halves on its own: air attacks every 180 seconds, army sightings every 120 seconds. A player that is no longer hostile is forgotten.

**Needs and reactions.** A need has one level for every threshold its score has reached.

| Need | Score | Thresholds | Reaction |
|---|---|---|---|
| Anti-air | air attack evidence | 2 / 4.5 / 8 | The Soviet planner wants that many Bofors positions (1, 2, 3) and builds what is missing. |
| Anti-tank | armour points in view | 4 / 8 / 14 | Every 15 seconds the anti-tank training pressure is topped up to 1.5 per level. |
| Anti-infantry | infantry squads in view | 4 / 8 / 12 | The anti-infantry training pressure is topped up the same way. |
| Counter-artillery | barrages plus artillery in view | 2 / 5 | None yet: recorded and logged only. |

So two air strikes within a few minutes get one Bofors position, sustained strikes a second, and spam a third. One strike alone does nothing.

**Anti-air positions (Soviet).** The Bofors position (`RusBunkers/Rus_BXP_Bofors`, 15 building points, 14 seconds) is in the planner's recipe table, but no build order contains it: only the anti-air need asks for it (`USkirmishConstructionComponent::ChooseReactionBuilding`).
- It needs a barracks first. The planner counts the positions it has, under construction included, and builds one while it has fewer than wanted.
- The base queue builds it ahead of its build order. After each one the build order gets the next turn, so a player who keeps bombing the positions cannot stop the base from growing. A standing crane's queue builds them too, with the same turn rule.
- A failed placement waits the usual 20 seconds and the queue goes on with its build order.
- It is no perimeter defense: it takes no pit slot, counts toward no defense cap and uses none of the defense line planning. The first stands on the side of the base (or the outpost nearest the attacks) that the strikes fell on; each further one a third of a turn on, so the positions cover the base all round.
- When the need decays, standing positions stay, but a destroyed one is not replaced.
- With nothing perceived the planner decides exactly as before.

**Strike Division.** It perceives the same things, but nothing reacts yet: it has no building planner of this kind and trains nothing through the pressure buckets.

**Tuning.** All numbers are in `FSkirmishPerceptionTuning` ([settings](../../RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionSettings.h)). The code defaults apply unless a `USkirmishPerceptionSettings` data asset exists at `/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishPerception`. The number of anti-air thresholds is the most positions the AI ever wants.

**Log.** Lines start with `RTS_SKIRMISH_PERCEPTION player=<n>`: `event=air_attack` / `event=barrage` for each thing perceived, `need=<name> level=a->b` when a level changes, `reaction=anti_air_position` when a position is started, `training=<need>` for each top-up, and a `status` line every 30 seconds while anything is remembered.

**Not perceived.** Air strikes of another AI (AI ability use broadcasts nothing), and damage as such: the game has no damage event that names the attacker.

**Known gap.** Ability aircraft keep their Blueprint's default owner. In a match with three or more sides, an AI's own strike aircraft attacking beside its own base could read as an attack by the player that Blueprint names, if that player is hostile. In a 1v1 the AI is player 2 and this cannot happen.

## Run and interpret the tests

Build the **DebugGame Editor** target, then run this from the project root in PowerShell. Use `-Editor` to supply a different editor executable path. [Test runner](../../Tools/SkirmishAI/run_skirmish_ai.ps1)

```powershell
.\Source\Tools\SkirmishAI\run_skirmish_ai.ps1 -Suite All
```

| Suite | Passing condition |
|---|---|
| Units | The Unreal automation group `RTS.Skirmish` passes. It covers profiles, mission-controller isolation, scouting, spending, site selection, and faction production rules. |
| Duel | Soviet and Strike Division controllers on `RTS_ToCopySmall` build, produce combat units, issue attack orders against each other's observed structures, and exchange damage. Strike Division must deploy a military producer. |
| DuelStrikeTrench | The duel with `-SkirmishDuelStrikeTrench`: the Strike Division starts with 200 extra building points and must also dig its own trench line and set a position onto it. Prints lines, positions and how many are manned when the duel ends. |
| DuelForge | The duel with `-SkirmishDuelForge`. The Soviet side plays the Director of Forge on the Tank Lover focus. Besides the duel conditions, at least one of its units must be a Forge override class, and no unit may be the base class of a type Forge overrides. Prints `forge_units=` and `replaced_base_units=`. |
| Economy | A Soviet player has separate home and expansion refineries, a deployed outpost with a nearby standing defense, an owned harvester, and income from deliveries. |
| StrikeEconomy | Strike Division deploys an economic building near the remote field, manages a harvester, and earns points from delivered stock. |
| TrenchCrane | The Trench fixture with a Defensive Soviet player, which builds its crane right after its refinery. It must also dig at least one outer line planned for the crane and have the crane queue finish a bunker; the trench cap is 180 m once a crane has stood (`-SkirmishTrenchCrane`). |
| Crane | A Balanced Soviet player with extra building points builds the construction crane. The crane animates, its queue finishes at least two defenses, and more pits stand than the build order alone places (`-SkirmishCrane`). |
| StrikeCrane | A Strike Division player on the Normal focus, with extra building points, builds the supply crane. The rig must leave its idle pose, and the crane queue must finish at least two pits (`-SkirmishStrikeCrane`). |
| Trench | A Balanced Soviet player that faces a hostile human digs at least one line of 9 m or more. It builds a pit on a slot, and that pit's anchor is held by the line's trench. No piece lies within 3 m of a production building, home trench stays at or under 100 m (180 m once a crane has stood), and a navigation path still runs from the factory exit to outside the ring (`-SkirmishTrench`). RTS_ToCopySmall has no human HQ, so the fixture spawns a deployed `Ger_HQ_Truck` about 160 m away for the lines to face. The fixture makes that HQ invulnerable: in a rendered run the map's own Soviet ML-20 pits destroyed it within seconds, and the AI then had nothing to face. |
| Break | A Soviet and a Strike Division AI build up on one team while the test destroys what each of them depends on, and each must recover: a building under construction, the refinery with its harvesters out, every harvester, the crane while its queue builds, a pit joined to a trench, barracks and factory in one frame, the whole base and army; a truck on its way, a truck while it unpacks, the supply crane, the barracks, the HQ, everything. The level is also restarted in mid game. A sabotage that never happens fails the run. During the whole run no point pool goes below zero, no unit is at NaN or lost out of the world, and no dead unit stays registered (`-SkirmishBreak`). This suite is compiled only into the test executables: run it with `Source/Tools/Debugging/run_test_batch.sh` and `batch_skirmish_rrtest.txt`, or in the editor with `-game -SkirmishBreak` on RTS_ToCopySmall. |
| BaseLayout | A Soviet player builds its whole build order and a full perimeter with 3000 building points at 4x time; the run ends once nothing new went up for 150 game seconds. The test then measures the layout. Training exits must have a free lane, sit on the navmesh, reach outside the base without a long detour, and match the exit the planner read from the Blueprint. Structures must not overlap, and no trench may lie in a building. Harvest lanes must be free, nothing may stand on an approach road past its first 30 m, defenses must face out of the perimeter they guard (home or outpost), the build order must be complete, and no structure may be lost. **Attack routes:** the test traces its own staged `MediumTank` route from every hostile start to home and to each outpost, independent of the planner. On each route it reports the first structure the attack meets and which defenses have that route in weapon range (the turret's real range), from 30 m before the route enters the perimeter until it reaches the core. Issues:
- `route_meets_core_first`: an attack reaches a core building before any defense.
- `route_uncovered`: fewer than 2 defenses cover a home route, or fewer than 1 an outpost route.
- `defenses_off_routes`: fewer than 60% of all defenses cover a route to their own perimeter, the nearest home or outpost.

For each origin the test also sends an invulnerable Panzer IV toward home and compares the direction it really comes in from (at 120 m) with the predicted route. `-LayoutRival` adds a second Soviet AI on its own team at least 90 m away, so home has two routes from different sides; losses then count as info, not issues. `-LayoutRoutesOff` passes `-SkirmishRoutePlanningOff`. Writes a JSON of every footprint box (with the component and its collision), exit, path, trench, road and fuel node, and plots it to a PNG next to it (`-SkirmishBaseLayout`; `-LayoutProfile`, `-LayoutMap` for a map with placed controllers, `-LayoutMeasure` to measure without failing; not part of `All`). |
| React | A lobby match on a real skirmish map (`-ReactMap`, default SK_Domruine) against an Aggressive Soviet AI at 3x time. The match controller must be its player's registered controller. The human HQ is made invulnerable and ordered to deploy, since nobody plays the human. The AI must send at least four waves (search patrols plus attack orders on a structure it found) and get a unit within 60 m of the human start. One human Panzer IV spawned 55 m from its start after 420 game seconds (and removed 90 seconds later) must raise a base alert, get at least one defend order, and have an AI combat unit come within 35 m of it (or kill it); the alert must end after the test removes it. The AI must raise its flag on a supply point; when the map has none the test spawns `BP_SupplyPoint_TowerCrane` between the starts, and points the AI holds at the start are made neutral first (`-SkirmishReact`; rendered, not part of `All`). |
| Perception | A Balanced Soviet player, hostile to the human, with 500 extra building points. Baseline: for at least 60 game seconds, and until one of its own transports has flown over the base, it must perceive no air attack and build no anti-air position. The test then sends seven air strike abilities, 20 game seconds apart, through the human's ability manager at the barracks, plus one barrage, one recon flight and a simulated armour sighting. The anti-air need must reach two positions, a Bofors position must be started and stand, the barrage must count as artillery and neither it nor the recon flight as an air strike, and anti-tank training must be topped up. After the strikes stop the need must decay to zero; the test then destroys the positions and none may be rebuilt within 60 game seconds. Aircraft sightings must stay at zero: the sighting of hostile aircraft itself is not exercised by this test (`-SkirmishPerception`). The record's arithmetic is covered by `RTS.Skirmish.Perception.*` in Units. |
| AirDropField | A Balanced Soviet player with 500 extra building points builds its air drop field. The test shortens the drop interval to 30 game seconds and alternates the package kinds. The field must get at least two finished drops, one of paratroopers and one of a vehicle on chains, with exactly one aircraft over the pad per drop (aircraft already flying when the drop starts do not count: drop aircraft have no owner and other drops spawn on the same enemy edge). Squads and a vehicle must arrive within 45 m of the pad, and the pad must clear units off it (no idle unit stays on it longer than 14 s). After the test destroys the field, no air drop of the field may still run 75 game seconds later (`-SkirmishAirDropField`; not part of `All`, it needs the field's assets from `Source/Tools/AirDropField`). |

The runner writes logs and the unit-test report under `Saved/SkirmishAI/<timestamp>/`.

On December 9, 2026 the BaseLayout suite was run before and after the layout fixes. The test's checks were also tightened between runs, so the counts are indicative, and runs are not deterministic.

| Run | Before | After (final build) |
|---|---|---|
| RTS_ToCopySmall, Balanced | 16 issues: factory exit blocked by a 53-K pit, research center built into an MG bunker, inward-facing defenses; a pit rebuilt nine times beside the map's placed German Flak | 1: the first pit lost to that unscouted Flak. Its loss revealed a Flak 37 and a Flak 88, and nothing more was built in their reach. |
| RTS_ToCopySmall, Tank | 12 issues | 1, the same first loss (PASS with 0 in an earlier run) |
| SK_Leitungsbruch, placed controller | 13 issues (24 with the tightened checks): factory exit blocked, overlaps, an expansion on the human start with 25 pits lost | PASS, 0 issues in two of three runs. The third had 2: a mortar pit at 116 degrees, and a lane to a crater crystal that regrew after the refinery stood. |

On the final build, Units (12 automation tests), Economy, Trench, Crane and Duel passed. TrenchCrane, DuelStrikeTrench and HarvesterEscort passed one build earlier. AirDropField failed on its aircraft count while another session was changing its test file; the field was built and dropped its units onto the pad. Break (`-SkirmishBreak`) was not run.

Not yet checked: the refinery is still faced as if harvesters dock on its +Y side. The G2 crane station's runtime bay comes from its own settings, and in these runs harvesters docked and delivered at every refinery. The duel ends when both sides meet its combat assertions. Use a longer match to evaluate victory conditions or faction balance.

On December 10, 2026 the BaseLayout suite compared the route-aware planner with `-SkirmishRoutePlanningOff`, all on the same final build. "Own routes" is the share of defenses with a route to their own perimeter in weapon range; "home cover" is how many defenses cover each home route. Runs are not deterministic: on SK_Leitungsbruch two runs of the same build differed by 9 points and 19 defenses.

| Run | Routes off: own routes, home cover | Route-aware: own routes, home cover | Route-aware result |
|---|---|---|---|
| SK_Leitungsbruch, placed controller (two runs) | 40/74 (54%), 6 | 61/89 (69%), 9; 42/70 (60%), 12 | 1 of 2 passed. The pass ran to the 25-minute time limit instead of settling, with 89 defenses (74 with routes off). The other run had a mortar pit at 111° (the limit is 110°) and an outpost bunker on a harvest lane. The old planner also built bunkers on harvest lanes. |
| RTS_ToCopySmall, rival AI at the north | 13/24 (54%), 3 and 6 | 13/24 (54%), 5 and 5 | Fail, `defenses_off_routes`. The share is the same, but the two routes are covered evenly, and the rival destroyed 1 structure instead of 13. Earlier builds passed this run at 68%. |
| RTS_ToCopySmall, Balanced | 8/20 (40%), 3 | 11/20 (55%), 7 | Fail, `defenses_off_routes` and the known first loss to the map's unscouted Flak |
| RTS_ToCopySmall, Tank | not run | 11/19 (58%), 7 | Fail, as Balanced |

- **What improved.** No attack route reached a core building before a defense, and every home route had at least 2 defenses in range, with or without route planning. With route planning on, more defenses cover each home route: 7 instead of 3 on Balanced, and 9 to 12 instead of 6 on SK_Leitungsbruch.
- **Single-route home.** On RTS_ToCopySmall home has one route. The band beside its road holds about five defenses at the 23.5 m defense spacing, and the rest of the up to twelve go round the ring, so 60% is out of reach there. The defense caps were not raised.
- **Caps.** Route guards between 69 and 80 m from their base count toward that base's cap of 12 (`GetPerimeterDefenseCount`). A build before this fix put 13 defenses at one SK_Leitungsbruch perimeter.
- **More defenses at the time limit.** SK_Leitungsbruch now finds sites where it used to run out, so it builds more defenses before the time limit. That is within the existing caps, but whether it is wanted is a balance call for Bas.
- **Probes.** In every route-aware run, the Panzer IV probes arrived along the predicted home routes, 0° off, including the rival's route from the north. The traced routes are where tanks really drive.
- **Regressions.** On the final build, Units (12 automation tests, 0 failed), Economy, Trench, TrenchCrane, Crane and Duel passed. Not rerun on it: Break, AirDropField, DuelStrikeTrench, HarvesterEscort and the Strike Division suites.
- **Shelter.** On SK_Leitungsbruch the research center and cold mortar had been built on the attack side and later stood on the approach road. With shelter working, they stand on the far side.

On December 3, 2026, all 11 automation tests passed, including one with asset-loading warnings. In the verified duel the Soviet side built six structures and issued two attack orders. Strike Division deployed five buildings and issued six attack orders. Both economy scenarios passed. The existing mission barracks and factory regression also passed its training, cancellation, and refund checks. [Mission trainer regression runner](../../Tools/EnemyBuildingTrainer/run_enemy_building_trainer_test.ps1)
