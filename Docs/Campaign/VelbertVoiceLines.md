# Velbert: voice lines

Written 2026-12-28 for `Ger_Velbert`. Nothing is recorded, and the owner has not approved any line yet. Films:
[VelbertCinematics.md](VelbertCinematics.md). Mission: [VelbertMission.md](VelbertMission.md).

- Edit texts in `Source/Tools/VelbertMap/cinema/script_lines.py`, then run `build_cinema.py`: it writes `lines.json` and the tables here.
- Stage titles, descriptions and live texts: `script_stages.py` in the same folder, written to `stages.json`.
- Until a line is recorded, a silent sound of the right length stands in for it, so the subtitles can be tested.
- Subtitles come from `CDT_VelbertTranscripts` in the map's folder (the game's own transcript table plus the Velbert rows). The mission has to point the portrait's
  `TranscriptTable` at it, as Warsaw does.

## For the owner to decide

- The two new people below: names, age, history.
- That Germans say "we built it", and the sentence about forced labourers in the opening.
- That Magpie finds the canvas in the last stage and keeps quiet about it, because he wants to go home.
- Two new portraits, `GermanMechanic` and `SovietSpotter`. Now `GermanScavengers` and `SovietSturmovikPilot` stand in.

## Speakers

| Speaker | Who | Voice |
|---|---|---|
| Advisor | The player's advisor, as in the other missions | Portrait `GermanAnnouncer`. "ze/zis/zat" on about one in four th-words, never two in a row, never as the first word. |
| Kotthaus | Lene Kotthaus, 52, runs the workshop in the mills | Dry, quick, tired hands. No accent in the spelling. Jokes about things, never about people who died. |
| Magpie | The observer in Shield's spotter plane; "Soroka" is his call sign | Russian radio, English subtitle. About 45. Good at his work and sick of it. He talks to his battery or his driver, never to the player. |

**Lene Kotthaus.** In 1941 she was seventeen and was sent to the bunker to switch the lamps of the false works on. She knows the panel because she hated it. She was proud of
the trick until she saw who had to work in the real factory. The idea to light it again is hers. She calls the player "Kommandant" and nobody else anything.

**Magpie.** He is not stupid. He sees that the bases always run east, that a wall is made of canvas. He has flown over this empty hill for years and wants to go home; a destroyed base
is the way home. He shouts only once, when the lie breaks.

**What nobody says:** the name of the factory, why Shield photographs the hill, that Radixite moves towards heat, what the canister of 1945 was made for.

## Play rules

- **Priority:** 1 stops the line that is playing, 2 goes to the front of the queue, 3 to the back, 4 is dropped when anything is playing or queued.
- **Repeats:** "once" = once per mission. A time = the shortest pause before the same group plays again.
- **Variants** (`_A`, `_B`, `_C`) play in turn. Four groups go by number instead, see `variantRule` in `lines.json`: `Half_Dead` by lie, `Mill_Lost` by mill, `Death_Again` by canister,
  `TankRepaired` by tank (0 the first, 1 a Panther, 2 and 3 in turn for the others).
- **At most three lines per plane:** the plane (`Plane_*`), what he saw (`Report_*`), and what to do (`Salvo_*`). `Salvo_Lie` only when own units stand in the ring.
- With the observation post, `Plane_Early` replaces `Plane_*` for that flight.
- One line per delivered tank: `LastTank` replaces `TankRepaired` for the sixth. `RepairPaused` replaces `Blackout_Long` as long as a tank is in work.
- No line starts during a film. Drop a line that is more than 10 s late, except priority 1.
- Under `Hill_1`, `Hill_2`, `Hill_3` nothing else talks. If the lie breaks, drop what is left of them.
- One group can have two speakers; the speaker belongs to the variant.

## Film lines

