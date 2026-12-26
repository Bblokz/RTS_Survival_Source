# Warsaw: voice lines

Written 2026-12-25 for `Ger_Warschau`. Nothing is recorded, and the owner has not approved any line yet. Films:
[WarsawCinematics.md](WarsawCinematics.md). Mission: [WarsawMission.md](WarsawMission.md).

- Data: `Source/Tools/WarsawMap/cinema/lines.json`. Edit the text there, then run `build_cinema.py`: it rewrites the tables here.
- Stage titles, descriptions and live texts: `stages.json` in the same folder.
- Until a line is recorded, a silent sound of the right length stands in for it, so the subtitles can be tested.

- Subtitles come from `CDT_WarsawTranscripts` in the map's folder (the game's own transcript table plus the Warsaw rows). The portrait
  widget `UW_Portrait` still reads the game's table only, so the mission has to point its `TranscriptTable` at this one.

## For the owner to decide

- The names, ages and histories below, and the three sentences about 1944 ("more than a hundred and fifty thousand").
- "For twenty years I have kept this city alive": the Director has run Warsaw since about 1956.
- The palm house: the advisor learns that the Purple Death took the wheat first, in 1945.
- Portraits: the Poles and the Director now use the faceless radio card `SovietInterceptStarik`. Wanted: `PolishLeader`,
  `PolishFighter`, `DirectorOfHarvest`.
- The Polish words and the Director's Russian need a native speaker before recording.

## Speakers

| Speaker | Who | Voice |
|---|---|---|
| Advisor | The player's advisor, as in the other missions | Portrait `GermanAnnouncer`. "ze/zis/zat" on about one in four th-words, never two in a row, never as the first word. |
| Zawada | Hanna Zawada, 48, speaks for the Poles in the city | Low, dry, tired. Good English with a Polish accent. |
| Bednarz | Leon Bednarz, 61, runs the brewery | Old, slow, friendly before the others are. |
| Iskra | Irena Maj, 26, called Iskra ("spark"), commands the guns at the power station | Fast, proud, impatient. |
| Kret | Staszek Lis, 38, called Kret ("mole"), digs for the Old Town | Quiet, jokes with a straight face. |
| Director of Harvest | The Director in person, over the city's loudspeakers | Russian, English subtitle. About 60, an agronomist by training. Calm, reads people as numbers. Never shouts. |

**Hanna Zawada.** In 1944 she was sixteen and carried barley from the Haberbusch brewery through the city at night. She was in
Warsaw when it was destroyed, came back with the first people who did, and never left again. In 1976 no pocket belongs to her: she goes
between them, so her voice stays when a pocket falls. She holds nothing back and complains about nothing. She does not say
"Kommandant" to the player. She says "German" in her head and nothing aloud, until the grain comes; at the end she says "neighbour".

**How she changes:** distrust (`Contact`), a first dry concession (`Trust_1`), respect (`Trust_2`), something personal (`Trust_3`), an
invitation to eat (victory). The advisor says "Warschau" once, and she corrects him. The victory film is captioned "Warszawa".

**Accents:** the Poles' accent is in the voice, never in the spelling. Polish words in the whole script: Warszawa, Dobrze, Dziękuję,
and the names.

**What nobody says:** where the Purple Death came from, or anything about the firebreaks. The advisor learns only that it took wheat
first.

## Play rules

- **Priority:** 1 stops the line that is playing, 2 goes to the front of the queue, 3 to the back, 4 is dropped when anything is
  playing or queued. The game's portrait queue is first in, first out, so the mission has to add this.
- **Repeats:** "once" = once per mission. A time = the shortest pause before the same group plays again.
- **Variants** (`_A`, `_B`, `_C`) play in turn, with three exceptions: `Delivered_*` goes by the number of trucks (A first, B second, C from
  the third on), so the voices get warmer as the food arrives; `Silo_*` and `Division_*` pick one at random.
- No line starts during a film. Drop a line that is more than 10 s late, except priority 1.
- A pocket that has fallen says nothing any more. Drop its queued lines.
- The first pocket that joins or falls gets a film. Later ones play the same line (`Joined_*`, `Fallen_*`) by radio, without a film.
- With the weigh station captured, `Weigh_Next*` plays 60 s ahead and replaces `Convoy_*` for that convoy.
- When two pockets are hungry at once, only the emptier one speaks.

## Film lines

