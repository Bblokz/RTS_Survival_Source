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
- `ue/test.sh drive|tow|gpu`: driving course, towing, pictures and the `Halftrack_` duel scenarios.