<!-- begin films -->
| Id | Line | Speaker | Film | Exact text to record | On screen | s |
|---|---|---|---|---|---|---|
| 133 | `Velbert_Open_Lamp` | Kotthaus | Opening, shot 1 | My lamp, Kommandant. On a stick, in an empty field. Now count to three. | same | 6.4 |
| 134 | `Velbert_Open_Magpie` | Magpie | Opening, shot 2 | Сорока — батарее. Попали хорошо. Свет погас. | Magpie to battery. Good hits. The light is out. | 4.8 |
| 135 | `Velbert_Open_Works` | Kotthaus | Opening, shot 3 | Six shells, for one lamp. Now think what he spends on a steelworks. | same | 6 |
| 136 | `Velbert_Open_1941` | Advisor | Opening, shot 4 | It never made any steel. We built it in 1941 from wood and felt, to save ze guns of Essen. | It never made any steel. We built it in 1941 from wood and felt, to save the guns of Essen. | 8.2 |
| 137 | `Velbert_Open_Cause` | Advisor | Opening, shot 5 | For two years ze bombs fell here. In Essen forced labourers still made guns. A good trick for a bad cause. | For two years the bombs fell here. In Essen forced labourers still made guns. A good trick for a bad cause. | 8.5 |
| 138 | `Velbert_Open_Workshop` | Advisor | Opening, shot 6 | Now it buys time for our workshop. Ze tanks in there need one more night. | Now it buys time for our workshop. The tanks in there need one more night. | 6.6 |
| 139 | `Velbert_Open_Bunker` | Kotthaus | Opening, shot 7 | That old bunker switches the whole hill on. We only have to ask Shield to leave. | same | 7 |
| 140 | `Velbert_Fall_1` | Magpie | LieFalls1, shot 1 | База на первом холме уничтожена. Следы ведут на восток. Батарея, за ними. | The base on the first hill is destroyed. Tracks lead east. Battery, follow them. | 6.6 |
| 141 | `Velbert_Fall_2` | Magpie | LieFalls2, shot 1 | Вторая база уничтожена. Опять бегут на восток. Упрямый народ. | Second base destroyed. They run east again. Stubborn people. | 4.8 |
| 142 | `Velbert_Fall_3` | Magpie | LieFalls3, shot 1 | Третья база уничтожена. Никого не вижу. Штаб хочет, чтобы кто-то проверил. | Third base destroyed. I see nobody. Headquarters wants somebody to go and look. | 6.3 |
| 143 | `Velbert_Guns_1` | Advisor | GunsMove, shot 1 | Let them drive, Kommandant. From the next place their shells no longer reach our workshop. | same | 6.6 |
| 144 | `Velbert_Column_Hold` | Advisor | ColumnArrives, shot 2 | Nobody fires. These men must get home and tell everybody zat we are dead. | Nobody fires. These men must get home and tell everybody that we are dead. | 6.2 |
| 145 | `Velbert_Break_Clue` | Magpie | LieBreaksClue, shot 1 | Парусина! Всё из парусины! Они в долине! | Canvas! It is all canvas! They are in the valley! | 5.2 |
| 146 | `Velbert_Break_Guns` | Magpie | LieBreaksGuns, shot 1 | Мёртвые пушек не взрывают! Прочесать долину! | Dead men do not blow up guns! Search the valley! | 5.2 |
| 147 | `Velbert_Break_Shot` | Magpie | LieBreaksShot, shot 1 | Нас обстреляли! База жива! Прочесать долину! | We are under fire! That base is alive! Search the valley! | 5.6 |
| 148 | `Velbert_Break_Light` | Magpie | LieBreaksLight, shot 1 | Свет в долине! Это не костёр! Они там! | Light in the valley! That is no campfire! They are down there! | 5.9 |
| 149 | `Velbert_Break_Seen` | Magpie | LieBreaksSeen, shot 1 | Там люди! Живые! Они ещё здесь! | People, over there! Alive! They are still here! | 4.5 |
| 150 | `Velbert_Break_Workshop` | Kotthaus | LieBreaksClue / LieBreaksSeen / LieBreaksLight / LieBreaksShot / LieBreaksGuns, shot 2 | Six minutes, Kommandant. Then my tanks drive. | same | 4 |
| 151 | `Velbert_Win_Held` | Kotthaus | VictoryHeld, shot 3 | Kommandant? Can I leave the light on now? | same | 4.3 |
| 152 | `Velbert_Win_Hard` | Advisor | VictoryHard, shot 2 | The tanks are out. But now he knows zat somebody lives here. | The tanks are out. But now he knows that somebody lives here. | 5.6 |
| 153 | `Velbert_Lose_HQ` | Advisor | DefeatHQ, shot 1 | The HQ is gone, Kommandant. Everybody who can drive, go south. | same | 5.2 |
| 154 | `Velbert_Lose_Mills` | Kotthaus | DefeatMills, shot 1 | That was the last mill. We needed one more night. | same | 5 |
| 155 | `Velbert_Death_First` | Advisor | DeathLoose1 / DeathLoose2 / DeathLoose3, shot 1 | That is the Purple Death. Keep everybody away from it! | same | 4.9 |
<!-- end films -->

## Dark start

<!-- begin start -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 1 | `Velbert_Orders` | Advisor | Opening film over or skipped (+2 s) | Set up the HQ, Kommandant. Then take ze switch room, up on the hill. It is lightly guarded. | Set up the HQ, Kommandant. Then take the switch room, up on the hill. It is lightly guarded. | 7.5 | 2 | once |
| 2 | `Velbert_First_Plane` | Kotthaus | Flight 1 is announced (2:35), valley still lit | The plane comes right over our mills. Throw the blackout switch, Kommandant, before he counts the windows. | same | 7.4 | 1 | once |
| 3 | `Velbert_Blackout_Price` | Kotthaus | Right after the first blackout began (+2 s) | Nobody can weld in the dark. Give us the lamps back when he is gone. | same | 6.7 | 2 | once |
| 4 | `Velbert_Magpie_Who` | Kotthaus | 10 s after his first report that the player hears | We listen to his radio. He calls himself Magpie. Yes, like the bird that takes everything shiny. | same | 7.4 | 3 | once |
| 5 | `Velbert_Bunker_Reminder` | Advisor | 5:30, control bunker not taken | Without the switch room he can only find one thing in this valley, Kommandant. Us. | same | 6.6 | 3 | once |
<!-- end start -->

## The lies