<!-- begin films -->
| Id | Line | Speaker | Film | Exact text to record | On screen | s |
|---|---|---|---|---|---|---|
| 107 | `Warsaw_Open_River` | Advisor | Opening, shot 1 | The Vistula, Kommandant. In 1944 the Red Army stopped on zis bank. We start on it. | The Vistula, Kommandant. In 1944 the Red Army stopped on this bank. We start on it. | 6.9 |
| 108 | `Warsaw_Open_1944` | Advisor | Opening, shot 2 | That summer the city rose against us. German troops killed more than a hundred and fifty thousand of its people, and then burned the city down, house by house. The Poles over there are their children. They owe us nothing. | same | 14.8 |
| 109 | `Warsaw_Open_Pockets` | Advisor | Opening, shot 3 | They still hold three places in ze ruins. Harvest starves them, und drives every grain truck past them to the Citadel. | They still hold three places in the ruins. Harvest starves them, and drives every grain truck past them to the Citadel. | 8.5 |
| 110 | `Warsaw_Open_Vault` | Advisor | Opening, shot 6 | Und that is where it goes, ze seed vault. Clean grain und clean seed. We need it, and so do they. | And that is where it goes, the seed vault. Clean grain and clean seed. We need it, and so do they. | 8.5 |
| 111 | `Warsaw_Land_Crossed` | Zawada | LandingNorth / LandingMiddle / LandingSouth, shot 1 | In 1944 I waited weeks for somebody to cross that river. I did not expect you. | same | 7.4 |
| 112 | `Warsaw_Joined_Brewery` | Bednarz | JoinedBrewery, shot 1 | The kettles are hot again. Now we bake properly, and every sack goes further. | same | 6.9 |
| 113 | `Warsaw_Joined_Power` | Iskra | JoinedPower, shot 1 | Everybody here has eaten. The guns on the roof are manned. We watch the river for you. | same | 7.2 |
| 114 | `Warsaw_Joined_OldTown` | Kret | JoinedOldTown, shot 1 | We have eaten, so now we dig. There is a bricked-up door under the Citadel wall. Give us some time. | same | 8.8 |
| 115 | `Warsaw_Fallen_Brewery` | Zawada | FallenBrewery, shot 1 | The brewery has fallen. Bednarz got some of them out. Not all. | same | 5.9 |
| 116 | `Warsaw_Fallen_Power` | Zawada | FallenPower, shot 1 | The power station is lost. Iskra kept firing until the food was gone. | same | 6.3 |
| 117 | `Warsaw_Fallen_OldTown` | Zawada | FallenOldTown, shot 1 | The Old Town has fallen. Some of them got out through the cellars. | same | 6.3 |
| 118 | `Warsaw_SecondWay_Open` | Kret | SecondWay, shot 1 | Kret here. The way is open, wide enough for your tanks. Mind your heads. | same | 6.6 |
| 119 | `Warsaw_Breach_Burn` | Director of Harvest | BreachGate / BreachSecondWay, shot 2 | Они внутри. Сжечь хранилище. Всё, до последнего зерна. | They are inside. Burn the vault. All of it, to the last grain. | 6.3 |
| 120 | `Warsaw_Win_Most` | Advisor | VictoryMost, shot 1 | Most of ze seed is safe, Kommandant. | Most of the seed is safe, Kommandant. | 3.9 |
| 121 | `Warsaw_Win_Half` | Advisor | VictoryHalf, shot 1 | The fire is out. About half of ze seed is safe. | The fire is out. About half of the seed is safe. | 5.2 |
| 122 | `Warsaw_Win_Little` | Advisor | VictoryLittle, shot 1 | The fire took most of it. We saved what we could. | same | 5.2 |
| 123 | `Warsaw_Win_Most_Zawada` | Zawada | VictoryMost, shot 2 | There is soup, neighbour. Barley, always barley. Come and eat. | same | 5.2 |
| 124 | `Warsaw_Win_Half_Zawada` | Zawada | VictoryHalf, shot 2 | Half is enough to plant. Come and eat, neighbour. | same | 4.8 |
| 125 | `Warsaw_Win_Little_Zawada` | Zawada | VictoryLittle, shot 2 | Seed is seed. Come, neighbour, help us plant it. | same | 4.8 |
| 126 | `Warsaw_Lose_Vault` | Zawada | DefeatVault, shot 1 | Thirty years of seed, and now it is smoke. | same | 4.8 |
| 127 | `Warsaw_Lose_HQ` | Advisor | DefeatHQ, shot 1 | The HQ is gone, Kommandant. All units, pull out to ze east. | The HQ is gone, Kommandant. All units, pull out to the east. | 5.6 |
<!-- end films -->

## Start in Praga

