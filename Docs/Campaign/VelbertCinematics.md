# Velbert: films

Written 2026-12-28 for `Ger_Velbert`, layout C. Mission: [VelbertMission.md](VelbertMission.md). Lines: [VelbertVoiceLines.md](VelbertVoiceLines.md).
Every camera position was measured on the map of 29 December (round 2, buildings still grey boxes). The look is not judged yet.

- Edit cameras, texts and events in `Source/Tools/VelbertMap/cinema/script_films.py`, then run `build_cinema.py`. It writes `shots.json` and the shot blocks below.
- Block pictures: `V:/RR_Velbert/cinema/preview/<film>.png`. Real pictures: `run_stills.sh`.
- In the game the films come from `DA_Velbert_Films`. The mission builds that asset from `shots.json`; build it again after a change.

## The picture to remember

One lamp on a pole in a dark field, and six shells for it. The victory is the same picture turned round: the light goes on in the valley, and nobody comes.

## How the opening teaches the rule

Nobody says "he shoots at what glows". The player sees it in the first 12 seconds, with the ring on the ground that later marks every target, and then hears the
question that is the whole mission: "Now think what he spends on a steelworks."

## Rules used

- Every film is one call of `PlayCameraTour`, and every film can be skipped with Space. The opening has the place and date card inside it.
- Field of view 90 degrees, never flatter than 40 degrees down, so no shot has a horizon. `bPawnFollowsFocus` is on, because the hills are 9 m high.
- The player looks north on this map (yaw 0). The last shot of every film ends within 45 degrees of north, the opening exactly north, so the way back to the player's
  view is a small turn. That also shows the fronts, which face south, with the moon behind the camera.
- Coordinates are cm (+X north, +Y east). Hard cuts inside a film; films in the middle of play ease over from the player's view.
- The mission clock stands still during a film, the battle does not. Stage films are at most 12 s.
- **1941:** three sentences, no music under the last one, no pride. The word "Krupp" is not spoken or written anywhere; the lines say "the gun factory in Essen".
- **Purple Death:** the film shows it, nobody explains it. Nobody says that Radixite moves towards heat; the photographs in the observation post are the only hint.

## For the mission: when what plays

1. **Events.** Every film below has a table: what the mission does at which second, and what must be true after a skip. `shots.json` holds the same under `events`.
   Set the end states from `BP_OnCameraTourFinished` too.
2. **Lamp of the opening.** A pole with a small lamp at (400, -21600), 46 m from the nearest mill. `decoy` builds it: 0 dark,
   1 lit, 2 gone. Without it shot 1 has no subject. The six shells do no damage.
3. **Order after a lie falls.** `LieFalls1`, 4 s of play, `GunsMove`, 2 s, then the line `Lie2_Go`. After lie 2: `LieFalls2`, then the guns' line `Guns_2` by radio, no
   film. After lie 3: `LieFalls3`, and the next thing is the line `Column_Warning`.
4. **`GunsMove` plays once.** Hold the guns until it starts, so that they are in the picture. If another film is running it is dropped and its line goes by radio.
5. **The Purple Death film plays once**, at the basket that was torn open first. Later ones use the lines `Death_Again_A` and `_B`.
6. **Two films at once:** the one that comes due is dropped and its line plays by radio (`Fall_1..3`, `Guns_1`, `Column_Hold`, `Death_First`).
   Broken lie, victory and defeat go first and cut a running film.
7. **`LieBreaksGuns`** plays when the howitzers were destroyed, whatever the stage; `LieBreaksClue` when the column found three clues.
8. **Victory:** `VictoryHeld` when the lie held, `VictoryHard` when the workshop was held for six minutes. Show the result screen after the film.
9. **Defeat:** the HQ film looks at the start position. If the HQ stands elsewhere, move both focus points by the same distance and keep the camera inside the play area.
10. **Music:** the tour has no music track. The rows name files in `/Game/RTS_Survival/Sounds/Music/`; nobody has listened to them against the picture.

## Opening

<!-- begin Opening -->
**Opening, 63.2 s.** Starts: Begin play, after Press To Start.

**1. 0.0-13.4 s (13.4 s).** Black, then one small warm light: a lamp on a pole in an empty field. Nothing else is lit. The camera backs away and up, and the field gets bigger and emptier.

