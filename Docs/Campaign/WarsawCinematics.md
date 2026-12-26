# Warsaw: films

Written 2026-12-25 for `Ger_Warschau`, layout C. Mission: [WarsawMission.md](WarsawMission.md). Lines:
[WarsawVoiceLines.md](WarsawVoiceLines.md). Camera paths are checked against the layout and
measured on the map of 2026-12-25 03:40.

- Data: `Source/Tools/WarsawMap/cinema/shots.json`. Edit it there. `build_cinema.py` rewrites the shot blocks below.
- Pictures: `run_stills.sh` for real ones (`Saved/Warsaw/cinema/stills/`), `preview.py` for a quick storyboard (`Saved/Warsaw/cinema/<film>.png`).
- In the game the films come from `DA_Warschau_Films`. The mission builds that asset from `shots.json`; build it again after a change.

## The picture to remember

The camera comes over the escarpment and the brick wall, and four grain silos move to the middle of the picture. The opening ends there, with one last cut to the HQ.
The breach, the victory and the defeat go back to the same silos: whole, burning, saved or black.

## Rules used

- Every film is one call of `PlayCameraTour` (`shots.json` holds the `Shots` and `Settings` pins). All can be skipped with Space. The
  opening has the place and date card inside it, so there is one film and one skip.
- The camera has a fixed field of view of 90 degrees and never looks flatter than 40 degrees down, so no shot has a horizon.
- `bPawnFollowsFocus` is on, because the upper city lies 12 m above the river road.
- Coordinates are cm in the map (+X north, +Y east).
- Far jumps are hard cuts. Films in the middle of the battle ease over from the player's view.
- The game keeps running during a film. Films in the battle stay at 12 s or less.
- **1944:** the opening says in three sentences what happened. The picture shows only empty streets, with no music. The camera looks
  south there. The ground between brewery and Citadel is no subject of any film and has no caption. It does lie in the background of the
  brewery and vault shots: keep it plain rubble there, with nothing that draws the eye.

## What the mission needs to do

1. **Only the first** pocket that joins and the first that falls get a film. Later ones get the line by radio.
2. **Breach:** set silo 1 to burning 2 s into shot 2. Start the vault clock when the film ends or is skipped, so that watching costs no
   seed.
3. **Second way:** set `WAR_SecondWay` to open 1.5 s into the film.
4. **Joined and fallen:** set the pocket's state when the film starts.
5. **Skip:** shots that are skipped never report. Set every state from `BP_OnCameraTourFinished` too.
6. **Victory and defeat:** play the film first, show the result screen after it. Victory by seed saved: 65% or more `VictoryMost`, 30% to
   65% `VictoryHalf`, less `VictoryLittle`. With no pocket alive the usual result is `VictoryLittle`; its line fits that too.
   The last shot of every victory film is the Old Town square. If the Old Town has fallen, play only the first shot and say the second line
   (`Warsaw_Win_*_Zawada`) by radio.
   Hide the Harvest banners in the Citadel (`WAR_LRV_HarvestBanner_*`) when a victory film starts.
7. **Defeat in Praga:** the shot looks at the HQ's start position. If the HQ stands elsewhere, move both focus points by the same
   distance and keep the camera inside the play area.
8. **Two films at once:** a film that comes due while another one plays is dropped, and its line plays by radio. Breach, victory and defeat
   go first.
9. **Music:** the tour has no music track. The music rows name files in `/Game/RTS_Survival/Sounds/Music/`; nobody has listened to them
   against the picture.

## Opening

<!-- begin Opening -->
**Opening, 59.2 s.** Starts: Begin play, after Press To Start.

**1. 0.0-13.6 s (13.6 s).** From the Praga beach over the dry Vistula, looking west: sand, the black channels, wrecks, the stranded steamer on the island, the city behind.

- Camera: (-4064, 17365, 4940) to (-4579, 15261, 7292). Looks at (-3500, 12000, -270) to (-5500, 6500, -100). Starts with: hard cut.
- Title card, first 6.2 s: Warschau / The dry Vistula / 1976
- Advisor (`Warsaw_Open_River`, 6.9 s, from 6.2 s): The Vistula, Kommandant. In 1944 the Red Army stopped on this bank. We start on it.
- Moves: Dust over the bed, crows on the steamer, one Harvest lamp on the island.
- Sound: Wind, loose rope on steel, crows. Music: Fade in from black: PostApoOrchestra/PostApo_Orchestra_TheFog_Wav

