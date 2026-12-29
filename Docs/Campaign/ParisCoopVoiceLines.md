# Paris co-op: voice lines

Written 2026-12-24. Nothing is recorded and the owner has not picked or approved any line. Films:
[ParisCoopCinematics.md](ParisCoopCinematics.md).

- Data: `Source/Tools/ParisMap/cinema/lines.json`. Edit the text there, then run `build_cinema.py`: it rewrites the tables here.
- Stage titles, descriptions and live texts: `Source/Tools/ParisMap/cinema/stages.json`.

## Speakers

| Speaker | Portrait | Language and style |
|---|---|---|
| Advisor | `GermanAnnouncer` | English, plain. "ze/zis/zat" on about one in four th-words, never two in a row, never as the first word. |
| Burrower | `GermanScavengers`, transcript speaker "Burrower" | English, no accent spelling, dry. The same voice as the Berlin Burrowers. |
| Harvest crew | `SovietHazmat`, transcript speaker "Harvest crew" | Russian radio, English subtitle. They talk to each other, never to the player. |

What the advisor may know: the Purple Death is alive and Harvest kept it asleep. He never says where it came from, never uses
the word Phytophage, and never links it to Radixite.

## Play rules

- **Priority:** 1 stops the line that is playing, 2 goes to the front of the queue, 3 to the back, 4 is dropped when anything is
  playing or queued. The portrait queue is first in, first out today, so the mission has to add this.
- **Repeat:** "once" = once per match. A time = the shortest gap before the same group plays again. "per nest" = one line each
  time it happens.
- **Variants** (`_A`, `_B`, `_C`) are played in turn. In a "once" group there is only one text.
- No line starts during a film. Lines that are more than 10 s late are dropped, except priority 1.
- When the hold passes a threshold, the hold line comes first and the nest warning follows it.
- The first nest has no `NestOpen` line: the film tells it.
- `Swallowed_..._B` only plays when the players held the crown, because clearing gives it back to the last holder.

## Film lines

<!-- begin films -->
| Id | Line | Speaker (portrait) | Film | Spoken text | Subtitle | s |
|---|---|---|---|---|---|---|
| 109 | `Paris_Open_City` | Advisor (`GermanAnnouncer`) | Opening, shot 2 | This is Paris, Kommandant. No atom bomb ever fell here. Und still ze city is dead. | This is Paris, Kommandant. No atom bomb ever fell here. And still the city is dead. | 6.9 |
| 110 | `Paris_Open_Tower` | Advisor (`GermanAnnouncer`) | Opening, shot 3 | Nobody bombed ze Tower either. The ground sank under one leg, und the top broke off across the river. Our tanks can drive over it. | Nobody bombed the Tower either. The ground sank under one leg, and the top broke off across the river. Our tanks can drive over it. | 9.8 |
| 111 | `Paris_Open_Arc` | Advisor (`GermanAnnouncer`) | Opening, shot 4 | Harvest holds three stations in the city. One is at the Arc de Triomphe. | Harvest holds three stations in the city. One is at the Arc de Triomphe. | 6.2 |
| 112 | `Paris_Open_Invalides` | Advisor (`GermanAnnouncer`) | Opening, shot 5 | One is at Les Invalides, und ze third is at the Tower. On the radio they call them crowns. | One is at Les Invalides, and the third is at the Tower. On the radio they call them crowns. | 7.9 |
| 113 | `Paris_Open_Harvest` | Advisor (`GermanAnnouncer`) | Opening, shot 6 | We do not know what a crown does. We only know zat Harvest guards them day und night. | We do not know what a crown does. We only know that Harvest guards them day and night. | 7.5 |
| 114 | `Paris_Open_Bridge` | Advisor (`GermanAnnouncer`) | Opening, shot 7 | Your partner lands on the other bank. Ze bridge between you is cracked. It holds infantry, team weapons und light tanks, nothing heavier. | Your partner lands on the other bank. The bridge between you is cracked. It holds infantry, team weapons and light tanks, nothing heavier. | 9.2 |
| 115 | `Paris_Turn_Radio` | Harvest crew (`SovietHazmat`) | TurnArc / TurnInvalides / TurnTower, shot 1 | [panicked] Пломбу сорвало! Оно идёт наверх! Всем покинуть станцию! Бегом! | The seal is gone! It's coming up! Everyone, leave the station! Run! | 5.9 |
| 116 | `Paris_Turn_Advisor` | Advisor (`GermanAnnouncer`) | TurnArc / TurnInvalides / TurnTower, shot 2 | So zat is what the crowns were for. They kept the Purple Death asleep under ze city. Und we switched them off. | So that is what the crowns were for. They kept the Purple Death asleep under the city. And we switched them off. | 8.9 |
| 117 | `Paris_Break_Radio` | Harvest crew (`SovietHazmat`) | Break, shot 1 | [shouting] Всем экипажам: оставить Париж. Повторяю, оставить Париж. Оно под Башней. | All crews, leave Paris. I repeat, leave Paris. It is under the Tower. | 6.3 |
| 118 | `Paris_Break_Running` | Advisor (`GermanAnnouncer`) | Break, shot 2 | Harvest is running, Kommandant. But not from us. | Harvest is running, Kommandant. But not from us. | 4.2 |
| 119 | `Paris_Break_Mother` | Advisor (`GermanAnnouncer`) | Break, shot 3 | This is ze mother nest. All the others grew out of it. | This is the mother nest. All the others grew out of it. | 5.6 |
| 120 | `Paris_Win_Dead` | Advisor (`GermanAnnouncer`) | Victory, shot 1 | It is dead, Kommandant. The growth is drying out in ze whole city. | It is dead, Kommandant. The growth is drying out in the whole city. | 5.9 |
| 121 | `Paris_Win_Kept` | Advisor (`GermanAnnouncer`) | Victory, shot 2 | Harvest had thirty years to kill this thing. Und they kept it instead. | Harvest had thirty years to kill this thing. And they kept it instead. | 5.9 |
| 122 | `Paris_Lose_South` | Advisor (`GermanAnnouncer`) | DefeatSouth, shot 1 | The HQ on ze south bank is gone. We cannot hold Paris with one base. All units, pull out. | The HQ on the south bank is gone. We cannot hold Paris with one base. All units, pull out. | 7.9 |
| 123 | `Paris_Lose_North` | Advisor (`GermanAnnouncer`) | DefeatNorth, shot 1 | The HQ on ze north bank is gone. We cannot hold Paris with one base. All units, pull out. | The HQ on the north bank is gone. We cannot hold Paris with one base. All units, pull out. | 7.9 |
<!-- end films -->

