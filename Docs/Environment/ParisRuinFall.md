# Paris ruins that fall in sections

Houses `BP_ParisHaus_*` on Coop_Paris come down bay by bay. Code: `Environment/DestructableEnvActor/RuinSections/`.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/`.

## Switch
- `Config/DefaultGame.ini`, `[/Script/RTS_Survival.RuinFallProjectSettings]`, `CatalogByMap`: map name to a `URuinFallCatalog`.
- A map without an entry has no sections: its houses die as a whole, as before. The house Blueprints and meshes hold nothing of this.
- On for Coop_Paris since 2026-12-26. Matches and tests need no flag; use one only for a rehearsal.
- Rehearsal on any map: `-RTSRuinFallCatalog=<asset path>`, or `none` to switch it off.

## How it works
- An intact house is one mesh. When the first section breaks it changes to one mesh per section, holes and navigation included.
- The host owns the health of each section (`FRuinSectionModel`). A hit counts for the section it strikes, a little for its
  neighbours, more at the foot. A section without health falls.
- A section also falls when less than half of its length still stands on something, or when more than 3 m of it hang over.
  Less than 1.5 m may hang on a standing neighbour. `Feet` in the data names what is below each 50 cm square of its plan.
  A wall with one end left tips along its length towards the open side.
- Every machine simulates the same fall from section, way and direction (`FRuinFallMotion`, `FRuinBreakMotion`): crack, slow lean,
  fall, break into two or three pieces, sink behind the dust. No physics. `URuinFallSubsystem` ticks only while something falls.
- Under the landing box: soldiers lose 90 % of their full health, everything else 8 %, half of that for small sections.
- After a fall the cover finder scans that house once more (`URuinFallSubsystem` asks it to; walls without sections keep their timing).
- Rubble is instanced, without collision; custom data 0 is the time a stone landed. After the last wall the house dies as usual.
- Network: facet `ChunkMask` of the house, `RuinSectionNet.cpp`.
- Looks: `URuinLookWarmUp` draws hole, section and rubble materials once from match start, a few at a time. Without that the engine draws
  a house plain grey after its first hit. A wall that is hit too early keeps its old look for up to 1 s. Same on maps with the switch only.
- Dust: `CrackPuff`, `FallVeil` (behind the wall) and `ImpactCloud` in `DA_ParisRuinFall`, systems `NS_ParisRuinDust_*`. Colour: `DustColour`, or
  `WornDustColour` when the Purple Death covers the house (custom primitive data 0-3 of the effect).
  The dust material is unlit: after a change of the map light, set `DUST_COLOUR` in `ruin_fall_build.py` by hand and save it with
  `STEPS=dustcolour` (sets only this value). Try values without saving through an exec file with `set RuinFallSettings DustColour (R=..,G=..,B=..,A=1.0)`;
  the path of the file must contain a folder `Binaries`. `dust_compare.py` puts the runs side by side.
- Walls the map holds as bare instances (`BACK_`) get a house each at the start (`RuinBackWalls.cpp`); the instance draws the wall until it is touched.
  Tags on the bare actor go to the nearest house, so lamps and banners tied to a `BACK_` wall fall with it.
- Closed courts: areas the map blocks behind houses (`ClosedCourts` in the catalog, listed from the map by `ruinfall/court_list.py`, import step
  `courts`). A court opens when a fallen wall leaves a real way from the street into it.
- Frame budget: 2 ms for splits, falls and landings together, at least one step a frame; the rest waits for the next frame. A guest
  queues falls that arrive together.

## For other systems
`URuinFallSubsystem`: `WearDownRuinNear`, `GetNextToWearDown`, `GetSectionAt`, `GetIsSectionStanding`, `GetVisibleMeshes`, `GetRubbleMeshes`, and the
events `OnSectionLoosened`, `OnSectionLanded`, `OnRuinSplit`. Things tagged `SpotOf_<key>` or attached to a house fall with their section.

## Change it
- Strength, harm, dust, rubble and sounds: `DA_ParisRuinFall`, written by `ruin_fall_build.py`. Dust values are in `ruinfall/dust.json`
  (`dust_sheet.sh` shows variants in front of a house; import with `STEPS=settings`). Sounds have three sets by wall area (from 0, 10 and 26 m2):
  crack, move and impact, no trickle. Except for the large impact they are copies in the `Sections` folder with their own volume (`COPIES` in the script, step `sounds`), sound class
  `RTS_SClass_Weapons`. At most 6 cracks and moving walls together and 5 impacts at once; a sound that must make room fades out in 0.4 s.
- New or changed house: run these beside the kit's generator, then import with `Source/Tools/ParisMap/ruinfall/ruin_fall_build.py`:
  1. `paris_sections.py -- --blend FILE` cuts it. The FBX files and `sections.json` must come from the same run.
  2. `paris_section_feet.py` on that FILE adds what each section stands on. Without it the support rule does not work.
  3. `paris_fall_rubble.py` makes the wall blocks, rail and heaps; only when these change.
  `check_closed.py` (in `Saved/Paris/ruins2/fall`) finds open faces.
- At most 24 sections per house (`URuinSectionSet::MaxSections`, on the wire).

## Tests
`RTS.RuinFall` (unit; `RTS.RuinFall.Cover` checks a fallen section and an ordinary wall), `ruinfall/run_match.sh` (host and guest), `ruinfall/run_show.sh` (pictures of one fall; `CASE=Gallery` every cut before and after; `CASE=Cost` frame times; `SOUND=1`, then `ruinfall/sound_check.py <game.log>`: did every fall play its sounds).
`ruinfall/look_check.py <folder>` finds pictures where a house turns grey; the log line `RTS_RUINFALL GREY` must say `frames=0`.
Match lines `RTS_RUINFALL`: `NAV` (can units walk where a wall stood, and what blocks; `whole=1` for a house without walls), `UNIT` (soldiers and a
truck under a wall), `COURT` (a closed court opened), `SLOW` (frames above 3 ms, split by kind of work), `HELD`/`LOST` (things that fell with their
wall), `TOTAL` with `hanging=` (things left in the air 9 s after their wall; must be 0). `run_match.sh`: `NOFALL=1` without shots, `NAVLOG=1` navigation tiles. `ruinfall/hang_count.py` + `hang_look.py` list what the map hangs on which section.
Things tagged for a house hang on the section with the nearest wall point (`URuinSectionSet::FindHolder`, `WallPoints` in the data, one in each 50 cm of visible wall). The hulls cannot tell:
at windows and corners those of two sections overlap. New or changed sections need new points: `wall_points.py` (Blender), then `ruin_fall_build.py` with `STEPS=points`. Test `Holder`.
A `LOST` line names house and section of a thing that is gone although a wall is near; `stands=1` means that its own wall still stands (or its main fire went, `main=0`).
`AllHouses` tries every order of two falls on every cut and fails when a wall is left hanging.
`CASE=Return run_match.sh`: the guest leaves and joins again; `rejoin_check.py <match>` compares its ruins with the host's. `LEAVES=2 MINUTES=21`: it leaves twice, each time only after four more houses are wholly down; `DOWN` lines show the death record it holds for each.
`LEAVES=2 MINUTES=21 run_match.sh -RTSRuinFallNoShots`: the same with no shot by the test, leaving by time. `THERE` lines show every 10 s that the guest is in the match. A failed snapshot names its cause in `RTS_NET capture gave up`.
`FILM=60 WIDTH=1920 HEIGHT=1080 run_show.sh`: a film, 2 s of rest before the first hit, a picture every frame.
`CASE=Tank run_show.sh <tag> F3 -nullrhi`: real tanks with a real attack order, every second one with the old aim; `tank_duel.py <folder>` counts shells through gaps, where shells ended, and shots until the first wall.
`RuinCourtProbe` (every match with `LEAVES=<n>`): the returned guest sends a vehicle through an opened court, `RTS_RUINCOURT` lines on both sides.

## Aiming at a ruin
A weapon stores the aim points of its target when it gets the order. `IAimOffsetProvider::GetDoAimOffsetPointsChange` (default no) makes it ask again; only a
house that has changed to sections says yes. So an ordered tank turns to the biggest wall that still stands, and the order ends when the last wall is down.
The enemy's free places (`CoopParisClosedGround`) stay closed as long as a wall of that house stands on them.
`URuinSectionComponent::GetAimPoints` (RuinSectionAim.cpp) gives places 2 m BEHIND the biggest solid hull of the biggest standing walls, also while the house is still
whole, seen from the nearest turret that has this house as its target. Reason: arcing shells (Panzer IV F1) burst by a timer up to 1.9 m beside the aim point and do
nothing to a wall they did not touch; aimed at the wall itself, half of them burst in front of it. Straight shells meet the wall on the way. Several tanks at one house share
the points of the nearest one. The points stay for 1 s (`log LogRuinAim Verbose`: turrets on the map, microseconds). Not the middle of the section's box: for a corner wall that is air.
Guns with a wide spread (Wespe, about 6 m) still send shells over or beside the wall.
Shells until the first wall falls (counted where they land, 8 tanks each, 22 m away): Panzer IV G 5 to 8, Panzer IV F1 6 to 11, Brummbaer 1. Accepted by the orchestrator, 26 Dec.
`URuinFallSettings::ShellFactor` makes direct hits stronger or weaker (1.0; `-RTSRuinShellFactor=<n>` for a try); blasts and the growth keep their strength.
Test `RTS.RuinFall.AimSolid`: every cut, shot at from five sides. `HIT` lines (`log LogRuinSections Verbose`) tell section, damage and health left.
Pictures of real tank fire: `CASE=Tank run_show.sh <tag> F1 -RTSRuinFallPictures -RTSRuinFallSkip=<n>` (one tank, one house; try it with `-nullrhi` first, the `VIEW` line must say `clear=1`), then `tank_sheet.py <show folder> <out.jpg>`.
Count shells by the `SHELL` lines (where they land); the `SHOT` lines miss some.
Real tanks: `CASE=Tank EXEC="log LogRuinSections Verbose,log LogRuinAim Verbose" run_show.sh <tag> F3 -nullrhi`, then `tank_duel.py <show folder>`. Switches: `-RTSRuinFallTank=<class path>`,
`-RTSRuinFallTankAway=<cm>`, `-RTSRuinFallTanks=<n>` (all at one house), `-RTSRuinFallCrowd=<n>` (more tanks that only stand about), `-RTSRuinFallOldAim` (every second tank).

## Holes and a guest who comes back
The host rounds a hole once, when it records it, to what is sent (`FRuinHole::GetRounded`: centre 1 cm, radius 2 cm), also a grown hole and the holes the whole house already had (`UWallHoleDamageComponent::GetHolesAsSent`). From then on host and guest use the same numbers. A hole goes with the last wall it touches. Everything else about a fall (place, heap, times, angle) both sides work out from section, yaw byte and way.
A house whose walls are all down keeps its actor collision on for the rubble. So a returning guest is asked `URuinSectionComponent::GetFitsDeath` for it, and other objects keep the old check
(`FRTSFacetReadback::Read`, `NetCopy_ApplyDead`). Test: `RTS.RuinFall.DeadCheck`.
Tests: `RTS.RuinFall.RejoinHoles`, `RTS.RuinFall.RejoinFalls` (all record groups of the guest check, every difference is listed).
