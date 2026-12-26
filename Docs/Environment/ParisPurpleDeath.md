# The Purple Death on Coop_Paris

System: [PurpleDeathGrowthSystem.md](PurpleDeathGrowthSystem.md). Mission: [ParisCoopMission.md](../Campaign/ParisCoopMission.md)
sections 6 and 7. Seam with the mission: [ParisCoopBuild.md](../Campaign/ParisCoopBuild.md) section 8. Numbers are starting values.

## Look

Plum-black wet glue over everything low, raised vessels that run away from the source, a faint slow pulse in the thick
vessels only. No neon, no glowing edge. The front is a thick ragged lip, never a flat decal.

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

## Cost

Game thread, headless on Coop_Paris, three nests at full spread, three arteries, open heart (15,381 cells): 0.006 ms per frame on
average, 0.13 ms worst. While the heart spreads: 0.09 ms, 1.5 ms worst. The one frame in which all three nests open: 2.9 ms. A hole:
0.03 to 0.13 ms. Sixty seconds after the last death the system sleeps. Drawing at 1920 x 1080 and quality 3 on an RTX 4070, cover shown
against hidden: 0.23 ms at the widest view and 0.22 to 0.27 ms at the heart. Estimate for an RTX 3060 (factor 2): about 0.5 ms; not measured.

Judge pictures of the cover only at quality 3 (`scalability 3`): without shadows the map is far too bright. Brightness is set by the
material numbers `Lift` 1.8, `ShadeLift` 0.3 (own light, keeps plum and relief in shade) and `GlowStrength` 0.22 (vessels).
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

## Meshes

Modelled by `paris-organisms` from `Saved/Paris/death/mesh_list.json` into
`/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/`. The code looks each one up by name and shows a placeholder until it
exists. Nest: Bud, Body, Flap, Husk. Heart: Body, Shell, Core, Husk. Artery: Segment, WeakSpot, Stump. Front: Boil.
Cover details (instanced, at most 4000): Pustules A/B, VeinFan A/B, Tendril on open ground, Skirt A/B against the real face of walls
that are at least 1.2 m wide.