**2. 13.6-29.4 s (15.8 s).** From the Royal Castle south along street after street of empty housefronts, to the ruin of the Prudential tower.

- Camera: (2516, -13752, 6179) to (-1930, -15126, 7452). Looks at (-1500, -12600, 1200) to (-8400, -14900, 1200). Starts with: hard cut.
- Advisor (`Warsaw_Open_1944`, 14.8 s, from 0.6 s): That summer the city rose against us. German troops killed more than a hundred and fifty thousand of its people, and then burned the city down, house by house. The Poles over there are their children. They owe us nothing.
- Moves: Nothing moves except smoke and birds. No soldiers, no fighting.
- Sound: Wind only. Music: None. The music stops for this line.

**3. 29.4-38.8 s (9.4 s).** The Old Town yard behind its barricades, lamps in the cellar windows. Behind it the dark wall of the Citadel.

- Camera: (1519, -14934, 7099) to (2211, -12137, 5884). Looks at (6800, -12800, 1200) to (7400, -12500, 1200). Starts with: hard cut.
- Caption: "Old Town"
- Advisor (`Warsaw_Open_Pockets`, 8.5 s, from 0.5 s): They still hold three places in the ruins. Harvest starves them, and drives every grain truck past them to the Citadel.
- Moves: A queue at a soup kettle, a flag in the yard, a Harvest patrol on the glacis.
- Sound: A spoon on a tin plate, low voices. Music: Low strings come in.

**4. 38.8-42.2 s (3.4 s).** The brewery yard with its cold chimney and barricaded gate.

- Camera: (-15816, -31207, 6409) to (-16228, -30432, 5882). Looks at (-13500, -27500, 1200) to (-13300, -27400, 1200). Starts with: hard cut.
- Caption: "Brewery"
- Moves: Two people carry one sack across the yard.
- Sound: A chain hoist. Music: Low strings.

**5. 42.2-45.6 s (3.4 s).** The power station by the river: the hall, the cold chimneys and the empty gun rings on the long roof by the road.

- Camera: (-8771, -6060, 5516) to (-9362, -5876, 4905). Looks at (-10800, -1900, 0) to (-10800, -1700, 0). Starts with: hard cut.
- Caption: "Power station"
- Moves: A sentry walks along the roof edge, if the pocket has one there.
- Sound: Wind in the stacks. Music: Low strings.

**6. 45.6-55.0 s (9.4 s).** Over the escarpment and the brick wall into the Citadel. The four silos of the seed vault come to the middle of the picture and stay there.

- Camera: (20532, -8654, 7674) to (17316, -14301, 5616). Looks at (18600, -14600, 1200) to (17059, -19199, 1200). Starts with: hard cut.
- Caption: "The Citadel" / "Seed vault"
- Advisor (`Warsaw_Open_Vault`, 8.5 s, from 0.5 s): And that is where it goes, the seed vault. Clean grain and clean seed. We need it, and so do they.
- Moves: A grain truck unloads at the conveyor. Guards on the wall, the battery's barrels.
- Sound: Conveyor, engines, a loudspeaker without clear words. Music: The theme opens when the silos fill the picture.

**7. 55.0-58.0 s (3 s).** The player's HQ in its yard in Praga. The camera slides over it and ends looking west, down the road to the river.

- Camera: (9500, 36453, 4550) to (9500, 35656, 4242). Looks at (9500, 31400, 0) to (9500, 30600, 0). Starts with: hard cut.
- Moves: Engines start, exhaust.
- Sound: The truck's engine. Music: The mission's own music takes over.

Back to the player's view in 1.2 s.
<!-- end Opening -->

## The first landing is held

Three versions, one per crossing.

<!-- begin Landing -->
**LandingNorth, 10.1 s.** Starts: The first landing is held, at the barge bridge, under the Old Town.

**1. 0.0-8.8 s (8.8 s).** The player's units climb the slipway out of the river bed and spread out on the river road. The camera rises until the escarpment and the city stand over them.