- Camera: (-1425, -22264, 1876) to (-1907, -24553, 4162). Looks at (400, -21600, 0) to (400, -21600, 0). Starts with: hard cut.
- Title card, first 4.7 s: Velbert / South edge of the Ruhr / 1976
- Kotthaus (`Velbert_Open_Lamp`, 6.4 s, from 4.7 s): My lamp, Kommandant. On a stick, in an empty field. Now count to three.
- Light: The lamp is the only warm light, about 12 m wide. Moon on the grass, weak. The shells are the first bright thing; after them only the moon is left.
- Moves: A plane crosses from the north and does not turn. A red ring appears on the grass around the pole. Then six shells, and the lamp is gone.
- Sound: Wind, a loose chain on the pole. The plane comes and goes. Two seconds of nothing. Shells. Music: None.

**2. 13.4-19.1 s (5.7 s).** Three heavy self-propelled howitzers of Shield from behind (ISU-152), their smoke drifting south. Past the barrels lies the valley, dark.

- Camera: (26433, -20167, 3041) to (26322, -21163, 2409). Looks at (23700, -21500, 0) to (23750, -21900, 0). Starts with: hard cut.
- Caption: "Shield howitzers"
- Magpie (`Velbert_Open_Magpie`, 4.8 s, from 0.4 s): Magpie to battery. Good hits. The light is out.
- Light: Moon from the front right, so the barrels stand dark against pale smoke. A little light from one open hatch.
- Moves: The barrels run back and the hulls rock on their tracks. A roof hatch opens, an empty case flies out, the hatch shuts.
- Sound: Breech blocks and idling diesels, then his radio voice. Music: One low held note.

**3. 19.1-25.9 s (6.8 s).** The field again, six craters where the pole stood. The camera flies on over the edge of the hill, and there stands a whole steelworks: halls, chimneys, a gasometer, a railway.

- Camera: (186, -24538, 3960) to (-2430, -18357, 6685). Looks at (600, -20600, 0) to (-300, -11800, 900). Starts with: hard cut.
- Caption: "The Rottberg"
- Kotthaus (`Velbert_Open_Works`, 6 s, from 0.4 s): Six shells, for one lamp. Now think what he spends on a steelworks.
- Light: Moon from behind the camera, flat on the fronts, so that they look real. No lamp burns in the works.
- Moves: Smoke over the craters. The works does not move at all.
- Sound: Earth still falling, wind. Music: The note opens into slow strings.

**4. 25.9-34.9 s (9 s).** Low and close past the hall and the gasometer. The walls are canvas on poles and move in the wind. Behind the front there is only grass.

- Camera: (-1580, -15674, 4790) to (-2277, -9837, 3705). Looks at (900, -12500, 900) to (300, -9000, 900). Starts with: hard cut.
- Advisor (`Velbert_Open_1941`, 8.2 s, from 0.4 s): It never made any steel. We built it in 1941 from wood and felt, to save the guns of Essen.
- Light: The moon falls across the canvas and shows every fold. No lamp.
- Moves: Canvas flaps, a loose sheet of felt lifts and falls.
- Sound: Canvas, a rope that knocks on wood. Music: Goes on.

**5. 34.9-44.2 s (9.3 s).** The far corner of the map: old bomb craters rim to rim in dead grass, and fins that still stick out of the ground.

- Camera: (-28924, 34470, 3056) to (-28002, 35099, 2750). Looks at (-26300, 32700, 0) to (-25600, 34500, 0). Starts with: hard cut.
- Advisor (`Velbert_Open_Cause`, 8.5 s, from 0.4 s): For two years the bombs fell here. In Essen forced labourers still made guns. A good trick for a bad cause.
- Light: Moon from the left: one side of each crater is black. The coldest and darkest picture of the film, but not below the brightness limit.
- Moves: Nothing moves except grass.
- Sound: Wind only. Music: None. The strings stop for this line.

**6. 44.2-51.6 s (7.4 s).** The real thing, and much smaller: three old mills in a narrow valley, nets over the yard, tanks without tracks and turrets.

- Camera: (-10535, -35052, 4384) to (-10898, -30401, 4365). Looks at (-6900, -32600, 0) to (-6500, -28800, 0). Starts with: hard cut.
- Caption: "The workshop"
- Advisor (`Velbert_Open_Workshop`, 6.6 s, from 0.4 s): Now it buys time for our workshop. The tanks in there need one more night.
- Light: Mostly moon and nets. A crack of amber at a door, one blue-white welding flicker.
- Moves: One welding light behind a curtain, a turret on a crane.
- Sound: A trip hammer, slow, under everything. Music: The strings come back, low.

**7. 51.6-59.4 s (7.8 s).** The concrete bunker on the edge of the hill from its entrance side, light in the open door, two Shield guards on its roof. The camera rises and looks east: behind the first works stands a second one, and behind that a third.

