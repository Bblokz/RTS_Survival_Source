# The Purple Death on Coop_Paris

System: [PurpleDeathGrowthSystem.md](PurpleDeathGrowthSystem.md). Mission: [ParisCoopMission.md](../Campaign/ParisCoopMission.md)
sections 6 and 7. Seam with the mission: [ParisCoopBuild.md](../Campaign/ParisCoopBuild.md) section 8. Numbers are starting values.

## Look

Plum-black wet glue over everything low, raised vessels that run away from the source, a faint slow pulse in the thick
vessels only. No neon, no glowing edge. The front is a thick ragged lip, never a flat decal.

**Wet look (Paris only).** After `SetDangerous(true)` the cover wears `M_PD_GroundWet` and `M_PD_DetailWet`, vehicles `M_PD_VehicleCoat`, ruins
`Functions/MF_PurpleDeathCoat`; the bodies wear `MI_PD_<body>Wet` when the project setting `bWearsWetBodies` is on. Warsaw keeps `M_PD_Ground`,
`M_PD_Detail` and `M_PD_Organism`, which the wet look never writes. Rules that cost a round each:
- **Roughness of flat skin stays above 0.42.** Below about 0.4 Lumen traces reflections for it, and the whole ground then costs 1.8 ms instead of
  0.4. Only the crests of the vessels are smoother.
- **Colour comes from metal, not from light.** The skin is so dark that a white shine of 1 % hides its purple and the ground turns silver in the sun.
  So the skin is partly metallic (`Tint` 0.65) with its own purple; only crests and pools have a small white shine.
- **Brightness:** `Lift` 1.6, `ShadeLift` 0.22 (own light, keeps purple in shade), `GlowStrength` 0.20.
- **Low sun:** a flat sun mirrors white in any wet surface, and from high up the ground turned pale gold. The struct `FPurpleDeathWet` (`LowSun`,
  `Dusk`, `Lean`, `Tame`) takes that away: full strength for a sun below 14 degrees, nothing above 30. So the ground, bodies and coats look
  different in a light with a low sun. Numbers on `M_PD_GroundWet`: `DuskShine` 0.8 (brightness of the sunlit skin), `DuskRed` 0.29 (lower =
  bluer, higher = magenta), `DuskGlint` 1 (small pale lights on the crests), `DuskTame` 0 = off. Paris (12 degrees) is the only map with growth
  that uses it. `Ger_Warschau` (40 degrees) has houses with the same wall material, but no coat there, and the rule only runs under a coat.
- **Veins of a wrapped house** glow with its weakness (`VeinGlow` 1, period 4.5 s): a healthy wall has none, a wall about to fall the most. The
  smaller the piece, the fewer veins; pieces under 1.5 m have none, and from 75 m on none are drawn. Two pictures of a weak wall compare only at
  the same moment of the pulse. Walls have more own light than the ground (`ShadeLift` 0.42).
- **Coat of the stones** (`M_PD_RubbleCoat`) is pulled 2 cm towards the camera, or pale edges stay open, and takes no decals, or street dirt lies
  on it as white patches. After the nest's death it dries and crumbles from 9 to 21 s; the game takes it off at 22 s.
- **What keeps it cheap:** fine film only within about 45 m, large shapes of the ground worked out per vertex, one projection on stones instead of
  up to three, a house reads the front edge only near the front. `wet/check_hlsl.py` counts the instructions and texture reads.
- **Change it:** `Source/Tools/PurpleDeathGrowth/build_wet_look.py` writes copies to `Tests/Look`; `wet/job.sh` photographs them; `wet/live.sh` saves
  the judged script into the files of the game, checks every user of the functions and puts the old files back if anything fails.
- **Pictures of two versions:** change every surface first, then take all pictures; take walls early, because the growth eats them.
- **Pictures:** `danger 1` belongs in every view script, or the old Warsaw cover shows. Houses are only wrapped with `-RTSRuinFallCatalog=...`.
  Never use `-PurpleDeathScript` in a real match: it unpauses the world, and the match then refuses to start (`world_changed`). There
  `wet/mission.sh` photographs with a Python camera (`-PDMatchShots=`).

