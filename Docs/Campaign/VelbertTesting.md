# Testing Ger_Velbert

How to look at one piece of the mission without playing up to it. Nothing here works in a shipping build.

## Three ways to start further on

| Way | How |
|---|---|
| In the editor | Drop a `VelbertStartAt` actor on the map, pick a checkpoint, press Play. Set it to None (or delete it) for a normal start. |
| Console | `Velbert Go <checkpoint>` loads the map again and starts there. Forwards and backwards. |
| Command line | `-VelbertStart=<checkpoint>` |

The first of these that is set wins: console, command line (first map load only), actor on the map.

Do not hold Ctrl when you press Play: the editor then starts you as a spectator, and the mission does not run.

## Console commands

Type `Velbert` for this list, `Velbert <command>` to run one.

| Command | What it does |
|---|---|
| `List` | shows the checkpoints |
| `Go <checkpoint>` | loads the map and starts there |
| `State` | prints the mission state |
| `Finish` | fulfils the running stage |
| `Speed <times>` | speeds up the mission clock, units stay normal; 1 = normal |
| `Skip <seconds>` | lets mission time pass at once |
| `Fly [line 1-5]` | the spotter plane comes now |
| `Aim <Workshop\|Lie1\|Lie2\|Lie3\|Basket1 ...>` | the howitzers aim there now |
| `Blackout [Off]` | the switch of the valley |
| `Lie [1-3] [Off]` | the switch of a lie |
| `Dummy <lie> <1-4> [Burn]` | raises a dummy for its price, or burns it |
| `Basket [Off]` | the fire basket of this stage |
| `Bridge [Pay]` | mends the broken bridge; Pay = as the button does it |
| `Site <ControlBunker\|ObservationPost\|BombGraveyard>` | does it |
| `Conviction <0-100>` | sets how far Shield believes the lie of this stage |
| `Attack [Clear]` | sends the next attack, or removes all attackers |
| `Truck [Kill]` | sends an ammunition truck, or destroys the one on the road |
| `Guns [Kill]` | tells where the howitzers are, or destroys them: the lie breaks |
| `Nets` | shoots at the howitzers from eight sides and names what stops the shots |
| `Plane` | tells where the spotter plane is |
| `Strike <layout point\|column> <ability>` | what the player's click with a commander's ability does (paid, announced, carried out), for example `Strike column GA_Barrage`; without an ability: lists the loaded ones |
| `Column [Order\|Ground\|Attack\|Clue\|Exit]` | tells where the inspection column is; Order = your army gets the same attack order as by a right click, Ground = it fires at the ground under the last vehicle, Attack = only hurts it, Clue = adds a clue, Exit = puts it before its exit |
| `Repair [points]` | how far the workshop is with the next tank, how many are done; adds repair points (900 = one tank) |
| `Hold <seconds>` | sets how long the workshop must still be held |
| `Production` | counts the queues that stand still in the dark |
| `Shell <VEL_Mill_1 ...>` | destroys a thing of the mission with nobody near |
| `Garrison <g_control\|g_guns\|g_south\|g_north\|g_post>` | removes a garrison |
| `Groups` | lists the enemy groups: units, what they do, metres from their post |
| `Map` | opens or closes the tactical map |
| `Plate` | reads the control panel, and names mission widgets over the battlefield |
| `Press <blackout\|lie\|dummy\|basket\|bridge>` | presses that button |
| `Click <blackout\|lie\|dummy\|basket\|bridge>` | the same with the mouse, the map must be open |
| `March <layout point> [Guard] [Half] [Plan]` | sends your army there; Guard = units nearer to the headquarters than to that point stay (headquarters, workshop yard, barracks, a new tank on its way); Plan = squads only, as a click with one squad selected: every soldier searches his own path |
| `Deploy` | orders the headquarters truck to become a building at the headquarters point |
| `Trainers [Menu]` | lists your buildings that train, their queues and their menus |
| `Train <unit> [most in the queue]` | one click in a training menu, at the building with the shortest queue; paid as usual |
| `Unfold <truck> <place>` | a trained truck becomes a building there |
| `Harvest <Radixite\|Metal> [number]` | sends idle harvesters to the nearest field |
| `Capture <control\|post>` | sends your squads in to take the bunker or the observation post |
| `Camera` | where the camera is, where it looks, and whether the box of the play area holds it |
| `Scroll <north\|south>` | scrolls until the camera stops |
| `HoldSpace` | skips the running film the way the player does |
| `Look <layout point\|north,east>` | moves the camera there (metres) |
| `Reinforce <checkpoint> <layout point> [number]` | gives you the units of that checkpoint once more |
| `Spawn <layout point> <unit>[*number]...` | gives you these units |
| `Disband` | takes your army away |
| `Raze` | shoots your drop-offs and all your units; the headquarters dies too |
| `Bank [Empty\|Fill]` | tells your radixite, metal and vehicle parts; Empty = takes them away, Fill = fills your stores (tests of the training only) |
| `Army` | lists your units: where they stand, men left, health |
| `Units` | counts the armies |
| `Film <name>` | plays that film now |
| `Cut` | ends the running film |
| `Slomo <times>` | speeds up the whole game |
| `Reveal` | both armies see each other; for runs without a graphics card, where the fog does not start |
| `Way <from> <to> [beside]` | measures the way for light, medium and heavy tanks; -1 = none; `nearest` = metres to the third point. For the broken bridge: `Way bridge_side_a bridge_side_b` |
| `Roads` | names the legs of the roads that vehicles cannot drive |
| `Tight` | names the points of the roads with less than 4 m of room for a heavy tank; -1 = it cannot stand there |
| `Check` | names the unit types of the mission that the unit spawner does not know |

