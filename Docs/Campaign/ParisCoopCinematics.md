# Paris co-op: films

Written 2026-12-24 for Coop_Paris. Design: [ParisCoopMission.md](ParisCoopMission.md). Lines:
[ParisCoopVoiceLines.md](ParisCoopVoiceLines.md). Nothing here was seen in Unreal: the map, the Tower and the growth did not
exist yet. The pictures were checked on a block-out drawn from the layout.

- Data: `Source/Tools/ParisMap/cinema/shots.json`. Edit it there. `build_cinema.py` rewrites the shot blocks below.
- Block-out pictures: run `preview.py`; they go to `Saved/Paris/cinema/<film>.png`.

## The picture to remember

The camera starts close over the broken tip on the north bank and flies backwards along the fallen iron. Then the river edge
passes, and the four legs come into the picture at the far end. It is shot 3 of the opening. The break and the victory end
on the same view, so the player sees the same place three times: dead iron, the mother nest under it, and grey dust.

## Films

| Film | In `shots.json` | Starts | Ends in |
|---|---|---|---|
| Opening | `Opening` | Both players are in the match | The players' own view, then line `Paris_Orders` |
| The turn | `TurnArc`, `TurnInvalides` or `TurnTower` | The first nest bursts; pick the one for its entrance | Own view, then `Paris_Turn_Decision` |
| The break | `Break` | The hold reaches 0 | Own view, then `Paris_Arteries_3/2/1/0` |
| Victory | `Victory` | The mother nest dies | The result screen |
| Defeat | `DefeatSouth` (player 1's HQ) or `DefeatNorth` (player 2's HQ) | An HQ is destroyed | The result screen |

Every film can be skipped with the co-op vote (hold Space), as in Coop_Berlin.

## Camera rules used

- The films use the game's own camera tour. It has no field of view per shot: it is always 90 degrees. It cannot look
  flatter than 40 degrees down, so no shot has a horizon.
- Coordinates are cm in the map (+X north, +Y east), measured from the layout sketch.
- Far jumps are hard cuts, because an ease over 200 m is a blur. Only shots of the same place ease into each other. The first
  shot of a film in the middle of the battle eases over from the player's view, as in Berlin.
- Each shot lifts the fog around what it shows. The fog stays lifted for 4 seconds after the film, also over the Soviet base.
- A shot is always at least as long as its line. `build_cinema.py` stretches it when a recorded line turns out longer.

## What the mission needs to do

1. **Film slots.** The film catalogue and director are fixed to Berlin's three films. Paris needs eight cuts and five
   triggers. `shots.json` has the same cut format, so only the names differ.
2. **The turn.** Open the first nest 1.5 s after the film starts. The 30 s warning runs before the film.
3. **The break.** Open the mother nest 1 s into shot 2 (about 8 s after the film starts). The Soviet retreat starts with the film.
4. **Victory and defeat.** A result cancels a running film. Play the film first and send the result when its `Return` part
   starts. Nothing may change the result during the film.
5. **Defeat.** The shots look at the HQ's start position. If the HQ stands elsewhere, move both focus points by the same
   distance, and keep the camera inside the play area.
6. **Overlay class.** `shots.json` names Berlin's overlay class. Change it if the shared parts are renamed.
7. **Music.** The film code has no music track. The music rows name files in `/Game/RTS_Survival/Sounds/Music/`; nobody has
   listened to them against the picture.

## What the asset owners need to know

- **Tower:** shots `Break` 2 and `Victory` 1 look straight down through the hole in the first floor. The block-out hole is 47 m
  wide. The camera needs at least 30 m free around the middle.
- **Tower wreck:** the hero shot starts 27 m above the north tip. This is the closest look at any landmark.
- **Terrain:** the shots see ground up to 125 m beyond the play area in the north, 120 m in the south and 30 m in the
  west (at most a fifth of the picture). It needs a plain ruined skirt.
- **Ruins higher than 25 m** near (10100, -2800) or (15300, -4300) would touch a camera path. The check assumes 15 m.