## Start and crowns

<!-- begin start -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 1 | `Paris_Orders` | Opening film over or skipped (+2 s). | Set up your base, Kommandant. Then take ze crown on your bank. Harvest will not wait long. | Set up your base, Kommandant. Then take the crown on your bank. Harvest will not wait long. | 7.2 | 2 | once |
| 2 | `Paris_Taken_Arc_A` | Crown Arc de Triomphe captured by either player, or given back to the players after clearing it. | The Arc de Triomphe is ours. | same | 3.6 | 2 | 30 s |
| 3 | `Paris_Taken_Arc_B` | Crown Arc de Triomphe captured by either player, or given back to the players after clearing it. | We have the Arc, Kommandant. | same | 3.2 | 2 | 30 s |
| 4 | `Paris_Taken_Invalides_A` | Crown Les Invalides captured by either player, or given back to the players after clearing it. | Les Invalides is in our hands. | same | 3.6 | 2 | 30 s |
| 5 | `Paris_Taken_Invalides_B` | Crown Les Invalides captured by either player, or given back to the players after clearing it. | We hold ze court at Les Invalides. | We hold the court at Les Invalides. | 3.9 | 2 | 30 s |
| 6 | `Paris_Taken_Tower_A` | Crown Tower captured by either player, or given back to the players after clearing it. | We have the Tower, Kommandant. What is left of it. | same | 4.9 | 2 | 30 s |
| 7 | `Paris_Taken_Tower_B` | Crown Tower captured by either player, or given back to the players after clearing it. | The Tower is ours. | same | 2.9 | 2 | 30 s |
| 8 | `Paris_Lost_Arc_A` | Crown Arc de Triomphe captured by the Soviets. | We lost the Arc de Triomphe. | same | 3.6 | 2 | 30 s |
| 9 | `Paris_Lost_Arc_B` | Crown Arc de Triomphe captured by the Soviets. | Harvest is back at the Arc. | same | 3.6 | 2 | 30 s |
| 10 | `Paris_Lost_Invalides_A` | Crown Les Invalides captured by the Soviets. | We lost Les Invalides. | same | 2.9 | 2 | 30 s |
| 11 | `Paris_Lost_Invalides_B` | Crown Les Invalides captured by the Soviets. | Harvest has retaken ze court at Les Invalides. | Harvest has retaken the court at Les Invalides. | 4.2 | 2 | 30 s |
| 12 | `Paris_Lost_Tower_A` | Crown Tower captured by the Soviets. | We lost the Tower. | same | 2.9 | 2 | 30 s |
| 13 | `Paris_Lost_Tower_B` | Crown Tower captured by the Soviets. | Harvest holds the Tower again. | same | 3.2 | 2 | 30 s |
| 14 | `Paris_Contested_Arc_A` | Enemy inside the circle of a player-held Arc de Triomphe for 2 s. | Harvest troops at the Arc! They want the crown back. | same | 4.9 | 2 | 75 s |
| 15 | `Paris_Contested_Arc_B` | Enemy inside the circle of a player-held Arc de Triomphe for 2 s. | The Arc is under attack, Kommandant. | same | 3.6 | 2 | 75 s |
| 16 | `Paris_Contested_Invalides_A` | Enemy inside the circle of a player-held Les Invalides for 2 s. | Harvest is inside ze court at Les Invalides! | Harvest is inside the court at Les Invalides! | 4.2 | 2 | 75 s |
| 17 | `Paris_Contested_Invalides_B` | Enemy inside the circle of a player-held Les Invalides for 2 s. | Les Invalides is under attack, Kommandant. | same | 3.6 | 2 | 75 s |
| 18 | `Paris_Contested_Tower_A` | Enemy inside the circle of a player-held Tower for 2 s. | Enemy units at the Tower crossing! | same | 3.6 | 2 | 75 s |
| 19 | `Paris_Contested_Tower_B` | Enemy inside the circle of a player-held Tower for 2 s. | The Tower is under attack, Kommandant. | same | 3.6 | 2 | 75 s |
| 20 | `Paris_Swallowed_Arc_A` | Growth covers more than half of the Arc de Triomphe circle. | The growth has covered the Arc. Nobody holds it now. | same | 4.9 | 2 | 90 s |
| 21 | `Paris_Swallowed_Arc_B` | Growth covers more than half of the Arc de Triomphe circle. | We cannot use the Arc while it is under ze growth. Clear it. | We cannot use the Arc while it is under the growth. Clear it. | 5.9 | 2 | 90 s |
| 22 | `Paris_Swallowed_Invalides_A` | Growth covers more than half of the Les Invalides circle. | The growth is all over Les Invalides. Nobody holds it now. | same | 5.2 | 2 | 90 s |
| 23 | `Paris_Swallowed_Invalides_B` | Growth covers more than half of the Les Invalides circle. | The court at Les Invalides is under the growth. Clear it. | same | 5.2 | 2 | 90 s |
| 24 | `Paris_Swallowed_Tower_A` | Growth covers more than half of the Tower circle. | The growth has covered the Tower crossing. Nobody holds it now. | same | 5.2 | 2 | 90 s |
| 25 | `Paris_Swallowed_Tower_B` | Growth covers more than half of the Tower circle. | We cannot use ze Tower crown while it is under the growth. Clear it. | We cannot use the Tower crown while it is under the growth. Clear it. | 6.2 | 2 | 90 s |
<!-- end start -->

## Gifts