- Camera: (-10422, -7079, 3921) to (-5576, -302, 7649). Looks at (-7800, -5800, 900) to (-1800, 6800, 900). Starts with: hard cut.
- Caption: "The old switch room"
- Kotthaus (`Velbert_Open_Bunker`, 7 s, from 0.4 s): That old bunker switches the whole hill on. We only have to ask Shield to leave.
- Light: Two amber lamps of Shield at the bunker. The works behind stay dark; only the searchlight touches them.
- Moves: A guard walks. A searchlight passes over the second hill and finds canvas.
- Sound: Boots on concrete, a generator. Music: The strings climb.

**8. 59.4-62.0 s (2.6 s).** The player's HQ truck in the dark, facing the valley road.

- Camera: (-25138, -32018, 4446) to (-24890, -29500, 4028). Looks at (-21000, -30000, 0) to (-21000, -29500, 0). Starts with: hard cut.
- Light: Moon from behind the camera, one shaded headlight on the road.
- Moves: Engine starts, one shaded headlight.
- Sound: The engine. Music: The mission's own music takes over.

Back to the player's view in 1.2 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | VEL_OpeningLamp to 1: a lamp on a pole, lit, at (400, -21600). Mills dark (VEL_Mill_1..3 state 1), lies dark (state 0). | VEL_OpeningLamp 2 (gone), mills lit (state 0). |
| 2.2 | A spotter plane crosses over the lamp from north to south, and flies on over the south edge. | No plane. |
| 6 | The usual ring for a target on the ground around the lamp, without seconds. | No ring. |
| 12 | Six shells within 1.6 s inside the ring, the normal effect without damage. First shell: VEL_OpeningLamp to 2, ring gone. | VEL_OpeningLamp 2. Six craters or none, no damage. |
| 13.4 | Muzzle smoke at the three howitzers. | Nothing. |
| 51.6 | Mills lit again (state 0), out of the picture; the player's own switch starts at lit. | Mills lit (state 0). |
<!-- end Opening -->

## A lie falls

<!-- begin LieFalls -->
**LieFalls1, 9.3 s.** Starts: Lie 1 is believed dead (LieFallen).

**1. 0.0-8.3 s (8.3 s).** The first works burns from end to end. The gasometer folds in on itself. The camera backs away until the hill is one fire in a dark land.

- Camera: (-3292, -13998, 5360) to (-5945, -11382, 6788). Looks at (-300, -10900, 900) to (400, -9800, 900). Starts with: eases over in 1 s.
- Caption: "The first lie is dead"
- Magpie (`Velbert_Fall_1`, 6.6 s, from 1.3 s): The base on the first hill is destroyed. Tracks lead east. Battery, follow them.
- Light: The fire lights the hill and the smoke from below, orange against the blue land. All lamps of the lie go out in the first second.
- Moves: The little train leaves its ring and lies down on its side. Sparks go up.
- Sound: Canvas and felt burn fast and loud. The spotter on the radio. Music: One bar of the theme, slow.

Back to the player's view in 1 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | VEL_Lie_1 to 2, every dummy that stands to 3, VEL_Train_1 to 2, all with effects. | The same states, instant. |

**LieFalls2, 8.0 s.** Starts: Lie 2 is believed dead (LieFallen).

**1. 0.0-7.0 s (7 s).** The second works burns. A chimney of planks leans, thinks about it and falls. The camera backs away until the hill is one fire in a dark land.

- Camera: (906, 13452, 5360) to (-1687, 12961, 6922). Looks at (4300, 10800, 900) to (4900, 11800, 900). Starts with: eases over in 1 s.
- Caption: "The second lie is dead"
- Magpie (`Velbert_Fall_2`, 4.8 s, from 1.3 s): Second base destroyed. They run east again. Stubborn people.
- Light: The fire lights the hill and the smoke from below, orange against the blue land. All lamps of the lie go out in the first second.
- Moves: The little train leaves its ring and lies down on its side. Sparks go up.
- Sound: Canvas and felt burn fast and loud. The spotter on the radio. Music: One bar of the theme, slow.

Back to the player's view in 1 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | VEL_Lie_2 to 2, every dummy that stands to 3, VEL_Train_2 to 2, all with effects. | The same states, instant. |

**LieFalls3, 9.0 s.** Starts: Lie 3 is believed dead (LieFallen).

**1. 0.0-8.0 s (8 s).** The third works burns, the biggest fire of the night. Nothing on the hill stands. The camera backs away until the hill is one fire in a dark land.

