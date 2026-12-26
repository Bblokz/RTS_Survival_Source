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
- **Shield (Rails):** the Director of Shield with its base on plates joined by track. A flag beside the director, `FSkirmishResolvedPlayer::bUsesShieldRails`, so units and attacks are those of Shield. Random never picks it. [What is built](../Units/ShieldRailBuilt.md)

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
- No wave, scout or new supply capturer leaves while the base defence holds units home (see Base defence).

## Split attacks (lobby matches)

A wave can go as a split attack: two or three groups that gather on different sides of the enemy base and go in together. It needs a base with structures at least 30 m apart; a base on one spot is attacked as before. Planning lives in `SkirmishAttackPlan` and has no world access, so unit tests drive every rule; the scouting component carries it out. [Split attack planning](../../RTS_Survival/Enemy/Skirmish/SkirmishAttackPlan.h)

| Personality | Most groups | Chance per wave |
|---|---:|---:|
| Aggressive | 3 | 60% |
| Balanced | 2 | 45% |
| Defensive | 2 | 30% |
| Steamroller | 1 (never splits) | 0% |

A Turtle never splits, and neither does any side on New To RTS. A personality option can set its own rule in its attack style (`bOverrideSplitAttacks`, `MaxAttackProngs`, `SplitAttackChance`); New To RTS and Turtle still never split.

1. **Targets.** The main group takes the known structure nearest to the AI's base. Each further group takes the structure furthest from those already picked. Structures closer than 30 m to a picked one get no group of their own.
2. **Group size.** Every group needs the personality's normal minimum and at least two units. The wave's units are divided evenly; the main group gets the odd ones. A wave never gets more groups than it can fill. A group left with fewer than two units because units refused the gathering order is dropped; with fewer than two groups left the wave goes as a normal attack. A saved wave keeps its saved size when it splits.
3. **Waiting for units.** The chance is rolled once per wave. A wave that won the roll but is short of units waits at most two cooldowns, then goes as a normal attack. A saved (massed) wave does not wait again, and wave saving is not rolled while a split waits.
4. **Gathering.** Each group attack-moves to a point 80 m outside the base's outermost known structure, on the side of its target. A group goes at most 100° round the base from the AI's own side, and two groups gather at least 50° apart. The point must lie on the unit's navmesh, on the landscape, and have a full path to the target. If it does not, the planner tries 40 m out, then half the angle, then straight in front of the base. Without any point the wave goes as a normal attack.
5. **Going in.** All groups get their attack order in the same update: when every unit has arrived (within 30 m) or stopped, at once when a unit of any group fires or is hit, and in any case 150 game seconds after the gathering order. A group whose structure fell in the meantime goes at the nearest structure still known.