<!-- begin lies -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 6 | `Velbert_Bunker_Taken` | Kotthaus | Control bunker taken | My old chair. I was seventeen. I switched on the lamps, and then I waited for the bombs. | same | 7.7 | 2 | once |
| 7 | `Velbert_Lie1_HowTo` | Kotthaus | Right after Bunker_Taken | This switch lights the ring, and every hall makes it brighter. It has to match or beat our valley. | same | 8.1 | 2 | once |
| 8 | `Velbert_Schein` | Kotthaus | 60 s after Bunker_Taken, nothing else to say | The door says Nachtscheinanlage. A works of night shine, or of night sham. The word does not care. | same | 7.7 | 4 | once |
| 9 | `Velbert_Lie1_Lit` | Kotthaus | Lie 1 switched on for the first time | Lamps on, train running. We make nothing, day and night. | same | 5 | 2 | once |
| 10 | `Velbert_Lie2_Lit` | Kotthaus | Lie 2 switched on for the first time | The second works is lit. He will think business is good. | same | 5.3 | 2 | once |
| 11 | `Velbert_Lie3_Lit` | Kotthaus | Lie 3 switched on for the first time | Third works, same felt, same girl at the switch. | same | 4.7 | 2 | once |
| 12 | `Velbert_Wrecks` | Advisor | 50 s after lie 1 was lit | Burning felt convinces him slowly, Kommandant. Wrecks up there help, ours as well as his. | same | 6.6 | 2 | once |
| 13 | `Velbert_TooGood_A` | Kotthaus | Conviction rose by less than 10 in the last 90 s of a stage with a lie, and an attack was beaten in that time | You hold that hill too well, Kommandant. It is supposed to die. | same | 5.7 | 2 | yes, 120 s apart |
| 14 | `Velbert_TooGood_B` | Advisor | Conviction rose by less than 10 in the last 90 s of a stage with a lie, and an attack was beaten in that time | If we win up there, we lose. Let some of zem through. | If we win up there, we lose. Let some of them through. | 5.6 | 2 | yes, 120 s apart |
| 15 | `Velbert_TooGood_C` | Kotthaus | Conviction rose by less than 10 in the last 90 s of a stage with a lie, and an attack was beaten in that time | He will never believe a base that cannot be taken. | same | 5 | 2 | yes, 120 s apart |
| 16 | `Velbert_Outshone_A` | Advisor | Stage 2, lie 1 is lit, but the valley glows more, 20 s before a flight | Our valley is brighter than the lie, Kommandant. | same | 4.2 | 1 | yes, 90 s apart |
| 17 | `Velbert_Outshone_B` | Kotthaus | Stage 2, lie 1 is lit, but the valley glows more, 20 s before a flight | He takes the brighter one, and that is us. Lamps out, or more halls. | same | 6.4 | 1 | yes, 90 s apart |
| 18 | `Velbert_LastHall_A` | Advisor | The last standing dummy of the present lie is gone | Nothing stands up there any more. Raise a new hall, or let him have the hill. | same | 6.9 | 2 | yes, 120 s apart |
| 19 | `Velbert_LastHall_B` | Kotthaus | The last standing dummy of the present lie is gone | That was the last hall. I can lie with one, but not with none. | same | 6.4 | 2 | yes, 120 s apart |
| 20 | `Velbert_Hall_Raised_A` | Kotthaus | A dummy hall is up | The hall is up. Do not lean on it. | same | 4.7 | 3 | yes, 25 s apart |
| 21 | `Velbert_Hall_Raised_B` | Kotthaus | A dummy hall is up | One more roof with nothing under it. | same | 4 | 3 | yes, 25 s apart |
| 22 | `Velbert_Hall_Raised_C` | Kotthaus | A dummy hall is up | It stands. Pray for no wind. | same | 3.6 | 3 | yes, 25 s apart |
| 23 | `Velbert_Hall_Hit_A` | Kotthaus | A dummy hall is destroyed | There goes a hall. Losses: canvas, one roll. | same | 4.3 | 3 | yes, 25 s apart |
| 24 | `Velbert_Hall_Hit_B` | Kotthaus | A dummy hall is destroyed | Direct hit. The whole shift was somewhere else. | same | 4.3 | 3 | yes, 25 s apart |
| 25 | `Velbert_Hall_Hit_C` | Advisor | A dummy hall is destroyed | Good. A fire like zat, he sees from far away. | Good. A fire like that, he sees from far away. | 4.9 | 3 | yes, 25 s apart |
| 26 | `Velbert_Gasometer_Hit` | Kotthaus | Dummy 4 (the gasometer) destroyed for the first time | That was the gasometer. A real one would have taken the hill along. | same | 6 | 3 | once |
| 27 | `Velbert_Half_Dead_A` | Magpie | Conviction of the present lie passes 50 | Внизу горит. Вижу разбитую технику. Ещё немного. | It burns down there. I see wrecks. A little more. | 5.2 | 3 | yes, 60 s apart |
| 28 | `Velbert_Half_Dead_B` | Magpie | Conviction of the present lie passes 50 | С каждым разом света меньше. С ними почти покончено. | Less light every time. They are nearly finished. | 4.5 | 3 | yes, 60 s apart |
| 29 | `Velbert_Half_Dead_C` | Magpie | Conviction of the present lie passes 50 | Этот холм долго не протянет. | That hill will not last much longer. | 4.1 | 3 | yes, 60 s apart |
<!-- end lies -->

## Spotter, salvo, blackout