<!-- begin start -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 1 | `Warsaw_Orders` | Advisor | Opening film over or skipped (+2 s) | Set up ze HQ, Kommandant. There is a grain truck stuck by the station, with a few guards. Take it. | Set up the HQ, Kommandant. There is a grain truck stuck by the station, with a few guards. Take it. | 8.2 | 2 | once |
| 2 | `Warsaw_Contact_1` | Zawada | HQ deployed (+8 s), or 60 s into the mission | You, with the tanks. My name is Zawada. I speak for the Poles in this city. What do you want here? | same | 9.2 | 2 | once |
| 3 | `Warsaw_Contact_2` | Advisor | Right after Contact_1 | We want the seed vault. In return we bring food to Warschau. | same | 5.6 | 2 | once |
| 4 | `Warsaw_Contact_3` | Zawada | Right after Contact_2 | Warszawa. And we heard promises from your side before. Bring the grain, then we talk. | same | 7 | 2 | once |
| 5 | `Warsaw_GrainTruck_Reminder` | Advisor | 3:30, stranded truck not captured | Kommandant, ze grain truck is still standing by the station. | Kommandant, the grain truck is still standing by the station. | 4.9 | 3 | once |
| 6 | `Warsaw_GrainTruck_Taken` | Advisor | Stranded grain truck captured | The truck is ours. It drives off when we hold ze other bank. In the tactical map you can change where it goes. | The truck is ours. It drives off when we hold the other bank. In the tactical map you can change where it goes. | 9.2 | 2 | once |
<!-- end start -->

## The river

<!-- begin river -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 7 | `Warsaw_River_Go` | Advisor | Stage 2 starts | Now the river. Nothing drives through ze black sludge. Use the fords und the wrecked bridges. | Now the river. Nothing drives through the black sludge. Use the fords and the wrecked bridges. | 6.9 | 2 | once |
| 8 | `Warsaw_River_Island` | Advisor | Island post destroyed | The island is clear. From here there are three ways to ze west bank. | The island is clear. From here there are three ways to the west bank. | 6.2 | 2 | once |
| 9 | `Warsaw_LandingRaid` | Advisor | Raid on the first landing starts (90 s after it is held) | Harvest wants the landing back, Kommandant. They are coming. | same | 4.6 | 1 | once |
| 10 | `Warsaw_Boats` | Zawada | A player unit reaches Berling's boats | Those boats are from September 1944. Polish soldiers crossed in them, under fire. Please leave them as they are. | same | 8.4 | 3 | once |
| 11 | `Warsaw_Crossing_Raided_A` | Advisor | A raid targets the island or a crossing | Harvest is on the island! | same | 3.2 | 1 | yes, 90 s apart |
| 12 | `Warsaw_Crossing_Raided_B` | Advisor | A raid targets the island or a crossing | They are coming for our crossing, Kommandant. | same | 3.9 | 1 | yes, 90 s apart |
| 13 | `Warsaw_Crossing_Raided_C` | Advisor | A raid targets the island or a crossing | Enemy armour at ze fords! | Enemy armour at the fords! | 3.2 | 1 | yes, 90 s apart |
| 14 | `Warsaw_Crossing_Guns_A` | Iskra | A raid enters the range of the power station's guns; pocket joined and alive | I see them on the river. Firing. | same | 3.9 | 3 | yes, 120 s apart |
| 15 | `Warsaw_Crossing_Guns_B` | Iskra | A raid enters the range of the power station's guns; pocket joined and alive | They're in range again. Heads down over there. | same | 4.2 | 3 | yes, 120 s apart |
<!-- end river -->

## Convoys and trucks

