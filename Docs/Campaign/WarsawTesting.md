# Testing Ger_Warschau

How to look at one piece of the mission without playing up to it. Nothing here works in a shipping build.

## Three ways to start further on

| Way | How |
|---|---|
| In the editor | Drop a `WarsawStartAt` actor on the map, pick a checkpoint, press Play. Set it to None (or delete it) for a normal start. |
| Console | `Warsaw Go <checkpoint>` loads the map again and starts there. Forwards and backwards. |
| Command line | `-WarsawStart=<checkpoint>`; `-WarsawSeed=<number>` repeats the same convoy roads and raids. |

The first of these that is set wins: console, command line (first map load only), actor on the map.

Do not hold Ctrl when you press Play: the editor then starts you as a spectator with its plain player controller, and the mission does not run (no HUD, `Warsaw` commands change nothing); stop and press Play again.

## Console commands

Type `Warsaw` for this list, `Warsaw <command>` to run one.

| Command | What it does |
|---|---|
| `List` | shows the checkpoints |
| `Go <checkpoint>` | loads the map and starts there |
| `State` | prints the mission state |
| `Finish` | fulfils the running stage |
| `Speed <times>` | speeds up the mission clock (food, convoys, raids, fire); units stay normal; 1 = normal |
| `Skip <seconds>` | lets mission time pass at once |
| `Look <layout point>` or `Look truck` | moves the camera there, for example `Look pocket_brewery` |
| `Slomo <times>` | speeds up the whole game |
| `Truck` | puts a captured grain truck at the headquarters |
| `Send <Brewery, Power or OldTown>` | sends the newest captured truck to that pocket |
| `Map` | opens or closes the tactical map |
| `Plate` | reads the mission's plate in the tactical map, and names its widgets over the battlefield (must be none) |
| `Press <Brewery, Power or OldTown>` | presses that button of the newest truck in the tactical map |
| `Click <Brewery, Power or OldTown>` | the same with a real mouse click; the map must be open |
| `Convoy [South\|River\|Broken]` | sends a grain convoy now; `Broken` = the next one gets a road nobody can drive |
| `Raid <IslandNorth\|IslandSouth\|Power\|Brewery\|OldTown\|Praga>` | sends a raid now |
| `Clear <pocket>` | removes the raids at a pocket, so its truck road opens again |
| `Block <pocket>` | puts a raid on the truck road of a pocket at once |
| `Shell <WAR_Dump\|WAR_Junction>` | shoots a side target to pieces with nobody near |
| `Spill [metres]` | drops grain on the road ahead of a captured truck, so you can watch it wait for the Purple Death |
| `Feed <Brewery\|Power\|OldTown> [trucks]` | delivers grain |
| `Food <Brewery\|Power\|OldTown> <0-100>` | sets the food |
| `Kill <Brewery\|Power\|OldTown>` | lets a pocket fall |
| `Blow <WeighStation\|AmmoDump\|RailJunction\|PalmHouse\|Boats>` | does a side target |
| `Garrison <g_gate\|g_court\|...>` | removes a garrison |
| `SecondWay` | opens the way of the Old Town |
| `Assault` | removes the gate garrison and calls the late division |
| `Breach [Second]` | breaches the Citadel, by the gate or by the second way |
| `Vault <seconds>` | sets what is left of the fire |
| `Win` | reaches the vault |
| `March <layout point> [Guard] [Half]` | sends your whole army there, for example `slip_n`, `weigh`, `dz_breach`; `Guard` = units near the headquarters stay, `Half` = every second unit |
| `Units` | counts both armies |
| `Trucks` | shows where the captured trucks are and where they go |
| `Groups` | lists the enemy groups: their units, what each does, metres from its post |
| `Reinforce <checkpoint> <layout point> [number]` | gives you the units of that checkpoint once more (or only the first ones), for example `Reinforce GateFight slip_m` |
| `Poles [Wake]` | counts the defenders of each pocket. They rest, and nobody shoots at them, until your units come within 80 m or the pocket joins; `Wake` ends that |
| `Army` | lists your units and where they stand |
| `Reveal [Sight]` | both armies see each other; `Sight` = only as far as with the fog of war. For runs without a graphics card: there the fog of war does not start, and nobody shoots at what is not seen |
| `Spawn <layout point> <unit>[*number]...` | gives you these units |
| `Disband` | takes your army away; the Poles stay |
| `Bank [Empty]` | tells your radixite, metal and vehicle parts; `Empty` = takes them away |
| `Harvest [number on metal]` | sends all your harvesters to work; one to metal unless you say otherwise |
| `Roads` | names the legs of the convoy and raid roads that vehicles cannot drive on this map; run it after every change of the terrain |
| `Drive [class path]` | puts a unit at the headquarters; without a class all of them drive 200 m west; `?` shows their speed |
| `Check` | names the unit types of the mission that the unit spawner does not know |
| `Goals` | shows whether a truck reaches the yard of each pocket |
| `LeaveWalls <On\|Off>` | attack moves leave targets behind walls, or do not, until the map loads again. On in every map from the start |
| `Marks <Off\|On>` | standing vehicles mark the navigation or not, to measure what that costs |
| `Tremble <seconds>` | logs how every vehicle trembles on the spot |
| `Sight <seconds>` | logs who is seen, how late, and which guns aim at something behind a wall |
| `Raze` | shoots your drop-offs and all your units; the headquarters dies too |
| `Film <name>` | plays that film now, for example `Film Opening` |
| `Effects` | names every effect and area mark in the picture, for the log |
| `Cut` | ends the running film; the mission clock stands still while one plays |