- Camera: (7765, 4258, 3913) to (9513, 4407, 6106). Looks at (8500, 800, -300) to (8500, -2800, 0). Starts with: eases over in 1.25 s.
- Caption: "The west bank"
- Zawada (`Warsaw_Land_Crossed`, 7.4 s, from 0.9 s): In 1944 I waited weeks for somebody to cross that river. I did not expect you.
- Moves: The units keep driving. Birds go up from the quay.
- Sound: Tracks on stone, engines, then wind. Music: One held note.

Back to the player's view in 1.25 s.

**LandingMiddle, 10.1 s.** Starts: The first landing is held, at the pontoon wreck, at the Karowa ramp.

**1. 0.0-8.8 s (8.8 s).** The player's units climb the slipway out of the river bed and spread out on the river road. The camera rises until the escarpment and the city stand over them.

- Camera: (-6235, 7058, 3913) to (-4487, 7507, 6106). Looks at (-5500, 3600, -300) to (-5500, 300, 0). Starts with: eases over in 1.25 s.
- Caption: "The west bank"
- Zawada (`Warsaw_Land_Crossed`, 7.4 s, from 0.9 s): In 1944 I waited weeks for somebody to cross that river. I did not expect you.
- Moves: The units keep driving. Birds go up from the quay.
- Sound: Tracks on stone, engines, then wind. Music: One held note.

Back to the player's view in 1.25 s.

**LandingSouth, 10.1 s.** Starts: The first landing is held, at the Czerniakow ford.

**1. 0.0-8.8 s (8.8 s).** The player's units climb the slipway out of the river bed and spread out on the river road. The camera rises until the escarpment and the city stand over them.

- Camera: (-15645, 8630, 3913) to (-17261, 8438, 6106). Looks at (-16500, 5200, -300) to (-16500, 1200, 0). Starts with: eases over in 1.25 s.
- Caption: "The west bank"
- Zawada (`Warsaw_Land_Crossed`, 7.4 s, from 0.9 s): In 1944 I waited weeks for somebody to cross that river. I did not expect you.
- Moves: The units keep driving. Birds go up from the quay.
- Sound: Tracks on stone, engines, then wind. Music: One held note.

Back to the player's view in 1.25 s.
<!-- end Landing -->

## The first pocket joins

<!-- begin Joined -->
**JoinedBrewery, 9.6 s.** Starts: The brewery is the first pocket to join.

**1. 0.0-8.3 s (8.3 s).** Low in the brewery's yard, at the food store and the flag. The camera backs away until the hall and the gate are in the picture.

- Camera: (-13201, -27949, 3215) to (-14806, -28139, 3771). Looks at (-11700, -26500, 1200) to (-12100, -26700, 1200). Starts with: eases over in 1.25 s.
- Caption: "The brewery joins"
- Bednarz (`Warsaw_Joined_Brewery`, 6.9 s, from 0.9 s): The kettles are hot again. Now we bake properly, and every sack goes further.
- Moves: Smoke comes out of the chimney for the first time.
- Sound: A steam whistle, once. Music: A short, quiet version of the theme.

Back to the player's view in 1.25 s.

**JoinedPower, 9.8 s.** Starts: The power station is the first pocket to join.

**1. 0.0-8.5 s (8.5 s).** Low in the power station's yard, at the flag beside the boiler hall. The camera backs away until the river shows behind it.

- Camera: (-11079, -3942, 2015) to (-10859, -4869, 2700). Looks at (-10100, -2100, 0) to (-10300, -1700, 0). Starts with: eases over in 1.25 s.
- Caption: "The power station joins"
- Iskra (`Warsaw_Joined_Power`, 7.2 s, from 0.9 s): Everybody here has eaten. The guns on the roof are manned. We watch the river for you.
- Moves: The roof guns turn towards the river.
- Sound: Turbines run up, then the guns train. Music: A short, quiet version of the theme.

Back to the player's view in 1.25 s.

**JoinedOldTown, 11.4 s.** Starts: The Old Town is the first pocket to join.

**1. 0.0-10.2 s (10.2 s).** Low in the Old Town square, at the flag and the kitchen fire, with the gabled houses behind.

