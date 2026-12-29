# Berlin soundscape spots

Ten small, self-contained sound loops placed on set pieces of `Ger_Berlin`. Some come with their own Niagara effect. They make
the ruined city sound alive between fights. Built 2026-12-02.

## The spots

| Actor (`SND_`)    | Host on the map                          | Sound                                                        | Effect |
|-------------------|------------------------------------------|--------------------------------------------------------------|--------|
| `PowerArc`        | power station by the start, between the pole row and bay 1 | downed cable buzzing, crackling arcs, spark pops | `NS_BerlinSnd_PowerArc`: spark bursts, blue-white arc flash, faint glow |
| `BusFire`         | burning bus on Alexanderplatz (`ATM_Fire_1`) | fire crackle, pops, metal pings                            | the existing atmosphere fire |
| `RubbleTrickle`   | Friedrichshain flak tower, west face     | gravel and bricks sliding down, plaster hiss, single thuds     | `NS_BerlinSnd_RubbleTrickle`: grit falling 9 m from a breach, clumps, dust veil, dust at the foot |
| `GirderGroan`     | Reichstag ruin, high in the middle (dome frame) | steel girder groaning and creaking in the wind          | none |
| `HarbourLap`      | harbour basin, by the moored barge       | water lapping on the quay, hollow hull knocks, rope creak     | none |
| `BellSway`        | church tower belfry                      | cracked bell swaying: dull irregular clangs, beam creak, wind | none |
| `RadioStatic`     | Zoo radio bunker (Leitturm relay)        | field radio left on: static, faint morse, tuning whistles     | none |
| `CrystalHum`      | Glasherz crystal in the crater           | eerie resonant hum, glassy chimes                             | `NS_BerlinSnd_CrystalMotes`: green motes drifting up, glints |
| `Crows`           | crow flock `AMB_CrowFlock_2` (sound at the centre of its circle) | a few crows cawing, wing flaps, wind in bare trees | the flock's own birds |
| `FuselageRattle`  | crashed "Ju 52" hull                     | wind through the torn fuselage, loose skin rattling, bangs    | none |

No spot is attached to its host, and none sits on a `BP_BerlinRuin_*` actor in the ruin kit. Seven hosts never die: the
flak tower, Glasherz, the Zoo bunker, the Ju 52 hull, the crow flock, the harbour water and the Reichstag ruin (no health
component). Three hosts can die, and their spot ends with them:

| Host (tag `SpotHost_<label>`) | Spot actors (tag `SpotOf_<host label>`) | How the host dies |
|---|---|---|
| `BER_Power_Bay_1` (`BP_Dest_` transformer) | `SND_PowerArc`, `SND_PowerArc_FX` | damage |
| `CHU_Tower` (church tower, wall holes) | `SND_BellSway` | damage |
| `BER_AlexBus` (scavengeable bus) | `SND_BusFire` | damage, or scavenged |

When the host dies, `URTSHostBoundSpotSubsystem` (`Source/RTS_Survival/Audio/Ambience/RTSHostBoundSpotSubsystem.h`) does three things:
- It fades the spot's sound out over 2.5 s.
- It stops the effect from spawning; particles already in the air finish.
- It destroys the spot actors 8 s later.

The subsystem binds the tags at world begin play, on any map, so the same tags work elsewhere. A
`SpotOf_` key with no `SpotHost_` actor is reported as an error. The atmosphere fire `ATM_Fire_1` and its light are not
part of the BusFire spot: they belong to the atmosphere pass and keep burning after the bus is gone, as before.

The three links were missing in both saved maps until 2026-12-26 (`Ger_Berlin` saved 11:52, `Coop_Berlin` 12:06); the maps before that are
in `Saved/BerlinSoundscape/backup/*_before_hostlinks_1226.umap`. Both now hold 19 hosts with 20 linked spot actors.
`SND_BusFire2` (cemetery, at the free fire `ATM_Fire_3`) has no host that can die and plays on.

The nearest two spots are 75 m apart (power station and bus fire). All others are more than 84 m apart.

## How it is built

- **Sound actor:** `SND_<Name>`, an `AmbientSound` that plays `S_BerlinSpot_<Name>` and starts by itself.
- **Effect actor:** `SND_<Name>_FX`, a `NiagaraActor`.
- Both actors sit in the outliner folder `Soundscape` and carry the tags `BerlinSoundscape` and `SndHost_<host label>`.
- **Sounds:** `/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_*`.
  - Mono, 44.1 kHz, looping, 18 to 28 s each.
  - Virtualisation is Restart, so a spot nobody hears holds no voice.
  - The sound class is `RTS_SClass_Ambience`, so the Ambience volume slider covers them, the Shorts director mutes them, and they pause with the game. That class is Always Play.