## Opening

<!-- begin Opening -->
**66.0 s in total.**

**1. Intro, 0.0-6.5 s (6.5 s).** Each player's own start, on their own bank. Title PARIS / The dry Seine / 1976.

- Moves: The arrival force stands still; dust and ash blow past.
- Sound: Wind. One long groan of steel, far away.
- Music: Fade in from black with PostApoOrchestra/PostApo_Orchestra_TheFog_Wav

**2. Tour, 6.5-16.0 s (9.5 s).** Low over the dry river, looking west. Black sludge between the quay walls, then the wreck across the whole bed and the stump on the left.

- Camera: (675, 15898, 6046) to (1644, 7432, 8380). Looks at (1400, 9000, -200) to (600, -2500, 0). FOV 90. Starts with: hard cut.
- Advisor (`Paris_Open_City`, 6.9 s): This is Paris, Kommandant. No atom bomb ever fell here. And still the city is dead.
- Moves: Ash over the bed, loose cable swinging under the wreck, birds leaving the iron as the camera comes closer.
- Sound: The groan again, nearer. Birds.
- Music: Low strings.

**3. Tour, 16.0-29.0 s (13 s).** THE PICTURE OF THE MAP. The camera starts close over the broken tip on the north bank and flies backwards along the fallen iron. The wreck runs away from it, over the river, into the four legs that still stand.

- Camera: (10148, -2769, 3045) to (7152, -4148, 9344). Looks at (7600, -3500, 300) to (-3600, -4900, 300). FOV 90. Starts with: hard cut.
- Caption: "The Eiffel Tower"
- Advisor (`Paris_Open_Tower`, 9.8 s): Nobody bombed the Tower either. The ground sank under one leg, and the top broke off across the river. Our tanks can drive over it.
- Moves: A few rivets and flakes of rust fall. One Soviet T-34 drives over the wreck towards the stump and shows how big it is.
- Sound: Tracks on steel plate, wind through the lattice, one deep strike as the four legs come into the picture.
- Music: The theme opens at 5 s, when the river edge passes.

**4. Tour, 29.0-36.5 s (7.5 s).** The Arc on its rise, seen from the south-east, with the Harvest station and the crown circle at its foot.

- Camera: (8943, 4768, 6340) to (11467, 6497, 4886). Looks at (13800, 3000, 600) to (14200, 3000, 600). FOV 90. Starts with: hard cut.
- Caption: "Arc de Triomphe" / "Harvest station"
- Advisor (`Paris_Open_Arc`, 6.2 s): Harvest holds three stations in the city. One is at the Arc de Triomphe.
- Moves: Station lamps, steam, a two-man patrol.
- Sound: Pump beat of the station, slow, like breathing.
- Music: Back to low strings.

**5. Tour, 36.5-45.3 s (8.8 s).** The court of Les Invalides between its walls, the broken dome behind.

- Camera: (-7465, 4289, 6857) to (-8767, 8000, 5419). Looks at (-13200, 7600, 0) to (-14000, 8000, 0). FOV 90. Starts with: hard cut.
- Caption: "Les Invalides" / "Harvest station"
- Advisor (`Paris_Open_Invalides`, 7.9 s): One is at Les Invalides, and the third is at the Tower. On the radio they call them crowns.
- Moves: The same lamps and steam. Guards at the wall.
- Sound: The same pump beat.
- Music: Low strings.

**6. Tour, 45.3-53.7 s (8.4 s).** The Harvest base from the west, with Bir-Hakeim and the river behind it. A column forms up on the road.

- Camera: (10474, -32213, 5382) to (11569, -30794, 5778). Looks at (8500, -28500, 0) to (6800, -26500, 0). FOV 90. Starts with: hard cut.
- Caption: "Harvest base"
- Advisor (`Paris_Open_Harvest`, 7.5 s): We do not know what a crown does. We only know that Harvest guards them day and night.
- Moves: Two tanks and a truck start to drive east.
- Sound: Engines starting, a Russian megaphone, no clear words.
- Music: A drum joins in.