<!-- begin gifts -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 26 | `Paris_Gift_Tower` | First time the players hold the Tower (after Taken). | From up there you both see everything that moves around the Tower. | same | 5.6 | 3 | once |
| 27 | `Paris_Gift_Arc` | First time the players hold the Arc (after Taken). | The Arc gives each of you one artillery strike every three minutes. It reaches everything we can see. | same | 7.5 | 3 | once |
| 28 | `Paris_Gift_Invalides` | First time the players hold Les Invalides (after Taken). | Send your damaged units to Les Invalides. Near ze court they heal und get repaired, as long as nobody shoots at them. | Send your damaged units to Les Invalides. Near the court they heal and get repaired, as long as nobody shoots at them. | 8.9 | 3 | once |
| 29 | `Paris_Gift_StrikeReady_A` | Arc strike recharged; not the first charge. *Heard by: owner of the strike.* | The artillery is ready again, Kommandant. | same | 3.6 | 4 | 170 s |
| 30 | `Paris_Gift_StrikeReady_B` | Arc strike recharged; not the first charge. *Heard by: owner of the strike.* | Ready to fire. Give us a target. | same | 3.9 | 4 | 170 s |
<!-- end gifts -->

## The Soviet hold

At 0% the break film plays, so there is no line for it.

<!-- begin hold -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 31 | `Paris_Hold_Two` | Players hold two crowns for the first time. | Two crowns, Kommandant. Harvest is losing its hold on ze city. Now keep them. | Two crowns, Kommandant. Harvest is losing its hold on the city. Now keep them. | 6.2 | 2 | once |
| 32 | `Paris_Hold_Three_A` | Players hold all three crowns. | All three crowns. Now it goes twice as fast. | same | 4.6 | 3 | 180 s |
| 33 | `Paris_Hold_Three_B` | Players hold all three crowns. | All three are ours. This is ze fastest way. | All three are ours. This is the fastest way. | 4.6 | 3 | 180 s |
| 34 | `Paris_Hold_Stopped_A` | Players drop below two crowns after holding two. | We need two crowns, Kommandant. With one, Harvest just waits. | same | 4.9 | 2 | 120 s |
| 35 | `Paris_Hold_Stopped_B` | Players drop below two crowns after holding two. | Only one crown left. Take the next one. | same | 4.2 | 2 | 120 s |
| 36 | `Paris_Hold_75` | Soviet hold passes 75%. | Their hold is down to three quarters. It is working, Kommandant. | same | 5.2 | 1 | once |
| 37 | `Paris_Hold_50` | Soviet hold passes 50%. | Half of their hold is gone. Get ready for the next nest. | same | 5.6 | 1 | once |
| 38 | `Paris_Hold_25` | Soviet hold passes 25%. | One quarter left. They do not have much more to send. | same | 5.2 | 1 | once |
| 70 | `Paris_SovietHQDown` | Soviet HQ destroyed. | Their HQ is gone, Kommandant! Harvest gets no new troops now, und their hold on ze city just dropped. | Their HQ is gone, Kommandant! Harvest gets no new troops now, and their hold on the city just dropped. | 7.9 | 1 | once |
<!-- end hold -->

## Nests and the turn