<!-- begin grain -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 16 | `Warsaw_Grain_HowTo` | Advisor | Landing film over or skipped (+3 s) | Harvest's convoys all drive to the Citadel. Kill the escort und take ze trucks. In the tactical map you say who gets the grain. | Harvest's convoys all drive to the Citadel. Kill the escort and take the trucks. In the tactical map you say who gets the grain. | 9.5 | 2 | once |
| 17 | `Warsaw_Grain_Why` | Zawada | Right after Grain_HowTo | Feed one pocket properly and it will fight beside you. Nobody fights on an empty stomach. | same | 7.4 | 2 | once |
| 18 | `Warsaw_Convoy_South_A` | Advisor | Convoy leaves the south entry | Convoy on the south road! | same | 3.2 | 2 | yes, 60 s apart |
| 19 | `Warsaw_Convoy_South_B` | Advisor | Convoy leaves the south entry | Grain trucks on the south road, Kommandant. | same | 3.9 | 2 | yes, 60 s apart |
| 20 | `Warsaw_Convoy_South_C` | Advisor | Convoy leaves the south entry | They are coming up from the south, trucks und escort. | They are coming up from the south, trucks and escort. | 4.9 | 2 | yes, 60 s apart |
| 21 | `Warsaw_Convoy_River_A` | Advisor | Convoy leaves the river entry | Convoy on the river road! | same | 3.2 | 2 | yes, 60 s apart |
| 22 | `Warsaw_Convoy_River_B` | Advisor | Convoy leaves the river entry | Grain trucks on the river road, Kommandant. | same | 3.9 | 2 | yes, 60 s apart |
| 23 | `Warsaw_Convoy_River_C` | Advisor | Convoy leaves the river entry | They are coming down ze river road, from the north. | They are coming down the river road, from the north. | 4.9 | 2 | yes, 60 s apart |
| 24 | `Warsaw_Convoy_Lost_A` | Advisor | Last truck of a convoy reaches the Citadel, none captured | That convoy got through. The grain is in ze Citadel. | That convoy got through. The grain is in the Citadel. | 4.9 | 3 | yes, 60 s apart |
| 25 | `Warsaw_Convoy_Lost_B` | Advisor | Last truck of a convoy reaches the Citadel, none captured | We missed them. There will be another. | same | 3.9 | 3 | yes, 60 s apart |
| 26 | `Warsaw_Truck_Captured_A` | Advisor | Grain truck captured, it drives to the brewery | Truck captured. It drives to ze brewery. | Truck captured. It drives to the brewery. | 3.9 | 2 | yes, 20 s apart |
| 27 | `Warsaw_Truck_Captured_B` | Advisor | Grain truck captured, it drives to the power station | We have a truck. It drives to ze power station. | We have a truck. It drives to the power station. | 4.9 | 2 | yes, 20 s apart |
| 28 | `Warsaw_Truck_Captured_C` | Advisor | Grain truck captured, it drives to the Old Town | Truck captured, Kommandant. It drives to the Old Town. | same | 4.6 | 2 | yes, 20 s apart |
| 29 | `Warsaw_Truck_Blocked` | Advisor | A captured truck has to wait at a road with a dug-in raid (+6 s) | Our truck stands at a blocked road. You can send it elsewhere in ze tactical map. | Our truck stands at a blocked road. You can send it elsewhere in the tactical map. | 6.9 | 3 | yes, 60 s apart |
| 30 | `Warsaw_Truck_Lost_A` | Advisor | A captured truck is destroyed on its way | We lost a truck, und the grain with it. | We lost a truck, and the grain with it. | 4.6 | 3 | yes, 45 s apart |
| 31 | `Warsaw_Truck_Lost_B` | Advisor | A captured truck is destroyed on its way | One of our trucks is burning. | same | 3.6 | 3 | yes, 45 s apart |
| 32 | `Warsaw_RoadClear_A` | Advisor | A dug-in raid that blocked a truck road is destroyed | The road is open again. | same | 3.2 | 3 | yes, 30 s apart |
| 33 | `Warsaw_RoadClear_B` | Advisor | A dug-in raid that blocked a truck road is destroyed | Road clear. The trucks can pass. | same | 3.6 | 3 | yes, 30 s apart |
<!-- end grain -->

## The pockets