## Stages

| | Nests (Arc, Invalides, Tower) | Arteries | Mother nest (Heart) |
|---|---|---|---|
| Size | body 8.6 m wide, 3.2 m high, across the 8 m shaft at street level, roots hanging into it | 1.6 m thick, 0.7 m above ground, nest to Tower; no collision, vehicles drive over it | body 16 m wide, 9 m high, between the Tower's legs (camera sees it through the hole in the first floor) |
| Warning | 30 s: a bud lifts the seal, ground trembles in growing shocks, purple light leaks | none | the mission's short film |
| Burst | flaps tear open in 1.2 s, spray and shock, the cover starts at the collar | rises out of the ground from the nest to the Tower in 12 s | body rises in 4 s, shell stays closed |
| Spreading | three times as fast in the first 12 m and twice up to 22 m, then the front does 0.5 m/s, up to 90 m; 0-2 boils on the front | a pulse runs to the Tower every 2 s; weak spot: a swollen sac 3.2 m wide | 1 m/s up to 110 m; every 40 s a surge pushes 20 m further, up to 150 m |
| Pushed back | explosions tear holes that stay open 12 s, then close from the edges | the weak spot can be shot at any time | closed: stops shells but takes no damage and is no target. Open (arteries dead): shell folds back, core shows |
| Dying | collapses in 3 s, vessels go dark, cover withers outward at 2.5 m/s | darkens and sinks from the weak spot both ways | core empties, body sinks and turns grey in 7 s; from second 4 the cover dries out everywhere and is gone about 17 s after the kill. Nests that still live die with it |
| Dead | black husk, never comes back | dry strand, half sunk | husk |

- **Where it differs:** the Arc nest has open avenues, so it spreads fastest and is easy to shell. The Invalides court walls slow
  the cover (it climbs their feet and pours through the gates). The Tower nest reaches the wreck's foot and cuts the tank route.
- **Overlap:** where a nest's reach ends, another living nest or the heart goes on from its ground. So the heart, which opens inside
  the Tower nest's cover, spreads and surges past it. When one dies, the other keeps the ground it reaches.
- **Boils** (2.4 m sacs on the front, at most 2 per nest and 4 for the heart) are ordinary enemy targets, so units push the front back
  without orders. A dead boil tears a hole of 9 m; a new one grows after 45 s.
- **Street level:** each shaft is a 6 m pit. Within 7 m of a nest the cover, the nest and all damage use the street level
  measured on a ring at 9 m.

## Numbers

Hits are Panzer IV KwK 40 direct hits (221 damage). Health = (hits - 0.5) x 221.

| | New to RTS | Normal | Hard | Brutal, Ironman |
|---|---|---|---|---|
| Nest, hits | 7 | 10 | 12 | 14 |
| Artery weak spot, hits | 4 | 5 | 6 | 7 |
| Heart, hits | 22 | 30 | 36 | 42 |
| Boil, hits | 1 | 2 | 2 | 3 |
| Hole stays open | 16 s | 12 s | 10 s | 8 s |
| Damage to units | x0.7 | x1 | x1 | x1.15 |
| Front speed (the mission passes it) | 0.4 m/s | 0.5 m/s | 0.55 m/s | 0.6 m/s |

- **Units:** a basic soldier (Scavengers) dies about 6 s after the cover reaches them: damage starts at a quarter and is full after
  2 s. The thin edge does less, and damage runs on 2.5 s after leaving. A squad ordered to turn round at the first damage lost 13 %.
  Units do not avoid the cover by themselves: a move order through it is followed. A Panzer IV loses about 9.5 health per second.
  Damage is the existing Radiation type, so hazmat takes none and vehicles only a little (light more than heavy).
- **Holes:** 75 mm shell 3 m radius, 88 mm 3.5 m, 150 mm 6 m, 250 kg bomb 10 m, flamethrower 2.5 m along its jet. Rifles do nothing.
- **Everyone suffers:** the growth is its own side, hostile to players and Soviets alike: seat 4 when the match has it and it is hostile
  to the players, else the enemy's seat 3. The log says which: `PURPLE DEATH OWNER: seat N`.
