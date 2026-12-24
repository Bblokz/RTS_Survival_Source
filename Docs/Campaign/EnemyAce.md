# Enemy ace: the Widow (design draft)

Status: started 2026-12-23. The owner picked the idea, the tank (**KV-5**) and the six main decisions under
[Picks](#picks). A [test version of meeting 1](#test-version-of-meeting-1) is built; everything else is a proposal.
Items marked **(open)** are undecided.

Related: [WorldMapCampaignDesign.md](WorldMapCampaignDesign.md), [TramCityMission.md](TramCityMission.md),
[DivisionEntry.md](../Missions/DivisionEntry.md), `Source/DesignTexts/Lore.txt`.

## Pitch

One enemy tank commander fights you through the whole campaign. She breaks off when she is badly hurt, comes back
repaired and changed, and remembers what you did to her. Killing her for good gives you something nobody else has.

Identity: **a fight you did not finish comes back.**

## Who she is (proposal)

- **Major Vera Morozova**, commander of a one-off KV-5. German crews call her *die Witwe*, the Widow.
- She was a young tank officer when Operation Svarog burned the glass line across her country. Her husband was on the
  wrong side of it.
- The player hears an enemy with a grudge. The truth comes out in Act 2: she knows the firebreak was meant to stop
  the Purple Death. She holds the line because her husband died for it. This gives the Act 2 reveal in the lore a face.
- In Act 3 the lore reveals that Radixite is alive. By then it is growing out of her tank.
- **She is not Starik.** The Old Man of Oder-Warthe is only ever heard. She is seen. They can mention each other.
- **She is not the enemy personality.** That is one unnamed commander per campaign, who bends the enemy turn. She is a
  unit in the field and works with every personality.

## The three meetings

| | Tank | What is new to the player | How it ends |
|---|---|---|---|
| 1. The introduction | Standard KV-5, own paint and number | A tank that shrugs off normal shots | She breaks off and leaves |
| 2. The grudge | Forge "Kontur": charged copper plates that are shot off one by one | New kill rings, and extra armour where you hurt her | She breaks off, or you trap her |
| 3. The last stand | Harvest "Quarryman": bucket wheels and growing crystals | She no longer retreats | One of you dies |

**Kill rings are true.** Each ring on her barrel is a tank of yours that she destroyed.

## Fair play rules (proposal)

1. **She can always be killed.** No invulnerability and no hidden health floor. A player who traps her in meeting 1
   wins, gets the trophy early, and later meetings go ahead without her.
2. **The player sees the escape coming.** Radio line, minimap marker on her and on her exit.
3. **Losing sight of her never fails a mission.** Killing her is a bonus objective (green plate).
4. **Only one Widow.** She has her own paint, name plate and boss icon. Missions she appears in use no other KV-5.

**How long an escape takes.** The KV-5 drives 12 km/h forward and 8 km/h in reverse (`CPPGameState.cpp`), at full
speed and without turning or pathing:

| Distance to the exit | Forward | Reverse |
|---|---|---|
| 100 m | 30 s | 45 s |
| 150 m | 45 s | 68 s |
| 250 m | 75 s | 113 s |

So the distance from the fight to her exit is the main difficulty knob. Proposal: 100 to 150 m in meeting 1, and
200 m or more in meeting 2.

## What exists today (read from code and assets on 2026-12-23, nothing was run)

| Need | State |
|---|---|
| KV-5 for meeting 1 | **Exists**: `Rus_Vehicle_KV-5`, turret, wrecks. Super heavy health and armour. ZiS-6 107 mm gun: 302 / 280 penetration, 9 s reload. |
| Forge KV-5 for meeting 2 | Being set up by the Soviet variants session: `Rus_Vehicle_KV-5_Forge` exists. Not checked here. |
| Harvest KV-5 for meeting 3 | Same session: `Rus_Vehicle_KV-5_Harvest` exists. Not checked here. |
| Charged plates and bucket wheels in C++ | Drafted, not in the live source. **Owned by the Soviet variants session** (`Saved/Concepts/SovietDirectorVariants/PHASE2_QUEUE.md`). Do not build them twice. |
| Plates shot off one by one | **Exists**: `UAddOnArmorPanelsComponent`, with debris and sound. |
| Enters a mission from the world map | **Exists**: `EnteringDivisions` brings a division in by name, with a timer and a minimap ping. The roster is a list of tank types, so one KV-5 plus escort fits. |
| World map remembers whether she survived | **Exists for divisions**: destroyed, survived, or never entered, plus the units lost. It does not store damage. |
| Retreats when hurt | **Partly**: vehicles under direct enemy control reverse to a base inside the map at 20% health and wait for repair. Nothing drives off the map. |
| Fleeing group with minimap marker | **Exists in the Berlin mission** (the runners). A model to copy from. |
| Boss icon on the minimap | **Exists**: `EnemyBoss`. |
| Smoke screen | **Effects only** (`NS_SmokeScreen_APC`, `NS_SmokeScreen_APC_INF`). No smoke ability was found in the C++ headers. |
| Rewards after a win | Campaign resources and commander XP (`FPrimaryReward`). No unique units or trophies. |

## What has to be built

1. **Ace record in the campaign save**: alive or dead, meetings so far, kills, health side that was hurt most, trophy.
   The same record travels in the mission context and comes back in the mission result.
2. **Ace flag on the spawned tank.** The division roster only holds a type, so a plain roster would spawn a plain
   KV-5. Prefer `M_TankSubtypeVersion` or an own Blueprint over a new tank type, which would also touch co-op prices.
3. **Break-off behaviour**: health trigger, order to the exit, leaves the map there, reported as survived. It must keep
   the normal 20% base retreat away from her.
4. **Kill tracking** per ace, and rings on the barrel.
5. **Name plate and health bar** for one unit.
6. **Portrait and voice**: Russian with subtitles, like the other Soviet speakers. `SovietInterceptStarik` shows that a
   radio card without a face works, and that is enough for a first version.
7. **Keep plain KV-5s out of her missions**: `SelectSuperHeavyOnDifficulty` can pick one on the hardest difficulty,
   and the enemy AI can train one at the Experimental tech level (`EnemyAITechLevel.cpp`). Survival and co-op can keep
   theirs.
8. **Trophy** (see decision 6).

**First playable version:** only meeting 1, on a test map, with the standard KV-5: break-off, exit, kill rings, name
plate and radio lines. It needs none of the unfinished variants and answers the main question: is chasing her fun?

## Test version of meeting 1

**Try it:** open `Maps/UnitTests/RTS_ToCopySmall`, press Play, start the game, open the console and type
`RTS.EnemyAce.StartTest`. It places three Panther G and a Tiger H1 at the camera, the Widow with two T-34/85 about 80 m
ahead, and her exit 120 m behind her. `RTS.EnemyAce.StartTest 200` sets the exit at 200 m. Typing the command again
clears the last try and starts a new one. It works on any map with an enemy controller and open ground, not in
Shipping. Not `UT_EnemyAI`: the German army on that map kills her within seconds.

What happens: she and her escort start hidden in the fog, and the name plate opens when the player first sees her. At 35% health she drives for the exit, the escort
attack-moves into a line between her and the closest player tank, and her exit is marked on the minimap. She leaves
the map within 8 m of the exit, or dies on the way. There is no invulnerability.

| Part | Where |
|---|---|
| Encounter actor to place in a map (ace, escort posts, exit, texts) | `Enemy/Ace/EnemyAceEncounter` |
| Break-off, drive to the exit, kill count, rings | `Enemy/Ace/EnemyAceComponent`, added to the spawned tank at runtime |
| Name plate, health bar, radio text | `Enemy/Ace/W_EnemyAcePlate` |
| Console command and tank placement | `Enemy/Ace/Tests/EnemyAceTestSetupSubsystem` |
| Automatic test (`-EnemyAceValidate`) | `Enemy/Ace/Tests/EnemyAceTestSubsystem`, runner `Tools/EnemyAce/run_enemy_ace_test.ps1` |

For a mission: place `AEnemyAceEncounter`, turn off `bStartOnBeginPlay`, call `StartEncounter` and bind `OnAceEscaped`
and `OnAceKilled`. Exactly one of the two is called.

Limits:

- Radio lines are placeholder text without a voice or portrait. The radio portrait needs a recorded line.
- A kill ring needs a tank of a human player that was her current target when it died. A tank she hits by accident
  does not count.
- The rings are plain engine cylinders. Their size and place on the barrel are settings of the encounter, now measured
  for the KV-5. At most 14 are drawn; the count goes on.
- She holds her post until the player comes. She does not hunt yet.
- The automatic test needs a graphics card: without one the fog never shows her, and Soviet guns never see a target.
- Nothing is saved between missions, and co-op guests do not see the name plate or rings.

## Decisions

The options as they were offered. The owner picked A in all six, see [Picks](#picks).

### D1. How does she live in the campaign?

- **A. Scripted first, then a hunter.** Meeting 1 is fixed in a story mission. After that she is a named piece on the
  world map that moves toward where you strike and joins battles near her. The last stand is fixed again.
- B. Three fixed story missions. Easiest to stage, the same every campaign.
- C. A map piece from the start. Freest, but the player may meet her late or never.
- D. Random ambush: a chance per mission, rising each time she stays away.
- E. She guards one region, the Svarog Line. All meetings happen there.
- F. You call her out: spend a turn to lure her into a duel on a map you choose.

### D2. Where do you first meet her?

- **A. Frankfurt (Oder), on the bridge.** The mission already has a Shield force crossing the bridge from the east.
  She leads it, and the bridge is her way out.
- B. Berlin, on the boulevard, late in the mission.
- C. Oder-Warthe: Starik sends her when you find his command post.
- D. Ore Mountains: far too early to beat her, so you hide from her.
- E. Pripyat: she leads one of the columns, and the ME410 drives her off.
- F. The Svarog Line at the start of Act 2. Everything happens in the second half.

### D3. How does she get away?

- **A. A real run with a rearguard.** At about 35% health she turns for the exit while her escort turns to block you.
  Killable all the way.
- B. Smoke and run. As A with a smoke burst. Needs a new smoke mechanic.
- C. Ammunition blast: she blows a bridge or a ruin behind her. Strong moment, only works where it is built.
- D. Air cover: Soviet aircraft strike your chasers.
- E. The crew escapes: you destroy the tank, she climbs out and returns in a new one. Breaks "same tank, more scars".
- F. Time limit: she leaves after a set number of minutes, whatever her health.

### D4. Why does her tank change?

- **A. The Directors pass her on.** Shield disgraces her for losing to you, Forge rebuilds her tank as a trial, and
  Harvest takes what is left. Each meeting shows another part of the Troika.
- B. She steals the parts. She has deserted, and hunts you on her own.
- C. She earns them. Each escape makes her more famous, and the Directors compete for her.
- D. She scavenges your wrecks. Her armour is made of your tanks. Needs new models.
- E. Radixite is taking over the tank. She changes nothing, it grows. Skips the Forge version.
- F. No explanation. Players see it and fill it in.

### D5. What does she remember?

- **A. The side you hurt, and the tanks she killed.** Extra armour on the side that took the most damage, plus true
  kill rings and one matching radio line.
- B. The weapon that hurt her most. She resists that damage type next time.
- C. The tank that beat her. She hunts that type first.
- D. Her wounds. A gun or track you destroyed is still weaker next time, which rewards hurting her.
- E. Words only. Lines and rings, no change in the fight.
- F. All of A, C and D.

### D6. What do you get for killing her for good?

- **A. The Widow's gun on one fixed hull.** One unique tank with her 107 mm gun and her rings, one per mission. One
  turret to build.
- B. The Widow's gun on a hull you choose from three. Closest to the first idea, three turrets to build.
- C. Her KV-5 itself, captured and repainted. Cheapest, because the tank exists. The kill must then leave it whole.
- D. Her gun as a fixed gun platform for your base.
- E. Her code book: enemy divisions near you are always visible on the world map.
- F. Her gunner joins you: one tank per mission starts as a veteran.

## Picks

Owner, 2026-12-23:

| Decision | Pick |
|---|---|
| Tank | **KV-5** |
| D1 Campaign life | **Scripted first, then a hunter.** Fixed first meeting, then a named world map piece, then a fixed last stand. |
| D2 First meeting | **Frankfurt (Oder), on the bridge.** She leads the Shield force from the east; the bridge is her way out. |
| D3 Escape | **A real run with a rearguard**, at about 35% health. Killable all the way. |
| D4 Why the tank changes | **The Directors pass her on:** Shield, then Forge, then Harvest. |
| D5 Memory | **The side you hurt, and the tanks she killed:** extra armour there, true kill rings, a matching radio line. |
| D6 Trophy | **Her 107 mm gun on one fixed hull**, one per mission. |

What follows from the picks:

- **Her exit in meeting 1 is the bridge**, which is also where the player's infantry cut the demolition wires. Chasing
  her and saving the bridge compete for the same units. That is the tension of the scene.
- Meeting 1 depends on the tram mission, which has no scripting yet, so the break-off is built and tried on a test map
  first.
- The hunter phase needs the ace record in the campaign save. Meeting 1 on its own does not.

## Open

- All numbers (35% break-off, exit distances) are first guesses and were not played.
- Where the last stand is: Moscow or the Ural Shield.
- Which tank carries her gun.
- What happens if the player never meets her during the hunter phase. Proposal: she then appears at the Svarog Line.
- Her commander name and nickname.
- Co-op: whether she appears there at all. Proposal: not in the first version.