<!-- begin spotter -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 30 | `Velbert_Plane_Workshop_A` | Advisor | Flight on line 1 (over the workshop) announced, 25 s before | Plane from the west. He comes right over the workshop. | same | 4.9 | 1 | yes, 60 s apart |
| 31 | `Velbert_Plane_Workshop_B` | Kotthaus | Flight on line 1 (over the workshop) announced, 25 s before | I hear him. He is coming over my roof. | same | 4.7 | 1 | yes, 60 s apart |
| 32 | `Velbert_Plane_Workshop_C` | Advisor | Flight on line 1 (over the workshop) announced, 25 s before | Magpie is on his way to ze valley, Kommandant. | Magpie is on his way to the valley, Kommandant. | 4.6 | 1 | yes, 60 s apart |
| 33 | `Velbert_Plane_Lie1_A` | Advisor | Flight on line 2 (over lie 1) announced, 25 s before | Plane from the north. He wants to look at ze first hill. | Plane from the north. He wants to look at the first hill. | 5.6 | 2 | yes, 60 s apart |
| 34 | `Velbert_Plane_Lie1_B` | Kotthaus | Flight on line 2 (over lie 1) announced, 25 s before | Here comes our visitor. Is the ring lit? | same | 4.3 | 2 | yes, 60 s apart |
| 35 | `Velbert_Plane_Lie1_C` | Advisor | Flight on line 2 (over lie 1) announced, 25 s before | Magpie comes over the first hill next. | same | 3.9 | 2 | yes, 60 s apart |
| 36 | `Velbert_Plane_Lie2_A` | Advisor | Flight on line 3 (over lie 2) announced, 25 s before | Plane from the north. He wants to look at ze second hill. | Plane from the north. He wants to look at the second hill. | 5.6 | 2 | yes, 60 s apart |
| 37 | `Velbert_Plane_Lie2_B` | Kotthaus | Flight on line 3 (over lie 2) announced, 25 s before | He is coming down over number two. Is it lit? | same | 5 | 2 | yes, 60 s apart |
| 38 | `Velbert_Plane_Lie2_C` | Advisor | Flight on line 3 (over lie 2) announced, 25 s before | Magpie comes over the second hill next. | same | 3.9 | 2 | yes, 60 s apart |
| 39 | `Velbert_Plane_Lie3_A` | Advisor | Flight on line 4 (over lie 3) announced, 25 s before | Plane from the north. He wants to look at ze third hill. | Plane from the north. He wants to look at the third hill. | 5.6 | 2 | yes, 60 s apart |
| 40 | `Velbert_Plane_Lie3_B` | Kotthaus | Flight on line 4 (over lie 3) announced, 25 s before | Last look, number three. Is it lit? | same | 4 | 2 | yes, 60 s apart |
| 41 | `Velbert_Plane_Lie3_C` | Advisor | Flight on line 4 (over lie 3) announced, 25 s before | Magpie comes over the third hill next. | same | 3.9 | 2 | yes, 60 s apart |
| 42 | `Velbert_Plane_Row_A` | Advisor | Flight over the workshop and all three hills announced, 25 s before | He will see all three hills and ze workshop. Darken the valley. | He will see all three hills and the workshop. Darken the valley. | 5.6 | 1 | yes, 60 s apart |
| 43 | `Velbert_Plane_Row_B` | Kotthaus | Flight over the workshop and all three hills announced, 25 s before | He flies along the whole row, us first. Lamps out. | same | 5 | 1 | yes, 60 s apart |
| 44 | `Velbert_Plane_Early_A` | Advisor | Any flight announced while the observation post is ours, 85 s before (instead of Plane_*) | The post has his course. It is in the tactical map. | same | 5.2 | 2 | yes, 60 s apart |
| 45 | `Velbert_Plane_Early_B` | Kotthaus | Any flight announced while the observation post is ours, 85 s before (instead of Plane_*) | He is still filling his flask, and we know where he will go. | same | 6 | 2 | yes, 60 s apart |
| 46 | `Velbert_Plane_Early_C` | Advisor | Any flight announced while the observation post is ours, 85 s before (instead of Plane_*) | More than a minute, Kommandant. Ze post can hear him warm up. | More than a minute, Kommandant. The post can hear him warm up. | 5.6 | 2 | yes, 60 s apart |
| 47 | `Velbert_Report_Workshop_A` | Magpie | The workshop is reported (PlaceReported) | Вижу свет в долине. Окна. Там кто-то живёт. | Light in the valley. Windows. Somebody lives there. | 4.5 | 1 | yes, 20 s apart |
| 48 | `Velbert_Report_Workshop_B` | Magpie | The workshop is reported (PlaceReported) | Старые мельницы светятся. Батарея, проверьте. | The old mills are lit. Battery, have a look at that. | 5.6 | 1 | yes, 20 s apart |
| 49 | `Velbert_Report_Workshop_C` | Magpie | The workshop is reported (PlaceReported) | Опять свет в долине. Огонь. | Light in the valley again. Fire. | 3.8 | 1 | yes, 20 s apart |
| 50 | `Velbert_Salvo_Workshop_A` | Advisor | Salvo aimed at the workshop, 20 s before the shells (right after Report_Workshop) | He has seen the workshop! Everybody away from ze mills! | He has seen the workshop! Everybody away from the mills! | 4.9 | 1 | yes, 20 s apart |
| 51 | `Velbert_Salvo_Workshop_B` | Kotthaus | Salvo aimed at the workshop, 20 s before the shells (right after Report_Workshop) | Too late for the switch. Out of the mills, all of you! | same | 5.7 | 1 | yes, 20 s apart |
| 52 | `Velbert_Salvo_Workshop_C` | Advisor | Salvo aimed at the workshop, 20 s before the shells (right after Report_Workshop) | Shells on the workshop! Clear ze yard! | Shells on the workshop! Clear the yard! | 3.9 | 1 | yes, 20 s apart |
| 53 | `Velbert_Report_Lie_A` | Magpie | A lie is reported (PlaceReported) | Целый завод, и весь в огнях. Батарея, огонь. | A whole works, and all of it lit. Battery, fire. | 5.2 | 1 | yes, 20 s apart |
| 54 | `Velbert_Report_Lie_B` | Magpie | A lie is reported (PlaceReported) | У них там ночная смена. Цель прежняя. | They have a night shift down there. Same target. | 4.8 | 1 | yes, 20 s apart |
| 55 | `Velbert_Report_Lie_C` | Magpie | A lie is reported (PlaceReported) | Ничему не учатся. Опять всё в огнях, как в праздник. | They never learn. Lit up like a holiday again. | 4.8 | 1 | yes, 20 s apart |
| 56 | `Velbert_Salvo_Lie_A` | Kotthaus | Salvo aimed at a lie, 20 s before the shells (right after Report_Lie), and player units stand inside the ring | He bought it. Off that hill, quick! | same | 4 | 1 | yes, 20 s apart |
| 57 | `Velbert_Salvo_Lie_B` | Advisor | Salvo aimed at a lie, 20 s before the shells (right after Report_Lie), and player units stand inside the ring | Shells are coming down on ze ring. Clear it now. | Shells are coming down on the ring. Clear it now. | 4.9 | 1 | yes, 20 s apart |
| 58 | `Velbert_Salvo_Lie_C` | Kotthaus | Salvo aimed at a lie, 20 s before the shells (right after Report_Lie), and player units stand inside the ring | It is coming. Save the people, leave the wood. | same | 4.7 | 1 | yes, 20 s apart |
| 59 | `Velbert_Report_Nothing_A` | Magpie | A flight ends and nothing was reported (FlightOver) | Темно. Холмы и ещё раз холмы. | Dark. Hills, and then more hills. | 3.8 | 3 | yes, 150 s apart |
| 60 | `Velbert_Report_Nothing_B` | Magpie | A flight ends and nothing was reported (FlightOver) | Ничего. Возвращаюсь. | Nothing. I am going back. | 3.4 | 3 | yes, 150 s apart |
| 61 | `Velbert_Report_Nothing_C` | Kotthaus | A flight ends and nothing was reported (FlightOver) | He is gone. You can have the lamps back on. | same | 5 | 3 | yes, 150 s apart |
| 62 | `Velbert_No_Guns_A` | Magpie | Something was reported, but the guns are on the road or cannot reach it (NothingToShell) | Есть цель. Батарея, вы где? | I have a target. Battery, where are you? | 4.5 | 3 | yes, 60 s apart |
| 63 | `Velbert_No_Guns_B` | Magpie | Something was reported, but the guns are on the road or cannot reach it (NothingToShell) | Цель есть, а стрелять некому. Прекрасно. | I have a target and nobody to shoot at it. Wonderful. | 5.6 | 3 | yes, 60 s apart |
| 64 | `Velbert_Blackout_On_A` | Kotthaus | The valley goes dark (BlackoutChanged) | Lamps out. Mind the holes in the floor. | same | 4.3 | 4 | yes, 150 s apart |
| 65 | `Velbert_Blackout_On_B` | Kotthaus | The valley goes dark (BlackoutChanged) | Dark. Tools down. | same | 2.6 | 4 | yes, 150 s apart |
| 66 | `Velbert_Blackout_On_C` | Advisor | The valley goes dark (BlackoutChanged) | Hold the blackout. | same | 2.6 | 4 | yes, 150 s apart |
| 67 | `Velbert_Blackout_Off_A` | Kotthaus | The valley is lit again (BlackoutChanged) | Light. Back to work. | same | 3 | 4 | yes, 150 s apart |
| 68 | `Velbert_Blackout_Off_B` | Kotthaus | The valley is lit again (BlackoutChanged) | Lamps on. Who has my hammer? | same | 3.6 | 4 | yes, 150 s apart |
| 69 | `Velbert_Blackout_Off_C` | Kotthaus | The valley is lit again (BlackoutChanged) | We can see again. We go on. | same | 4 | 4 | yes, 150 s apart |
| 70 | `Velbert_Blackout_Long_A` | Kotthaus | Dark for 90 s and no flight announced, no tank left to repair (else RepairPaused) | It is still dark down here, Kommandant. Tanks do not repair themselves. | same | 5.7 | 3 | yes, 120 s apart |
| 71 | `Velbert_Blackout_Long_B` | Advisor | Dark for 90 s and no flight announced, no tank left to repair (else RepairPaused) | The mills stand still as long as it is dark. | same | 4.9 | 3 | yes, 120 s apart |
<!-- end spotter -->