- Camera: (5499, -12992, 3284) to (4431, -13382, 4028). Looks at (7500, -13800, 1200) to (7800, -13500, 1200). Starts with: eases over in 1.25 s.
- Caption: "The Old Town joins"
- Kret (`Warsaw_Joined_OldTown`, 8.8 s, from 0.9 s): We have eaten, so now we dig. There is a bricked-up door under the Citadel wall. Give us some time.
- Moves: Fighters climb out of the cellars. Picks and lamps go down into the tunnel.
- Sound: Voices, picks on brick. Music: A short, quiet version of the theme.

Back to the player's view in 1.25 s.
<!-- end Joined -->

## The first pocket falls

<!-- begin Fallen -->
**FallenBrewery, 8.6 s.** Starts: The brewery is the first pocket to fall.

**1. 0.0-7.3 s (7.3 s).** The brewery's yard from the other side than in the joined film, burnt and empty. The camera backs away from it.

- Camera: (-11541, -30609, 5362) to (-12486, -33094, 6656). Looks at (-13300, -27300, 1200) to (-13300, -27300, 1200). Starts with: eases over in 1.25 s.
- Caption: "The brewery has fallen"
- Zawada (`Warsaw_Fallen_Brewery`, 5.9 s, from 0.9 s): The brewery has fallen. Bednarz got some of them out. Not all.
- Moves: Fire, a Harvest flag, people leaving through the ruins.
- Sound: Fire. No screams. Music: None.

Back to the player's view in 1.25 s.

**FallenPower, 8.8 s.** Starts: The power station is the first pocket to fall.

**1. 0.0-7.6 s (7.6 s).** The power station's yard from the other side than in the joined film, burnt and empty. The camera backs away from it.

- Camera: (-10279, 1811, 4162) to (-11841, 3806, 5592). Looks at (-10800, -1900, 0) to (-10800, -2100, 0). Starts with: eases over in 1.25 s.
- Caption: "The power station has fallen"
- Zawada (`Warsaw_Fallen_Power`, 6.3 s, from 0.9 s): The power station is lost. Iskra kept firing until the food was gone.
- Moves: Fire, a Harvest flag, people leaving through the ruins.
- Sound: Fire. No screams. Music: None.

Back to the player's view in 1.25 s.

**FallenOldTown, 8.8 s.** Starts: The Old Town is the first pocket to fall.

**1. 0.0-7.6 s (7.6 s).** The Old Town's yard from the other side than in the joined film, burnt and empty. The camera backs away from it.

- Camera: (9707, -9747, 5362) to (12152, -9175, 6792). Looks at (7400, -12700, 1200) to (7300, -12700, 1200). Starts with: eases over in 1.25 s.
- Caption: "The Old Town has fallen"
- Zawada (`Warsaw_Fallen_OldTown`, 6.3 s, from 0.9 s): The Old Town has fallen. Some of them got out through the cellars.
- Moves: Fire, a Harvest flag, people leaving through the ruins.
- Sound: Fire. No screams. Music: None.

Back to the player's view in 1.25 s.
<!-- end Fallen -->

## The second way is open

<!-- begin SecondWay -->
**SecondWay, 9.4 s.** Starts: The Old Town has dug the second way open.

**1. 0.0-8.2 s (8.2 s).** The foot of the Citadel wall north of the Old Town. The bricked-up door bursts outwards and dust rolls down the slope.

- Camera: (15346, -10765, 3805) to (13990, -10367, 4877). Looks at (16372, -12695, 1200) to (16450, -13100, 1200). Starts with: eases over in 1.25 s.
- Caption: "The second way is open"
- Kret (`Warsaw_SecondWay_Open`, 6.6 s, from 1.2 s): Kret here. The way is open, wide enough for your tanks. Mind your heads.
- Moves: The wall opens at 1.5 s. Lamps come out of the dust.
- Sound: A dull blast, bricks sliding. Music: A low drum.

Back to the player's view in 1.25 s.
<!-- end SecondWay -->

## The breach

<!-- begin Breach -->
**BreachGate, 11.4 s.** Starts: The Citadel is breached by the main gate.