**7. Tour, 53.7-64.2 s (10.5 s).** The cracked Concorde bridge. The camera rises until both player bases stand left and right of the river, joined by the bridge.

- Camera: (1102, 29516, 4699) to (0, 34563, 13288). Looks at (-300, 25200, 0) to (0, 25600, 0). FOV 90. Starts with: hard cut.
- Caption: "Concorde bridge" / "Infantry, team weapons and light tanks"
- Advisor (`Paris_Open_Bridge`, 9.2 s): Your partner lands on the other bank. The bridge between you is cracked. It holds infantry, team weapons and light tanks, nothing heavier.
- Moves: Grit falls from the bridge. Both arrival forces are visible.
- Sound: Wind, concrete ticking.
- Music: Ends on one held note.

**8. Return, 64.2-65.9 s (1.75 s).** Back to the player's own view. Fades under the game music.
<!-- end Opening -->

## The turn, nest at the Arc

<!-- begin TurnArc -->
**18.6 s in total.**

**1. Tour, 0.0-7.5 s (7.5 s).** The shaft at the Arc de Triomphe. The Harvest seal lifts, breaks and the first plum-black mass comes over the collar.

- Camera: (15297, -4263, 2676) to (15941, -5665, 3547). Looks at (16200, -2700, 0) to (16200, -2700, 0). FOV 90. Starts with: eases over in 1.25 s.
- Caption: "The seal is broken"
- Harvest crew (`Paris_Turn_Radio`, 5.9 s): The seal is gone! It's coming up! Everyone, leave the station! Run!
- Moves: The seal at 1.5 s, the growth after it. Soviet guards run; one is caught.
- Sound: Steel tearing, a deep wet rumble. Under it the crew's radio.
- Music: Starts with the seal: CnChorror/HorrorCNC_OA_WAV_Armageddon_Version_1

**2. Tour, 7.5-17.3 s (9.8 s).** The growth front spreads from the shaft towards the Arc de Triomphe, with player and Soviet units in one picture.

- Camera: (15069, -6922, 4854) to (17479, -5887, 7317). Looks at (16200, -2700, 0) to (15100, 650, 600). FOV 90. Starts with: eases over in 1.5 s.
- Caption: "Purple Death" / "It attacks everyone"
- Advisor (`Paris_Turn_Advisor`, 8.9 s): So that is what the crowns were for. They kept the Purple Death asleep under the city. And we switched them off.
- Moves: The growth front, at twice its game speed if the growth code allows it. Fighting goes on.
- Sound: Wet crackling, distant shots.
- Music: Holds low under the advisor.

**3. Return, 17.3-18.6 s (1.25 s).** Back to the player's own view. Fades under the game music.
<!-- end TurnArc -->

## The turn, nest at Les Invalides

<!-- begin TurnInvalides -->
**18.6 s in total.**

**1. Tour, 0.0-7.5 s (7.5 s).** The shaft at Les Invalides. The Harvest seal lifts, breaks and the first plum-black mass comes over the collar.

- Camera: (-17360, 217, 2676) to (-17218, -1197, 3547). Looks at (-16200, 1600, 0) to (-16200, 1600, 0). FOV 90. Starts with: eases over in 1.25 s.
- Caption: "The seal is broken"
- Harvest crew (`Paris_Turn_Radio`, 5.9 s): The seal is gone! It's coming up! Everyone, leave the station! Run!
- Moves: The seal at 1.5 s, the growth after it. Soviet guards run; one is caught.
- Sound: Steel tearing, a deep wet rumble. Under it the crew's radio.
- Music: Starts with the seal: CnChorror/HorrorCNC_OA_WAV_Armageddon_Version_1

**2. Tour, 7.5-17.3 s (9.8 s).** The growth front spreads from the shaft towards Les Invalides, with player and Soviet units in one picture.