A match waits for "Press To Start". Whoever starts at a checkpoint skips that.

## Checkpoints

<!-- begin checkpoints -->
| Checkpoint | Clock | State | What to look at |
|---|---|---|---|
| `Start` | 0:00 | DarkStart | The opening film, the headquarters and the workshop. |
| `FirstPlane` | 2:30 | DarkStart | The first plane is announced in five seconds. Throw the blackout switch in the tactical map. |
| `BunkerFight` | 4:20 | DarkStart | Take the control bunker: a light garrison, right-click with infantry. |
| `Lie1` | 5:30 | Lie1 | The panel wakes up: raise halls and switch the first lie on. |
| `Lie1Salvo` | 6:40 | Lie1; lie lit, 3 of 4 halls stand, conviction 0% | The lie is lit, the plane comes in fifteen seconds and the salvo after it. |
| `Lie1Attack` | 7:20 | Lie1; lie lit, 4 of 4 halls stand, conviction 0% | The first attack leaves in ten seconds. |
| `Lie1Basket` | 7:20 | Lie1; lie lit, 3 of 4 halls stand, conviction 0% | The first fire basket: light it, the plane comes in half a minute. |
| `Lie1Falls` | 9:20 | Lie1; lie lit, 2 of 4 halls stand, conviction 92% | The lie falls after one more hall or wreck. |
| `AmmoRoad` | 7:00 | Lie1 | The next ammunition truck passes this ambush in about a minute. |
| `PostFight` | 8:20 | Lie1 | The garrison of the observation post. |
| `GunsMove` | 12:00 | Lie2 | The howitzers drive to their second place. |
| `Bridge` | 12:40 | Lie2 | Mend the broken bridge from the tactical map. |
| `Lie2Attack` | 14:20 | Lie2; lie lit, 4 of 4 halls stand, conviction 0% | The second attack leaves in ten seconds. |
| `Lie2Falls` | 17:20 | Lie2; lie lit, 2 of 4 halls stand, conviction 92% | The second lie falls after one more hall or wreck. |
| `Lie3Attack` | 20:40 | Lie3; lie lit, 4 of 4 halls stand, conviction 0% | The heaviest attack leaves in ten seconds. |
| `Lie3Falls` | 24:00 | Lie3; lie lit, 2 of 4 halls stand, conviction 92% | The last lie falls after one more hall or wreck. |
| `ColumnSoon` | 25:00 | GoHome | The column comes in twenty seconds. Your units stand on its road: take them away. |
| `Column` | 25:20 | GoHome | The column drives onto the map now; nobody is near its road. |
| `LastClue` | 26:00 | GoHome; 2 clues | Two clues are found. One more, and the lie breaks. |
| `Hold` | 26:40 | HoldWorkshop; 360 s to hold, 3 mills left | The lie is broken. Six minutes against a division. |
| `HoldGuns` | 16:40 | HoldWorkshop; lie lit, 3 of 4 halls stand, conviction 40%; 320 s to hold, 2 mills left; fallen lies: 1; howitzers dead | The howitzers were destroyed during the second lie: one lie has fallen, two mills stand, no shells come. |
| `HoldLastMinute` | 31:40 | HoldWorkshop; 60 s to hold, 1 mills left | One mill is left, and one minute. |
<!-- end checkpoints -->

The table comes from `Source/Tools/VelbertMap/mission/content/checkpoints.json`; run `mission/write_doc.py` after a change there.

## Runs without a person

All scripts lie in `Source/Tools/VelbertMap/mission/`; everything runs headless and through the queue. Logs: `V:/RR_Velbert/mission/logs/`.