A match waits for "Press To Start". Whoever starts at a checkpoint skips that.

## Checkpoints

<!-- begin checkpoints -->
| Checkpoint | Clock | State | What to look at |
|---|---|---|---|
| `Start` | 0:00 | brewery 75%; power station 75%; Old Town 75% | The opening film, the headquarters and the stranded truck. |
| `PragaDone` | 3:20 | brewery 75%; power station 75%; Old Town 75% | The crossing is open; the first truck waits for a landing. |
| `Crossing` | 8:00 | brewery 75%; power station 75%; Old Town 75% | Three crossings and the island post, minute 8. |
| `LandingHeld` | 9:05 | brewery 74%; power station 74%; Old Town 74% | The hunger starts, the tactical map shows the pockets, and the waiting truck drives over. |
| `FirstConvoy` | 9:50 | brewery 84%; power station 64%; Old Town 64% | The first convoy leaves in ten seconds (seed 1: south road, past this ambush). |
| `BreweryJoined` | 12:15 | brewery joined, 92%; power station 32%; Old Town 32% | The brewery yard is a friend: trucks are worth more now. |
| `PowerJoined` | 14:20 | brewery joined, 64%; power station joined, 79%; Old Town 29% | The guns on the power station cover the crossing. |
| `OldTownDigging` | 17:20 | brewery joined, 24%; power station joined, 39%; Old Town joined, 39% | The Old Town has joined and digs; its road is open. |
| `TwoRaids` | 20:40 | brewery joined, 29%, road blocked; power station joined, 44%; Old Town joined, 44% | Two raids leave in twenty seconds; the road to the brewery is blocked already. |
| `DumpBlown` | 22:20 | brewery joined, 57%; power station joined, 72%; Old Town fallen | The dump is gone and the battery is silent. |
| `SecondWay` | 25:00 | brewery joined, 22%; power station joined, 37%; Old Town joined, 37% | The dug way into the Citadel is open; go through. |
| `GateFight` | 25:40 | brewery joined, 38%; power station joined, 53%; Old Town fallen | The gate garrison, the gun behind the gate and the battery. |
| `LateDivision` | 26:20 | brewery joined, 54%; power station joined, 69%; Old Town fallen | A division is called now and enters Praga in a minute. |
| `GateBreach` | 26:42 | brewery joined, 49%; power station joined, 64%; Old Town fallen; vault 358 of 360 s | Just through the main gate; two friends give the vault 6 minutes. |
| `SecondWayBreach` | 27:10 | brewery joined, 24%; power station joined, 39%; Old Town joined, 39%; vault 450 of 480 s | In by the second way; the gate garrison comes back into the court in 15 seconds. |
| `VaultLastMinute` | 33:40 | brewery joined, 24%; power station joined, 39%; Old Town joined, 39%; vault 60 of 480 s | Three silos are lost, one minute is left. |
<!-- end checkpoints -->

## Runs without a person

