# The Purple Death on Ger_Warschau: spilled grain

**The rule, and the only line the player reads:** *"The Purple Death grows on spilled grain."*

The lore says the disease took wheat first. Paris shows it rising from under a city, as nests with a boss heart. Warsaw shows how it
travels: with the food. Every grain truck that is blown up, by the player or by its own crew, spills its load, and in seconds the spill
is a patch of black, wet, swollen wheat that closes the road for up to a minute. Then it has eaten the grain and dries out.

It adds no goal, no counter and no button. It gives a price to something the player does ten times on this map anyway: stopping a truck.

## Ideas that were weighed

| Idea | Verdict |
|---|---|
| **A. Spilled grain**: a destroyed truck becomes a short-lived bloom | **Chosen.** Comes from the map's own loop, is read at a glance, ends by itself, works for and against both sides |
| B. Tainted trucks: some loads are sick and harm the pocket that eats them | No. A sixth rule, needs an icon and an explanation, breaks the food sums |
| C. The river bed grows shut and narrows the crossings | No as a rule: punishes a slow landing and undoes the power station's gift. Kept as scenery, one barge |
| D. A fallen pocket is overgrown | No. Punishes the same loss twice and hides the pocket's own "fallen" look |
| E. Shooting the palm house lets the growth out on the west avenue | No. Nobody drives there, so it is a trap without a reason |
| F. Burning wheat strips to stop the growth at the Citadel | No. That is the firebreak of Act 2 |
| G. An infected silo in the vault | No. Touches the vault's fire clock |
| H. Killing Harvest's burner crew frees the growth on the convoy road | No. A side mission with its own rule |

## What happens

1. A truck with grain dies by weapons, or its crew scuttles it. Grain lies round the wreck. For **12 s** the heap swells and darkens.
2. The bloom opens: black growth creeps over **12 to 18 m**, ears of dead wheat up to 2.5 m high stand on it. Trucks that die within
   25 m of each other in those seconds make one larger bloom; a truck that dies inside a living bloom feeds it 10 s longer.
3. It lives **60 s, plus 10 s per further truck, at most 80 s**, then starves and dries from the centre out.

**The road is dry for the next convoy, always.** Usually by itself: 108 s at most after the first truck died, and convoys are 120 s apart.
But a convoy that was held up for a while before its trucks died would leave a living bloom for the next one, so a bloom also starves at
once when a loaded truck of a later convoy comes within 180 m.

**A captured truck stops in front of a bloom** (20 m) and drives on by itself when the road is dry. The player sees the bloom before its
bonnet, and the mission's display says "Purple Death ahead". If a bloom opens round a truck, it drives out instead.

**To units** (the existing growth code): infantry dies in about 6 s, hazmat suits are immune, a Panzer IV loses about 9.5 health per
second. It hurts everybody: Harvest raiders that run into it die too. It never blocks navigation.

**The choice.** Bring a squad and take the truck: food for a pocket, a clean road. Or shoot it from afar: no food, and that road belongs to
the bloom until somebody burns or shoots it away, at most a minute. On the Mostowa ramp or in a street this is also a weapon, because the next raid has to come through.

**Fighting it.** Eight direct hits of a Panzer IV on the heap (`BloomHits` in `DA_WAR_PurpleDeath`), fire, or patience. Shells tear holes that
close after 12 s. It gives nothing: the reward was the truck. Fire is the fast way and costs something: flame damage to a bloom counts
`FlameDamageFactor` = 2 times (same data asset; only on this map, Paris keeps 1). **Value still to be approved by the owner.**
Fire first has to heat a cold target: the shared health component takes no health until a threshold (default 50) is reached, and the target cools
down again when the flames pause. The factor works before that, so it also heats twice as fast. Damage is applied on the host only.

Measured on Ger_Warschau, one unit at a time, from the first damage, **with factor 1**:

| Who gets the order | Bloom | Cost |
|---|---|---|
| Panzer IV from 32 m (test map) | dead in 28 s; three together 10 s | none |
| Flamethrower tank from 60 m | dead in 14 s; it drives to 12 m by itself | 40 of 720 health |
| Flamethrower tank placed at 12.5 m | dead in 16 s | none left at the end of the run |
| Rifle squad (Scavengers) | dead in 30 s; it stops 33 to 36 m away by itself | none |
| Flamethrower squad alone, 3 times | not killed, it takes 28 to 36% of its health | 1 of 2 soldiers dead each time |
| Flamethrower squad ordered back after 12 s | not killed | both alive with about 74% |