- Camera: (9025, 34725, 4928) to (6826, 34960, 5763). Looks at (11200, 31500, 900) to (10900, 32000, 900). Starts with: eases over in 1 s.
- Caption: "The third lie is dead"
- Magpie (`Velbert_Fall_3`, 6.3 s, from 1.3 s): Third base destroyed. I see nobody. Headquarters wants somebody to go and look.
- Light: The fire lights the hill and the smoke from below, orange against the blue land. All lamps of the lie go out in the first second.
- Moves: The little train leaves its ring and lies down on its side. Sparks go up.
- Sound: Canvas and felt burn fast and loud. The spotter on the radio. Music: The theme, slow, once through.

Back to the player's view in 1 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | VEL_Lie_3 to 2, every dummy that stands to 3, VEL_Train_3 to 2, all with effects. | The same states, instant. |
<!-- end LieFalls -->

## The guns move

<!-- begin GunsMove -->
**GunsMove, 9.0 s.** Starts: The howitzers drive off for the first time (GunsLeave, Number 1), 4 s after LieFalls1 ended.

**1. 0.0-8.0 s (8 s).** The first gun place empties. Three self-propelled howitzers drive off to the east in a line, along the edge of the plateau, barrels forward.

- Camera: (24015, -20430, 3560) to (23488, -16816, 3984). Looks at (24900, -18000, 0) to (25300, -15400, 0). Starts with: eases over in 1 s.
- Caption: "The guns are moving"
- Advisor (`Velbert_Guns_1`, 6.6 s, from 1 s): Let them drive, Kommandant. From the next place their shells no longer reach our workshop.
- Light: Moon from behind, long shadows ahead of the guns. One shaded lamp on each hull.
- Moves: Tracks throw earth, exhaust smoke, hatches shut one after the other. The emplacements stay behind, open.
- Sound: Heavy diesels, tracks on stone. Music: A low drum.

Back to the player's view in 1 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The howitzers drive off by themselves, engines already running. VEL_GunPlace_1 to 0. | The guns drive. |
<!-- end GunsMove -->

## The column arrives

<!-- begin Column -->
**ColumnArrives, 11.5 s.** Starts: The inspection column enters the map (ColumnEnters).

**1. 0.0-3.8 s (3.8 s).** Six vehicles come over the plateau with their lamps on, slowly, close together. They are not looking for a fight.

- Camera: (28553, -16089, 3323) to (26698, -15913, 3465). Looks at (26600, -13400, 0) to (25400, -12700, 0). Starts with: eases over in 1 s.
- Caption: "The inspection column"
- Light: White headlamps, the first ones Shield shows openly. They cross the grass before the vehicles do.
- Moves: The lamps of the column move over burnt grass. An officer stands in the second car.
- Sound: Engines in low gear. Music: One held note.

**2. 3.8-10.7 s (6.9 s).** The road ahead of them, over the bridge and on to the east, with the strip on the ground that no unit may stand in.

- Camera: (21542, -9364, 4162) to (18618, -618, 5178). Looks at (22700, -5800, 0) to (21500, 1800, 0). Starts with: hard cut.
- Caption: "Hold your fire"
- Advisor (`Velbert_Column_Hold`, 6.2 s, from 0.3 s): Nobody fires. These men must get home and tell everybody that we are dead.
- Light: Moon only, and the glow of the strip. The bridge must be readable without lamps.
- Moves: The strip lights up along the road, bridge first, then the bend.
- Sound: The engines are behind us now. Music: The same note.

Back to the player's view in 0.8 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The column drives, lamps on. No player unit fires at it by itself. | The same. |
| 4.4 | The strip along its road appears, from the north-west to lie 3. | The strip is there. |
<!-- end Column -->

## The lie breaks

<!-- begin LieBreaks -->
**LieBreaksClue, 11.4 s.** Starts: Three clues, the last one a unit of the player, and the column has stood at the canvas (LieBroken).

**1. 0.0-6.2 s (6.2 s).** The north entry of the map. Trucks and tanks turn off the road, all at once, to the south-west.

- Camera: (28824, -17070, 3323) to (26589, -17533, 3956). Looks at (26600, -14600, 0) to (25000, -13600, 0). Starts with: eases over in 0.8 s.
- Caption: "He knows"
- Magpie (`Velbert_Break_Clue`, 5.2 s, from 0.5 s): Canvas! It is all canvas! They are in the valley!
- Light: Many headlamps in dust, white. No fire yet.
- Moves: Every lamp on. Behind the first tanks there are more.
- Sound: Engines, many. His voice, not bored any more. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 6.2-10.9 s (4.7 s).** The workshop yard with every lamp on. Nets come down, turrets drop into place, men run.