<!-- begin pockets -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 34 | `Warsaw_Delivered_Brewery_A` | Bednarz | Truck delivered to the brewery | Your truck is here. Real barley. I had to sit down. | same | 5.8 | 3 | yes, 30 s apart |
| 35 | `Warsaw_Delivered_Brewery_B` | Bednarz | Truck delivered to the brewery | Another one. The ovens are lit. | same | 3.9 | 3 | yes, 30 s apart |
| 36 | `Warsaw_Delivered_Brewery_C` | Bednarz | Truck delivered to the brewery | Truck is in. There is bread, if you pass by. | same | 5.4 | 3 | yes, 30 s apart |
| 37 | `Warsaw_Delivered_Power_A` | Iskra | Truck delivered to the power station | Your truck is here. We searched it for a bomb. There was none. | same | 5.9 | 3 | yes, 30 s apart |
| 38 | `Warsaw_Delivered_Power_B` | Iskra | Truck delivered to the power station | Food is in. Thank you, German. | same | 3.6 | 3 | yes, 30 s apart |
| 39 | `Warsaw_Delivered_Power_C` | Iskra | Truck delivered to the power station | Truck is in. You are late for dinner, but there is dinner. | same | 5.6 | 3 | yes, 30 s apart |
| 40 | `Warsaw_Delivered_OldTown_A` | Kret | Truck delivered to the Old Town | A truck full of grain, from Germans. Give me a moment. | same | 5.6 | 3 | yes, 30 s apart |
| 41 | `Warsaw_Delivered_OldTown_B` | Kret | Truck delivered to the Old Town | Unloaded. The sacks are underground already. | same | 3.8 | 3 | yes, 30 s apart |
| 42 | `Warsaw_Delivered_OldTown_C` | Kret | Truck delivered to the Old Town | Truck is in. Dziękuję, neighbour. | same | 3.4 | 3 | yes, 30 s apart |
| 43 | `Warsaw_Hungry_Brewery_A` | Bednarz | Food of the brewery falls below 25% | Brewery here. We are boiling the last sacks. | same | 4.6 | 2 | yes, 120 s apart |
| 44 | `Warsaw_Hungry_Brewery_B` | Bednarz | Food of the brewery falls below 25% | We are down to malt dust. Please send a truck. | same | 5.4 | 2 | yes, 120 s apart |
| 45 | `Warsaw_Hungry_Power_A` | Iskra | Food of the power station falls below 25% | Power station. The soup is mostly water now. | same | 4.2 | 2 | yes, 120 s apart |
| 46 | `Warsaw_Hungry_Power_B` | Iskra | Food of the power station falls below 25% | My gunners are dizzy. We need food up here. | same | 4.6 | 2 | yes, 120 s apart |
| 47 | `Warsaw_Hungry_OldTown_A` | Kret | Food of the Old Town falls below 25% | Old Town. One meal a day, and we had it this morning. | same | 5.9 | 2 | yes, 120 s apart |
| 48 | `Warsaw_Hungry_OldTown_B` | Kret | Food of the Old Town falls below 25% | Kret here. The shelves are empty. Send us something. | same | 4.8 | 2 | yes, 120 s apart |
| 49 | `Warsaw_Starving_Brewery` | Zawada | Food of the brewery falls below 10% | The brewery has almost nothing left. The next truck must go there. | same | 5.9 | 1 | yes, 120 s apart |
| 50 | `Warsaw_Starving_Power` | Zawada | Food of the power station falls below 10% | The power station is nearly out of food. They need the next truck. | same | 6.3 | 1 | yes, 120 s apart |
| 51 | `Warsaw_Starving_OldTown` | Zawada | Food of the Old Town falls below 10% | The Old Town cannot hold much longer. Send them the next truck. | same | 5.9 | 1 | yes, 120 s apart |
| 52 | `Warsaw_Attack_Brewery_A` | Bednarz | A raid reaches the brewery | Harvest at the brewery! A big group this time! | same | 5 | 1 | yes, 90 s apart |
| 53 | `Warsaw_Attack_Brewery_B` | Bednarz | A raid reaches the brewery | They are at our wall again. We could use some tanks. | same | 5.8 | 1 | yes, 90 s apart |
| 54 | `Warsaw_Attack_Power_A` | Iskra | A raid reaches the power station | Shooting at the power station! They came up the river road! | same | 5.2 | 1 | yes, 90 s apart |
| 55 | `Warsaw_Attack_Power_B` | Iskra | A raid reaches the power station | They want my boilers! Send somebody! | same | 3.6 | 1 | yes, 90 s apart |
| 56 | `Warsaw_Attack_OldTown_A` | Kret | A raid reaches the Old Town | Old Town here. They are coming up the Mostowa ramp! | same | 5.2 | 1 | yes, 90 s apart |
| 57 | `Warsaw_Attack_OldTown_B` | Kret | A raid reaches the Old Town | We have visitors in the Old Town. Not the good kind. | same | 5.6 | 1 | yes, 90 s apart |
| 58 | `Warsaw_DugIn_Brewery_A` | Advisor | A raid has dug in and blocks the truck road to the brewery | Harvest has dug in on the road to the brewery. No truck gets through. | same | 6.2 | 2 | yes, 60 s apart |
| 59 | `Warsaw_DugIn_Brewery_B` | Advisor | A raid has dug in and blocks the truck road to the brewery | The road to ze brewery is blocked, Kommandant. | The road to the brewery is blocked, Kommandant. | 4.2 | 2 | yes, 60 s apart |
| 60 | `Warsaw_DugIn_Power_A` | Advisor | A raid has dug in and blocks the truck road to the power station | Harvest has dug in by the power station. No truck gets through. | same | 5.6 | 2 | yes, 60 s apart |
| 61 | `Warsaw_DugIn_Power_B` | Advisor | A raid has dug in and blocks the truck road to the power station | The road to ze power station is blocked, Kommandant. | The road to the power station is blocked, Kommandant. | 4.6 | 2 | yes, 60 s apart |
| 62 | `Warsaw_DugIn_OldTown_A` | Advisor | A raid has dug in and blocks the truck road to the Old Town | Harvest has dug in below the Old Town. No truck gets through. | same | 5.6 | 2 | yes, 60 s apart |
| 63 | `Warsaw_DugIn_OldTown_B` | Advisor | A raid has dug in and blocks the truck road to the Old Town | The road to ze Old Town is blocked, Kommandant. | The road to the Old Town is blocked, Kommandant. | 4.6 | 2 | yes, 60 s apart |
<!-- end pockets -->