How the factor was chosen: a fresh flamethrower squad walks 30 m to a full bloom, game without pictures, from the first damage to the end of the bloom.
Goal: 15 to 20 s, 8 of 10 squads win, the smallest factor that does it.

| Factor | Fights won | Time of a squad that faces the bloom | Health left per soldier when the bloom died |
|---|---|---|---|
| **2** | 10 of 10 | 15 to 18 s | 142 to 193 |
| 2.5 | 10 of 10 | 13 to 14 s | 183 to 208 |
| 3 | 4 of 5 | 10 s | 223 to 239 |
| 4 | 5 of 5 | 7 to 8 s | 249 to 264 |
| 5 | 4 of 5 | 6 to 7 s | 254 to 274 |

**No cover at a bloom.** In some of these fights the soldiers stood about 31 degrees off the bloom and fired past it, and lost. Cause: the cover finder
made cover points round the hit box of the bloom's target (6.6 x 6.6 x 2.9 m), and flame soldiers took them. Since 2026-12-25 the target and the bloom actor
carry the tag `NoCover` (`RTSCoverFinderConstants::NoCoverActorTag`), and the cover finder passes over actors with it.

**A target that stands in the road.** The plates of the next chapter lift the street level that the growth reads, and with it the target: its hit box
started 14 to 17 cm over the road. A kneeling man holds his flame thrower 54 to 65 cm high, and his lower flame falls 20 cm per metre; from more than
about 2.6 m it passed under the box into the road, and he did half the damage. So `SinkTarget` puts the box 20 cm under the lowest ground at its foot and
adds a low rim, 90 cm further out and up to 10 cm over the street level. The rim is low on purpose: a wall beside a bloom still stops every shell.
Test: `RTS.WarsawDeath.LowFlamesMeetTheTarget`.

Measured on Ger_Warschau, factor 2, plates always on, 2026-12-25: 20 of 20 fights won with the camera on the men (15.0 to 18.0 s, 147 to 178 health left
per man), all 934 flame rays on the target, both men kneeling in 10 of the fights; 20 of 20 with the men out of the picture (15.3 to 17.7 s, 908 of 908
rays). No burst went to the sky or past the bloom. The men stop where they did before, 6.3 to 6.7 m from the middle, and lose health there as before. A Panzer IV
needs 25 s from 32 m (28 s on the test map before).

**Enemies first.** Units shoot a bloom by themselves only while no vehicle or soldier of the enemy is within 95 m of it (`QuietRangeCm`, twice
the longest reach of a direct gun). When one comes, they let go of the bloom and pick the enemy. An attack order on the bloom always counts.
Harvest's units obey the same rule, so a convoy guard is not held up.

**Where grain stays dead** (no bloom, only spilled grain): the Citadel (19500, -17000) r 90 m; the three pocket yards r 35 m; the five
crossings r 20 m; the player's HQ r 60 m; the three Radixite fields r 25 m (that they feed the growth is an Act 3 secret). After the breach
nothing new opens and what lives starves within 10 s, so the vault keeps its own clock. At most 4 blooms live at a time and 24 per match
(the growth code has room for 32); past that the grain stays dead.

**Over the mission clock**

| Phase | Reach of one truck | Front | Fixed places |
|---|---|---|---|
| 0 Praga | 12 m | 90 cm/s | The first truck in Praga; a few dead patches in the wheat fields |
| 1 The Vistula | 12 m | 90 cm/s | The barge has crept 8 m out of its hull |
| 2 The pockets | 14 m | 110 cm/s | Half of the wheat dead; barge to 20 m by the end |
| 3 The Citadel | none new | none | Fields all dead |

## Fixed places

| What | At (cm) | Clear of |
|---|---|---|
| **First sight.** Wrecked Zil grain truck on its side in a collapsed house lot, small living bloom (9 m) | (-4800, 23750) | On purpose touches the shoulder of Targowa, the player's first road; 17 of its 22 m stay free. Opens by itself at the start, never starves, can be shot |
| **Barge** with rotten grain, growth creeping over the dry bed | hull 6 (-23500, 10342), 20 m | Czerniakow ford 60 m, raft 95 m, raid routes 49 m |
| **Harvest's trial wheat**, six crushable plots on the glacis: own tufts of real blades (`SM_WAR_DEA_WheatTuft_A/B/C`, 56 to 104 triangles) in sowing rows with soil between them, old grey-brown straw, uneven in height and frayed at the edge, with trodden spots and one pair of wheel tracks, stakes with cord and a painted sign ("ОПЫТНЫЙ ПОСЕВ", trial sowing). Dry and harmless; patches of black-brown, sunken ears grow with each phase | (27977,-18777), (24200,-11700), (26600,-12600), (13700,-10800), (10100,-21600), (19400,-23700) | Roads 2.5 m or more, fort wall 4.6 m |
| **Palm house beds**, six test beds from green to dead under the glass | (-23700, -35800) | Inside the 15 x 26 m house |