- **Attenuation:** `/Game/RTS_Survival/Sounds/Settings/Ambience/`. Distance is measured from the ground ear (`URTSAudioMixSubsystem`). That point sits 6 to 15 m above the camera pawn, over the middle of the screen. Falloff mode is Silent: with the template's Continues, a loop would never leave range or virtualise.
  - `Att_BerlinSpot`: full volume within 30 m of the ear, silent at 70 m, -60 dB at the edge.
  - `Att_BerlinSpot_Large`: 42 m and 92 m, for the tall hosts (bell, girder, flak tower).
  - Both use the natural-sound curve, with a low-pass filter towards the edge.
- **Effects:** `/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/`.
  - Stateless emitters only, built by `RTS.ImpactVfx.BuildFromRecipe`.
  - Effect type `NET_BerlinAtmosphere`, which pauses each system beyond 150 m.
  - Materials: `M_BerlinSnd_Glow` (additive dot: sparks, flash, motes), `M_BerlinSnd_Grit` (dark translucent chip) and `M_BerlinSnd_Dust` (dust-puff sheet).
- **Seamless loops:** ElevenLabs sound effects in loop mode (`eleven_text_to_sound_v2`, `loop=True`), downloaded as WAV.
  - Not MP3: MP3 pads both ends and breaks the seam.
  - Only linear gain is applied afterwards, with no trim or fades.
  - The seam jump (sample step across the loop point) is under 0.03 for every pick.
  - Two takes were made per concept. Whisper found no speech in any pick.

## Tools (`Source/Tools/BerlinMap/soundscape/`)

| File                 | What it does |
|----------------------|--------------|
| `sc_gen_sounds.py`   | Writes the ElevenLabs takes to `D:/RTS_Soundscape_Berlin` (outside the repo), with seam and loudness numbers in `takes.json`. The concept prompts live here. |
| `sc_build_assets.py` | Headless asset build (`run_headless.sh ".../sc_build_assets.py [fx\|sounds]"`). `PICKS` maps each spot to its take and attenuation. |
| `sc_server.py` / `sc_cmd.py` | The Berlin throwaway-editor command loop, on its own folder `Saved/BerlinSoundscape/cmd`. |
| `sc_place.py`        | Places the spots (re-runnable: removes every `SND_` actor first) and prints a check. `place(dry=True)` prints the plan only. Run `sc_link_hosts.py` after it. |
| `sc_links.py`        | The list of all links (host and its spots), and what is wrong with the links of an open map. |
| `sc_link_hosts.py`   | Tags the three mortal hosts of round 1 and their spot actors (`SpotHost_` / `SpotOf_`), on `Ger_Berlin` or `Coop_Berlin`. Re-runnable. |
| `sc_check_links.py`  | Read-only, headless (`run_headless.sh <path>/sc_check_links.py links`): are all links in both saved maps? PASS or FAIL for each. |
| `sc_file_facts.py`   | The same question in a second, from the file alone (plain python), with size, md5 and number of navmesh tiles. |
| `sc_census.py`, `sc_census_compare.py`, `sc_census_noise.py` | Writes down every actor of both maps with all its properties, and compares two such folders: what did a save change? Trees, logs, poles, fences and hand weapons roll new numbers at every load; `sc_census_noise.py` takes the unsaved map as the measure for that. |
| `sc_host_death_test.py` | PIE: kills the three hosts (damage, scavenge finish) and checks that their spots fade and go while the others keep playing. A missing link is a FAIL (until 2026-12-26 it took the links from the map and passed without them). Needs an editor built with the subsystem. |
| `coop_probe/init_unreal.py` | The same check in a two-player match on `Coop_Berlin`, on host and guest. Start it with `coop_probe/run.sh`. Run once, 12-26: the host passed; on the guest all four spots ended too, but the probe crashed before its verdict (repaired, not run again). It does not measure how the fade sounds. |
| `sc_save.py`         | Saves the open Berlin map once the navmesh is built (`save_map`; `save_current_level` returned False there). Refuses when the navmesh is not ready or a link is missing. A `-nullrhi` editor is enough. |
| `sc_pie_check.py`    | PIE: is every sound playing, is every effect active. |
| `sc_shots.py`        | Rendered PIE pictures of the effects: game camera (`GAME_SHOTS` frames, 2.5 s apart) plus a close-up. Frames taken 0.5 to 1.7 s apart, or through a CameraActor with the pawn moved away, came out with other exposure and no Niagara. The cause is not known. The pictures that worked were taken through the camera pawn, 2.5 s apart. |
| `sc_arc_frames.py`   | A frame sequence of one effect (debugging). |
| `sc_dump.py`, `sc_probe_hosts.py` | Read-only map dump and host probe. |

To swap a sound, generate new takes, change `PICKS`, then run `sc_build_assets.py sounds` headless. The placed actors keep
pointing at the same asset.