- Camera: (-10406, -32591, 3960) to (-10577, -29306, 4092). Looks at (-6600, -31500, 0) to (-6200, -29000, 0). Starts with: hard cut.
- Caption: "Hold the workshop"
- Kotthaus (`Velbert_Break_Workshop`, 4 s, from 0.3 s): Six minutes, Kommandant. Then my tanks drive.
- Light: Every lamp of the workshop at once, amber. For the first time nobody hides it.
- Moves: Engines start one after the other.
- Sound: The trip hammer stops. Music: Goes on.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The division enters at the north entry. | The same. |
| 0.2 | Mills lit (state 0), the clock of six minutes starts when the film ends or is skipped. | The same. |

**LieBreaksSeen, 10.6 s.** Starts: The same before the column has reached the canvas (LieBroken).

**1. 0.0-5.4 s (5.4 s).** The north entry of the map. Trucks and tanks turn off the road, all at once, to the south-west.

- Camera: (28824, -17070, 3323) to (26589, -17533, 3956). Looks at (26600, -14600, 0) to (25000, -13600, 0). Starts with: eases over in 0.8 s.
- Caption: "He knows"
- Magpie (`Velbert_Break_Seen`, 4.5 s, from 0.5 s): People, over there! Alive! They are still here!
- Light: Many headlamps in dust, white. No fire yet.
- Moves: Every lamp on. Behind the first tanks there are more.
- Sound: Engines, many. His voice, not bored any more. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 5.4-10.1 s (4.7 s).** The workshop yard with every lamp on. Nets come down, turrets drop into place, men run.

- Camera: (-10406, -32591, 3960) to (-10577, -29306, 4092). Looks at (-6600, -31500, 0) to (-6200, -29000, 0). Starts with: hard cut.
- Caption: "Hold the workshop"
- Kotthaus (`Velbert_Break_Workshop`, 4 s, from 0.3 s): Six minutes, Kommandant. Then my tanks drive.
- Light: Every lamp of the workshop at once, amber. For the first time nobody hides it.
- Moves: Engines start one after the other.
- Sound: The trip hammer stops. Music: Goes on.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The division enters at the north entry. | The same. |
| 0.2 | Mills lit (state 0), the clock of six minutes starts when the film ends or is skipped. | The same. |

**LieBreaksLight, 12.0 s.** Starts: Three clues, the last one a light of the workshop (LieBroken).

**1. 0.0-6.8 s (6.8 s).** The north entry of the map. Trucks and tanks turn off the road, all at once, to the south-west.

- Camera: (28824, -17070, 3323) to (26589, -17533, 3956). Looks at (26600, -14600, 0) to (25000, -13600, 0). Starts with: eases over in 0.8 s.
- Caption: "He knows"
- Magpie (`Velbert_Break_Light`, 5.9 s, from 0.5 s): Light in the valley! That is no campfire! They are down there!
- Light: Many headlamps in dust, white. No fire yet.
- Moves: Every lamp on. Behind the first tanks there are more.
- Sound: Engines, many. His voice, not bored any more. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 6.8-11.5 s (4.7 s).** The workshop yard with every lamp on. Nets come down, turrets drop into place, men run.

- Camera: (-10406, -32591, 3960) to (-10577, -29306, 4092). Looks at (-6600, -31500, 0) to (-6200, -29000, 0). Starts with: hard cut.
- Caption: "Hold the workshop"
- Kotthaus (`Velbert_Break_Workshop`, 4 s, from 0.3 s): Six minutes, Kommandant. Then my tanks drive.
- Light: Every lamp of the workshop at once, amber. For the first time nobody hides it.
- Moves: Engines start one after the other.
- Sound: The trip hammer stops. Music: Goes on.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The division enters at the north entry. | The same. |
| 0.2 | Mills lit (state 0), the clock of six minutes starts when the film ends or is skipped. | The same. |

**LieBreaksShot, 11.7 s.** Starts: The player attacked the column (LieBroken).

**1. 0.0-6.5 s (6.5 s).** The north entry of the map. Trucks and tanks turn off the road, all at once, to the south-west.

- Camera: (28824, -17070, 3323) to (26589, -17533, 3956). Looks at (26600, -14600, 0) to (25000, -13600, 0). Starts with: eases over in 0.8 s.
- Caption: "He knows"
- Magpie (`Velbert_Break_Shot`, 5.6 s, from 0.5 s): We are under fire! That base is alive! Search the valley!
- Light: Many headlamps in dust, white. No fire yet.
- Moves: Every lamp on. Behind the first tanks there are more.
- Sound: Engines, many. His voice, not bored any more. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 6.5-11.2 s (4.7 s).** The workshop yard with every lamp on. Nets come down, turrets drop into place, men run.