## Guns, trucks, attacks

<!-- begin guns -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 72 | `Velbert_Guns_Near_A` | Advisor | The first player unit comes within 80 m of a howitzer; again after 150 s | Not the guns, Kommandant! If they stop shooting, he knows somebody is alive down here. | same | 6.6 | 1 | yes, 150 s apart |
| 73 | `Velbert_Guns_Near_B` | Advisor | The first player unit comes within 80 m of a howitzer; again after 150 s | Leave the guns alone. A dead base does not shoot back. | same | 5.2 | 1 | yes, 150 s apart |
| 74 | `Velbert_Guns_2` | Advisor | The guns leave the second place (GunsLeave, Number 2); by radio, no film | The guns are moving again. Their next place is close to ze third hill, so look before you drive. | The guns are moving again. Their next place is close to the third hill, so look before you drive. | 7.9 | 2 | once |
| 75 | `Velbert_Truck_Hint` | Advisor | Second ammunition truck departs, none destroyed yet | His shells come by truck, on the road in the north-west. A burnt truck makes his next salvo smaller. | same | 7.9 | 3 | once |
| 76 | `Velbert_Truck_Lost_A` | Advisor | An ammunition truck is destroyed | The truck is gone. His next salvo will be a small one. | same | 5.6 | 3 | yes, 45 s apart |
| 77 | `Velbert_Truck_Lost_B` | Magpie | An ammunition truck is destroyed | Батарея ждёт снаряды. А я вижу дым на дороге. | The battery is waiting for shells. And I see smoke on the road. | 6.3 | 3 | yes, 45 s apart |
| 78 | `Velbert_Truck_Lost_C` | Kotthaus | An ammunition truck is destroyed | That one burned longer than any of my halls. | same | 4.7 | 3 | yes, 45 s apart |
| 79 | `Velbert_Attack_1` | Advisor | Attack 1 departs | Shield is coming down from the north to ze first hill. Fight, but leave him something to find. | Shield is coming down from the north to the first hill. Fight, but leave him something to find. | 7.5 | 1 | once |
| 80 | `Velbert_Attack_2` | Advisor | Attack 2 departs | They are crossing ze north bridge, to the second hill. | They are crossing the north bridge, to the second hill. | 4.9 | 1 | once |
| 81 | `Velbert_Attack_3` | Advisor | Attack 3 departs | Heavy tanks on the north road, Kommandant. For the third hill he sends everything he has. | same | 6.9 | 1 | once |
| 82 | `Velbert_Attack_Again_A` | Advisor | A smaller attack follows on the same hill | They are coming up ze hill again. | They are coming up the hill again. | 3.9 | 1 | yes, 60 s apart |
| 83 | `Velbert_Attack_Again_B` | Advisor | A smaller attack follows on the same hill | Another attack, a smaller one. | same | 3.2 | 1 | yes, 60 s apart |
<!-- end guns -->

