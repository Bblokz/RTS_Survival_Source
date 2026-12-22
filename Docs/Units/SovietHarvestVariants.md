# Soviet Harvest versions: T-34E "Dikobraz" and SU-122 "Seyatel"

Built 2026-12-22 from concept picks in `Saved/Concepts/SovietDirectorVariants/PICKS.md`. All numbers are untested
proposals, not balanced.

## Where things are

| | T-34E "Dikobraz" | SU-122 "Seyatel" |
| --- | --- | --- |
| Vehicle BP | `Rus_Medium/T34/Rus_Vehicle_T34E_Harvest` | `Rus_Medium/Su122/Rus_Vehicle_Su122_Harvest` |
| Turret BP | `Turrets/.../T34E/Rus_Turret_T34E_76_Harvest` | `Rus_Medium/Su122/EmbTurret_SU122_Harvest` |
| Assets | `Rus_Medium/T34/Harvest/` | `Rus_Medium/Su122/Harvest/` |
| Price | 700 radixite / 375 vehicle parts | 760 / 320 |

Both are Harvest rows in `DA_Directoriate_UnitOverrides`. The prices sit in `M_TankCosts` of the same asset.
**Nothing charges them yet**: there is no per-version price in the game until the Council system is built.

Blender sources (outside the repo): `BlenderTanks/(KADO-3D)/Variants/T34E_Dikobraz` and `SU122_Seyatel`, with shared
kit, paint and import helpers in `Variants/_SovietHarvestShared`.

## T-34E "Dikobraz"

* Side plates are add-on armour panels (12, value 15 as the component defaults). The front beak and turret collar are
  fixed.
* `USpikedHullComponent` (`Units/Tanks/SpikedHull`): hostile soldiers within 60 cm of the hull take 25 damage per
  second.
* Ram: a hostile light tank or armoured car within 2.5 m of the hull while the Dikobraz moves at 1 m/s or faster
  (head-on or raking past) takes 120, at most once per 2 s per target. The reach is that wide because vehicle steering
  passes other vehicles about 2.2 m off; with a touch-only reach an ordered ram never hit.
* 23 km/h (speed multiplier 23/26). Muzzle brake is looks only.

## SU-122 "Seyatel"

* Gun `M_30S_122MM_Seyatel`: the SU-122 gun with 65% of the HE damage, plus a ground fire (radius 350, 10 s,
  20 damage per second) with a red tint (`FRTSGroundFireSettings::FlameColorMlt` / `SmokeColorMlt`).
* Death blast: 1.5x reach, 1.6x damage and a Radixite burst (`ATankMaster::DeathBlastVariant`).
* Fuel drums removed from the hull; side skirts are looks only.

## Test

`-RTSHarvestVariantsTest` in a `-game` run on `Maps/UnitTests/RTS_ToCopySmall` plays spikes, ram, shell patch and death
(`Units/Tanks/SpikedHull/Tests`); grep the log for `RTS_HARVEST`, last line `RESULT PASS|FAIL`. With
`-RenderOffscreen` it also saves pictures to `Saved/HarvestVariantsTest`.

## Editor helper

`RTS.Authoring.SetAttachSocket <BlueprintPath> <Component> <Socket>` (`Utils/Editor`) puts a Blueprint component on a
bone of its parent; editor Python cannot set this. The coil barrel and muzzle brake ride `B_Gun` this way.