- **For the AI:** `GetSecondsUntilCovered(Location)` and `IsCoveredSoon(Location, Seconds)` are one lookup; exact up to 12 s ahead.

## Spines and roots (Paris only)

Only after `SetDangerous(true)`, before the first nest opens. Warsaw never calls it. The host decides, the guest gets rows. Numbers:
`FPurpleDeathSpineNumbers` and `FPurpleDeathDifficulty`.

| | Hurts | From area | Warning | Damage |
|---|---|---|---|---|
| Lancet | infantry | start | 0.8 s | 85 |
| Tusk | vehicles | 1,500 m2 | 3.6 s: a slow second, then as before | 65 |
| Scythe | both, 11 m (a root 7 m and drawn at 0.65), can be shot | 5,000 m2 | 1.2 s | 100 infantry, 40 vehicles |
| Quill | both, 35 m, can be shot | 6,500 m2 | 1.2 s | per needle 45 infantry, 10 vehicles |

**What the player sees of a tusk.** Its foot is behind the hull, so the ground also breaks in front of the tank and at both sides, full after 1 s, with
pink light in the cracks until the tusk comes out (`CrackGlow` in `MI_PD_Bulge_L`). The places come from the row: for a tusk `Variant` holds the side and
size of the hull (`FPurpleDeathTuskHull`), 0 = no hull. No swelling where a house stands or the ground is 80 cm higher or lower.

- No strikes in the first 20 s of a nest. At most 14 standing per nest and 24 on the map.
- **Roots** are scythes, later quills, tied to the nest by cords. Each adds 20 % health and takes 20 % off every hit, at most 80 %.

| | New to RTS | Normal | Hard | Brutal, Ironman |
|---|---|---|---|---|
| Nest health, times the table above | 2 | 3 | 4 | 4 |
| Roots at the start | 3 | 4 | 5 | 5 |
| Roots that come back, whole life | 2 | 4 | 5 | 6 |
| Root health | 300 | 450 | 450 | 450 |

- A cut root comes back after 30 s (45 s against up to 3 attackers), 25 s between two, none under 40 % nest health. The stump of one
  that nobody replaces dries out.
- **Where roots stand:** the first ones spread round the nest, each in the widest gap. Later ones come up on the attackers' side, but one always
  stands elsewhere if the ground allows it.
- **Units that choose for themselves** shoot roots first: the host takes the nest out of the list they search (`SetIsOffered`) while at least half of the
  units that reach the nest also reach a root whose cord has joined. Before that a shell on the nest is worth more.
  It stays in the list as long as a unit without an order has it in range and no root. Switch: `bNestHidesBehindRoots`.
- **Free spines** within 45 m of their nest leave the same list while a unit that chooses for itself fights the nest or a joined root. The list is one
  for all, so this is decided for each spine: a unit that reaches the spine and nothing of its nest, and whose main gun
  has had no target for 1 s, brings it back. Once it has taken it the spine hides from the others again; that unit stays on it. A gun that
  shoots at the nest into a wall has a target.
  A direct order on a spine always works. Switch: `bFreeSpinesHideInFight`.
- **To reach** something means: in range, and no wall in the line of fire (`TraceLines`, at most 12 lines each 0.25 s, one line holds 1.5 s).
  Switch: `bReachNeedsFreeLine`. A gun that already aims at something behind a wall goes on: that is the weapon code of all maps.
- **Attack move** keeps a target until it is dead. When the nest or a free spine hides, units on an attack move that shoot it and reach something
  offered go back to their search, each at most every 3 s (`FPurpleDeathAttackMoves`, switch `bAttackMovesLeaveNest`). A direct order goes on,
  except one with an attack move queued behind it, which reads the same.
- **Dry coat:** cover of a dead nest thins out in the picture for 22 s after it dried, while the ground is free at once. A shell hole opens at once.
  A dangerous growth sleeps 75 s after its last death, Warsaw's after 60 s.