## The next hills

<!-- begin next -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 84 | `Velbert_Lie2_Go` | Kotthaus | Stage 3 begins (after GunsMove) | The second works is on the same panel, next switch. Put a few halls up first. | same | 7 | 2 | once |
| 85 | `Velbert_Forward_Base` | Advisor | Right after Lie2_Go | There is flat ground south of the second hill, Kommandant. Good for a forward base. | same | 6.6 | 2 | once |
| 86 | `Velbert_Bridge_Hint` | Advisor | 60 s into stage 3, broken bridge not mended | The next bridge has lost half its road. Mend it, or our tanks must take the long road to the third hill. | same | 8.9 | 3 | once |
| 87 | `Velbert_Lie3_Go` | Kotthaus | Stage 4 begins | One switch left. After this one I am out of steelworks. | same | 5.3 | 2 | once |
| 88 | `Velbert_Lie3_Road` | Advisor | Right after Lie3_Go | This hill stands beside his own road. He does not have far to come. | same | 6.2 | 2 | once |
| 89 | `Velbert_Kotthaus_1943` | Kotthaus | Stage 4, after the first salvo on lie 3, no attack on its way | I was proud of this switch, until I saw who had to work in Essen. This time I asked first. | same | 8.4 | 3 | once |
<!-- end next -->

## Workshop and HQ

<!-- begin home -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 90 | `Velbert_Mills_Attacked_A` | Kotthaus | A mill takes damage from units, not from a salvo | They are in the yard! Send somebody! | same | 4 | 1 | yes, 75 s apart |
| 91 | `Velbert_Mills_Attacked_B` | Advisor | A mill takes damage from units, not from a salvo | Shield is at ze mills, Kommandant! | Shield is at the mills, Kommandant! | 3.6 | 1 | yes, 75 s apart |
| 92 | `Velbert_Mill_Lost_A` | Kotthaus | A mill is destroyed, not the last one (MillLost) | We lost a mill, and what stood in it. | same | 4.7 | 1 | yes, 5 s apart |
| 93 | `Velbert_Mill_Lost_B` | Kotthaus | A mill is destroyed, not the last one (MillLost) | Two mills gone. The last one has a wooden roof, Kommandant. | same | 5.3 | 1 | yes, 5 s apart |
| 94 | `Velbert_HQ_Attacked_A` | Advisor | HQ takes damage | The HQ is under fire! | same | 3.2 | 1 | yes, 75 s apart |
| 95 | `Velbert_HQ_Attacked_B` | Advisor | HQ takes damage | They are shooting at our HQ, Kommandant! | same | 3.9 | 1 | yes, 75 s apart |
| 96 | `Velbert_TankRepaired_A` | Kotthaus | A repaired tank drives out of the yard, not the sixth | One of yours, Kommandant. It drives and it shoots. Do not ask about the heater. | same | 6.7 | 2 | yes, 60 s apart |
| 97 | `Velbert_TankRepaired_B` | Kotthaus | A repaired tank drives out of the yard, not the sixth | This one is a Panther. Be gentle with the gearbox. I was not. | same | 6 | 2 | yes, 60 s apart |
| 98 | `Velbert_TankRepaired_C` | Kotthaus | A repaired tank drives out of the yard, not the sixth | Another one out of the yard. Mind the wet paint. | same | 5 | 2 | yes, 60 s apart |
| 99 | `Velbert_TankRepaired_D` | Kotthaus | A repaired tank drives out of the yard, not the sixth | This one is ready. A few screws were left over. They always are. | same | 6 | 2 | yes, 60 s apart |
| 100 | `Velbert_RepairPaused_A` | Kotthaus | Dark for 90 s, no flight announced, a tank still in work (then instead of Blackout_Long) | There is an engine hanging from the crane, Kommandant. I can hear it, but I cannot see it. | same | 7.7 | 3 | yes, 240 s apart |
| 101 | `Velbert_RepairPaused_B` | Kotthaus | Dark for 90 s, no flight announced, a tank still in work (then instead of Blackout_Long) | My people play cards in the dark. Nobody wins, and nothing gets mended. | same | 6 | 3 | yes, 240 s apart |
| 102 | `Velbert_LastTank` | Kotthaus | The sixth repaired tank drives out of the yard (instead of TankRepaired) | That was the last one, Kommandant. What is left in the yard has no engine and a bad temper. | same | 8.1 | 2 | once |
<!-- end home -->