<!-- begin nests -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 39 | `Paris_NestWarning_Arc_A` | WarnNest at the Arc de Triomphe entrance, 30 s before the burst. | The ground is shaking west of ze Arc! Get your men away from the shaft! | The ground is shaking west of the Arc! Get your men away from the shaft! | 6.6 | 1 | per nest |
| 40 | `Paris_NestWarning_Arc_B` | WarnNest at the Arc de Triomphe entrance, 30 s before the burst. | Something is moving under the Arc. The shaft in the west, stay clear of it! | same | 6.6 | 1 | per nest |
| 41 | `Paris_NestWarning_Invalides_A` | WarnNest at the Les Invalides entrance, 30 s before the burst. | The ground is shaking west of Les Invalides! Get your men away from the shaft! | same | 6.6 | 1 | per nest |
| 42 | `Paris_NestWarning_Invalides_B` | WarnNest at the Les Invalides entrance, 30 s before the burst. | Something is moving under Les Invalides. Stay clear of ze shaft in the west! | Something is moving under Les Invalides. Stay clear of the shaft in the west! | 6.2 | 1 | per nest |
| 43 | `Paris_NestWarning_Tower_A` | WarnNest at the Tower entrance, 30 s before the burst. | The ground is shaking behind the Tower! Get your men away from ze shaft! | The ground is shaking behind the Tower! Get your men away from the shaft! | 6.2 | 1 | per nest |
| 44 | `Paris_NestWarning_Tower_B` | WarnNest at the Tower entrance, 30 s before the burst. | Something is moving under the Tower. The shaft on the west side, stay clear of it! | same | 6.9 | 1 | per nest |
| 45 | `Paris_NestOpen_Arc_A` | Second or third nest bursts at Arc de Triomphe (the first one has the film). | A nest has opened by ze Arc! | A nest has opened by the Arc! | 3.9 | 1 | per nest |
| 46 | `Paris_NestOpen_Arc_B` | Second or third nest bursts at Arc de Triomphe (the first one has the film). | It is out! West of the Arc, und it is spreading! | It is out! West of the Arc, and it is spreading! | 5.2 | 1 | per nest |
| 47 | `Paris_NestOpen_Invalides_A` | Second or third nest bursts at Les Invalides (the first one has the film). | A nest has opened by Les Invalides! | same | 3.9 | 1 | per nest |
| 48 | `Paris_NestOpen_Invalides_B` | Second or third nest bursts at Les Invalides (the first one has the film). | It is out! West of Les Invalides, und it is spreading! | It is out! West of Les Invalides, and it is spreading! | 5.2 | 1 | per nest |
| 49 | `Paris_NestOpen_Tower_A` | Second or third nest bursts at Tower (the first one has the film). | A nest has opened behind the Tower! | same | 3.9 | 1 | per nest |
| 50 | `Paris_NestOpen_Tower_B` | Second or third nest bursts at Tower (the first one has the film). | It is out! Behind ze Tower, und it is spreading! | It is out! Behind the Tower, and it is spreading! | 4.9 | 1 | per nest |
| 51 | `Paris_Turn_Decision` | Turn film over or skipped (+3 s). | If we stop, Harvest takes the crowns back. If we go on, more of it wakes up. We go on, und we kill it. | If we stop, Harvest takes the crowns back. If we go on, more of it wakes up. We go on, and we kill it. | 9.5 | 2 | once |
| 52 | `Paris_Nest_HowTo` | 20 s after the turn film, no nest killed yet; and when a player's units hurt a nest with two or more roots, to that player: once per nest, again after 25 s if no root fell. | Shells und fire push it back. If ze nest has roots, cut them first, then kill it. | Shells and fire push it back. If the nest has roots, cut them first, then kill it. | 7.2 | 2, first among these, waits up to 30 s | 25 s, at most 4 per player |
| 53 | `Paris_GrowthNear_Arc_A` | Growth front within 15 m of the Arc de Triomphe circle, crown not swallowed. | The growth is close to ze Arc. Stop it, or we lose the crown. | The growth is close to the Arc. Stop it, or we lose the crown. | 6.2 | 2 | 120 s |
| 54 | `Paris_GrowthNear_Arc_B` | Growth front within 15 m of the Arc de Triomphe circle, crown not swallowed. | The growth is coming up to the Arc, Kommandant. | same | 4.6 | 2 | 120 s |
| 55 | `Paris_GrowthNear_Invalides_A` | Growth front within 15 m of the Les Invalides circle, crown not swallowed. | The growth is close to Les Invalides. Stop it, or we lose the crown. | same | 6.2 | 2 | 120 s |
| 56 | `Paris_GrowthNear_Invalides_B` | Growth front within 15 m of the Les Invalides circle, crown not swallowed. | The growth is at the walls of Les Invalides. | same | 4.6 | 2 | 120 s |
| 57 | `Paris_GrowthNear_Tower_A` | Growth front within 15 m of the Tower circle, crown not swallowed. | The growth is close to ze Tower crown. Stop it, or we lose the crossing. | The growth is close to the Tower crown. Stop it, or we lose the crossing. | 6.6 | 2 | 120 s |
| 58 | `Paris_GrowthNear_Tower_B` | Growth front within 15 m of the Tower circle, crown not swallowed. | The growth is under the Tower, Kommandant. | same | 3.9 | 2 | 120 s |
| 64 | `Paris_NestDead_Arc_A` | Nest at Arc de Triomphe destroyed. | The nest by the Arc is dead. It will not come back. | same | 5.6 | 2 | per nest |
| 65 | `Paris_NestDead_Arc_B` | Nest at Arc de Triomphe destroyed. | We killed the nest at the Arc. | same | 3.9 | 2 | per nest |
| 66 | `Paris_NestDead_Invalides_A` | Nest at Les Invalides destroyed. | The nest by Les Invalides is dead. It will not come back. | same | 5.6 | 2 | per nest |
| 67 | `Paris_NestDead_Invalides_B` | Nest at Les Invalides destroyed. | We killed ze nest at Les Invalides. | We killed the nest at Les Invalides. | 3.9 | 2 | per nest |
| 68 | `Paris_NestDead_Tower_A` | Nest at Tower destroyed. | The nest behind ze Tower is dead. It will not come back. | The nest behind the Tower is dead. It will not come back. | 5.6 | 2 | per nest |
| 69 | `Paris_NestDead_Tower_B` | Nest at Tower destroyed. | We killed the nest at the Tower. | same | 3.9 | 2 | per nest |
<!-- end nests -->

## The growth

<!-- begin growth -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 59 | `Paris_FirstInfantryLost` | First player infantry unit dies in the growth. | It killed them in seconds! Keep your infantry out of ze growth, Kommandant. | It killed them in seconds! Keep your infantry out of the growth, Kommandant. | 5.9 | 1 | once |
| 60 | `Paris_Hazmat_Have` | After FirstInfantryLost, a player can train or has hazmat infantry. | Hazmat squads can walk through it. Send those in first. | same | 4.9 | 3 | once |
| 61 | `Paris_Hazmat_None` | After FirstInfantryLost, nobody has hazmat infantry. | We have no suits for this. Leave ze growth to the tanks und the guns. | We have no suits for this. Leave the growth to the tanks and the guns. | 6.6 | 3 | once |
| 62 | `Paris_GrowthOnTanks` | First player vehicle damaged by the growth for 5 s. | It eats armour too, only slower. Do not park in it. | same | 5.2 | 3 | once |
| 63 | `Paris_HarvestLosesPost` | Growth kills three Soviet squads or swallows a Soviet crown. | **Harvest crew.** [nervous] Вторая корона, ответьте. Вторая корона? ...Вычёркиваю. | Crown Two, answer. Crown Two? ... Crossing it off. | 4.5 | 4 | once |
<!-- end growth -->

## The partner and the bridge