| Command | What it does |
|---|---|
| `python content/check_content.py` | tests the JSON files against layout, code and texts; needs no Unreal |
| `bash job.sh assets nav` | makes all data assets, the stage Blueprints and the flat test map `Ger_Velbert_Test/Ger_Velbert_Flat` (outside `Ger_Velbert/`, which is always packaged) with its navigation |
| `bash job.sh realcopy` | makes `Ger_Velbert_Mission`, our own copy of the real map with the mission in it |
| `bash job.sh tests:RTS.Velbert` | unit tests |
| `bash job.sh "play:cp:900:$(python check_checkpoints.py script)"`, then `python check_checkpoints.py read <log>` | jumps to every checkpoint and compares what stands there |
| `bash job.sh "play:parts:1500:$(python check_play.py script <part>...)"`, then `python check_play.py read <log> <part>...` | plays single mechanisms, or whole playthroughs (`held`, `broken`, `defeat`) |
| `python from_state.py <log of an earned run> <held\|broken>` | writes a script that begins at lie 3 with what that run had there: the recorded army is placed, the barracks is paid, harvesters bring the stock |
| `python path_errors.py <log>` | counts path errors per checkpoint |
| `python ledger.py <log>` | per attack: units gained and lost, how many fell right after a salvo, the nearest enemy, the army left |
| `bash ring_pictures.sh <folder>`, `bash infantry_ring/infantry_ring_pictures.sh <folder>` | pictures of the howitzers' target ring and of the quiet ring under own infantry; needs the graphics card. `bash strip_pictures.sh <folder>`: the marked road and the mark "Seen by the column" |

A script is a list of console commands with `;` between them. A place can also be written as `north,east` in metres. These words exist only there:
`Wait <s>`, `Force <s>` (waits until your units and the howitzers are loaded), `Ground <s>` (until the navigation is ready), `Until <text> <s>` (until the
state line holds this text; cuts films), `Lamp <s>` (blackout that many seconds before every plane, light after it; dark all the time from the announcement of the column until it has left), `Past <text> <count>` (leaves out the next commands when the state line holds this text), `Save <radixite> <s>` (waits until you
have that much), `Turns` (who turned on the spot since the last time), `Quit`.

A long script goes through a file: write it to `V:/...txt` and call `play:<tag>:<seconds>:@V:/...txt`. A command line cuts a script near 8190 characters, so
`limit.py` refuses more than 7000 characters given directly. Every game log ends with `orders sent=N received=N whole=1 finished=1`. A run
without `whole=1 finished=1` proves nothing: the script was cut, or the game stopped before its end.

Nothing hurts the column unless the player means it: an attack order on one of its vehicles, an order at a place he chooses (fire at the ground, grenade, rockets,
aimed ability), a commander's strike within 25 m of its road for the next 60 s, or his mine within 12 m of a vehicle. The log tells when that changes
(`column_harmless=0` or `1`). Parts: `column_duel` (a fight with the howitzers of place 3 across the road and a stray hit of 5000 on each vehicle: the lie holds, the column
is whole), `column_order`, `column_ground` and `column_strike` (each breaks the lie).

Three more parts test what the column sees: `never_moved` (a squad stays for good: clues after 10, 35 and 60 s in sight, the third breaks the lie), `step_aside` (the army stands on the third hill at the announcement, leaves when the strip is on the ground, and no
clue is found) and `forgotten_squad` (one squad stays on the road: exactly one clue, then it leaves and the lie still holds). The log names the unit:
`column_sees unit=... at=... seconds=...`.

The two runs that count for the whole mission are `earned` and `earned_broken`: from the true start, on the real map, without a gift. Harvesters, a barracks
outside the dark zone, squads from its queue and the tanks of the workshop do it; of the console words only `Reveal` helps. `held` and `broken` get units by
`Reinforce` and prove only that the stages follow each other.
In the state line `guns=2/1` means second place, on the move; `howitzers=3` is how many there are.

`MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert` in front plays the real map instead of the flat one.

### Units that stop on their way

`short_of_goal.py <log> ...` lists every enemy unit that came no nearer to its goal for more than 60 s. "STANDS" = more than once, removed, or lifted by the column's help. Every complete run ends with it.

A squad may look stuck because of one soldier: its place used to be the average of all of them. On the march the mission now takes the soldier in the middle of the others (`VelbertUnits::GetMarchPlace`), and a soldier more than `StragglerCm` (30 m) away gets his own path (log line `RTS_VELBERT straggler`). The reason: a squad copies its leader's path sideways, and beside a ramp the copy stays on the ground below.

`check_dll.py [dbg]` runs in the slot before every game: it stops a game whose editor library does not hold the code of this mission.

## Where the numbers are

Every number is in `DA_Velbert_Tuning` (folder `Maps/GerMissions/Ger_Velbert`), units in `DA_Velbert_Forces`. `build.sh` writes both again from
`content/tuning.json`, `forces.json`, `posts.json` and `plan.py`: a change in the editor is lost there unless the JSON gets it too. Clock numbers that
stand in no JSON (glow, flight times, conviction) keep what the editor saved.