## Things to know

- Niagara does not run in a `-nullrhi` editor, PIE included: even the atmosphere's own systems report inactive there.
  Check effects in a rendering editor.
- A `-nullrhi` commandlet import of a SoundWave raises a handled ensure ("Decoder for AudioFormat 'BINKA' not found"). The
  asset still saves, and it gets compressed at cook.
- The map carries git skip-worktree, so these placements do not show in `git status`.
- Look check (2026-12-03, Saved/BerlinSoundscape/shots/r4): arc sparks and flash, a faint dust and grit trickle on the shaded
  tower face, and motes round the crystal all read from the game camera. The dark ball in the arc pictures is the camera
  pawn, not the effect. All pictures were taken in the fog-darkened state. The rubble dust colour (0.08 to 0.10) was then matched to the atmosphere's ruin smoke (0.10) and has not been looked at in a lit state.
- The sounds have not been listened to in game.

## Round 2 picks (owner, 2026-12-12)

Ten object-sound ideas were offered for hosts that had no sound yet. Picked to build:
1. Rail yard switch tower: signal bell now and then, signal wire twang, cooling rails ticking; ends with the tower.
2. Radixite trees whisper: glassy leaf hiss + ember crackle on the 13 RADTREE_ trees, going silent while units are near
   (URTSAmbientUnitDuckComponent from SK_Greenhouse).
4. Brandenburg Gate wind: low howl through the broken colonnade, quadriga sheet metal clanking; ends with the Gate.
7. Air control tower chatter: muffled Russian radio chatter + teletype inside the Soviet tower (ACT_); ends with it.
10. Garden yards life: hand pump drip, swing creak, laundry flapping in the 8 gardens; quiet, very local.
Not picked: tram depot wires, cemetery gate, airstrip windsock, abandoned Flak 88 phone, Forge station machinery.

### Round 2 built (2026-12-12)

All five picks are on Ger_Berlin. The map was saved 15:44 with 24 new actors. A reload census against the backup
`Saved/BerlinSoundscape/backup/Ger_Berlin_pre_round2_1212.umap` shows only these additions: 3 AmbientSound, 13 BP_BerlinSnd_RadTree, 8 BP_BerlinSnd_Garden.

| Actor | What | Host (ends with it) |
|---|---|---|
| `SND_SwitchTower` | AmbientSound in the cabin (take SwitchTower_t2) | `RY_Target_SwitchTower` |
| `SND_GateWind` | AmbientSound between the columns, Att_BerlinSpot_Large (GateWind_t2) | `POI_BrandenburgGateRuin` |
| `SND_TowerChatter` | AmbientSound in the lower floors (TowerChatter_t2) | `ACT_Rus_Building_AirControlTower` |
| `SND_RadTree_00..12` | BP_BerlinSnd_RadTree, volume 0.7, on 13 RADTREE_ trees (RadixiteTreeWhisper_t1) | its tree |
| `SND_Garden_G00..G07` | BP_BerlinSnd_Garden, volume 0.9, in the middle of each yard (GardenYard_t1) | none (walls are only cover) |

The map has 13 RADTREE_ trees (the earlier count of 14 was wrong). Each tree gets one spot actor.

- Both Blueprint types are in `/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/`. Each Blueprint does two things:
  - It starts its loop at a random point.
  - It has a `SoundVolume` that you can edit per instance.
- The tree Blueprint carries `URTSAmbientUnitDuckComponent`. The whisper sinks to 20 % while a tank or squad is within 9 m of the tree.
- Tools:
  - `sc2_build_assets.py`: headless, `-DisablePlugins=Fab` only, because the UECP bridge needs BpGeneratorUltimate.
  - `sc2_place.py`: removes only its own actors before it places them again.
  - `sc2_test.py`: PIE test.
  - `sc_place.py`'s `clear()` now removes only the round 1 spots.
- Test: `sc2_test.py` PASS (2026-12-12, Development).
  - All 24 spots play.
  - The tree next to a T-26 ducks and a far tree does not.
  - The switch tower, the Gate, the air control tower and a tree were killed. Their spots stopped within 4 s and were gone 11 s later. The other spots kept playing.
  - `sc_host_death_test.py` (round 1) also passes again. It now checks only its own three hosts.
- Two C++ fixes came out of the test:
  - `URTSHostBoundSpotSubsystem` now also ends a spot on a host's `IHealthBarOwner` death event (`FOnUnitDies`). A dead building expansion can leave its ruin in the world, so `OnDestroyed` may never come. Before this fix the tower chatter kept playing.
  - `URTSAmbientUnitDuckComponent` leaves alone a sound that is fading out for good. Before this fix a duck could cancel the host-death fade.
- Built: Development only. DebugGame still needs a build.
- The sounds have not been listened to in game.