<!-- begin partner -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 71 | `Paris_Help_South_A` | Soviets damage the south-bank HQ or three of its buildings within 10 s. *Heard by: player on the north bank.* | Your partner's base on ze south bank is under attack. Send something fast over the bridge. | Your partner's base on the south bank is under attack. Send something fast over the bridge. | 6.9 | 1 | 90 s |
| 72 | `Paris_Help_South_B` | Soviets damage the south-bank HQ or three of its buildings within 10 s. *Heard by: player on the north bank.* | They are hitting the south bank base! Light tanks can cross at the Concorde. | same | 6.2 | 1 | 90 s |
| 73 | `Paris_HelpLast_South` | South-bank HQ below 35% health. | The south bank HQ will not last much longer. If it falls, we lose the whole city. | same | 7.2 | 1 | 120 s |
| 74 | `Paris_Help_North_A` | Soviets damage the north-bank HQ or three of its buildings within 10 s. *Heard by: player on the south bank.* | Your partner's base on ze north bank is under attack. Send something fast over the bridge. | Your partner's base on the north bank is under attack. Send something fast over the bridge. | 6.9 | 1 | 90 s |
| 75 | `Paris_Help_North_B` | Soviets damage the north-bank HQ or three of its buildings within 10 s. *Heard by: player on the south bank.* | They are hitting the north bank base! Light tanks can cross at the Concorde. | same | 6.2 | 1 | 90 s |
| 76 | `Paris_HelpLast_North` | North-bank HQ below 35% health. | The north bank HQ will not last much longer. If it falls, we lose the whole city. | same | 7.2 | 1 | 120 s |
| 77 | `Paris_Concorde_A` | Player orders a medium or heavy vehicle to a point whose shortest way is the Concorde bridge. *Heard by: player who gave the order.* | That is too heavy for ze Concorde bridge. It has to go round by the Tower. | That is too heavy for the Concorde bridge. It has to go round by the Tower. | 6.9 | 3 | 120 s |
| 78 | `Paris_Concorde_B` | Player orders a medium or heavy vehicle to a point whose shortest way is the Concorde bridge. *Heard by: player who gave the order.* | The bridge holds light tanks, nothing more. Send the heavy ones over the Tower. | same | 6.2 | 3 | 120 s |
<!-- end partner -->

## The last metro

<!-- begin metro -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 79 | `Paris_Metro_Call1` | 2:00 after the opening, station not found. | **Burrower.** Hello? Is somebody up there? This is the metro. We have a small delay. | same | 6.9 | 3 | once |
| 80 | `Paris_Metro_Advisor` | After Metro_Call1. | Somebody is alive under ze city, Kommandant. Search the river walls with infantry. | Somebody is alive under the city, Kommandant. Search the river walls with infantry. | 5.9 | 3 | once |
| 81 | `Paris_Metro_Call2` | 6:00 after the opening, station not found. | **Burrower.** The metro again. The door is still stuck. We are not going anywhere. | same | 6.5 | 4 | once |
| 82 | `Paris_Metro_Call3` | 45 s after the turn film, station not found. | **Burrower.** Something is scratching at our wall. It is not the rats. We ate the rats. | same | 7.3 | 2 | once |
| 83 | `Paris_Metro_Near` | Player unit within 25 m of the station. | **Burrower.** I hear boots. Please say something that is not Russian. | same | 5.4 | 2 | once |
| 84 | `Paris_Metro_Hold` | Player infantry starts the 20 s hold at the entrance. | **Burrower.** Good, you are real. Twenty seconds for the door. We only had thirty years to fix it. | same | 8.1 | 1 | once |
| 85 | `Paris_Metro_Contested_A` | Enemy at the entrance during the hold. | **Burrower.** Is that shooting? Then the door stays shut for now. | same | 5.4 | 3 | 30 s |
| 86 | `Paris_Metro_Contested_B` | Enemy at the entrance during the hold. | **Burrower.** We can wait. We are good at it. | same | 4.6 | 3 | 30 s |
| 87 | `Paris_Metro_FreedEarly` | Burrowers freed before the first nest. | **Burrower.** Thank you. One thing about those Soviet seals. They are not there to keep you out. | same | 7.7 | 1 | once |
| 88 | `Paris_Metro_FreedLate` | Burrowers freed after the first nest. | **Burrower.** Thank you. I see you have met our neighbour. Thirty years, and it never paid rent. | same | 7.7 | 1 | once |
| 89 | `Paris_Metro_Who` | 8 s after the Burrowers are freed. | **Burrower.** Some of us are French, some are German. After thirty years down there, nobody asks. | same | 7.3 | 4 | once |
| 90 | `Paris_Metro_LastCall` | Second nest warning, station not freed. | **Burrower.** The wall is coming in. Do not send anybody down here now. | same | 6.2 | 1 | once |
| 91 | `Paris_Metro_Lost` | Second nest bursts, station not freed. | The metro does not answer any more. We were too late for zem. | The metro does not answer any more. We were too late for them. | 5.9 | 2 | once |
| 92 | `Paris_Metro_MotherNest` | Break film over, Burrowers alive. | **Burrower.** So that is what we heard breathing under the Tower. We always said it was the pipes. | same | 8.1 | 4 | once |
<!-- end metro -->

## The finale

<!-- begin finale -->
| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |
|---|---|---|---|---|---|---|---|
| 93 | `Paris_Arteries_3` | Break film over, three arteries alive. | Three arteries feed the mother nest. Cut zem all, or nothing can hurt it. | Three arteries feed the mother nest. Cut them all, or nothing can hurt it. | 6.2 | 1 | once |
| 94 | `Paris_Arteries_2` | Break film over, two arteries alive. | Two arteries still feed the mother nest. Cut zem both, or nothing can hurt it. | Two arteries still feed the mother nest. Cut them both, or nothing can hurt it. | 6.6 | 1 | once |
| 95 | `Paris_Arteries_1` | Break film over, one artery alive. | One artery still feeds ze mother nest. Cut it, or nothing can hurt the thing. | One artery still feeds the mother nest. Cut it, or nothing can hurt the thing. | 6.6 | 1 | once |
| 96 | `Paris_Arteries_0` | Break film over, no artery alive. | You killed every nest, so nothing feeds it now. Go for ze mother nest, Kommandant. | You killed every nest, so nothing feeds it now. Go for the mother nest, Kommandant. | 6.6 | 1 | once |
| 97 | `Paris_Artery_Where` | 15 s after Arteries_1/2/3, no artery hit yet. | Look for ze thick, soft part, halfway along the artery. Shoot there. | Look for the thick, soft part, halfway along the artery. Shoot there. | 5.6 | 2 | once |
| 98 | `Paris_ArteryCut_Arc` | Artery from the Arc cut, others still alive. | The artery from ze Arc is cut. | The artery from the Arc is cut. | 3.9 | 2 | once |
| 99 | `Paris_ArteryCut_Invalides` | Artery from Les Invalides cut, others still alive. | The artery from Les Invalides is cut. | same | 3.9 | 2 | once |
| 100 | `Paris_ArteryCut_Tower` | Artery behind the Tower cut, others still alive. | The short artery behind the Tower is cut. | same | 4.2 | 2 | once |
| 101 | `Paris_HeartImmune_A` | Players hit the mother nest for 5 s while an artery lives. | We are wasting shells. The arteries first, Kommandant. | same | 4.2 | 2 | 60 s |
| 102 | `Paris_HeartImmune_B` | Players hit the mother nest for 5 s while an artery lives. | It heals faster than we can shoot. Cut the arteries. | same | 4.9 | 2 | 60 s |
| 103 | `Paris_HeartVulnerable` | Last living artery cut. | The last artery is cut! Now it bleeds. Everybody to the Tower! | same | 5.6 | 1 | once |
| 104 | `Paris_Surge_A` | 5 s before each surge of the mother nest. | It is pushing outwards! Pull back a little! | same | 4.2 | 1 | - |
| 105 | `Paris_Surge_B` | 5 s before each surge of the mother nest. | Another surge! Infantry out of there first! | same | 3.9 | 1 | - |
| 106 | `Paris_Surge_C` | 5 s before each surge of the mother nest. | Here it comes again! Give it some ground! | same | 4.2 | 1 | - |
| 107 | `Paris_HeartHalf` | Mother nest at 50% health. | Half of it is dead. Do not stop now. | same | 4.6 | 2 | once |
| 108 | `Paris_HarvestRetreat` | First retreating Soviet group leaves the map. | Harvest is leaving by the west road. They are not our problem any more. | same | 6.2 | 4 | once |
<!-- end finale -->