- Units of a split attack are out of the pool while they gather and return behind their attack order, like any wave. A unit the base defence calls home, or one on a repair retreat, just leaves its group.
- One split attack at a time. While its groups gather, the side's waves go out as normal attacks at its usual tempo.
- Gathering groups still go in while the base defence holds units home: they are far from the base.
- Placed controllers (the Duel and the other fixture tests) never split.
- Side effect on tempo: a wave that won the roll waits for its units, so an Aggressive side (which otherwise attacks with a single unit) sends fewer one-unit waves once it knows two separate structures.
- Not built: supply points as targets. Only known structures get a group. A main force with a harvester raid beside it is in [Attack judgement](#attack-judgement-lobby-matches).
- Log: `RTS_SKIRMISH_ATTACK player=N split_rule ...`, `kind=split prongs= units= staging=`, `kind=split hold|hold_given_up`, `kind=split_assault reason=all_staged|contact|timeout targets=`.

## Attack judgement (lobby matches)

Since 2026-12-16 a skirmish AI weighs its waves. It sends a wave only when that wave is strong enough for what the AI knows at the target, and it calls a wave home when the wave loses its fight. Light vehicles can raid a known harvester while the main wave goes. The rules are world-free in `SkirmishAttackJudgement`, and unit tests drive them. The scouting component measures the world and gives the orders (`SkirmishScoutingComponent_Judgement.cpp`). [Judgement rules](../../RTS_Survival/Enemy/Skirmish/SkirmishAttackJudgement.h)

**Who judges.**
- Only lobby matches, once the match difficulty is applied. Placed controllers (the Duel and the other fixture tests) send waves as before.
- New To RTS keeps the old waves: no strength check, no retreats, no raids.
- Turtle judges like a Defensive side and never raids.

**What the AI knows.** Only what its own units saw. The AI never reads the opponent's true positions.
- **Hostile units:** each tank and squad its soldiers and vehicles see is remembered where it was seen, for 150 game seconds (harvesters 240). A remembered unit that is not where it was last seen, while the AI's units look there, is forgotten.
- **Defences:** each known hostile structure with weapons counts 1.5 per weapon, up to 3 weapons.
- **Beaten waves:** a target that beat a wave is remembered with that wave's strength, at half strength every 300 game seconds.
  - A wave beats its target when it is called home, or when at least 60% of its units die out there.
  - The next wave within 60 m of that target needs 1.25 times the beaten wave's strength. This also covers defences the AI never saw.

**Strength.**
- **Tanks:** light tanks and armoured cars 1, medium tanks and tank destroyers 2, heavy tanks 4, other fighting vehicles 1.5.
- **Squads:** 1, but towed guns and mortars 0.5.
- **Health:** a unit counts by its health. A unit at almost no health still counts a quarter.
- **Near a target:** everything known within 70 m of it.

**Before a wave goes.** The check runs before wave saving, so a wave that waits does not roll wave saving again.
1. The AI goes through its known structures from nearest to furthest. It picks the first one whose required strength its free units bring. Required strength is the known enemy near the target times the personality's ratio, and at least the beaten-wave figure above. A weak outpost can be picked before a fortified base next door.
2. The wave takes as many free units as bring that strength (the average free unit decides how many). It never takes fewer than the personality's own group would.
3. When no structure can be beaten, the wave holds at the nearest one. After the personality's longest hold it goes anyway with every free unit (`verdict=go_after_hold`). The AI never stays passive for good.

**Calling a wave home.** Every 4 seconds the AI looks at each wave, split group, search patrol and raid it sent. Units leave the wave when they are back in the pool, dead, on a repair retreat, or taken by the base defence. A wave within 90 m of home is left to the base defence. Otherwise it comes home when:
- **Outmatched:** the known enemy within 70 m of the wave is at least the outmatch ratio times what is left of the wave; or
- **Losses:** what is left is at most the keep fraction of its starting strength, and the known enemy near it is stronger than what is left.

No wave is judged in its first 12 seconds. A wave called home goes to 30 m from the base anchor (the AI's HQ deploys on it), on the side it came from:
- **Squads** get the real retreat command, the same as the player's Retreat button: retreat behaviour, no stopping to fight.
- **Vehicles** get a plain move. Only squads carry out the retreat command.
- A squad without Retreat on its command card, or one whose retreat is refused, also gets the plain move.

Its return to the pool is queued behind that order. A unit that refuses both goes straight back into the pool.

**Harvester raids.** A raid is rolled when a wave goes at a structure, and also every 30 game seconds between waves and while a wave holds for strength. A wave that waits for its split groups rolls only when it starts waiting; no roll runs between waves while it waits. A raid goes when all of these hold:
- The AI knows a hostile harvester whose known guards the raid can beat with the personality's ratio. The one nearest the AI's base is taken.
- The pool has at least 2 free light tanks or armoured cars. The raid takes 2 or 3 of them, and nothing heavier. While the AI knows a hostile harvester, its waves take light vehicles last (just before Hazmat Engineers), so they are still free for a raid unless the wave needs them.
- The free units left still make the main wave:
  - Beside a wave that goes now: its group size and the strength its target needs. A wave that goes after its longest hold takes every unit, so no raid goes with it.
  - Between waves: only the next wave's group size. When the raid leaves that wave too weak, the strength check holds it.
- At least 75 game seconds have passed since the last raid.

The raiders attack the harvester while it is in sight, else they attack-move to where it was last seen. A raid gives up at an even fight (outmatch 1.0) or once it has lost 40% of its strength.

**Light vehicles for raids (2026-12-16).** A side that raids trains light tanks for a raid detachment. Every 15 game seconds, `ASkirmishEnemyController::ApplyTrainingPreference` tops the light tank training bucket up to a share of all four focus buckets together: 0.4 × the raid chance. That is 30% for Aggressive, 20% for Balanced and 12% for Defensive. Steamroller, Turtle and New To RTS get none. A share, because the buckets grow into the hundreds over a match: the first version topped the bucket up to a fixed 1.9, and in the React run it added nothing in all 17 checks (the light bucket was already 35 to 641). The build focus preference (a fixed 3 per family) has the same flaw and still does nothing; that code is older and was left alone. The top-up stops while the AI has 4 or more light vehicles of its own (raid size + 1). Harvesters, fuel trucks and other units the pools leave out do not count toward the 4. The top-up also stops while no light tank can be trained yet. Light tanks here are the vehicles `Global_GetIsLightTank` accepts: BT-7, T-26, T-70, SU-76 and the like, not armoured cars. Log: `RTS_SKIRMISH_RAID_TRAINING player= share= bucket_before= total= added= own_raid_vehicles=`.

**Raid reserve (2026-12-16).** While a raiding side knows a hostile harvester, it holds up to 3 light vehicles (one full raid) out of its pool (`SkirmishScoutingComponent_HeldUnits.cpp`). Main waves, split attacks, scouts and supply capture cannot take them; the base defence still can. When 2 or more stand in the reserve, a raid goes with them at the next raid check without rolling the personality's raid chance and without the check that the main wave keeps its group; the 75 s cooldown still applies. With a smaller reserve the side raids from its pool as before. When no harvester is known any more, or the side stops raiding, the reserve goes back to the pool. A held vehicle leaves the reserve when it dies, gets back into the pool another way, starts a damaged-vehicle retreat, is sent to defend the base, or (when the side has a repair post) falls below 70% health. Logs: `RTS_SKIRMISH_RAID_RESERVE hold`, `RTS_SKIRMISH_HELD drop list= unit= reason=`, and `source=reserve|pool` on the raid line.

**Repair stops (2026-12-16).** In lobby matches, a vehicle in the free pool below 70% health drives to a spot 12 m from the side's repair post (`BTX_RusRepairPost`) and leaves the pool. The post's crew repairs any allied vehicle within 35 m. The vehicle goes back to the pool once it has no damage left, or after 180 game seconds, or when the post is lost; a vehicle given up on is not sent again for 300 s. A beaten wave's damaged vehicles drive straight to the post instead of the HQ. Squads are not covered. Without a repair post nothing changes. The older damaged-vehicle retreat (below 20% health, with hazmat engineers) still runs first and owns its vehicles. Logs: `RTS_SKIRMISH_REPAIR send|back reason=repaired|timeout|post_lost`. These numbers (reserve 3, 70%, 180 s, 300 s) are first guesses, not reviewed by the owner. 2026-12-16 runs: Units 37, Judgement, React and Split all PASS. Judgement: 2 raids, both from the reserve; the test's T-34 at 50% was sent to the post and came back repaired; 2 beaten-wave vehicles drove straight to the post. React: 2 raids from the reserve (the run before had none); a T-70 at 15% came back repaired at 100%; a T-34 at 12% died on its way to the post. Split: 2 raids from the reserve, 3 split attacks, 2 split assaults. React wave numbers stayed close to the run before (27 attack orders vs 32, 2 massed waves vs 1). The training share added nothing in these runs: the light-tank bucket already held 30% to 45% of all pressure, so supply was never the limit; main waves taking the light vehicles was.

| Personality | Strength ratio | Keep fraction | Outmatch | Longest hold | Raid chance |
|---|---:|---:|---:|---:|---:|
| Aggressive | 0.8 | 0.30 | 3.0 | 90 s | 75% |
| Balanced | 1.1 | 0.45 | 2.0 | 150 s | 50% |
| Defensive (and Turtle) | 1.4 | 0.55 | 1.5 | 240 s | 30% (Turtle 0%) |
| Steamroller | 1.2 | 0.35 | 2.5 | 180 s | 0% |

These are first numbers, not yet reviewed. The raid chance is per roll. On 2026-12-16 the chances were raised from 50%, 30% and 15%, and the cooldown cut from 120 s to 75 s. A personality option can set its own raid chance in its attack style (`bOverrideRaids`, `RaidChance`). The code default of Aggressive's *Harvester hunters* sets 95%. `DA_SkirmishAIPersonalities` gets it only after **Reset To Default Options** or by hand.

**Log.**
- `RTS_SKIRMISH_JUDGEMENT player=N rule ...` when the rule changes.
- `RTS_SKIRMISH_ATTACK player=N` lines:
  - `kind=judged verdict=go|go_after_hold target= nearest= enemy= repelled= need= free= units=`
  - `kind=hold` (every 30 s while it waits)
  - `kind=retreat job=assault|raid reason=losses|outmatched units= value=left/start enemy=`
  - `kind=repelled`
  - `kind=raid target= visible= units= free_left= main_min=`
  - `kind=raid skipped reason=no_light_vehicles|main_wave_short|no_harvester_known|...` (once a minute)

`-SkirmishForceRaids` (map tests) makes every wave roll a raid.

## Base defence

`USkirmishBaseDefenseComponent` checks every 2 seconds for armed hostile ground units (soldiers and vehicles with an attack order; no trucks or harvesters) within 65 m of one of the side's buildings (expansions, deployed trucks, the base anchor). While there are any, the base is on alert: every combat unit of the side within 90 m of a building or of the threat attack-moves at the hostile unit closest to a building. That includes units waiting in the pool and units on their way out with a wave. A defender leaves the pool, and rejoins it by itself when its order ends. [Base defence](../../RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.cpp)

- Left alone: units already in combat, units already answering the alert, squads with a soldier on a trench gun or another emplacement, harvesters and their escorts, trucks, team weapons, damaged vehicles on a repair retreat, and a unit capturing a supply point.
- The alert ends 8 seconds after the last hostile unit near the base is gone.
- The defence holds units home for 90 seconds, then releases them for 60 seconds, and repeats while the alert lasts. In a release the defence gives no orders and waves, scouts and capturers leave again (waves attack-move, so they still fight what besieges the base). Without it a side harassed from range, or one whose base is next to the opponent's as in the Duel test, never attacked.
- Aircraft raise no alert: only ground units count.
- Log: `RTS_SKIRMISH_BASE_DEFENSE player=N alert|defend|clear|trench|trench_none|trench_keep|trench_leave|trench_release`.

**Trench manning (2026-12-17).** Before an infantry squad gets the attack-move, the defence looks for free spots of the side's own trenches (`SkirmishBaseDefenseComponent_Trenches.cpp`). A spot qualifies when:
- it belongs to a trench or trench gun of the side;
- no other soldier holds or has reserved it, and no squad still holding for this alert was sent there;
- it faces the attacker: the attacker is within the cover's protected half-angle (60°), so the trench is between soldier and attacker;
- its hold location is within the soldier's own weapon range of the attacker ("considerable range"); and
- the squad walks at most 90 m to it.

Free trench guns (emplacement operator slots: MG and other trench positions) come first, then the spots nearest the squad. The first soldier takes the best spot, and his squad mates take the free spots within 25 m of it (`SkirmishTrenchSpots`, unit-tested in `RTS.Skirmish.TrenchSpots.*`). The squad gets a planned move to those exact spots (the same per-soldier plan the player's squad move preview sends). The plain enter-cover-and-hold order only takes cover near where the squad stands, so it cannot pick the spots facing the attacker. The order is queued behind the move when the squad's card has it; the AI's squads mostly do not (all 13 trench orders in the test run logged `hold_order=0`), so the defence then sets hold position itself, which is what that order ends with.

A squad gets the trench order only when spots are found for at least half its soldiers; otherwise the rest would stand in the open next to the trench. A squad with too few spots, a team weapon crew, and every vehicle attack-move as before. `trench_none` logs how many spots each filter left (`guns=facing/free/own`), but only when own trench spots were near the attacker at all. On the update after the order, `trench_reserved reserved=n/m` shows how many of its points the squad's soldiers reserved.

The squad stays out of the pool while it holds. For 40 s after the order, while the squad is still moving, it is left alone: soldiers sometimes reserve their spot only on arrival. After that the defence does not re-order it while one of its soldiers holds or walks to an own trench spot from which he can still aim at the current attacker (the 90° aim arc, wider than the 60° used to pick spots) within 1.2 times his range. Otherwise it gives the squad its stance back (`trench_leave`) and orders it again like any unit near the base. At the end of a hold period, and when the alert clears, all holders get their old stance back (the hold order leaves them on hold position) and return to the pool (`trench_release`). A squad whose soldiers still hold the trench against the next attacker is taken back without a move (`trench_keep`).

A squad that leaves the trench with not one soldier on a cover point (`trench_leave refused=1`) is not sent back to the trench for the rest of the alert; it attack-moves. Without this, such a squad was sent back on every update.

This changes only how the AI uses its trenches. Where the AI digs them is unchanged.

Seen in the TrenchMan runs:
- Idle AI soldiers near a trench gun usually crew it by themselves before any attack: automatic cover gives gun slots an 8 m head start. The test kills those crews before its attack. Then the defence sends its squads onto the free guns first (`gun_spots=1` with `guns=2/2/2`).
- The AI's own tanks, attack-moving at the attacker, drive through the trench line. Idle infantry steps aside for a vehicle (`RTSOverlapEvasionComponent::TryEvasionSquadUnit`, `RTS_COVER_MOVE_CANCEL source=ExecuteMoveToSelfPathFinding`), and that pulls holders out of the trench. The tanks also run the attacker over; crushing ignores invulnerability. In a real match a holder pushed out like this either takes the trench again by automatic cover or is let go and attack-moves. The test removes the AI's combat vehicles during its trench phase so it judges the infantry alone.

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

**Soviet.** The planner chooses a missing building from the build order, checks its building-point cost, and searches for a site. The order opens with two barracks. They stand side by side (centres 12 m apart along the first one's local Y), turned the same way, so their concrete plateaus form a row. The first takes only a site with room for the second beside it; the second goes on either side of the first (`SKIRMISH_BARRACKS_PAIR`). If no paired site exists, the usual search places it. It tests terrain slope, footprint clearance, and navigable access around the building. Defense placement considers existing pit coverage and scouted threats. Completed barracks and factories feed the existing building trainer. [Building training](EnemyBuildingTraining.md)

The Soviet AI can build its opening refinery near home. For a remote field, it spends 10 building points on a ZIL expansion truck. The truck drives from home to a reachable, level site near the deposit and converts there into a camouflaged outpost over 12 game seconds. Destroying the truck interrupts the expansion. A standing outpost allows refineries within 60 metres and gives the defense planner a new perimeter. The AI can dispatch another truck for a different unserved field. It ranks candidate sites using remaining yield, distance, and whether both metal and radixite are within hauling range. It skips depleted fields, sites already served, and sites too close to a known hostile structure. The refinery trains and replaces T-34 Breaker harvesters. Delivered radixite feeds training points and metal feeds building points alongside passive income. Unit and building orders spend those point pools directly. [Soviet refinery](SovietRefinery.md)

**Construction crane (Soviet).** Every profile builds one construction crane (`Rus_Bxp_ConstructionCrane`, the Soviet grab crane on its camo concrete pedestal) once its refinery runs: defensive profiles (Turtle focus or Defensive personality) right after the first refinery, the rest after the research center and assembly yard. While a finished crane stands, the planner runs a second construction queue next to the base queue. The crane queue builds only defenses, for every personality. A free defense line slot comes first: the pit type the base has fewest of that fits the slot. With no slot waiting, it builds a bunker while the base has fewer than three per perimeter and at least two pits for every bunker: the MG bunker (`Rus_BXP_MGBunker`, 12 points) or, once the research center stands, the dome bunker (`Rus_BXP_DomeBunker`, 22 points), whichever it has fewer of. Otherwise it builds the pit type the base has fewest of on the ring. While the crane stands, a perimeter holds up to twelve defenses instead of seven. Bunkers have no trench port: they stand on the ring behind the lines, facing the approach with the fewest bunkers on it (the closest scouted hostile structure while the lines know no approach), and never on an approach road. Only the crane queue builds bunkers; the base queue builds pits only. The base queue spends first: when it is saving for its next building, the crane queue only spends points above that cost. The crane plays its work cycles while its queue builds and returns to rest afterwards. A crane destroyed mid-build does not stop the pit it started; the planner rebuilds the crane through the base queue. [Animated crane component](../../RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h)

**Air drop field (Soviet).** Every profile builds one air drop field (`RusBuildings/AirDropField/Rus_Bxp_AirDropField`, 30 points) right after its research center. The field is the air control tower with the 21 m Soviet landing pad from the intro landing field beside it, 21 m along the tower's +X. While the field stands and an AI player owns it, `UAirDropFieldComponent` on the Blueprint brings one transport to the pad every so often:
- **Paratroopers:** squads jump from the paratrooper transport over the pad.
- **Vehicle on chains:** one vehicle hangs under the cargo transport and is lowered onto the pad. The transport comes in from beyond the pad, on the side away from the tower, and leaves the same way.

Each drop picks one package by weight. The landed units go to the AI's idle pool like its other air drops. A unit still standing idle on the pad 4 seconds after it landed walks or drives 23 m off the pad's far side, so the next drop has room. The next drop never starts while the previous transport is still flying. When the field is destroyed, no new drop starts; a transport already on its way still delivers. The AI rebuilds a destroyed field like its other buildings, and the new one starts again from its first-drop delay. The pad is decoration: sunk so about 7 cm shows, with no collision. Runtime navigation ignores it, so drops set units down at ground height, and a colliding pad would trap them inside it. The tuning lives in `/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAirDropField` (`USkirmishAirDropFieldSettings`). For each difficulty it sets the first-drop delay, the interval and its random extra, and the packages: squad options and count for paratroopers (up to 6 in one transport), vehicle options for the chains. The aircraft abilities are `GA_SovietParatroopers` and `GA_SovietT34Drop` from the global ability data asset. The construction planner centres the field's footprint between tower and pad (`FootprintOffset`), and the defense lines keep off the pad as well as the tower. A map can place the Blueprint for player 2 to 4 too; it then drops for that player. [Air drop field component](../../RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h)

**Fuel depot (Soviet, 2026-12-16).** Every profile builds one fuel depot right after its first refinery. The depot is `RusBunkers/Rus_BXP_FuelDepot`, type `BTX_RusFuelDepot`, and costs 15 building points and 16 s. It is the long camo bunker, with a fuel crane (`BP_MissionFuelCrane`) and its barrel stack on the west side and a truck bay on the east side. It runs on its own:
- **No crane before the depot stands.** The depot's `UFuelDeliveryDepotComponent` waits while its building is under construction. Then it raises the crane and sends the first truck 10 s later.
- **Trucks come from the map edge behind the base.** `SkirmishFuelDepot::Establish` takes the line from the map centre (the FOW manager's square) through the AI's home. Then it looks for a spot 15 m inside the edge that a truck can stand on and that has a full navmesh path to the truck bay. It tries that bearing first, then 30, 60 and 90 degrees to either side. On each bearing it steps further in by 25 m at a time, up to 75 m, but never closer than 60 m to the depot. The search runs again before every truck, because walls and buildings go up during the match. With no route, the truck keeps the last home, or else the Blueprint's spawn node 35 m behind the bay.
- **The ZIL fuel truck stays out of the AI's unit pools.** It carries `SkirmishSupplyTruck`, drives to the bay with a 15 m straight run-in, and the crane lifts its six barrel pallets onto the stack. That gives the AI **3 training points** for each fully unloaded truck. This is a different pool from the 4 building points that the factory and refinery fuel routes give per truck. The truck then drives back to the map edge and disappears, and a full one sets off 120 s later. A destroyed truck is replaced after 180 s. Deliveries stop when the depot or its crane is destroyed. When the bunker dies, its crane goes down with it (smoke and sink), so a rebuilt depot leaves no spare crane. The intro mission's depot keeps its standing crane. The AI rebuilds the depot like its other buildings.

On SK_Domruine (React run, about 3× speed) the depot found its route at the -30° bearing, 62 m from the bay, and trucks landed every 76 real seconds. That is about one delivery per 3.8 game minutes, or about 0.8 training points per minute. The depot is the armed long camo bunker (same health and hull gun). It has no veterancy class and does not count as a production building for defeat.

The footprint covers x -1300..800 and y -1600..800 in the bunker's frame: the crane and stack, the bunker, and the bay with its run-in. The Strike Division does not build the depot. The numbers are first numbers and not yet reviewed. [Fuel delivery depot](../Missions/FuelDeliveryDepot.md)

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

**Ability aircraft owner (fixed).** `GlobalAbilityHelpers::SpawnAircraftAtLocation` now gives an ability's aircraft the casting player when that player is 3 or 4 (`FRTSUnitOwnerSpawning::GetOwnerOverrideForAIPlayer`). The human and player 2 keep their Blueprint owner, as before. Before this fix, an AI on slot 3 or 4 would have read its own strike aircraft as an attack by the player the Blueprint names.

**Recon and structures.** The vision bubbles of the AI's own recon flight (`AGlobalAbilityVisionBubble`, owner from `GetOwningPlayer()`) see for the AI like its own units do: armour seen through them counts. Hostile structures (expansions and nomadic vehicles) inside any vision are remembered with where they stood (`GetKnownHostileStructureLocations()`; log line `structure_seen=`). Units and structures seen through recon are counted (`GetSeenThroughReconCount()`). No need is raised from structures yet.

**Seen in a live match.** In the Duel run of 2026-12-10 the two Pe-2s placed on RTS_ToCopySmall (owner 2, hostile to both duel sides) flew attack orders over player 3's units: 25 sightings, anti-air need up to level 2, two Bofors positions built.

## Global ability loadouts (Soviet)

Every skirmish AI controller has a `USkirmishAbilityLoadoutComponent`. At the start of the match it draws which global abilities the AI gets, and then decides when and where each one may be used. The strategic AI component still picks the ability and the target. The loadout only removes options from its list (`AEnemyController::FilterEnemyGlobalAbilityOptions`). A skirmish AI without the component sends no abilities. Strike Division gets no loadout. [Loadout component](../../RTS_Survival/Enemy/Skirmish/Abilities/SkirmishAbilityLoadoutComponent.h)

**Slots.** The loadout is a list of slots. Each slot has a first difficulty, an unlock minute, a building, the target kinds it may hit and an array of candidates. At the start of the match one candidate is drawn per slot, by weight (`-SkirmishAbilitySeed=N` fixes the draw). A candidate can have a higher first difficulty and its own building. An ability is drawn at most once per loadout. When the difficulty is known (from `USkirmishDifficultyBonusComponent`, else Normal after 45 s), the drawn abilities are loaded with `SetEnemyGlobalAbilityLoadout`.

| Slot | First difficulty | Unlock (Normal) | Needs | Targets | Candidates |
|---|---|---|---|---|---|
| Recon | New To RTS | 4 min | nothing | defensive, field, base | Soviet recon flight (no strike) |
| LightStrike | New To RTS | 12 min | air drop field | defensive, field | 2×Pe-2, 2×Il-2, 2×Yak-3 |
| Barrage | Normal | 15 min | research center | defensive | small barrage |
| MediumStrike | Hard | 18 min | air drop field | defensive, field | 4×Pe-2, 2×MiG-21 rockets, 2×Su-2 bombing, 2×Su-2 tank busters |
| Heavy | Brutal | 25 min | air drop field | defensive, field, base | large barrage and its variation (need research center), Pe-8 500/1000, Pe-8 3000 (weight 0.5), Radixite nuke (Ironman only, weight 0.5) |
| SecondStrike | Ironman | 18 min | air drop field | defensive, field | the MediumStrike pool |

Slots per difficulty: New To RTS 2, Normal 3, Hard 4, Brutal 5, Ironman 6. New To RTS and Normal have the same timing. They differ only in the number of slots.

**Timing per difficulty.**

| Difficulty | Unlock time × | Cooldown × | Min. gap between strikes | Base strikes from |
|---|---|---|---|---|
| New To RTS | 1.0 | 1.5 | 120 s | never |
| Normal | 1.0 | 1.5 | 120 s | never |
| Hard | 0.8 | 1.0 | 90 s | minute 20 |
| Brutal | 0.65 | 0.85 | 75 s | at once |
| Ironman | 0.55 | 0.75 | 60 s | at once |

The cooldown factor overrides each loaded ability's cooldown (`ApplyCooldownOverride`). Every 60 s of match time at most one strike is sent across all skirmish AIs together (`SharedStrikeGapSeconds`). A recon flight is no strike: it ignores the gaps and may look into a base. A slot can also wait `MinSecondsBetweenUses` between two uses on top of its cooldown. Recon waits 180 s, so it does not circle the player's base at every cooldown. Each loaded ability logs its cooldown, for example `cooldown=60->90` (recon on Normal).

**Targets.** A target within 40 m of a hostile structure is *base*, within 45 m of an own structure *defensive*, else *field*. Recon targets are the hostile structures the AI knows (scouting and perception, at most 6), else the start locations still to search.

**Tuning.** All numbers are in `FSkirmishAbilityLoadoutTuning` ([settings](../../RTS_Survival/Enemy/Skirmish/Abilities/SkirmishAbilityLoadoutSettings.h)). The code defaults apply unless a `USkirmishAbilityLoadoutSettings` data asset exists at `/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAbilityLoadouts` (not created yet). The asset has a *Reset To Defaults* button.

**Log.** `RTS_SKIRMISH_ABILITY_LOADOUT player=<n> slot= ability= unlock_minute= building=` per drawn slot and one summary line, then `RTS_SKIRMISH_ABILITY player=<n> slot= ability= target= minute= unlock_minute=` for each ability sent.

**Missing templates.** A candidate whose ability has no template in `DA_GlobalAbilitySystem` is taken out before the draw, with a warning: `RTS_SKIRMISH_ABILITY_LOADOUT slot=<slot> missing_template=<ability>`. On 2026-12-15 the three Soviet barrages (`GA_SovietSmallBarrage`, `GA_SovietLargeBarrage`, `GA_SovietLargeBarrageVariation`) have no template. So the Barrage slot is empty, Normal plays with 2 abilities, and the Heavy slot draws only Pe-8s and the nuke. Adding the templates fills them with no code change.

**Strike targets.** The strategic AI aims strikes at bulks of hostile units (`CurrentPlayerUnitBulkLocations`: at least 3 units within 45 m). With no hostile army in the field no strike goes out, even when it is unlocked. `RTS_SKIRMISH_ABILITY_OPTIONS player=<n> offered= kept= locked= strike_gap= target_not_allowed=` (at most once a minute) shows why options were taken out.

**Open.** No announcer warning before an AI barrage (needs voice lines). The draw does not depend on the personality yet. The portrait queue raises "Custom announcer voice line will be lost" for each AI ability after the first in headless runs: there the first warning line never finishes. Not checked in a match with audio.

## Walls and the Soviet HQ (Soviet)

`USkirmishWallComponent` (on `ASkirmishEnemyController`) builds the walkable Soviet walls (`Rus_Building_*_Soviet`) and their gates (`BP_RusWallGateC`, an `AWallGate` that opens by itself for the AI's units).
The layout is `SkirmishWallLayout`. It pays from the AI's building points after the base queue's savings and builds 6 pieces at a time. Prices are counted in quarter points: a point spent on walls buys several pieces, and the change is kept as wall credit for the next piece (`M_WallCredit`; refunds give whole points back to the pool).

**Rings.** Every ring is a stepped outline round a set of square cells, one straight (11.81 m) wide, on a lattice fixed when the ring is first planned. The walls' inner faces stand 5.53 m outside the cells.
- A cell is taken where a building footprint (with the lane its units leave by), grown by the margin less 5.53 m, reaches into it. So the wall follows the buildings and steps in where they stand back.
- The cells are then filled so that no row or column has a gap, and joined into one block. So there are no U-shaped bays and no cells touching only at a corner.
- The outermost run toward every grid direction is at least 3 cells long (4 toward the enemy on the base ring), so a gate always fits one slot clear of the corners.
- Every outline edge is one wall slot. An outward corner holds `WallLeftConnection`; an inward corner holds `Rus_Building_WallInnerCorner_Soviet` (two straights mitred, built by `Tools/SkirmishAI/Walls/ue_build_inner_corner.py`). Every outline closes with whole pieces: `wall_outline_proto.py` proves it for any cell set.
- **Keep.** Around the deployed HQ, 9 m clear, a gate toward each grid direction. It is planned as soon as the HQ stands, so the base planner keeps buildings off its line, and built once 2 base buildings stand.
- **Base ring and annexes are off** (`bM_BuildBaseRing`, default false, since 2026-12-13): the AI walls only the keep. The command line switch `-SkirmishWallBaseRing` turns them back on for tests. The two bullets below describe them when on.
- **Base ring.** Around the group of buildings at home, 8 m clear, once 4 buildings stand. The giant gate (gate C at 2.5x over two slots, banner straights on both sides) faces the enemy. Three more gates face left, back and right.
- **Annexes.** The AI's buildings within 300 m of home are grouped (outposts are not: the defense lines dig their own trench ring around each outpost, on the ground an annex would need): footprints closer than 30 m form one group. The group at home (HQ, keep, home point) gets the base ring. Every other group gets an annex with one gate toward its nearest radixite or metal field (else toward the base ring) and one opposite. An annex that would come within 15 m of the base ring joins it, and the base ring grows over it. Two annexes that would crowd each other become one. At most 4 annexes exist, the largest first. An annex is not built (and its buildings stay open until they spread) if over a quarter of it, weighted, would stand on blocked ground: a canal, ruins, or a trench line reserved later. A piece never steps more than 1.5 m below its ring.

**Gates.** Gate C at 1.25x fills exactly one slot; its towers sink 78 cm into the walls on both ends. A gate stands one slot clear of every corner (two after an inward one) and keeps one slot between itself and the next gate. The walkway on top of the walls breaks at each gate. A gate's build time runs before it appears (gates have no construction stage); it is then spawned for the AI's player with its units let through (`SKIRMISH_WALL_DONE ... allowed_player=`). A wrecked gate counts as lost: it is built again 30 s later and its wreck is cleared then.
- Each gate is wanted where a direction from the ring's middle leaves it. A harvest crossing moves the nearest such gate onto it when it lies within 40 m, else gets a gate of its own: none on the keep (it keeps its four gates), at most one on an annex, at most two on the base ring. The harvesters' way runs from the nearest drop-off inside the ring (refinery, HQ; else the ring's middle) to each radixite or metal field up to 150 m outside it (fields within 30 m count as one). The log line `SKIRMISH_WALL_HARVEST_GATE` names each crossing.
- Each gate takes the free slot with the lowest cost: blocked ground under the gate, then blocked 12 m lanes in front and behind (with ground near the ring height, so no canal or cliff), then the distance to where it is wanted. A gate that is being built or stands keeps its place while the outline still has room for it there. A new gate never replaces a straight that is being built or stands.

**Growth.** When buildings reach past the outline, only the cells they need are added (then filled as above), so the wall moves out locally. Pieces that no longer fit are sold (refund as a player sale), the new ones built. An annex whose buildings joined the base ring, or are gone, is sold.

**Open ground.** A piece is blocked by:
- any corner outside the playable area: the square of the FOW manager (its location, ± its map extent), which the camera bounds also use (`SKIRMISH_WALL_PLAYABLE_AREA`; blocker `outside_playable_area`). A map without a FOW manager has no such limit.
- a crater, a radixite pool or a resource deposit (crystals, metal), at any height, with 1 m to spare: the box of each of their visible meshes, seen from above, is a keep-out zone (`SKIRMISH_WALL_KEEP_OUT` in the log). The overlap probe below starts 50 cm above the ground, so it passes over a low crater rim or a pool's basin; small crystals would give way to it. Map designers can tag any other actor `RTSWallKeepOut`. The zones are read once, when the walls first look: craters made later and depleted deposits are not updated;
- ground too steep;
- a building, prop, ruin (`ECC_Destructible`) or deposit at least 1.2 m across;
- a reserved trench line;
- a large map mesh without collision (at least 1.5 m tall).

A blocked piece is left open and retried every 30 s. When a ring is planned or grows, and every minute while it has a blocked piece, a blocked wall piece moves out: the cell outside it is added (at most 4 cells with the filling, never a whole side), but only if that lowers the blocked weight (a gate counts 3, the giant gate 10) and sells nothing already started. A ring adds at most 24 such cells per match. A straight that still stands on blocked ground is then cut: its slot is filled with half straights (`Rus_Building_WallHalf_Soviet`, 5.91 m) where a half is clear and with quarters (`Rus_Building_WallQuarter_Soviet`, 2.95 m) inside a half that is not, so only the quarters on the crater, crystal or ruin stay open. Corners are never cut, and a straight with no clear part stays whole and open. Where a ring's line runs across a crater (Domruine's keep passes the start crater) that stretch stays open by design: a one-cell move cannot route around a crater about 60 m across. A cut straight costs up to 1 point (four quarters) against half a point whole. The parts meet end to end like straights; the blocked ones stay in the plan, retried like any blocked piece. Ruins and map walls wider than a cell are not walked round: the ring stays open there (about a fifth of the pieces on SK_Domruine). Pits the defense lines dig later on a wall's line are not avoided: the pit then fills that gap.

**Soviet HQ.** In lobby matches the AI's starting force adds `Rus_HQ_Truck`, a Soviet child of the Light Forge truck (`Ger_Forge_Truck`). It drives in 12 m and deploys at the AI start, with subtype `Nomadic_RusHq`. Deployed it shows:
- two camo nets;
- a roof Bofors with 3x range (`UNomadicBuildingTurretComponent::M_RangeMultiplier`);
- four Mosin guards.

`UNomadicBuildingDecorComponent` shows the tagged decor only while deployed. The Blueprint is built by `Tools/SkirmishAI/RusHQ/ue_build_rushq.py`.

**Wall point costs (halved on the owner's ask, 2026-12-13; not yet balanced).**

| Piece | Points | Build time |
|---|---|---|
| Straight | 1/2 | 4 s |
| Half straight | 1/4 | 2.5 s |
| Quarter straight | 1/4 | 1.5 s |
| Corner, inner corner | 1 | 5 s |
| Gate | 1 1/2 | 6 s |
| Giant gate | 4 | 12 s |

**Standalone wall turrets**

The Soviet wall component creates a runtime `TurretMount` on completed full straights, banner straights and outward corners. Offsets are wall-local in centimetres. The raised footing sits on the outer edge, and mounted meshes do not contribute navigation obstacles. The wall layout and player-built walls are unchanged.

Edit **Skirmish / Walls / Turrets** on the controller's wall component. The defaults buy one upgrade at a time from the surplus after base reservations. Costs in the editor are quarter points. The AI waits for each ring's planned and building sections, ignoring blocked ground. It counts only standing mountable sections, with one turret per 8, 5, 3, 2 or 2 sections on New to RTS, Normal, Hard, Brutal or Ironman respectively. Set a density to zero to disable purchases for that difficulty.

| Turret | Completed buildings | Points | Seconds | Relative weight |
|---|---:|---:|---:|---:|
| RusAuto | 2 | 2 | 10 | 4 |
| SovietFlameTurret | 3 | 2.5 | 12 | 3 |
| RusBall | 4 | 3 | 14 | 3 |
| RusBall_50MM | 6 | 4 | 18 | 2 |

The native `ASovietFlameTurret` uses the full-size RusFlame mesh on the raised footing. Its three-second placement and activation clip run after purchase. The turret can take damage during assembly and starts firing after activation. It shares the 50 mm turret health profile and the Soviet IS-3 flame effect, sound and damage settings. Its default target preference is infantry. The separate visual Blueprint remains a preview asset.

The AI scores enemy-facing walls, corners, neighbours of gates and recently damaged sides higher, and penalises nearby turrets. Damage or a loss delays purchases on that side for 30 seconds. A destroyed turret leaves the wall standing and reserves a replacement slot. A destroyed wall takes its turret with it. Replanning preserves the mount on retained walls and refunds a cancelled order in full or a live turret at the wall sale fraction.

**Check it.**
- `run_skirmish_ai.ps1 -Suite FlameTurrets` limits the purchase pool to the native Soviet flame turret and also checks target health loss. The showcase directory contains `Flame.png`. Both turret tests hold the layout fixed once the probe starts so the wall can be rebuilt at its original location. Use the expansion showcase to test replanning.
- `run_skirmish_ai.ps1 -Suite WallTurrets` runs the lobby AI on SK_Domruine and checks ownership, attachment, automatic fire against a human-team vehicle, independent destruction, replacement, support loss and wall rebuilding.
- `run_skirmish_ai.ps1 -Suite Showcase -ShowcaseBaseRing -ShowcaseTurretsOnly -ShowcaseTimes '800,1100' -ShowcaseWallPush '850:front:2'` captures close-ups and JSON before and after a forced expansion. Each mounted piece records the actor, owner, attachment and transform. Counts on the base ring cover the whole controller. Verify both checkpoints with `python Tools/SkirmishAI/Walls/check_wall_turrets.py <picture folder> --density 3` for Hard or `--density 2` for Brutal. The comparison needs at least one equipped section to move and one to stay. Allow the outer ring time to buy turrets before pushing it.
- Run `run_skirmish_ai.ps1 -Suite Showcase -ShowcaseMap SK_Domruine -ShowcaseWalls`. Use `-ShowcaseWallPush '650:back:2'` to move every wall that looks back out by 2 cells in a test.
- It pictures every ring: `wall_overview`, `wall_top`, corners, gates, joints, walkway, and `wall_keep_*` / `wall_annexN_*`.
- It writes every piece's plan and world transform to the checkpoint JSON (`walls`, `keep`, `annexes`).
- `python Tools/SkirmishAI/Walls/check_wall_ring.py <run folder> --checkpoint t0900` measures every joint from the meshes.
- `python Tools/SkirmishAI/Walls/check_wall_outline.py <run folder> --checkpoint t0900` lays every ring out again from its cells with `wall_outline_proto.py` and compares each piece, each joint and each gate's place.


**Wall gun platforms**

Five building expansions, `Rus_BXP_WallPlatform_A` to `_E` (type `BTX_RusWallPlatform`, folder `BuildingExpansions/RusWallPlatform`), stand on a plain full wall straight. Each carries a 53-K 45 mm gun, a 120 mm mortar and two or three DShKs, plus a reinforced ladder down to the ground on the inner side.
- A Bastion, B Stupeni, C Kazemat, D Tri-Bashnya and E Mostik are the five concept designs (2026-12-15). Each is one static mesh in BXP space: the wall straight's footprint centre on the ground, +X outward. The wall itself is not in the mesh. Materials: Soviet concrete, Zone Industry atlas, Soviet steel, the shield emblem, Soviet sandbags and ammo crates (existing shaders only).
- Each is a copy of `Rus_BXP_53KPit`. `Howitzer` holds the 53-K; every other gun is its own child actor with a `UPitAdditionalTurretComponent`, so it stays hidden while the platform is built and is set up as a turret of the expansion. There are no trench anchors. B (1259 cm long) is squashed to 93.8% along the wall in its Blueprint, so it fits the 1181 cm straight and does not overlap the platform on the next straight; its guns move with it.
- **Destruction.** `WallHoleDamage` cuts shell holes in the concrete, atlas and sandbag slots, using the air control tower's hole settings and the platform's own debris (`Holes/`). On death, `PitDefense` kills the crew, blows the sandbags, leaves scorch marks and sinks the platform its full height (`delta_z` = top + 1.5 m, 5 s). A building expansion's wall-hole collapse throws chunks but leaves the actor, so the sink plays out in full.
- **Construction (VAT).** `DeployAnimationData` = `DA_BxpWallPlatform_<X>_Deploy` (NomadicDeploy, BXP mode). One shared choreography for all five: supports slide out of the wall faces and rise from the ground, deck blocks are lowered, the ladder assembles bottom to top, the upper works grow, then rails, sandbag courses, crates, and smoke over each gun as it appears. Work dirs `Saved/NomadicDeploy/BxpWallPlatform_<X>`; the choreography is `Tools/SkirmishAI/WallPlatform/wp_choreo.py`.
- **On the wall.** `USkirmishWallComponent` treats the platforms as extra mount options (**Skirmish / Walls / Turrets / Platforms**; `PlatformMount` = (130, -590, 0) wall-local). Only a plain full straight can carry one: a banner straight's pole stands where the deck goes. The platform is spawned for the AI's player, started as a field defense (`StartFieldDefenseConstruction`), attached to the wall and driven by the mount's build timer. When the wall is sold (replanned), the platform is sold and refunded; tested 2026-12-15 (`WALL_TURRET_SOLD refund=18`). A platform destroyed while it is built counts as lost and the mount retries after `RetrySeconds` (30 s). When the wall is lost, the platform dies with it. Both tested with `-WallPlatformDeaths` (2026-12-15).
- **Mid-game upgrade (2026-12-15).** In a normal game every gun slot of a ring is usually taken by cheap turrets within about 5 minutes, so the random pick alone almost never gave a platform (a 12-minute Hard game on SK_Domruine built none). Once `FindMount` finds no free slot, `TryUpgradeToPlatform` sells the best-scored live wall turret on a plain straight (refund as for a sale) and starts a platform there. Conditions: game time past `UpgradeStartSeconds` (420), at most one per `UpgradeIntervalSeconds` (90), the base not under attack, the wall's side not attacked within `ThreatMemorySeconds`, fewer than `MaxUpgradedPlatforms` (3) platforms standing, and free points for the platform plus `UpgradeSparePoints` (4) without counting the refund. Logged `WALL_PLATFORM_UPGRADE`. Same Hard game with it: D at about 590 s and C at about 700 s, each in place of an auto turret. Off under `-SkirmishTestWallTurrets` and `-SkirmishTestWallPlatforms`.
- **Placeholder numbers (not balanced, owner to set):** 24 quarter points (6 points), 30 s, weight 0.5 each, at least 5 buildings; health and vision as the 53-K pit (`CPPGameState`, T2 vision).

Rebuild: `wp_bxp_mesh.py` (Blender 5) → `ue_wp_import.py` → `wp_build_bps.py` (headless UECP) → NomadicDeploy Blender steps → `wp_vat_setup.py bursts` → `wp_nd_batch.py` with the UE steps. Order and commands in `Tools/SkirmishAI/WallPlatform/README.md`.

**Check it.**
- `sh Tools/SkirmishAI/WallPlatform/run_wp_game.sh` builds all five on wall straights in a throwaway editor (`RTS_ToCopySmall`). It checks that the turrets are hidden while building and shown when built, fires debug shell hits, kills the platforms and follows the sink. Pictures and `result.json` go to `Saved/SkirmishAI/WallPlatform/test/`.
- `run_skirmish_ai.ps1 -Suite WallPlatforms [-WallPlatformDesigns C] [-WallPlatformDifficulty Brutal]` runs the lobby AI on SK_Domruine with `-SkirmishTestWallPlatforms[=letters]`: the AI may only buy platforms, and only for mounts that can carry one. It needs `WALL_PLATFORM_DONE` in the log.
- Add `-WallPlatformDeaths` (`-SkirmishTestWallPlatformDeaths`): the test shoots down a platform part-way up and checks the mount releases it for a retry, then kills the wall under a built platform and checks the platform dies with it. It needs `RTS_SKIRMISH_SHOWCASE RESULT PASS`.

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
| TrenchMan | The Trench fixture; once its lines stand, the AI must man them (`-SkirmishTrenchMan`; not part of `All`). The map's own human units are removed so only the test's attacker threatens the base. The map's other Soviet pits also get lines and trench guns from the AI, so only guns on a home line count.<br>1. An invulnerable German rifle squad stands 25 m behind the base centre, where no trench spot faces it within rifle range. A fresh AI Mosin squad must get a defend order, with no trench order and at least one no-spot fallback.<br>2. That attacker is removed. The AI squads crewing the trench guns that face the next attacker's spot are killed, and so are the AI's combat vehicles. Another attacker stands 22 m in front of a trench gun on a home line. A fresh AI Mosin squad, 15 m behind the base centre, must at the same time: still be a trench holder, have at least one soldier on a point the defence sent it to, and (when a gun faces the attacker within reach) have that gun crewed. All of this must hold without a break for 30 s. A status line every 10 s shows each condition.<br>2026-12-17: PASS 3 of 3 runs after the fixes. The test squad held 6/6, 3/3 and 1/6 of its assigned points, with 6 soldiers in the trench each time, and the facing guns were crewed. Two runs before the fixture removed the AI's tanks failed: in one, the tanks pushed the holders out of the trench; in the other, they ran the attacker over five times. |
| Trench | A Balanced Soviet player that faces a hostile human digs at least one line of 9 m or more. It builds a pit on a slot, and that pit's anchor is held by the line's trench. No piece lies within 3 m of a production building, home trench stays at or under 100 m (180 m once a crane has stood), and a navigation path still runs from the factory exit to outside the ring (`-SkirmishTrench`). RTS_ToCopySmall has no human HQ, so the fixture spawns a deployed `Ger_HQ_Truck` about 160 m away for the lines to face. The fixture makes that HQ invulnerable: in a rendered run the map's own Soviet ML-20 pits destroyed it within seconds, and the AI then had nothing to face. |
| Break | A Soviet and a Strike Division AI build up on one team while the test destroys what each of them depends on, and each must recover: a building under construction, the refinery with its harvesters out, every harvester, the crane while its queue builds, a pit joined to a trench, barracks and factory in one frame, the whole base and army; a truck on its way, a truck while it unpacks, the supply crane, the barracks, the HQ, everything. The level is also restarted in mid game. A sabotage that never happens fails the run. During the whole run no point pool goes below zero, no unit is at NaN or lost out of the world, and no dead unit stays registered (`-SkirmishBreak`). This suite is compiled only into the test executables: run it with `Source/Tools/Debugging/run_test_batch.sh` and `batch_skirmish_rrtest.txt`, or in the editor with `-game -SkirmishBreak` on RTS_ToCopySmall. |
| BaseLayout | A Soviet player builds its whole build order and a full perimeter with 3000 building points at 4x time; the run ends once nothing new went up for 150 game seconds. The test then measures the layout. Training exits must have a free lane, sit on the navmesh, reach outside the base without a long detour, and match the exit the planner read from the Blueprint. Structures must not overlap, and no trench may lie in a building. Harvest lanes must be free, nothing may stand on an approach road past its first 30 m, defenses must face out of the perimeter they guard (home or outpost), the build order must be complete, and no structure may be lost. **Attack routes:** the test traces its own staged `MediumTank` route from every hostile start to home and to each outpost, independent of the planner. On each route it reports the first structure the attack meets and which defenses have that route in weapon range (the turret's real range), from 30 m before the route enters the perimeter until it reaches the core. Issues:
- `route_meets_core_first`: an attack reaches a core building before any defense.
- `route_uncovered`: fewer than 2 defenses cover a home route, or fewer than 1 an outpost route.
- `defenses_off_routes`: fewer than 60% of all defenses cover a route to their own perimeter, the nearest home or outpost.

For each origin the test also sends an invulnerable Panzer IV toward home and compares the direction it really comes in from (at 120 m) with the predicted route. `-LayoutRival` adds a second Soviet AI on its own team at least 90 m away, so home has two routes from different sides; losses then count as info, not issues. `-LayoutRoutesOff` passes `-SkirmishRoutePlanningOff`. Writes a JSON of every footprint box (with the component and its collision), exit, path, trench, road and fuel node, and plots it to a PNG next to it (`-SkirmishBaseLayout`; `-LayoutProfile`, `-LayoutMap` for a map with placed controllers, `-LayoutMeasure` to measure without failing; not part of `All`). |
| React | A lobby match on a real skirmish map (`-ReactMap`, default SK_Domruine) against an Aggressive Soviet AI at 3x time. The match controller must be its player's registered controller. The human HQ is made invulnerable and ordered to deploy, since nobody plays the human. The AI must send at least four waves (search patrols plus attack orders on a structure it found) and get a unit within 60 m of the human start. One human Panzer IV spawned 55 m from its start after 420 game seconds (and removed 90 seconds later) must raise a base alert, get at least one defend order, and have an AI combat unit come within 35 m of it (or kill it); the alert must end after the test removes it. The AI must raise its flag on a supply point; when the map has none the test spawns `BP_SupplyPoint_TowerCrane` between the starts, and points the AI holds at the start are made neutral first (`-SkirmishReact`; rendered, not part of `All`). It also runs on a map that is not in the lobby list, from the `DA_<Map>_Skirmish` asset beside the map. 2026-12-10: PASS on SK_Domruine and SK_Greenhouse. |
| Split | The React match with `-SkirmishReactSplit -SkirmishForceSplitAttacks`: the human also gets a deployed, invulnerable armoury truck 60 m beside the HQ, and every wave that can be split is. On top of the React conditions the AI must send a split attack whose groups go at two different structures (`RTS_SKIRMISH_ATTACK ... kind=split_assault targets=2`). Rendered, not part of `All`. 2026-12-11: PASS on SK_Domruine (two groups of two; launched on contact after 76 game seconds in one run and when all had gathered after 104 in another) and SK_Greenhouse (two groups of two, launched when all had gathered, after 88 game seconds). In both runs the later base alert called a second gathering attack home, and those units rejoined the pool. Without the force switch (Aggressive, 60%) the same setup on SK_Domruine also passed with one natural split at two structures; two waves waited for units and went as normal attacks, and the side gave 17 attack orders in 538 game seconds against 16 in 510 in the plain React run. The planning rules are covered by `RTS.Skirmish.AttackPlan.*` in Units. |
| Judgement | The React match with `-SkirmishReactJudgement -SkirmishForceRaids`; only the attack judgement is checked. Setup:<br>- At 60 game seconds a human Pz I harvester is placed 70 m from the AI start toward the human and 35 m off that line. It stays invulnerable until a raid goes at it: in the first run the AI's base defences killed it within 5 seconds, three times.<br>- Once the AI knows the harvester, five AI BA-14 armoured cars join the AI's pool. In the first run three BA-14s added at 60 s went straight into a search patrol.<br>- At 300 game seconds six invulnerable human Panzer IVs stand 25 m in front of the human HQ.<br>The AI must hold a wave for strength, later send a wave that had waited, call a beaten wave home, give at least one squad the real retreat command, and get at least one of those units back in its pool. It must also raid the harvester with light vehicles only, leaving its main wave at least its minimum group (`-SkirmishReactJudgement`; rendered, not part of `All`). The rules are covered by `RTS.Skirmish.Judgement.*` in Units. 2026-12-16: PASS on SK_Domruine in 456 test seconds: 11 holds, 11 held waves sent (3 after the longest hold), 5 retreats, 6 units back in the pool. One raid of 2 BA-14s left 12 free units (main minimum 2). Eleven earlier raid rolls were refused: 9 with `main_wave_short` (the wave against the guarded HQ needed nearly every free unit), the rest with `no_light_vehicles`.<br>After the raid changes, on the same day: PASS in 94 test seconds. The raid went at 282 game seconds, against about 1366 before; 4 rolls were refused, 3 with `no_light_vehicles`. Squads got the retreat command. The plain React run after these changes sent no raid in 510 game seconds: in all 5 refused rolls the AI had fewer than 2 free light vehicles. That depends on what the AI builds. |
| Hunt | The older lobby-path check on the same map (`-ReactMap`): the match controller must be its player's registered controller and stand at its start, and one of its units must reach the human start (`-SkirmishHunt`; rendered, not part of `All`). 2026-12-10: PASS on SK_Domruine. |
| Perception | A Balanced Soviet player, hostile to the human, with 500 extra building points. Baseline: for at least 60 game seconds, and until one of its own transports has flown over the base, it must perceive no air attack and build no anti-air position. The test then sends seven air strike abilities, 20 game seconds apart, through the human's ability manager at the barracks, plus one barrage, one recon flight and a simulated armour sighting. The anti-air need must reach two positions, a Bofors position must be started and stand, the barrage must count as artillery and neither it nor the recon flight as an air strike, and anti-tank training must be topped up. After the strikes stop the need must decay to zero; the test then destroys the positions and none may be rebuilt within 60 game seconds. Aircraft sightings must stay at zero: the sighting of hostile aircraft itself is not exercised by this test (`-SkirmishPerception`). The record's arithmetic is covered by `RTS.Skirmish.Perception.*` in Units. |
| Abilities | A Balanced Soviet player on Normal (`-SkirmishDifficulty=Normal -SkirmishAbilitySeed=7`), hostile to the human, with 500 extra building points, plays 17 game minutes. It must draw every Normal slot that has a template (2 of 3 today; a warning is logged), fly a recon flight, and see units or structures of the human through it. The map's human soldiers are dead by minute 10. So at minute 11 the test places 4 invulnerable human Panzer IVs in the field halfway between the bases, and a strike must be sent at them. At least one new aircraft must belong to player 3 (the summary also counts new aircraft of any other owner: 0 in every run so far). No ability may be sent before its slot unlocks, and no strike may hit a base (`-SkirmishAbilities`). The test also fails when an aircraft of any other owner appears, or a slot repeats sooner than its `MinSecondsBetweenUses`. Run of 2026-12-15: recon at 4.00, 7.20, 10.20, 13.20 and 16.20 min; Il-2 strike at 12.00 min on the field group, with 2 Sturmoviks owned by player 3; no aircraft of another owner. The rules of the draw and of the targets are covered by `RTS.Skirmish.Abilities.*` in Units. |
| AirDropField | A Balanced Soviet player with 500 extra building points builds its air drop field. The test shortens the drop interval to 30 game seconds and alternates the package kinds. The field must get at least two finished drops, one of paratroopers and one of a vehicle on chains, with exactly one aircraft over the pad per drop (aircraft already flying when the drop starts do not count: drop aircraft have no owner and other drops spawn on the same enemy edge). Squads and a vehicle must arrive within 45 m of the pad, and the pad must clear units off it (no idle unit stays on it longer than 14 s). After the test destroys the field, no air drop of the field may still run 75 game seconds later (`-SkirmishAirDropField`; not part of `All`, it needs the field's assets from `Source/Tools/AirDropField`). |
| FuelDepot | A Balanced Soviet player with 500 extra building points builds its fuel depot (`Rus_BXP_FuelDepot`) on RTS_ToCopySmall at 4x speed. While the depot is under construction it may have no crane. Exactly one depot may stand. Its first truck must start at least 60 m from the depot, carry `SkirmishSupplyTruck` (out of the AI pools), be unloaded for training points, and drive home and disappear. The test then destroys the depot, and its crane must go down with it. 2026-12-16: PASS. The first truck started 132 m out on the map edge behind the base, 3 points were granted, and the first delivery was done 45 real seconds after the scenario started. After the depot was destroyed, its crane went down 0.1 s later. The intro depot test (`run_fuel_depot_test.ps1`, normal and `-SpawnAtLoad`) passed after the change. That run also passed Units 36, React and Economy. AirDropField failed once (one unit idle on the pad for 14 s, cause not found) and passed on the rerun. BaseLayout failed once: a dome bunker at the far outpost was lost to the map's own player-2 SU-76. That is still open: there is no older BaseLayout log to compare, and the depot changed every build order. |
| Showcase | Pictures of the Soviet AI base as it grows on a real skirmish map (`-ShowcaseMap`, default SK_Domruine), at 5x time (`-ShowcaseSpeed`). At each checkpoint (`-ShowcaseTimes`, default 180, 360, 600, 900 and 1200 game seconds) time almost stops and the test takes 1920x1080 pictures of each AI base: straight down (north up), from four sides at 30 degrees, and low from the side that faces the human. When defenses lie far from the core it also takes a wide top view, and at the last checkpoint one of the whole map. Fog is lifted for the pictures, and the human HQ is invulnerable and deployed. A map with a lobby definition plays through the lobby setup (`-ShowcasePersonality`, default Balanced). A map without one (SK_Spreeinsel) plays with its placed AI controller. Each checkpoint writes a JSON file with every AI structure. Then run `python Source/Tools/SkirmishAI/Showcase/annotate_showcase.py <folder>`. It labels the top views, marks the wide and map views with numbers and a legend, and makes one sheet per checkpoint plus a timeline per AI. It fails when a listed picture is missing. Rendered, not part of `All`. 2026-12-12: PASS on SK_Domruine (lobby, 36 pictures, 40 AI structures at 1200 s) and SK_Spreeinsel (placed controller, 36 pictures, 41 structures), each twice. The two runs are not like-for-like: the lobby AI gets the Hard start force and attacks, the placed one does neither. |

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