**1. 0.0-3.2 s (3.2 s).** The broken main gate, dust still falling, the player's units in front of it.

- Camera: (27066, -18731, 4188) to (27348, -19128, 4618). Looks at (24561, -18644, 1200) to (24300, -18700, 1200). Starts with: eases over in 1 s.
- Caption: "The Citadel is open"
- Moves: The doors fall inwards.
- Sound: Steel on stone. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 3.2-10.4 s (7.2 s).** The four silos. Fire runs up the conveyor and into the first one.

- Camera: (20019, -19165, 5337) to (20954, -19809, 5725). Looks at (16591, -18622, 1200) to (16604, -18562, 1200). Starts with: eases over in 1.2 s.
- Caption: "The vault is burning"
- Director of Harvest (`Warsaw_Breach_Burn`, 6.3 s, from 0.5 s): They are inside. Burn the vault. All of it, to the last grain.
- Moves: Silo 1 catches fire at 2 s. Guards run from it.
- Sound: The Director on the loudspeakers, then the fire takes hold. Music: Goes on into the fight.

Back to the player's view in 1 s.

**BreachSecondWay, 11.4 s.** Starts: The Citadel is breached by the second way.

**1. 0.0-3.2 s (3.2 s).** The second way, the player's units going through it.

- Camera: (15282, -10951, 3651) to (15359, -10566, 4098). Looks at (16372, -12695, 1200) to (16420, -12950, 1200). Starts with: eases over in 1 s.
- Caption: "The Citadel is open"
- Moves: Units climb out of the breach into the court.
- Sound: Engines echo off brick. Music: Starts: CNCTension/CNCTension_BBM_06_Rush

**2. 3.2-10.4 s (7.2 s).** The four silos. Fire runs up the conveyor and into the first one.

- Camera: (17498, -15758, 5337) to (17155, -14675, 5725). Looks at (17015, -19195, 1200) to (17076, -19200, 1200). Starts with: eases over in 1.2 s.
- Caption: "The vault is burning"
- Director of Harvest (`Warsaw_Breach_Burn`, 6.3 s, from 0.5 s): They are inside. Burn the vault. All of it, to the last grain.
- Moves: Silo 1 catches fire at 2 s. Guards run from it.
- Sound: The Director on the loudspeakers, then the fire takes hold. Music: Goes on into the fight.

Back to the player's view in 1 s.
<!-- end Breach -->

## Victory

<!-- begin Victory -->
**VictoryMost, 11.1 s.** Starts: Vault reached, 65% of the seed or more saved.

**1. 0.0-4.7 s (4.7 s).** Whole silos, a thin line of smoke. Player units and Poles stand between them.

- Camera: (18746, -16237, 5337) to (19826, -15862, 5804). Looks at (16805, -19115, 1200) to (16738, -19060, 1200). Starts with: eases over in 1 s.
- Advisor (`Warsaw_Win_Most`, 3.9 s, from 0.3 s): Most of the seed is safe, Kommandant.
- Moves: People open the seed store and carry sacks out.
- Sound: The fire dies down, a hatch opens, grain runs. Music: Starts: TopSecret_WW2Music/wav/Themes/Victory

**2. 4.7-10.6 s (5.9 s).** The Citadel and the silos behind the Old Town. All four silos stand. The camera comes down into the square and ends on the kitchen fire and the Polish flag.

- Camera: (1797, -14422, 7065) to (4773, -13392, 3759). Looks at (7900, -12900, 1200) to (7700, -13700, 1200). Starts with: hard cut.
- Caption: "Warszawa"
- Zawada (`Warsaw_Win_Most_Zawada`, 5.2 s, from 0.3 s): There is soup, neighbour. Barley, always barley. Come and eat.
- Moves: People around the fire, smoke from the kitchen.
- Sound: A bicycle bell, far off. Wind. Music: Goes on under the result screen.

Back to the player's view in 0.5 s.

**VictoryHalf, 11.9 s.** Starts: Vault reached, 30% to 65% saved.

**1. 0.0-5.9 s (5.9 s).** Two silos black, two whole. Buckets go from hand to hand.