## Trust

<!-- begin trust -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 64 | `Warsaw_Trust_1` | Zawada | 15 s after the first delivery | Dobrze. One truck is not a friendship, but it is a truck. | same | 5.9 | 3 | once |
| 65 | `Warsaw_PalmHint` | Zawada | 60 s after the first delivery | My people see a glass roof in the south-west. It is lit at night. Harvest does not waste lamps. | same | 8.4 | 3 | once |
| 66 | `Warsaw_Trust_2` | Zawada | 30 s after the fifth delivery | Before, my people only asked when you will leave. Now they ask your name. | same | 6.6 | 3 | once |
| 67 | `Warsaw_Trust_3` | Zawada | 30 s after the tenth delivery | In 1944 I was sixteen. I carried barley out of that brewery, at night, on my back. A truck is better. | same | 9.2 | 3 | once |
<!-- end trust -->

## Side targets

<!-- begin side -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 68 | `Warsaw_Weigh_Taken` | Advisor | Weigh station captured | The weigh station is ours. Harvest writes everything down, so now we know ze road before the convoy comes. | The weigh station is ours. Harvest writes everything down, so now we know the road before the convoy comes. | 7.9 | 2 | once |
| 69 | `Warsaw_Weigh_NextSouth_A` | Advisor | Weigh station held, 60 s before a convoy on the south road (instead of Convoy_South) | The next convoy takes ze south road. | The next convoy takes the south road. | 3.9 | 2 | yes, 60 s apart |
| 70 | `Warsaw_Weigh_NextSouth_B` | Advisor | Weigh station held, 60 s before a convoy on the south road (instead of Convoy_South) | South road next, Kommandant. | same | 2.9 | 2 | yes, 60 s apart |
| 71 | `Warsaw_Weigh_NextRiver_A` | Advisor | Weigh station held, 60 s before a convoy on the river road (instead of Convoy_River) | The next convoy takes ze river road. | The next convoy takes the river road. | 3.9 | 2 | yes, 60 s apart |
| 72 | `Warsaw_Weigh_NextRiver_B` | Advisor | Weigh station held, 60 s before a convoy on the river road (instead of Convoy_River) | River road next, Kommandant. | same | 2.9 | 2 | yes, 60 s apart |
| 73 | `Warsaw_Battery_A` | Advisor | Citadel battery starts to shell player units | The Citadel's guns! Get out from under them! | same | 4.2 | 1 | yes, 90 s apart |
| 74 | `Warsaw_Battery_B` | Advisor | Citadel battery starts to shell player units | They are shelling us from the Citadel. Keep moving! | same | 4.6 | 1 | yes, 90 s apart |
| 75 | `Warsaw_Battery_C` | Advisor | Citadel battery starts to shell player units | Incoming, from the Citadel! | same | 2.9 | 1 | yes, 90 s apart |
| 76 | `Warsaw_Battery_HowTo` | Advisor | 8 s after the first Battery line, dump still whole | Those guns get their shells from a dump, north-west of ze Citadel. Blow it up und they are quiet. | Those guns get their shells from a dump, north-west of the Citadel. Blow it up and they are quiet. | 7.9 | 2 | once |
| 77 | `Warsaw_Dump_Blown` | Advisor | Ammo dump destroyed | The dump is gone. That battery has nothing left to fire. | same | 5.2 | 2 | once |
| 78 | `Warsaw_Junction_Blown` | Advisor | Rail junction destroyed | The points are gone. Any train from the east will be late. | same | 5.6 | 2 | once |
| 79 | `Warsaw_PalmHouse_1` | Advisor | A player unit enters the palm house | Wheat, in test beds. Purple spots on every leaf. Kommandant, that is the Purple Death. | same | 6.6 | 2 | once |
| 80 | `Warsaw_PalmHouse_2` | Advisor | Right after PalmHouse_1 | Harvest's notes say it took ze wheat first, in 1945. The people came later. | Harvest's notes say it took the wheat first, in 1945. The people came later. | 6.2 | 2 | once |
<!-- end side -->