- Camera: (-10406, -32591, 3960) to (-10577, -29306, 4092). Looks at (-6600, -31500, 0) to (-6200, -29000, 0). Starts with: hard cut.
- Caption: "Hold the workshop"
- Kotthaus (`Velbert_Break_Workshop`, 4 s, from 0.3 s): Six minutes, Kommandant. Then my tanks drive.
- Light: Every lamp of the workshop at once, amber. For the first time nobody hides it.
- Moves: Engines start one after the other.
- Sound: The trip hammer stops. Music: Goes on.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The division enters at the north entry. | The same. |
| 0.2 | Mills lit (state 0), the clock of six minutes starts when the film ends or is skipped. | The same. |

**LieBreaksGuns, 11.4 s.** Starts: The howitzers were destroyed (LieBroken).

**1. 0.0-6.2 s (6.2 s).** The north entry of the map. Tanks and trucks come over the plateau in one wide line.

- Camera: (28824, -17070, 3323) to (26589, -17533, 3956). Looks at (26600, -14600, 0) to (25000, -13600, 0). Starts with: eases over in 0.8 s.
- Caption: "He knows"
- Magpie (`Velbert_Break_Guns`, 5.2 s, from 0.5 s): Dead men do not blow up guns! Search the valley!
- Light: Many headlamps in dust, white. No fire yet.
- Moves: Every lamp on. Behind the first tanks there are more.
- Sound: Engines, many. His voice, not bored any more. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 6.2-10.9 s (4.7 s).** The workshop yard with every lamp on. Nets come down, turrets drop into place, men run.

- Camera: (-10406, -32591, 3960) to (-10577, -29306, 4092). Looks at (-6600, -31500, 0) to (-6200, -29000, 0). Starts with: hard cut.
- Caption: "Hold the workshop"
- Kotthaus (`Velbert_Break_Workshop`, 4 s, from 0.3 s): Six minutes, Kommandant. Then my tanks drive.
- Light: Every lamp of the workshop at once, amber. For the first time nobody hides it.
- Moves: Engines start one after the other.
- Sound: The trip hammer stops. Music: Goes on.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The division enters at the north entry. | The same. |
| 0.2 | Mills lit (state 0), the clock of six minutes starts when the film ends or is skipped. | The same. |
<!-- end LieBreaks -->

## Victory

<!-- begin Victory -->
**VictoryHeld, 11.1 s.** Starts: The column has left and the lie held (Won).

**1. 0.0-3.2 s (3.2 s).** The last truck of the column drives out over the east edge. Its red tail lamp gets small.

- Camera: (24563, 30652, 3398) to (24108, 32053, 3814). Looks at (23800, 33000, 0) to (23750, 34600, 0). Starts with: eases over in 0.8 s.
- Caption: "They are going home"
- Light: One red tail lamp and the moon.
- Moves: One soldier on the truck is asleep.
- Sound: One engine, going away. Music: Starts: PostApoOrchestra/PostApoOrchestra_LastofUs_Wav

**2. 3.2-5.6 s (2.4 s).** The third hill, still burning. Nobody on it.

- Camera: (8209, 35841, 5485) to (6474, 35384, 5886). Looks at (11000, 32000, 900) to (10600, 31400, 900). Starts with: hard cut.
- Light: Low red embers, no high flames. Darker than the film of the falling lie.
- Moves: The last piece of the gasometer falls in.
- Sound: Fire, no voices. Music: Goes on.

**3. 5.6-10.6 s (5 s).** The workshop in the dark. The big door of the middle mill opens, and warm light falls across the yard and over the tanks.

- Camera: (-7309, -30625, 2362) to (-8629, -30140, 3205). Looks at (-4900, -30200, 0) to (-5200, -29900, 0). Starts with: hard cut.
- Kotthaus (`Velbert_Win_Held`, 4.3 s, from 0.3 s): Kommandant? Can I leave the light on now?
- Light: Starts with the moon alone. Then a door of amber light, the warmest picture of the mission.
- Moves: The door opens at the start of the shot; the lamps of the yard follow, one by one.
- Sound: A bolt, a door on rollers, then the hammer starts again. Music: The theme, warm.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | Lie 3 burns (state 2). The valley is dark (mills 1) and all evacuation tanks stand ready (VEL_Evacuation 1). | The same. |
| 5.6 | The door of the middle mill opens, then mills lit (state 0). | Mills lit. |

**VictoryHard, 10.9 s.** Starts: The lie broke, but the workshop held for six minutes (WorkshopSafe, Won).

**1. 0.0-4.0 s (4 s).** The tanks drive out of the yard under their own power, some without paint, one without a turret.