- Camera: (18746, -16237, 5337) to (19826, -15862, 5804). Looks at (16805, -19115, 1200) to (16738, -19060, 1200). Starts with: eases over in 1 s.
- Advisor (`Warsaw_Win_Half`, 5.2 s, from 0.3 s): The fire is out. About half of the seed is safe.
- Moves: People open the seed store and carry sacks out.
- Sound: The fire dies down, a hatch opens, grain runs. Music: Starts: PostApoOrchestra/PostApoOrchestra_LastofUs_Wav

**2. 5.9-11.4 s (5.5 s).** The Citadel and the silos behind the Old Town. Some of the silos are black. The camera comes down into the square and ends on the kitchen fire and the Polish flag.

- Camera: (1797, -14422, 7065) to (4773, -13392, 3759). Looks at (7900, -12900, 1200) to (7700, -13700, 1200). Starts with: hard cut.
- Caption: "Warszawa"
- Zawada (`Warsaw_Win_Half_Zawada`, 4.8 s, from 0.3 s): Half is enough to plant. Come and eat, neighbour.
- Moves: People around the fire, smoke from the kitchen.
- Sound: A bicycle bell, far off. Wind. Music: Goes on under the result screen.

Back to the player's view in 0.5 s.

**VictoryLittle, 11.9 s.** Starts: Vault reached, less than 30% saved.

**1. 0.0-5.9 s (5.9 s).** Three burnt shells and one silo with a scorched roof.

- Camera: (18746, -16237, 5337) to (19826, -15862, 5804). Looks at (16805, -19115, 1200) to (16738, -19060, 1200). Starts with: eases over in 1 s.
- Advisor (`Warsaw_Win_Little`, 5.2 s, from 0.3 s): The fire took most of it. We saved what we could.
- Moves: People open the seed store and carry sacks out.
- Sound: The fire dies down, a hatch opens, grain runs. Music: Starts: PostApoOrchestra/PostApoOrchestra_LastofUs_Wav

**2. 5.9-11.4 s (5.5 s).** The Citadel and the silos behind the Old Town. Most of the silos are black. The camera comes down into the square and ends on the kitchen fire and the Polish flag.

- Camera: (1797, -14422, 7065) to (4773, -13392, 3759). Looks at (7900, -12900, 1200) to (7700, -13700, 1200). Starts with: hard cut.
- Caption: "Warszawa"
- Zawada (`Warsaw_Win_Little_Zawada`, 4.8 s, from 0.3 s): Seed is seed. Come, neighbour, help us plant it.
- Moves: People around the fire, smoke from the kitchen.
- Sound: A bicycle bell, far off. Wind. Music: Goes on under the result screen.

Back to the player's view in 0.5 s.
<!-- end Victory -->

## Defeat

<!-- begin Defeat -->
**DefeatVault, 8.5 s.** Starts: The last silo has burnt out.

**1. 0.0-8.0 s (8 s).** Four burnt silos. The camera backs away until the whole Citadel is in the picture, grey with ash.

- Camera: (18789, -16267, 5337) to (20831, -14954, 6998). Looks at (16798, -19110, 1200) to (16731, -19054, 1200). Starts with: eases over in 1 s.
- Caption: "The seed is lost"
- Zawada (`Warsaw_Lose_Vault`, 4.8 s, from 1.5 s): Thirty years of seed, and now it is smoke.
- Moves: The last roof falls in. Ash drifts over the court.
- Sound: The roof, then only wind. Music: Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav

Back to the player's view in 0.5 s.

**DefeatHQ, 8.5 s.** Starts: The HQ is destroyed.

**1. 0.0-8.0 s (8 s).** The burning HQ in Praga, seen low from the side. The camera backs away and turns west until the road to the river is in the picture.

- Camera: (8004, 32518, 2409) to (8092, 35249, 4885). Looks at (9500, 30300, 0) to (9500, 29600, 0). Starts with: eases over in 1 s.
- Caption: "HQ destroyed" / "Praga"
- Advisor (`Warsaw_Lose_HQ`, 5.6 s, from 1.2 s): The HQ is gone, Kommandant. All units, pull out to the east.
- Moves: Fire, collapsing parts, surviving units drive east.
- Sound: One late explosion, then fire and wind. Music: Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav

Back to the player's view in 0.5 s.
<!-- end Defeat -->