- Camera: (-18385, -2185, 4854) to (-14850, -2777, 7317). Looks at (-16200, 1600, 0) to (-14850, 4800, 0). FOV 90. Starts with: eases over in 1.5 s.
- Caption: "Purple Death" / "It attacks everyone"
- Advisor (`Paris_Turn_Advisor`, 8.9 s): So that is what the crowns were for. They kept the Purple Death asleep under the city. And we switched them off.
- Moves: The growth front, at twice its game speed if the growth code allows it. Fighting goes on.
- Sound: Wet crackling, distant shots.
- Music: Holds low under the advisor.

**3. Return, 17.3-18.6 s (1.25 s).** Back to the player's own view. Fades under the game music.
<!-- end TurnInvalides -->

## The turn, nest at the Tower

<!-- begin TurnTower -->
**18.6 s in total.**

**1. Tour, 0.0-7.5 s (7.5 s).** The shaft at the Tower. The Harvest seal lifts, breaks and the first plum-black mass comes over the collar.

- Camera: (-10563, -11203, 2676) to (-10707, -12738, 3547). Looks at (-9000, -10300, 0) to (-9000, -10300, 0). FOV 90. Starts with: eases over in 1.25 s.
- Caption: "The seal is broken"
- Harvest crew (`Paris_Turn_Radio`, 5.9 s): The seal is gone! It's coming up! Everyone, leave the station! Run!
- Moves: The seal at 1.5 s, the growth after it. Soviet guards run; one is caught.
- Sound: Steel tearing, a deep wet rumble. Under it the crew's radio.
- Music: Starts with the seal: CnChorror/HorrorCNC_OA_WAV_Armageddon_Version_1

**2. Tour, 7.5-17.3 s (9.8 s).** The growth front spreads from the shaft towards the Tower, with player and Soviet units in one picture.

- Camera: (-12348, -13109, 4854) to (-10439, -14162, 7317). Looks at (-9000, -10300, 0) to (-6650, -7600, 0). FOV 90. Starts with: eases over in 1.5 s.
- Caption: "Purple Death" / "It attacks everyone"
- Advisor (`Paris_Turn_Advisor`, 8.9 s): So that is what the crowns were for. They kept the Purple Death asleep under the city. And we switched them off.
- Moves: The growth front, at twice its game speed if the growth code allows it. Fighting goes on.
- Sound: Wet crackling, distant shots.
- Music: Holds low under the advisor.

**3. Return, 17.3-18.6 s (1.25 s).** Back to the player's own view. Fades under the game music.
<!-- end TurnTower -->

## The break

<!-- begin Break -->
**24.8 s in total.**

**1. Tour, 0.0-7.3 s (7.3 s).** The Harvest base. Trucks and tanks turn round and drive west, under the camera.

- Camera: (11995, -30917, 5671) to (9239, -32568, 4554). Looks at (8200, -27500, 0) to (8000, -29500, 0). FOV 90. Starts with: eases over in 1.25 s.
- Caption: "The Soviets break"
- Harvest crew (`Paris_Break_Radio`, 6.3 s): All crews, leave Paris. I repeat, leave Paris. It is under the Tower.
- Moves: The retreat column. The crews leave everything else behind.
- Sound: Engines, horns, the radio order.
- Music: Starts: Orchestra/TensionOrchestra_BBM_02_Desperate_struggle

**2. Tour, 7.3-14.8 s (7.5 s).** Straight down into the stump. The paving breaks and the mother nest swells up. The camera rises through the hole in the first floor and does not lose sight of it.

- Camera: (-7721, -5334, 2330) to (-6388, -4663, 7786). Looks at (-8300, -5000, 0) to (-8300, -5000, 0). FOV 90. Starts with: hard cut.
- Advisor (`Paris_Break_Running`, 4.2 s): Harvest is running, Kommandant. But not from us.
- Moves: The heart opens at 1 s. The first beat makes dust jump off the iron.
- Sound: Paving cracks. Then one slow, very low beat every two seconds.
- Music: Music stops at the first beat.

**3. Tour, 14.8-23.3 s (8.5 s).** The hero picture of the opening again, from the same side: wreck, river, stump. Now the ground between the legs pulses and the arteries run out from it.

