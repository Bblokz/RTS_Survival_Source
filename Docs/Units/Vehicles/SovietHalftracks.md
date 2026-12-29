# Soviet half-tracks

Five half-tracks of the Shield faction, in the "Half-tracks" tab of the vehicle factory (`ShieldRailMenus.cpp`).

| Vehicle | Subtype | Weapon row | Radixite / parts | Notes |
|---|---|---|---|---|
| ZiS-42 | `Tank_ZiS42` | none | 90 / 35 | Tows guns, carries a squad |
| ZiS-42 AA | `Tank_ZiS42_AA` | `Gun61K_37MM` | 130 / 50 | Crew of three, clip reload |
| M3 | `Tank_M3_Halftrack` | `M2_12_7MM` | 130 / 40 | Two squads fire from inside |
| SU-57 | `Tank_SU_57` | `M1_57MM` | 190 / 85 | Gun turns 24 degrees left, 27 right |
| M17 | `Tank_M17` | `M2_12_7MM_Quad` | 140 / 55 | Four heavy machine guns |

The enemy AI does not train them: they are not in its tech list, wave pool or base presets.

## GAZ-MM 72-K

The older 25 mm truck (`GAZMM_72K/`) has the same treatment. Its new models are in `GAZMM_72K/Shield/`; skeletons, sockets, stats and
animations are the old ones. The Forge version keeps its old models and paint, but shares the new wreck (`Env_Dest_GAZMM72K`).

## Player colour and rank paint

A new Soviet vehicle needs both, or it shows neither:

- Chevron: a place in `BY_HAND` of `Source/Tools/SovietVehicleTeamColor/placements.py`, then `ue/run.sh chevron` (writes `DA_TeamChevron`).
- Rank paint: a `T_<Set>_Vet_BC` texture, then `ue/run.sh vet` (makes `MI_<Set>_Vet` and its entry in `DA_VeterancyCamo`).

## Assets

`Content/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/Halftracks/`

- `Zis/` and `Us/`: the two running gears, with sprung wheels and real track links (`Source/Tools/TrackFleet/gears`).
- `M_RusHalftrack`: shared material (base colour, normal, ORM, team colour).
- One folder per vehicle: hull, wreck, gun, turret Blueprint, vehicle Blueprint.
- `Crew/`: seated crews and their hand-held rounds.

Model sources, the look brief and all scripts: `_AssetSource/SovietHalftracks/` (`BRIEF.md`).

## Rebuild and test

- `_AssetSource/SovietHalftracks/ue/run.sh units [vehicle...]` makes the Blueprints; `HT_DEV=1` uses the main project.
  It overwrites hand edits in those Blueprints.
- Never save `Rus_Turret_M3` in a build without the weapon `M2_12_7MM`: its gun is reset. The script skips the M3 there.
- `ue/run.sh spawner <all five>` puts them in the list the game spawns from (`RTS_BP_RTSAsyncSpawner`).
- `ue/run.sh gaz art wire`: imports the GAZ and switches its Blueprints. It saves nothing if the Forge version would change.
- `ue/test.sh drive|tow|duel|gpu`: driving course, towing, the `Halftrack_` duel scenarios and pictures.
- `ue/test.sh looks`: all six in player colour and rank paint, and the GAZ firing. `gazdrive`: the course for the GAZ only.