## New facts in these lines (owner approval needed)

The design already lists the unburned city, the quarantine, the fall of the Tower and the metro group. The lines add:

1. "Crown" is Harvest's own radio name for a station. The advisor picks it up from their radio.
2. The players' side did not know that Paris was never hit, and nobody has bombed the Tower.
3. The stations keep the growth asleep, and the players switch a station off by taking it.
4. All nests grew out of the mother nest. When it dies, the growth in the whole city dries out.
5. Harvest orders its crews out of Paris because of what is under the Tower, not because of the players.
6. The Burrowers in the metro are French and German survivors who have been down there for thirty years. They ate the rats, their
   door is stuck, and they heard something breathing under the Tower.
7. There is a west road out of the city that Harvest uses to leave.
8. A nest can have roots that protect it. Line 52 (`Paris_Nest_HowTo`) was changed for this on 26 December; it used to say "Shoot
   your way to the shaft, and kill the nest inside".

## Recording sheet

Nothing was recorded. Folder for the finished files: `AAAGerMissions/Paris/`, one `<file>.wav` per line.

1. Record the text exactly as written here, with the voice and radio chain of the speaker (`VoiceLines/AGENTS.md`).
2. Put the **subtitle** text in `<file>.script.txt`, not the "ze" spelling, so the player reads clean English. For the Russian
   lines put the Russian in `<file>.script.txt` and the English in `<file>.translation.txt`.
3. Import the files to `/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Paris/` and run
   `NewVoiceLines.bat`.
4. Run `build_cinema.py`: it reads the real lengths, stretches shots that are too short and ticks the lines off below. Then run
   `check_cinema.py`.

<!-- begin sheet -->
### Advisor: 108 lines, about 9.8 minutes