## Behind the player: Praga and the late division

<!-- begin praga -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 81 | `Warsaw_Praga_Probe_A` | Advisor | The light probe enters Praga | Enemy units in Praga! They are coming up from the south, behind us. | same | 5.9 | 1 | yes, 60 s apart |
| 82 | `Warsaw_Praga_Probe_B` | Advisor | The light probe enters Praga | Harvest is in Praga, Kommandant. Look to ze HQ! | Harvest is in Praga, Kommandant. Look to the HQ! | 4.6 | 1 | yes, 60 s apart |
| 83 | `Warsaw_HQ_Attacked_A` | Advisor | HQ takes damage | The HQ is under attack! | same | 3.2 | 1 | yes, 75 s apart |
| 84 | `Warsaw_HQ_Attacked_B` | Advisor | HQ takes damage | They are shooting at our HQ, Kommandant! | same | 3.9 | 1 | yes, 75 s apart |
| 85 | `Warsaw_Division_Called_A` | Advisor | The late division is called, junction whole | A Harvest division is coming by rail. It will come out in Praga, behind us. | same | 6.6 | 1 | once |
| 86 | `Warsaw_Division_Called_B` | Advisor | The late division is called, junction whole | More Harvest troops on the way, by train. Guard ze HQ. | More Harvest troops on the way, by train. Guard the HQ. | 5.2 | 1 | once |
| 87 | `Warsaw_Division_Delayed` | Advisor | The late division is called, junction destroyed | A Harvest division is on its way to Praga. Without the junction they must walk the last part. | same | 7.5 | 1 | once |
| 88 | `Warsaw_Division_Arrived_A` | Advisor | The late division enters the map | Their division is here! They are heading for the HQ! | same | 4.9 | 1 | once |
| 89 | `Warsaw_Division_Arrived_B` | Advisor | The late division enters the map | The train is in. Enemy column in Praga! | same | 4.2 | 1 | once |
<!-- end praga -->

## The Director of Harvest

Broadcast to the whole city.

<!-- begin harvest -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 90 | `Warsaw_Director_Ration` | Director of Harvest | First convoy captured (+10 s) | Внимание. Норма хлеба снижена на треть. Можете поблагодарить своих немецких гостей. | Attention. The bread ration is cut by one third. You may thank your German guests. | 7 | 3 | once |
| 91 | `Warsaw_Director_Alive` | Director of Harvest | First pocket has joined (+20 s) | Двадцать лет я держу этот город живым. Ровно настолько, насколько нужно. | For twenty years I have kept this city alive. Exactly as alive as it needed to be. | 7.7 | 3 | once |
| 92 | `Warsaw_Director_Fallen` | Director of Harvest | First pocket has fallen (+10 s) | Одним районом в списке меньше. Норма для остальных прежняя. | One district fewer on the list. The ration for the others stays as it is. | 7 | 3 | once |
| 93 | `Warsaw_Director_Count` | Director of Harvest | Eighth truck captured | Вы считаете танки. Я считаю калории. Зимой увидим, кто считал лучше. | You count tanks. I count calories. In winter you will see who counted better. | 6.6 | 3 | once |
<!-- end harvest -->

## The Citadel

<!-- begin citadel -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 94 | `Warsaw_Convoys_Over` | Advisor | Last convoy gone | That was the last convoy. Now only ze Citadel is left. | That was the last convoy. Now only the Citadel is left. | 5.2 | 2 | once |
| 95 | `Warsaw_Citadel_Warning` | Zawada | First player unit near the Citadel (the trigger range of the late division) | Listen. The moment you break in, they will burn the seed. Go in fast, or do not go in. | same | 8.4 | 2 | once |
| 96 | `Warsaw_Citadel_Buckets` | Zawada | Right after Citadel_Warning, at least one joined pocket alive | Our people know the old wells in there. They will slow the fire down for you. | same | 7.4 | 2 | once |
| 97 | `Warsaw_SecondWay_Digging` | Kret | Digging half done | Halfway through. It is all brick down here, and somebody built it well. | same | 6.3 | 3 | once |
| 98 | `Warsaw_Gate_Shut` | Advisor | Not used, do not record: the gate opens by itself when its guards are dead | The gate guards are gone. Now shoot ze doors open. | The gate guards are gone. Now shoot the doors open. | 4.9 | 2 | once |
| 99 | `Warsaw_Burn_Go` | Advisor | Breach film over or skipped (+0.5 s) | Harvest is burning the seed! Get to ze vault, Kommandant! | Harvest is burning the seed! Get to the vault, Kommandant! | 4.9 | 1 | once |
| 100 | `Warsaw_GateGarrison` | Advisor | The gate garrison drives into the court (after a breach by the second way) | The gate guards are coming back into the court! Watch our rear! | same | 5.6 | 1 | once |
| 101 | `Warsaw_Silo_1_A` | Advisor | First silo burnt | The first silo is gone! | same | 3.2 | 1 | once |
| 102 | `Warsaw_Silo_1_B` | Advisor | First silo burnt | One silo has burnt out, three are left. | same | 4.2 | 1 | once |
| 103 | `Warsaw_Silo_2_A` | Advisor | Second silo burnt | Half ze seed is gone, Kommandant! | Half the seed is gone, Kommandant! | 3.6 | 1 | once |
| 104 | `Warsaw_Silo_2_B` | Advisor | Second silo burnt | Two silos burnt, two left. Hurry! | same | 3.6 | 1 | once |
| 105 | `Warsaw_Silo_3_A` | Advisor | Third silo burnt | Only one silo left! | same | 2.9 | 1 | once |
| 106 | `Warsaw_Silo_3_B` | Advisor | Third silo burnt | That is the third silo. Get in there, now! | same | 4.6 | 1 | once |
<!-- end citadel -->