- Camera: (-9597, -32619, 3253) to (-10480, -34774, 3890). Looks at (-6900, -30800, 0) to (-8000, -31600, 0). Starts with: eases over in 0.8 s.
- Light: Lamps of the workshop from behind the tanks, muzzle flashes far off.
- Moves: They keep coming.
- Sound: Engines, tracks on stone. Music: Starts: TopSecret_WW2Music/wav/Themes/Victory

**2. 4.0-10.4 s (6.4 s).** The column of tanks on the valley road, towards the camera and past it, to the west. Behind it the mills stand empty.

- Camera: (-13698, -35158, 3960) to (-15923, -33781, 4638). Looks at (-11600, -31800, 0) to (-11800, -31000, 0). Starts with: hard cut.
- Advisor (`Velbert_Win_Hard`, 5.6 s, from 0.4 s): The tanks are out. But now he knows that somebody lives here.
- Light: Headlamps on the road, the mills behind them already dark.
- Moves: The last truck stops, somebody jumps on.
- Sound: Engines, thinner. Guns far behind. Music: Goes on.

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | VEL_Evacuation to 2 with movement: the tanks drive out of the yard and west on the valley road. | VEL_Evacuation 2, instant. |
<!-- end Victory -->

## Defeat

<!-- begin Defeat -->
**DefeatHQ, 8.5 s.** Starts: The HQ is destroyed (Lost).

**1. 0.0-8.0 s (8 s).** The burning HQ, low from the side. The camera backs away until the dark valley behind it is in the picture.

- Camera: (-22673, -31458, 2590) to (-25303, -30123, 4550). Looks at (-21000, -29600, 0) to (-20400, -28900, 0). Starts with: eases over in 1 s.
- Caption: "HQ destroyed"
- Advisor (`Velbert_Lose_HQ`, 5.2 s, from 1.3 s): The HQ is gone, Kommandant. Everybody who can drive, go south.
- Light: The fire is the only light near the camera; the valley behind it is moonlit.
- Moves: Fire, falling parts. Two trucks leave without lamps.
- Sound: One late explosion, then fire and wind. Music: Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | Look at where the HQ stood: move both focus points by the same distance. | Nothing. |

**DefeatMills, 8.5 s.** Starts: The third mill is destroyed (Lost).

**1. 0.0-8.0 s (8 s).** Three burning mills in a row, very bright. The camera backs away. It is the brightest thing on the whole map.

- Camera: (-7648, -32056, 3677) to (-11379, -30440, 5248). Looks at (-4600, -30000, 0) to (-5400, -29600, 0). Starts with: eases over in 1 s.
- Caption: "The workshop is lost"
- Kotthaus (`Velbert_Lose_Mills`, 5 s, from 1.6 s): That was the last mill. We needed one more night.
- Light: Three fires. Brighter than any lie was.
- Moves: A roof falls in. In the yard stand tanks that nobody will finish.
- Sound: Fire, then one long creak of wood. Music: Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav

Back to the player's view in 0.5 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | VEL_Mill_1..3 at 2. | The same. |
<!-- end Defeat -->

## The Purple Death gets loose

<!-- begin Death -->
**DeathLoose1, 6.8 s.** Starts: The first canister is torn open, at fire basket 1 (OnDeathFreed, first time in the mission).

**1. 0.0-6.1 s (6.1 s).** A fresh crater beside the fire basket. In it lies a torn canister, and something wet and black swells out of it.

- Camera: (20956, -13794, 2229) to (19399, -12975, 3121). Looks at (22400, -12400, 0) to (22100, -12200, 0). Starts with: eases over in 0.7 s.
- Caption: "The Purple Death"
- Advisor (`Velbert_Death_First`, 4.9 s, from 0.7 s): That is the Purple Death. Keep everybody away from it!
- Light: The basket burns beside it: orange from one side, moon from the other. No purple lamp; the growth is dark and wet.
- Moves: Hissing vapour, the knot grows and splits. The first briars feel for the ground.
- Sound: A thin hiss, then something that sounds like wet rope. Music: None.

Back to the player's view in 0.7 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The film starts with the 10 s warning of the site. The warning and the growth run on during the film. | The same. |

**DeathLoose2, 6.8 s.** Starts: The first canister is torn open, at fire basket 2 (OnDeathFreed, first time in the mission).

**1. 0.0-6.1 s (6.1 s).** A fresh crater beside the fire basket. In it lies a torn canister, and something wet and black swells out of it.