- **Attackers** are the vehicles and whole squads within 45 m of a nest. More of them meet more:

| Attackers, Normal | 3 | 4 | 5 | 6 | 8 | 10 |
|---|---|---|---|---|---|---|
| Scythes that break out beside them, at once | 0 | 3 | 4 | 5 | 6 | 6 |
| Seconds between two of those | - | 6 | 4.8 | 4 | 3 | 3 |
| Emergency roots at each clench (attackers - 4, at most 3) | 0 | 0 | 1 | 2 | 3 | 3 |

- **Scythes beside attackers** come only while the nest or a root is hit, 7 to 9.5 m from a unit that stands in the cover, with the normal
  warning and never twice in a row at the same unit. Hard and Brutal start at 5 and 4.5 s. New to RTS: one at a time, every 15 s.
- **Clench:** below 50 % and 25 % the nest jerks together and stays narrower. It then raises its emergency roots: ordinary roots whose
  cord joins after 3.5 s instead of 5.1 s. They do not use up the returning ones. New to RTS has none.
  Switch `bEmergencyRootsInSight` (off; `-PurpleDeathRootLine=0|1` in a run): they stand where at least half of the attackers can hit them,
  past walls and the nest, and anywhere when there is no such place.
- **Fire** does three times its damage to roots and free spines, not to the nest. As on every unit it first has to heat a cold target.
  A root or free spine that was hit by fire begins no attack for 3 s; a blow already drawn back still lands.
- **Test switches:** `-PurpleDeathDifficulty=0..3`, `-PurpleDeathAmbush=0|1`. The numbers of a difficulty sit inside it:
  `-ini:Game:[/Script/RTS_Survival.PurpleDeathGrowthSettings]:Normal=(EmergencyRootsAbove=5)`. A match of Coop_Paris takes its numbers from
  `DA_ParisNestTuning` instead ([ParisNestTuning.md](ParisNestTuning.md)); there add `-PurpleDeathProjectSettings`.
- The cover does half damage to vehicles near these nests.
- **Line of sight to a vehicle:** goes to its pivot on the street, so bumps count as a wall and scythes and quills often do not attack. `bAimsAtHull` in the spine numbers (off; project settings or `DA_ParisNestTuning`) sends it to the middle of the hull: harder. `-PurpleDeathAimAtHull=0|1` for one run; `damage.sh` and `damage.py` in `Source/Tools/PurpleDeathGrowth/spines/` measure it.
- **The blow of a scythe:** who dies falls along the sweep of the blade (`FRTSPushDamageEvent`). `bScytheThrowsDown` beside `bAimsAtHull` (off) also throws the soldiers flat who survive, 3.2 s, as a large HE shell does: harder. `-PurpleDeathScytheThrows=0|1` for one run; `throw.sh` checks it, `throw_net.sh` with two PCs, `damage.sh` with `men0 men1 mix0 mix1 run0 run1` and `men.py` measure it.
- **The spines leave the creatures of the Purple Death alone** (Crawler, Ram, Quill Walker), whoever owns them: `PDUnits::GetIsOfGrowth`.
- **Movement, timing of the damage and how to film it:** [ParisDeathSpines.md](ParisDeathSpines.md). `PD_SPINE wall` and `blocked` (what stood in the way) need `exec Log LogPurpleDeathSpines Verbose`.
- **In a log:** `PD_SPINE`, `PD_TARGET` (both PCs), `PD_SLOW` (a frame above 2 ms, by part), `PD_MISSING` (an asset with its path).

## Cost

Game thread, headless on Coop_Paris, three nests at full spread, three arteries, open heart (15,381 cells): 0.006 ms per frame on
average, 0.13 ms worst. While the heart spreads: 0.09 ms, 1.5 ms worst. The one frame in which all three nests open: 2.9 ms. A hole:
0.03 to 0.13 ms. Sixty seconds after the last death the system sleeps. Drawing at 1920 x 1080 and quality 3 on an RTX 4070, cover shown
against hidden: 0.23 ms at the widest view and 0.22 to 0.27 ms at the heart (plain look). The wet look adds 0.40 ms at the widest view (8.97 against
8.57 ms for the whole frame, two readings each). Estimate for an RTX 3060 (factor 2): about 1.3 ms in all; not measured.