## Let them go home

<!-- begin column -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 103 | `Velbert_Column_Warning` | Advisor | The column is announced, 60 s before (ColumnAnnounced) | He sends people up ze third hill. Clear the marked road. Nobody shoots. | He sends people up the third hill. Clear the marked road. Nobody shoots. | 5.9 | 1 | once |
| 104 | `Velbert_Column_Dark` | Kotthaus | 10 s after Column_Warning, valley lit | Valley dark, please. And whoever smokes, not now. | same | 4.3 | 1 | once |
| 105 | `Velbert_Column_Magpie` | Magpie | 10 s after the film ColumnArrives | Я просил отпуск. Мне дали экскурсию. | I asked for leave. They gave me a sightseeing tour. | 5.2 | 3 | once |
| 106 | `Velbert_Column_Ride` | Magpie | The column is on north bridge 2 | Сверху эти холмы были красивее. | These hills looked better from above. | 3.8 | 3 | once |
| 107 | `Velbert_Clue_Light_A` | Advisor | Clue: the workshop is lit or was reported (ClueFound, WorkshopLit or WorkshopReported) | They have seen light in ze valley. Dark, now! | They have seen light in the valley. Dark, now! | 4.6 | 1 | yes, 15 s apart |
| 108 | `Velbert_Clue_Light_B` | Magpie | Clue: the workshop is lit or was reported (ClueFound, WorkshopLit or WorkshopReported) | Там, на западе. Для звезды низковато. | There, in the west. Rather low for a star. | 4.8 | 1 | yes, 15 s apart |
| 109 | `Velbert_Clue_Light_C` | Kotthaus | Clue: the workshop is lit or was reported (ClueFound, WorkshopLit or WorkshopReported) | That was one of my lamps. Put it out! | same | 4.7 | 1 | yes, 15 s apart |
| 110 | `Velbert_Clue_Seen_A` | Advisor | Clue: a unit beside the road was seen (ClueFound, UnitSeen) | They have seen one of our units. Back, away from the road! | same | 5.6 | 1 | yes, 9 s apart |
| 111 | `Velbert_Clue_Seen_B` | Magpie | Clue: a unit beside the road was seen (ClueFound, UnitSeen) | Там кто-то стоит. Запишите. | Somebody is standing over there. Write that down. | 4.5 | 1 | yes, 9 s apart |
| 112 | `Velbert_Clue_Two` | Advisor | Two clues found, one more breaks the lie | One more mistake and he knows. Keep ze road clear, the valley dark. | One more mistake and he knows. Keep the road clear, the valley dark. | 5.9 | 1 | once |
| 113 | `Velbert_Hill_1` | Magpie | The column stops on lie 3 (+4 s), fewer than three clues | Эта стена из парусины. И эта тоже. | This wall is made of canvas. This one too. | 4.8 | 1 | once |
| 114 | `Velbert_Hill_2` | Kotthaus | Right after Hill_1 | He is touching it. He has his hand on my wall. | same | 5.3 | 1 | once |
| 115 | `Velbert_Hill_3` | Magpie | Right after Hill_2 | Пишите: база уничтожена, живых нет. Про парусину не надо. Я хочу домой. | Write: base destroyed, nobody alive. Leave out the canvas. I want to go home. | 6.6 | 1 | once |
| 116 | `Velbert_Column_Leaves` | Advisor | The column has turned round and is on its way to the east edge (+8 s) | They are going home, Kommandant. Stay off ze road, and do not wave. | They are going home, Kommandant. Stay off the road, and do not wave. | 5.9 | 2 | once |
<!-- end column -->

## The lie is broken

<!-- begin broken -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 117 | `Velbert_Hold_Go` | Advisor | Film LieBreaks over or skipped (+1 s) | His whole division is coming for the mills. Hold them until our tanks are out. | same | 6.6 | 1 | once |
| 118 | `Velbert_Hold_Three` | Kotthaus | Three minutes left | Three minutes. The first ones have engines again. | same | 4.3 | 1 | once |
| 119 | `Velbert_Hold_One` | Kotthaus | One minute left | One minute. Somebody open the yard gate! | same | 4 | 1 | once |
<!-- end broken -->

## Side targets