| Done | File | Tone | Text to record |
|---|---|---|---|
|   | `Paris_Open_City` | calm | This is Paris, Kommandant. No atom bomb ever fell here. Und still ze city is dead. |
|   | `Paris_Open_Tower` | calm, a little puzzled | Nobody bombed ze Tower either. The ground sank under one leg, und the top broke off across the river. Our tanks can drive over it. |
|   | `Paris_Open_Arc` | briefing | Harvest holds three stations in the city. One is at the Arc de Triomphe. |
|   | `Paris_Open_Invalides` | briefing | One is at Les Invalides, und ze third is at the Tower. On the radio they call them crowns. |
|   | `Paris_Open_Harvest` | briefing | We do not know what a crown does. We only know zat Harvest guards them day und night. |
|   | `Paris_Open_Bridge` | briefing | Your partner lands on the other bank. Ze bridge between you is cracked. It holds infantry, team weapons und light tanks, nothing heavier. |
|   | `Paris_Turn_Advisor` | slow, realising it while he speaks | So zat is what the crowns were for. They kept the Purple Death asleep under ze city. Und we switched them off. |
|   | `Paris_Break_Running` | quiet | Harvest is running, Kommandant. But not from us. |
|   | `Paris_Break_Mother` | quiet | This is ze mother nest. All the others grew out of it. |
|   | `Paris_Win_Dead` | relieved, not loud | It is dead, Kommandant. The growth is drying out in ze whole city. |
|   | `Paris_Win_Kept` | dry | Harvest had thirty years to kill this thing. Und they kept it instead. |
|   | `Paris_Lose_South` | tired, factual | The HQ on ze south bank is gone. We cannot hold Paris with one base. All units, pull out. |
|   | `Paris_Lose_North` | tired, factual | The HQ on ze north bank is gone. We cannot hold Paris with one base. All units, pull out. |
|   | `Paris_Orders` | plain | Set up your base, Kommandant. Then take ze crown on your bank. Harvest will not wait long. |
|   | `Paris_Taken_Arc_A` | plain | The Arc de Triomphe is ours. |
|   | `Paris_Taken_Arc_B` | plain | We have the Arc, Kommandant. |
|   | `Paris_Taken_Invalides_A` | plain | Les Invalides is in our hands. |
|   | `Paris_Taken_Invalides_B` | plain | We hold ze court at Les Invalides. |
|   | `Paris_Taken_Tower_A` | plain | We have the Tower, Kommandant. What is left of it. |
|   | `Paris_Taken_Tower_B` | plain | The Tower is ours. |
|   | `Paris_Lost_Arc_A` | plain | We lost the Arc de Triomphe. |
|   | `Paris_Lost_Arc_B` | plain | Harvest is back at the Arc. |
|   | `Paris_Lost_Invalides_A` | plain | We lost Les Invalides. |
|   | `Paris_Lost_Invalides_B` | plain | Harvest has retaken ze court at Les Invalides. |
|   | `Paris_Lost_Tower_A` | plain | We lost the Tower. |
|   | `Paris_Lost_Tower_B` | plain | Harvest holds the Tower again. |
|   | `Paris_Contested_Arc_A` | plain | Harvest troops at the Arc! They want the crown back. |
|   | `Paris_Contested_Arc_B` | plain | The Arc is under attack, Kommandant. |
|   | `Paris_Contested_Invalides_A` | plain | Harvest is inside ze court at Les Invalides! |
|   | `Paris_Contested_Invalides_B` | plain | Les Invalides is under attack, Kommandant. |
|   | `Paris_Contested_Tower_A` | plain | Enemy units at the Tower crossing! |
|   | `Paris_Contested_Tower_B` | plain | The Tower is under attack, Kommandant. |
|   | `Paris_Swallowed_Arc_A` | plain | The growth has covered the Arc. Nobody holds it now. |
|   | `Paris_Swallowed_Arc_B` | plain | We cannot use the Arc while it is under ze growth. Clear it. |
|   | `Paris_Swallowed_Invalides_A` | plain | The growth is all over Les Invalides. Nobody holds it now. |
|   | `Paris_Swallowed_Invalides_B` | plain | The court at Les Invalides is under the growth. Clear it. |
|   | `Paris_Swallowed_Tower_A` | plain | The growth has covered the Tower crossing. Nobody holds it now. |
|   | `Paris_Swallowed_Tower_B` | plain | We cannot use ze Tower crown while it is under the growth. Clear it. |
|   | `Paris_Gift_Tower` | plain | From up there you both see everything that moves around the Tower. |
|   | `Paris_Gift_Arc` | plain | The Arc gives each of you one artillery strike every three minutes. It reaches everything we can see. |
|   | `Paris_Gift_Invalides` | plain | Send your damaged units to Les Invalides. Near ze court they heal und get repaired, as long as nobody shoots at them. |
|   | `Paris_Gift_StrikeReady_A` | plain | The artillery is ready again, Kommandant. |
|   | `Paris_Gift_StrikeReady_B` | plain | Ready to fire. Give us a target. |
|   | `Paris_Hold_Two` | plain | Two crowns, Kommandant. Harvest is losing its hold on ze city. Now keep them. |
|   | `Paris_Hold_Three_A` | plain | All three crowns. Now it goes twice as fast. |
|   | `Paris_Hold_Three_B` | plain | All three are ours. This is ze fastest way. |
|   | `Paris_Hold_Stopped_A` | plain | We need two crowns, Kommandant. With one, Harvest just waits. |
|   | `Paris_Hold_Stopped_B` | plain | Only one crown left. Take the next one. |
|   | `Paris_Hold_75` | plain | Their hold is down to three quarters. It is working, Kommandant. |
|   | `Paris_Hold_50` | plain | Half of their hold is gone. Get ready for the next nest. |
|   | `Paris_Hold_25` | plain | One quarter left. They do not have much more to send. |
|   | `Paris_NestWarning_Arc_A` | urgent | The ground is shaking west of ze Arc! Get your men away from the shaft! |
|   | `Paris_NestWarning_Arc_B` | urgent | Something is moving under the Arc. The shaft in the west, stay clear of it! |
|   | `Paris_NestWarning_Invalides_A` | urgent | The ground is shaking west of Les Invalides! Get your men away from the shaft! |
|   | `Paris_NestWarning_Invalides_B` | urgent | Something is moving under Les Invalides. Stay clear of ze shaft in the west! |
|   | `Paris_NestWarning_Tower_A` | urgent | The ground is shaking behind the Tower! Get your men away from ze shaft! |
|   | `Paris_NestWarning_Tower_B` | urgent | Something is moving under the Tower. The shaft on the west side, stay clear of it! |
|   | `Paris_NestOpen_Arc_A` | urgent | A nest has opened by ze Arc! |
|   | `Paris_NestOpen_Arc_B` | urgent | It is out! West of the Arc, und it is spreading! |
|   | `Paris_NestOpen_Invalides_A` | urgent | A nest has opened by Les Invalides! |
|   | `Paris_NestOpen_Invalides_B` | urgent | It is out! West of Les Invalides, und it is spreading! |
|   | `Paris_NestOpen_Tower_A` | urgent | A nest has opened behind the Tower! |
|   | `Paris_NestOpen_Tower_B` | urgent | It is out! Behind ze Tower, und it is spreading! |
|   | `Paris_Turn_Decision` | decided | If we stop, Harvest takes the crowns back. If we go on, more of it wakes up. We go on, und we kill it. |
|   | `Paris_Nest_HowTo` | plain (**changed 26 Dec, not approved yet**) | Shells und fire push it back. If ze nest has roots, cut them first, then kill it. |
|   | `Paris_GrowthNear_Arc_A` | plain | The growth is close to ze Arc. Stop it, or we lose the crown. |
|   | `Paris_GrowthNear_Arc_B` | plain | The growth is coming up to the Arc, Kommandant. |
|   | `Paris_GrowthNear_Invalides_A` | plain | The growth is close to Les Invalides. Stop it, or we lose the crown. |
|   | `Paris_GrowthNear_Invalides_B` | plain | The growth is at the walls of Les Invalides. |
|   | `Paris_GrowthNear_Tower_A` | plain | The growth is close to ze Tower crown. Stop it, or we lose the crossing. |
|   | `Paris_GrowthNear_Tower_B` | plain | The growth is under the Tower, Kommandant. |
|   | `Paris_FirstInfantryLost` | shocked | It killed them in seconds! Keep your infantry out of ze growth, Kommandant. |
|   | `Paris_Hazmat_Have` | plain | Hazmat squads can walk through it. Send those in first. |
|   | `Paris_Hazmat_None` | plain | We have no suits for this. Leave ze growth to the tanks und the guns. |
|   | `Paris_GrowthOnTanks` | plain | It eats armour too, only slower. Do not park in it. |
|   | `Paris_NestDead_Arc_A` | plain | The nest by the Arc is dead. It will not come back. |
|   | `Paris_NestDead_Arc_B` | plain | We killed the nest at the Arc. |
|   | `Paris_NestDead_Invalides_A` | plain | The nest by Les Invalides is dead. It will not come back. |
|   | `Paris_NestDead_Invalides_B` | plain | We killed ze nest at Les Invalides. |
|   | `Paris_NestDead_Tower_A` | plain | The nest behind ze Tower is dead. It will not come back. |
|   | `Paris_NestDead_Tower_B` | plain | We killed the nest at the Tower. |
|   | `Paris_SovietHQDown` | pleased | Their HQ is gone, Kommandant! Harvest gets no new troops now, und their hold on ze city just dropped. |
|   | `Paris_Help_South_A` | urgent | Your partner's base on ze south bank is under attack. Send something fast over the bridge. |
|   | `Paris_Help_South_B` | urgent | They are hitting the south bank base! Light tanks can cross at the Concorde. |
|   | `Paris_HelpLast_South` | urgent | The south bank HQ will not last much longer. If it falls, we lose the whole city. |
|   | `Paris_Help_North_A` | urgent | Your partner's base on ze north bank is under attack. Send something fast over the bridge. |
|   | `Paris_Help_North_B` | urgent | They are hitting the north bank base! Light tanks can cross at the Concorde. |
|   | `Paris_HelpLast_North` | urgent | The north bank HQ will not last much longer. If it falls, we lose the whole city. |
|   | `Paris_Concorde_A` | plain | That is too heavy for ze Concorde bridge. It has to go round by the Tower. |
|   | `Paris_Concorde_B` | plain | The bridge holds light tanks, nothing more. Send the heavy ones over the Tower. |
|   | `Paris_Metro_Advisor` | plain | Somebody is alive under ze city, Kommandant. Search the river walls with infantry. |
|   | `Paris_Metro_Lost` | quiet | The metro does not answer any more. We were too late for zem. |
|   | `Paris_Arteries_3` | plain | Three arteries feed the mother nest. Cut zem all, or nothing can hurt it. |
|   | `Paris_Arteries_2` | plain | Two arteries still feed the mother nest. Cut zem both, or nothing can hurt it. |
|   | `Paris_Arteries_1` | plain | One artery still feeds ze mother nest. Cut it, or nothing can hurt the thing. |
|   | `Paris_Arteries_0` | plain | You killed every nest, so nothing feeds it now. Go for ze mother nest, Kommandant. |
|   | `Paris_Artery_Where` | plain | Look for ze thick, soft part, halfway along the artery. Shoot there. |
|   | `Paris_ArteryCut_Arc` | plain | The artery from ze Arc is cut. |
|   | `Paris_ArteryCut_Invalides` | plain | The artery from Les Invalides is cut. |
|   | `Paris_ArteryCut_Tower` | plain | The short artery behind the Tower is cut. |
|   | `Paris_HeartImmune_A` | plain | We are wasting shells. The arteries first, Kommandant. |
|   | `Paris_HeartImmune_B` | plain | It heals faster than we can shoot. Cut the arteries. |
|   | `Paris_HeartVulnerable` | loud | The last artery is cut! Now it bleeds. Everybody to the Tower! |
|   | `Paris_Surge_A` | urgent | It is pushing outwards! Pull back a little! |
|   | `Paris_Surge_B` | urgent | Another surge! Infantry out of there first! |
|   | `Paris_Surge_C` | urgent | Here it comes again! Give it some ground! |
|   | `Paris_HeartHalf` | plain | Half of it is dead. Do not stop now. |
|   | `Paris_HarvestRetreat` | plain | Harvest is leaving by the west road. They are not our problem any more. |