- Camera: (-875, -2957, 8833) to (4423, -3352, 10984). Looks at (-8000, -5000, 0) to (-6500, -4500, 0). FOV 90. Starts with: eases over in 2 s.
- Caption: "The mother nest"
- Advisor (`Paris_Break_Mother`, 5.6 s): This is the mother nest. All the others grew out of it.
- Moves: The living arteries light up one after another, away from the stump.
- Sound: The beat goes on. Steel groans.
- Music: Comes back with the arteries.

**4. Return, 23.3-24.8 s (1.5 s).** Back to the player's own view. Fades under the game music.
<!-- end Break -->

## Victory

<!-- begin Victory -->
**18.2 s in total.**

**1. Tour, 0.0-7.0 s (7 s).** Down through the first floor onto the mother nest. It sinks in, turns grey and stops.

- Camera: (-6590, -4377, 7301) to (-7301, -5000, 3484). Looks at (-8300, -5000, 0) to (-8300, -5000, 0). FOV 90. Starts with: eases over in 1.25 s.
- Advisor (`Paris_Win_Dead`, 5.9 s): It is dead, Kommandant. The growth is drying out in the whole city.
- Moves: The heart withers over the whole shot.
- Sound: The beat slows down. A last one. Wind.
- Music: Silence until the last beat.

**2. Tour, 7.0-17.0 s (10 s).** Back along the wreck and up, the widest picture of the Tower. The purple turns to grey dust, from the stump outwards.

- Camera: (1073, -4405, 8450) to (8646, -707, 11579). Looks at (-6000, -4900, 0) to (-1500, -4400, 0). FOV 90. Starts with: eases over in 2 s.
- Advisor (`Paris_Win_Kept`, 5.9 s): Harvest had thirty years to kill this thing. And they kept it instead.
- Moves: The growth withers. Units of both players stand around the stump.
- Sound: Wind, a loose cable, one engine.
- Music: Starts with the pull back: PostApoOrchestra/PostApoOrchestra_LastofUs_Wav

**3. Return, 17.0-18.2 s (1.25 s).** Back to the player's own view. Fades under the game music.
<!-- end Victory -->

## Defeat, south bank

<!-- begin DefeatSouth -->
**11.2 s in total.**

**1. Tour, 0.0-10.0 s (10 s).** The burning HQ on the south bank. The camera backs away until the empty bank and the road west are in the picture.

- Camera: (-11169, 31505, 3664) to (-11862, 34489, 7577). Looks at (-12500, 29200, 0) to (-12500, 27200, 0). FOV 90. Starts with: eases over in 1 s.
- Caption: "HQ destroyed" / "South bank"
- Advisor (`Paris_Lose_South`, 7.9 s): The HQ on the south bank is gone. We cannot hold Paris with one base. All units, pull out.
- Moves: Fire, smoke, collapsing parts; surviving units drive east.
- Sound: One late secondary explosion, then fire and wind.
- Music: Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav

**2. Return, 10.0-11.2 s (1.25 s).** Back to the player's own view. Fades under the game music.
<!-- end DefeatSouth -->

## Defeat, north bank

<!-- begin DefeatNorth -->
**11.2 s in total.**

**1. Tour, 0.0-10.0 s (10 s).** The burning HQ on the north bank. The camera backs away until the empty bank and the road west are in the picture.

- Camera: (11875, 26813, 3664) to (12500, 32056, 8359). Looks at (13000, 24400, 0) to (12500, 23400, 0). FOV 90. Starts with: eases over in 1 s.
- Caption: "HQ destroyed" / "North bank"
- Advisor (`Paris_Lose_North`, 7.9 s): The HQ on the north bank is gone. We cannot hold Paris with one base. All units, pull out.
- Moves: Fire, smoke, collapsing parts; surviving units drive east.
- Sound: One late secondary explosion, then fire and wind.
- Music: Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav

**2. Return, 10.0-11.2 s (1.25 s).** Back to the player's own view. Fades under the game music.
<!-- end DefeatNorth -->