- Camera: (20901, 6752, 2158) to (19227, 7547, 2987). Looks at (22400, 8200, 0) to (22200, 8400, 0). Starts with: eases over in 0.7 s.
- Caption: "The Purple Death"
- Advisor (`Velbert_Death_First`, 4.9 s, from 0.7 s): That is the Purple Death. Keep everybody away from it!
- Light: The basket burns beside it: orange from one side, moon from the other. No purple lamp; the growth is dark and wet.
- Moves: Hissing vapour, the knot grows and splits. The first briars feel for the ground.
- Sound: A thin hiss, then something that sounds like wet rope. Music: None.

Back to the player's view in 0.7 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The film starts with the 10 s warning of the site. The warning and the growth run on during the film. | The same. |

**DeathLoose3, 6.8 s.** Starts: The first canister is torn open, at fire basket 3 (OnDeathFreed, first time in the mission).

**1. 0.0-6.1 s (6.1 s).** A fresh crater beside the fire basket. In it lies a torn canister, and something wet and black swells out of it.

- Camera: (23062, 32090, 2229) to (21451, 31584, 3121). Looks at (24600, 30800, 0) to (24200, 31000, 0). Starts with: eases over in 0.7 s.
- Caption: "The Purple Death"
- Advisor (`Velbert_Death_First`, 4.9 s, from 0.7 s): That is the Purple Death. Keep everybody away from it!
- Light: The basket burns beside it: orange from one side, moon from the other. No purple lamp; the growth is dark and wet.
- Moves: Hissing vapour, the knot grows and splits. The first briars feel for the ground.
- Sound: A thin hiss, then something that sounds like wet rope. Music: None.

Back to the player's view in 0.7 s.

| Second | The mission does | After a skip |
|---|---|---|
| 0 | The film starts with the 10 s warning of the site. The warning and the growth run on during the film. | The same. |
<!-- end Death -->

## Two critiques of this script

**First, of the draft that told the story in order (1941, valley, guns, lamp, HQ; about 70 s).**

*A bored player:* 35 seconds of history before anything happens; I would skip, and then I have missed the only rule. The lamp is the best thing in it and comes fifth.
"Count to ten" and nothing happens for ten seconds. A fifth shot with the bunker, a sixth with a map view of three hills, a seventh with the bunker again.
In play, five lines per plane: announced, seen, aimed, dark, light again. After three planes I turn the voices off.

*A German reader:* Who is "we"? Say plainly that Germans built it. A clever trick that saved a gun factory is not a nice story while forced labourers stood at the
machines there. A German does not explain the word "Schein" to another German.

*Changed:* the film starts with the lamp and the shells; history follows as the answer to "why is there a steelworks?". "Count to three". Bunker and hills are one shot. "We built it",
and one sentence for the forced labourers without music. The Schein line now jokes with the word instead of translating it. Aiming at a lie is only announced when own
units stand in the ring; dark and light lines rest 150 s.

**Second, of the rewritten script with the block pictures.**

*A bored player:* the bunker shot says that the switch room works, not what it switches. The guns' second move says "right behind their own road", which helps nobody. "Early warning from the post" says
nothing I do not see. In the column stage nobody talks for a minute while I am not allowed to shoot. North entry and valley shots show the edge of the map, and the guns' film flies the camera over it.
The defeat of the mills turns away from the hill. The broken lie takes 14 s while my HQ is in danger.

*A German reader:* Kotthaus jokes about everything. She sat at that switch in 1941: what does she think about it? "Dead men cannot do that" is unclear.

*Changed:* "That old bunker switches the whole hill on." New lines for the second move and the early warning. Magpie talks once more on the bridge. Kotthaus gets one serious
line in stage 4 (`Kotthaus_1943`). Six cameras turned so that the edge stays out or small. The two broken-lie films cut to 12 s, "Dead men do not blow up guns!".

**Then the player's view was decided: north.** Seven films ended looking east or south, so the way back to the player turned the picture by 90 degrees or more. They now end near north,
and the third hill, the guns and the baskets are filmed from the south.

**What I would still attack:** shots 4 and 5 of the opening are 20 seconds of history in a row. They stay, because without them the relit hill is a joke without a price. If the
owner wants it shorter, cut shot 5 (then about 55 s) and say its line nowhere else.

**On the first real map:** the camera over the bomb graveyard looked at grass, because the craters lie further west and north; it now looks at the duds and craters. The howitzers
stood at the edge of the frame and small; it now uses their real pads. The burning hill in the victory film was hidden behind a chimney for a second; it is seen from the south now.

## Not certain

- "For two years the bombs fell out here" rests on `MapDesigner/MissionIdeas/brainstorm/3_secrets.md` (until 1943 about two thirds of the explosive bombs meant for the real works).
  That page was not checked again. That forced labourers worked in the real factory is well known; whether any worked on the decoy itself is not claimed.
- The Russian needs a native speaker before recording.