### Burrower: 12 lines, about 1.4 minutes

| Done | File | Tone | Text to record |
|---|---|---|---|
|   | `Paris_Metro_Call1` | polite, dry, weak signal | Hello? Is somebody up there? This is the metro. We have a small delay. |
|   | `Paris_Metro_Call2` | dry, weak signal | The metro again. The door is still stuck. We are not going anywhere. |
|   | `Paris_Metro_Call3` | dry, lower voice | Something is scratching at our wall. It is not the rats. We ate the rats. |
|   | `Paris_Metro_Near` | dry, close | I hear boots. Please say something that is not Russian. |
|   | `Paris_Metro_Hold` | busy, dry | Good, you are real. Twenty seconds for the door. We only had thirty years to fix it. |
|   | `Paris_Metro_Contested_A` | dry | Is that shooting? Then the door stays shut for now. |
|   | `Paris_Metro_Contested_B` | dry | We can wait. We are good at it. |
|   | `Paris_Metro_FreedEarly` | serious for once | Thank you. One thing about those Soviet seals. They are not there to keep you out. |
|   | `Paris_Metro_FreedLate` | dry | Thank you. I see you have met our neighbour. Thirty years, and it never paid rent. |
|   | `Paris_Metro_Who` | plain | Some of us are French, some are German. After thirty years down there, nobody asks. |
|   | `Paris_Metro_LastCall` | calm, no drama | The wall is coming in. Do not send anybody down here now. |
|   | `Paris_Metro_MotherNest` | dry | So that is what we heard breathing under the Tower. We always said it was the pipes. |

### Harvest crew: 3 lines, about 0.3 minutes

| Done | File | Tone | Text to record |
|---|---|---|---|
|   | `Paris_Turn_Radio` | panicked | [panicked] Пломбу сорвало! Оно идёт наверх! Всем покинуть станцию! Бегом! |
|   | `Paris_Break_Radio` | an order, voice not quite steady | [shouting] Всем экипажам: оставить Париж. Повторяю, оставить Париж. Оно под Башней. |
|   | `Paris_HarvestLosesPost` | nervous, then flat | [nervous] Вторая корона, ответьте. Вторая корона? ...Вычёркиваю. |
<!-- end sheet -->