The danger (spines, houses and vehicles together) on Coop_Paris, no graphics card, three grown nests, 24 standing spines, 8 tanks at the
edge: 0.12 to 0.20 ms game thread on average, on against off, three runs on a busy PC. A spine's target actor costs up to 3 ms, so only one
is made in a frame. A unit that is hit or dies costs 4 to 42 ms in the editor: its death code and the report about missing voice lines.

Judge pictures of the cover only at quality 3 (`scalability 3`): without shadows the map is far too bright. Brightness is set by the
material numbers `Lift` 1.8, `ShadeLift` 0.3 (own light, keeps plum and relief in shade) and `GlowStrength` 0.22 (vessels); wet look: see Look.
Haze or mist sheets above the ground lie on top of the cover and bleach it.

## Sound

Heard only when the camera is close, like the Berlin fires. Everything is synthesized; the sounds and all numbers sit in
`DA_PurpleDeathSounds` (`/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds/`), which Project Settings, RTS Purple Death names.

| Sound | When | Length | Silent beyond |
|---|---|---|---|
| Nest: one heartbeat, wet breathing | nest lives | loop, 7 beats in 20 s | 50 m |
| Mother nest: two-beat, deeper | heart lives | loop, 14 in 25 s | 80 m |
| Warning: rumble with a wet creak at every shock, swells until the burst | warning | loop, 10 shocks in 24 s | 50 m |
| Sticky crawl | where the cover is creeping on near the camera, at most 2 places; a resting edge is silent | loop, 24 s | 26 m |
| Burst of a nest, of the mother nest | opening | 4.2 s, 7 s | 80 m |
| Surge | every surge | 4.6 s | 80 m |
| Weak spot bursts | an artery that was shot; one that dies with its nest is silent | 2.4 s | 80 m |
| Death: falling groan, then dry crackling | nest, mother nest | 12.5 s, 15 s | 80 m |

- **Voices:** `APurpleDeathSpeaker` owns six audio components and never more: 2 beats, 2 crawl, 2 single sounds. The nearest get
  them; a more important single sound takes the voice of a lesser one.
- **In step:** the beat starts at the second that fits `SwellRate` of the body's material and the world time. When it drifts by
  more than 0.08 s the pitch changes by at most 3 % until it fits again; when it is more than 0.3 s off it starts
  again at the right moment. Measured in the engine's own mixer: less than 0.1 s off for nest, warning and mother nest.
  A changed `SwellRate` stretches the loop; for more than a few per cent make the loop again. The core of the mother nest now
  beats exactly twice per swell of the body (0.56, was 0.55).
- **Two PCs:** each PC plays from the rows and state it already gets. A single sound older than one second is skipped, and a
  state after a reconnect starts only the loops of what still lives.