How to read it: **wet and shining is alive and kills; dry and dull is dead.** The fields and beds are always dry.

## What the player sees

The growth's own ground cover from Paris, but no funnel and no heart. The body is a sagging mound of fermented grain, split along wet seams
with a faint purple light, and out of it and over the cover stand ears: stalks like wet cord with swollen, plum-black grains. The disease
has the shape of what it ate. No neon: light only inside the cracks.

**Over pavements.** The road meshes of the map have no collision and lie 5 cm (road) and 14 cm (pavement) over the ground that the growth
measures, while its cover is only 6 cm thick in places. So `UWarsawBloomFooting` lays an invisible plate (20 x 20 x 12 cm) on the middle of each
2 m cell from 4 s before a bloom opens until the growth has read its ground, a few seconds later. Within 7 m of the middle the growth uses one street level, read on a ring at 9 m;
for that one moment 12 plates on the ring lift it over the highest ground of the disc. The thinnest cover then lies 18 cm over the ground.
The growth looks through every funnel that it ever had, by object number, and the engine gives the number of a destroyed funnel to a later actor. Such a
bloom's plates were not seen: on the map 6 of 10 later blooms stood as low as without plates. `SpawnBloomActor` now takes another actor when the number is
known (10 of 10 lifted; `WAR.Death.CheckNumbers 0` shows the old behaviour).
The plates ignore every collision channel and the navmesh; only a search by object type can hit one. `WAR.Death.Plates` counts them,
`WAR.Death.Ground` checks a living bloom every half metre.

**The heap** is poured grain: low ridge, flanks of 26 degrees, frayed foot with loose grains. Its shape is in `grain_heap_shape.py`.

## Cost

Four grown blooms on Ger_Warschau at `scalability 3`, graphics time per frame, 2026-12-25: 9.19 to 9.25 ms with them, 8.22 and 8.30 ms without, so
about 0.95 ms. The ears are about 0.65 ms of that; ground cover and mound are within the spread of the measurement. Kept as it is. Options if it ever
has to be cheaper, not measured: ears without shadows, or fewer ears at the rim.

Laying the plates takes 0.11 to 0.15 ms per step on average, with 1 to 3 of about 216 steps over 1 ms (4.6 ms at most in that game). Steps of 2.7 and
4.5 ms also come when only the fixed places at the start of the map lay plates. One step of 9.2 ms was seen once and is not explained.

Design limits: at most 4 living blooms with 160 ears each in 3 instanced draws, polled 4 times a second; wheat patches in 3 draws each, no tick;
nothing at all until the first grain falls.

## Calls for the mission

`UWarsawDeathSubsystem` (world subsystem, C++ and Blueprint). Trucks report by themselves through `WarsawGrainCargo`, a component on the
truck Blueprint. Numbers live in `DA_WAR_PurpleDeath`.

| Call | When | Arguments |
|---|---|---|
| `SetDeathPhase` | start of each main stage and every checkpoint | `Phase` 0-3 as above, `bInstant` true for skip-forward |
| `OnFirstBloom` (event) | bind at begin play | location; show the one line, once |
| `AddDeadGround` | when the HQ deploys | HQ location, 6000 |
| `SpillGrain` | only for scripted spills | location, number of trucks |
| `GetIsRoadOvergrown` | in the drive step of a captured truck, about once a second | truck location, goal; true = stand still |
| `EndAllBlooms` | end cinematics, or if a camera needs a clean road | `bInstant` |

For tests: `WAR.Death.Spill [trucks]` (under the camera), `WAR.Death.Phase <0-3> [instant]`, `WAR.Death.Show <cover | ears | mound | heap> <0 | 1>`, `WAR.Death.End`, `WAR.Death.Kneel <x> <y> <radius>` (soldiers of player 1 kneel; works only while they are in the picture).