`-WarsawScript="Wait 5;State;Feed Brewery 3;Wait 5;State;Quit"` plays a list of commands, also over several `Go`. Its lines in
the log start with `RTS_WARSAW`. Only in scripts: `Wait <seconds>`, `Record` (writes every unit you lose, where, and the nearest enemies), `Shot <name>`
(a picture with the HUD), `Exec <console command>`, `Nav` (what the navigation still has to build), `Quit`, and the test player:
`Fight <layout point>... [Groups=<n>]` attacks these points one after the other as an average player does (draws hurt vehicles back, waits for
new units when half the front is gone), `Join` sends new units after it. `Salvo` measures the first salvo of the battery. `VOICES=1 job.sh ...` runs the voice lines; without it a run has no sound and
reports lines as lost. Scripts: `Source/Tools/WarsawMap/mission/`.

| Test | Command |
|---|---|
| Rules (food, convoys, raids, vault, checkpoints) | `bash Source/Tools/WarsawMap/mission/tests.sh rules RTS.Warsaw` |
| Play a script headless | `bash Source/Tools/WarsawMap/mission/game.sh <tag> <map package> "Go Crossing;Wait 8;State;Quit"` |
| Several steps in one turn of the queue | `bash Source/Tools/WarsawMap/mission/job.sh nav "play:<tag>:<seconds>:<script>"`; `MAP=<package>` picks another map |
| The mission on the real ground, before the map agent has it on `Ger_Warschau` | `job.sh realcopy` makes the throwaway map `Ger_Warschau/Ger_Warschau_Mission`; then `MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/Ger_Warschau_Mission job.sh "play:..."` |
| Pictures of the HUD, films, signs and results (graphics card, one run) | `MAP=<package> bash Source/Tools/WarsawMap/mission/shots.sh <name>`; pictures in `Saved/Warsaw/mission/shots/` |
| Every checkpoint, compared with its table | script: `python Source/Tools/WarsawMap/mission/check_checkpoints.py script`; result: `... read Saved/Warsaw/mission/logs/game_<tag>.log` |
| Every mechanism (truck, convoy, raid, breach, silos, win ...) | the same two calls of `check_play.py`, with part names behind them for a few |
| Units that find no path, counted per checkpoint | `python Source/Tools/WarsawMap/mission/path_errors.py Saved/Warsaw/mission/logs/game_<tag>.log` |
| A whole battle with march orders only | part `battle` of `check_play.py`; about 15 minutes |
| Judged battles, one after the other | `bash Saved/Warsaw/mission/tools/battle.sh normal_a_6 normal_b_1 hold_1`: part name plus a new number each time. A battle ends 25 s after it was won or lost, at the latest after 26 minutes. Prints losses, killers and the build used. `battle_table.py <tag>...` gives one line per battle |
| How the enemy stands and fights at a post | parts `posts`, `posts_back`, `pits`, `trench`, `bait`, `senate`, `senate_men` |
| Attack moves at a closed wall | parts `wall`, `wall_on`, `wall_out`, `wall_out_on`, `wall_order`; read with `Saved/Warsaw/mission/tools/wall_moves.py` |
| Does the headquarters guard hold | parts `hold` and `hold_blown` (rail junction blown) |
| All films, shells and effects in pictures | `ONLY=lasta` and `ONLY=lastb` with `shots_last.sh <name>` |

## Start through the campaign

Ger_Warschau has no place on the world map yet, so this run borrows the Berlin mission's place, in memory only. It chooses a doctrine, a commander and a difficulty, opens the world map, launches the mission, wins it by script and presses Continue.

`-WarsawCampaign=Breakthrough` (or `Strike`) needs `-RTSWorldCampaignSaveSlot=WarsawTest`. Without an own save slot it refuses to start, because it would replace your real campaign.

```
CAMPAIGN=Breakthrough bash Source/Tools/WarsawMap/mission/job.sh "play:campaign:1200:Cut;Wait 20;Units;State;Win;Wait 40"
```

## What keeps the runs honest

- Every run writes the build it used to `Saved/Warsaw/mission/logs/run_builds.txt` (time of the game DLL). Compare battles of one build only.
- A game opens only on a build that passed the short crash run; the first job on a new build does that by itself.
- At most one job has the big map open. These files in `Saved/Warsaw/mission/logs/` stop what has not started yet: `hold_map` (while somebody
  saves the map), `hold_battles`, `no_battles`, `no_salvo`. Delete the file to go on.
- `unit_names.py` checks the units in every script against the game's own names. A script with a wrong name does not start, and a game that
  still answers "No such unit" is ended at once.
- `switch_walls.py` turns the attack-move setting of the mission on (`WALLS=off`: off). It saves only while nobody is in the editor.