<!-- begin side -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 120 | `Velbert_Post_Hint` | Advisor | Second flight over, observation post not taken | Shield has a tower in the south-east. From up there we could follow his plane much earlier. | same | 7.2 | 3 | once |
| 121 | `Velbert_Post_Taken` | Advisor | Observation post taken | The tower is ours. Now we know his course before he is in the air. | same | 6.6 | 2 | once |
| 122 | `Velbert_Photos_1` | Advisor | 10 s after Post_Taken | There are photographs on the wall, taken at night, from the air. The same hill, once a year. | same | 7.5 | 3 | once |
| 123 | `Velbert_Photos_2` | Advisor | Right after Photos_1 | The oldest is from 1961. Nobody was here in 1961. | same | 4.9 | 3 | once |
| 124 | `Velbert_Dud` | Kotthaus | A player unit reaches the bomb graveyard | Somebody painted an address on this one. Essen. It is still on its way. | same | 6.4 | 3 | once |
<!-- end side -->

## The fire baskets

<!-- begin death -->
| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |
|---|---|---|---|---|---|---|---|---|
| 125 | `Velbert_Basket_Hint` | Kotthaus | 70 s after lie 1 was lit, first attack not yet at the ramp | Light a fire basket, and he shoots at that first. But beside it lies a canister from 1945. Not ours. | same | 8.4 | 2 | once |
| 126 | `Velbert_Basket_Lit_A` | Kotthaus | A fire basket is lit | The basket burns. Now stay away from it. | same | 4.3 | 2 | yes, 20 s apart |
| 127 | `Velbert_Basket_Lit_B` | Kotthaus | A fire basket is lit | That is brighter than all my halls. Out of the field, please. | same | 5.7 | 2 | yes, 20 s apart |
| 128 | `Velbert_Basket_Lit_C` | Advisor | A fire basket is lit | The basket is lit. Infantry, away from ze field. | The basket is lit. Infantry, away from the field. | 4.6 | 2 | yes, 20 s apart |
| 129 | `Velbert_Death_Again_A` | Advisor | The second and the third canister are torn open (OnDeathFreed) | It is out again! Keep our infantry back! | same | 4.2 | 1 | yes, 20 s apart |
| 130 | `Velbert_Death_Again_B` | Kotthaus | The second and the third canister are torn open (OnDeathFreed) | And that was the last one. Two minutes, then it is dead. | same | 5.7 | 1 | yes, 20 s apart |
| 131 | `Velbert_Death_Dry_A` | Advisor | A growth has dried out | It has dried up. The way is free. | same | 4.2 | 3 | yes, 20 s apart |
| 132 | `Velbert_Death_Dry_B` | Kotthaus | A growth has dried out | It is dry. Do not kick it. | same | 4 | 3 | yes, 20 s apart |
<!-- end death -->

## How to say it

Lines that are not here are plain.

<!-- begin tone -->
| Line | Say it |
|---|---|
| `Velbert_Open_Lamp` | low, she is enjoying this |
| `Velbert_Open_Magpie` | routine, bored |
| `Velbert_Open_Works` | dry |
| `Velbert_Open_1941` | plain |
| `Velbert_Open_Cause` | plain and slow, no pride, no music |
| `Velbert_Open_Workshop` | plain |
| `Velbert_Open_Bunker` | dry |
| `Velbert_Fall_1` | satisfied |
| `Velbert_Fall_2` | tired |
| `Velbert_Fall_3` | he already knows who that will be |
| `Velbert_Guns_1` | relieved |
| `Velbert_Column_Hold` | very calm |
| `Velbert_Break_Clue` | loud, the first time in the mission |
| `Velbert_Break_Guns` | loud, the first time in the mission |
| `Velbert_Break_Shot` | loud, the first time in the mission |
| `Velbert_Break_Light` | loud, the first time in the mission |
| `Velbert_Break_Seen` | loud, the first time in the mission |
| `Velbert_Break_Workshop` | already shouting orders to others |
| `Velbert_Win_Held` | quiet, she smiles |
| `Velbert_Win_Hard` | out of breath, not triumphant |
| `Velbert_Lose_HQ` | controlled |
| `Velbert_Lose_Mills` | very quiet |
| `Velbert_Death_First` | alarmed |
| `Velbert_Bunker_Taken` | matter of fact; she did not like it |
| `Velbert_Kotthaus_1943` | plain, no self-pity |
| `Velbert_TankRepaired_A` | dry, wiping her hands |
| `Velbert_TankRepaired_B` | dry, wiping her hands |
| `Velbert_TankRepaired_C` | dry, wiping her hands |
| `Velbert_TankRepaired_D` | dry, wiping her hands |
| `Velbert_Column_Magpie` | to his driver |
| `Velbert_Hill_1` | slow; he understands |
| `Velbert_Hill_2` | whispers |
| `Velbert_Hill_3` | tired; after a pause |
| `Velbert_Photos_1` | puzzled |
| `Velbert_Photos_2` | puzzled; no answer |
| `Velbert_Dud` | quiet |
<!-- end tone -->

## Recording

Only after the owner's OK. Import each recording over the silent sound of the same name in
`/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Velbert/`; nothing in the mission has to change. Then run `build_cinema.py` again: it takes over the real lengths
and stretches the film shots.

<!-- begin sheet -->
| Speaker | Lines | Minutes | Recorded |
|---|---|---|---|
| Advisor | 60 | 5.6 | 0 |
| Kotthaus | 66 | 5.9 | 0 |
| Magpie | 29 | 2.4 | 0 |
<!-- end sheet -->