- **Sliders:** loops follow Ambience, single sounds SFX.
- **Cost:** 0.0006 ms per update, ten updates a second, everything alive round the camera (own code; without the engine's mixing).
- **Small speakers:** beats, warning, surge, bursts and weak spot have a second layer from 120 Hz up on the same moments as the deep
  one, about -27 dB in 120-300 Hz and -31 dB in 300-2000 Hz (table `MIDDLE` in `pd_sounds.py`; `pd_bands.py` measures the levels, also
  after a 150 Hz high-pass).
- **Not judged yet:** nobody has listened to these sounds; loudness was set by numbers only.
- **Change it:** `Source/Tools/PurpleDeathGrowth/sounds/pd_sounds.py` makes the waves, `run.sh assets` imports them and fills the
  set, `run.sh tests` runs the tests, `run.sh play <script> <name>` logs what is played and `read_play.py <log>` tells how far
  the beat is off.

### Spines, cords, ruins, vehicles and the living cover

Paris only: the first call of `APurpleDeathSpeaker::SetScene` switches this on and loads `DA_PurpleDeathDangerSounds` (named by
`DA_PurpleDeathSounds`). Warsaw never calls it: six voices, no new sound in memory.

| What | Sounds like | When |
|---|---|---|
| Lancet | dry ticks that speed up, 0.8 s | bulge; then break-out, and a hit on flesh |
| Tusk | a quiet low creak, 1 s (the `WindUp` entry), then three heavy knocks on stone, 2.5 s | same, plus hurt and death; strike = hits a hull |
| Scythe | a creak that climbs, 1.5 s | same, plus a 1.2 s wind-up that falls silent before the blow |
| Quill | a rattle in fits with hissing, 1.5 s | same, wind-up ends at the throw |
| Root cord | one pull per beat of its nest (loop); snap, then the nest groans | lives; is cut |
| Hit on a nest | with roots: a dull thud and a pull that runs away; without: tearing flesh and a groan | low rank |
| Clench of a nest | a blow of flesh far below the warnings, then a strangled breath: 1.75 s below half health, 2.45 s and deeper below a quarter | once each; replaces the hit sound of that nest while it lasts; silent for who joins later |
| Ruin | grinding, louder and brighter towards the next part (loop); four seconds of straining that end in a crack | eaten; 4 s before a fall |
| Vehicle | slime (loop, follows the clock); catch, groan, swallow (gulp at 4.6 s), tear loose | from 10 %; 10 %, 60 %, full, freed |
| Cover | five breaths in 40 s, lower with more area, from 400 m2; calls with an answer | see below |

- **Warnings end on the event.** A cue up to 1 s late starts that much further in; older is silent. Only a nearer warning can take
  the voice of a warning, and while one plays the loops and lesser cues drop to 40 %.
- **Voices:** 15 instead of 6 (5 single, 2 grips, 1 cord, 1 breath). Five, because a spine can warn, break out and strike while
  another warns. Nearest first; among single sounds the rank in `EPurpleDeathCue` decides.
- **Silence before a surge:** everything of the cover fades from 7 s, is gone from 4 s before it, and is back 4 s after it.
- **Calls:** one slot of 60 s each, one of four stays empty; from 1200 m2, an answer from 5000 m2. Heard up to 180 m. Slot, take and
  place come from the growth time, so both PCs hear the same one.
- **Sources:** synthesis and recordings from the project (`WARFARE`, engines, creaks). `pd_read_waves.py` reads them out of the assets
  without an editor, `pd_danger.py` makes 20 candidates of each and keeps the best by loudness, attack, limiter and small speaker.
- **Not judged by ear.** `pd_look.py apart` and `levels` give the numbers, `pd_listen.py` makes one file to listen to. `ruin_fall_levels.py` and `ruin_fall_listen.py` do the same for the falling ruins (recordings from `Saved/Paris/death2/sound/falls`). `RuinStrains` is quieter before a small wall (0.2 below 10 m2, 0.4 below 26 m2, `GetStrainVolume`); each PC finds the wall itself, its size is not sent.
- **Change it:** `pd_danger.py [name]`, then `run.sh danger`, `run.sh danger check` (`DBG=1` for the DebugGame build).
- **Cost:** with everything near 0.002 ms per update (ten a second, growth included), worst 0.012 ms. The nine voices are made one per
  frame while the set loads: all in one frame may stall it.
- **Never twice in a row:** a cord out of step starts again at most every 10 s, a nest that is hit sounds once a second, and a spine
  that dies ends its wind-up.
- **Match log:** `-RTSPurpleDeathEar` holds the view at the nest and at eaten ruins, so a game without a graphics card hears them.
- **In a log:** `-LogCmds="LogPurpleDeathSound Verbose"` prints `PD_CUE`, `PD_GRIP`, `PD_CORD`, `PD_BREATH`, `PD_HUSH`.

## Ruins and vehicles

Paris only, while the growth is dangerous (`SetDangerous`). Code: `PurpleDeathDevour*`; the host decides, guests get rows and the state.

- **Ruins** (houses with falling sections, [ParisRuinFall.md](ParisRuinFall.md)): the cover climbs 0.3 m/s from where it touches the
  house. Once wrapped, the house loses its health in 90 to 180 s (goal 130), one section after another; 4 s of straining announce each fall. The
  fall treats soldiers below like any other falling section. Dies the nest, the coat dries and the house keeps what still stands.
- **Weakness:** once wrapped, custom primitive data 6 of the wall goes from 1 to 2 as the house gets weaker (time since wrapped, or what has
  fallen, whichever is more). The material shows it; a dry coat goes back to 1.
- **Rubble** (`PurpleDeathDevourRubble`): the map's heaps, skirts and street stones and everything that falls wear the overlay
  `Materials/M_PD_RubbleCoat`. It reads the field of the growth itself, so host and guest need no message. Custom float 0 of a stone is the
  time it landed, 0 for one that always lay there. Without the material nothing happens.
- **No grey moment** (`PurpleDeathDevourWarmup`): this project draws a mesh in grey default material until the driver has compiled its new
  overlay. A twin that is never registered asks first; the real mesh gets its coat when that is ready, after 6 s in any case.
  `FPurpleDeathDevour::PrepareNextLook` asks for the coats and the bodies when the danger is switched on (the nest warning), one step
  per tick. This works only in a packaged game: a program with the editor in it never prepares pipelines, so there the first run after
  a new material may wait about 100 ms once. Check in a packaged Development build: `RTS_PD_WARMUP` says `in_time=1`, and with
  `r.PSOPrecache.Validation=2` no `PSO PRECACHING MISS` names an `M_PD_` material.
- **Vehicles and guns** have a clock. It runs at a third while they drive and back twice as fast outside. A change counts after 1 s.

| | Light, guns | Medium | Heavy |
|---|---|---|---|
| Taken after standing | 30 s | 45 s | 60 s |
| 10 %: caught, the crew calls | 3 s | 4.5 s | 6 s |
| 60 %: speed 60 %, passengers get out, nobody gets in | 18 s | 27 s | 36 s |

- **Ordered out** (move, attack move or retreat that ends outside the cover): it counts as driving also while it turns or waits for its
  path, but no longer than 15 s without having moved 2 m. So a blocked vehicle is taken, and repeated orders win no time.
- **Turning** stays at full speed until 80 %, then it is 60 %.
- **Taken:** no way back. It sinks for 5 s and is lost without wreck, explosion, salvage or resources; a mound stays, the nest heals a little.
- **Damage:** the cover never takes the last 5 % of a vehicle that stands in it, spines (`LimitSpineDamage`) not from 60 % on. Weapons kill it as always.
- **Never taken:** headquarters, also as a truck; nomadic buildings that stand; trains; aircraft; whatever is towed, carried or attached.
- **For the AI:** `FPurpleDeathDevour::GetClockShare(Unit)`, 0 to 1.
- **Cost**, game thread, in a match (one nest, 25 houses, six vehicles): 0.03 ms on average, 2.1 ms worst on the host, 2.4 ms on the guest.
- **Test:** `RTS.PurpleDeath.Devour` (unit), `Vehicles.Swallowed` (crash suite), `-RTSPurpleDevourTest` (host and guest). In a log: `RTS_PD_HOUSE`,
  `RTS_PD_VEHICLE`, `RTS_PD_MOUND`, `RTS_PD_RUBBLE`, `RTS_PD_WARMUP`; `RTS_PD_OWN slow` names every tick above 1.5 ms.

## Meshes

Modelled by `paris-organisms` from `Saved/Paris/death/mesh_list.json` into
`/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/`. The code looks each one up by name and shows a placeholder until it
exists. Nest: Bud, Body, Flap, Husk. Heart: Body, Shell, Core, Husk. Artery: Segment, WeakSpot, Stump. Front: Boil.
Cover details (instanced, at most 4000): Pustules A/B, VeinFan A/B, Tendril on open ground, Skirt A/B against the real face of walls
that are at least 1.2 m wide.