## How to say it

Lines that are not here are plain.

<!-- begin tone -->
| Line | Say it |
|---|---|
| `Warsaw_Open_River` | quiet |
| `Warsaw_Open_1944` | plain and slow, no accent played up, no music swell |
| `Warsaw_Land_Crossed` | dry |
| `Warsaw_Joined_Brewery` | an old man in a good mood |
| `Warsaw_Joined_Power` | proud |
| `Warsaw_Fallen_Brewery` | low, no accusation |
| `Warsaw_Fallen_Power` | low, no accusation |
| `Warsaw_Fallen_OldTown` | low, no accusation |
| `Warsaw_SecondWay_Open` | pleased |
| `Warsaw_Breach_Burn` | calm, as if ordering a delivery |
| `Warsaw_Win_Most_Zawada` | warm |
| `Warsaw_Win_Half_Zawada` | warm |
| `Warsaw_Win_Little_Zawada` | tired, warm |
| `Warsaw_Lose_Vault` | very quiet |
| `Warsaw_Contact_1` | flat, tired, not friendly |
| `Warsaw_Contact_3` | corrects the name without raising her voice |
| `Warsaw_Boats` | quiet |
| `Warsaw_Crossing_Guns_A` | brisk |
| `Warsaw_Crossing_Guns_B` | brisk |
| `Warsaw_Grain_Why` | matter of fact |
| `Warsaw_Starving_Brewery` | urgent, controlled |
| `Warsaw_Starving_Power` | urgent, controlled |
| `Warsaw_Starving_OldTown` | urgent, controlled |
| `Warsaw_Attack_Brewery_A` | shouting over gunfire |
| `Warsaw_Attack_Brewery_B` | shouting over gunfire |
| `Warsaw_Attack_Power_A` | shouting over gunfire |
| `Warsaw_Attack_Power_B` | shouting over gunfire |
| `Warsaw_Attack_OldTown_A` | shouting over gunfire |
| `Warsaw_Attack_OldTown_B` | shouting over gunfire |
| `Warsaw_Trust_1` | almost amused |
| `Warsaw_Trust_3` | warm, unsentimental |
| `Warsaw_PalmHouse_1` | uneasy |
| `Warsaw_PalmHouse_2` | uneasy |
| `Warsaw_Director_Ration` | loudspeaker, reading a list |
| `Warsaw_Director_Alive` | loudspeaker, calm |
| `Warsaw_Director_Fallen` | loudspeaker, calm |
| `Warsaw_Director_Count` | loudspeaker, to the player's side |
| `Warsaw_Citadel_Warning` | serious |
| `Warsaw_SecondWay_Digging` | out of breath |
<!-- end tone -->

## Recording

Only after the owner's OK. Import each recording over the silent sound of the same name in
`/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Warsaw/`; nothing in the mission has to change. Then run
`build_cinema.py` again: it takes over the real lengths and stretches the film shots.

<!-- begin sheet -->
| Speaker | Lines | Minutes | Recorded |
|---|---|---|---|
| Advisor | 73 | 6.3 | 0 |
| Zawada | 21 | 2.4 | 0 |
| Bednarz | 8 | 0.7 | 0 |
| Iskra | 10 | 0.8 | 0 |
| Kret | 10 | 0.9 | 0 |
| Director of Harvest | 5 | 0.6 | 0 |
<!-- end sheet -->
