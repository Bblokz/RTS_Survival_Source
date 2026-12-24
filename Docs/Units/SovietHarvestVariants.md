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

## Batch two: C++ per version

Code only so far; Blueprints and data rows come in the editor pass. All numbers are untested proposals.

| Version | Class | What it does |
| --- | --- | --- |
| SU-76 "Stork" | `URaisedGunMountComponent` | Mode ability: raises the gun on a scissor lift; the tank is anchored while it is up |
| KV-5 "Quarryman" | `UMiningWheelsComponent` | Drives the wheels for mining and for cutting through walls. Set `bM_IsCombatUnit` on its `UHarvester`, so the AI does not treat it as a worker |
| T-28 "Cold Store" | `FCryoChill` | `FWeaponData::Chill` on a flame thrower slows what it hits; `BrittleTargetDamageMlt` is a gun's bonus against a chilled vehicle |
| T-26 "Weevils" | `UWeevilReleaseAimAbilityComponent`, `AWeevilCrawler` | Aim ability that releases a carried crawler bomb |
| T-70 "Crop Duster" / "Seed Drill" | `URadixiteSprayComponent`, `UMineSowerComponent` | Lay a burning strip or mines behind the moving tank; started by a `UBehTrailLayer` behaviour |
| KV-2 "Millstone" | `UCraneLoaderComponent`, `UMillstoneMortarAnimInstance` | The crane plays over the reload and holds it (`UWeaponState::SetReloadPaused`) while the tank drives |
| KV-1 "Crystal Garden" | `URadixiteRegrowthComponent` | Crystal add-on armour grows back out of combat |
| KV-1 "Homestead" | `UBehHomesteadRest` | Garrison behaviour that heals the riders |
| T-34/76 "Pastukh" | `UTurretClearanceComponent` | Keeps the main gun and the rear turret from passing through each other |

## Test

`-RTSHarvestVariantsTest` in a `-game` run on `Maps/UnitTests/RTS_ToCopySmall` plays spikes, ram, shell patch and death
(`Units/Tanks/SpikedHull/Tests`); grep the log for `RTS_HARVEST`, last line `RESULT PASS|FAIL`. With
`-RenderOffscreen` it also saves pictures to `Saved/HarvestVariantsTest`.

## Editor helper

`RTS.Authoring.SetAttachSocket <BlueprintPath> <Component> <Socket>` (`Utils/Editor`) puts a Blueprint component on a
bone of its parent; editor Python cannot set this. The coil barrel and muzzle brake ride `B_Gun` this way.

## Seven trainable versions (T-34/85, T-34/100, SU-100)

Each has its own `ETankSubtype`, spawner row and unit data, so a Harvest player can train them side by side. That all
three T-34/85 versions are trainable together is the owner's call; for the T-34/100 and SU-100 pairs it is assumed.
Assets: `Rus_Medium/T34/Harvest/` and `Rus_Medium/Su100/Harvest/`. Numbers live in `HarvestTankVersions`
(`CPPGameState.cpp`) and the weapon data next to it.

| Version | Radixite / parts | Health | Special |
| --- | --- | --- | --- |
| T-34/85 Karusel | 640 / 370 | 1.2x | 8-round drum gun, then 48 s reload; turret rear armour halved |
| T-34/85 Yozh | 620 / 360 | 1.35x | spike plates and ram (`USpikedHullComponent`), 0.9x speed |
| T-34/85 Rubin | 665 / 330 | 1.2x | ability: charged shot, double penetration, burns |
| T-34/100 Yozh | 725 / 400 | 1.35x | spike skirts and nose ram, 0.9x speed |
| T-34/100 Nakal | 850 / 325 | 1.2x | ability: 2 s charge, one piercing shot |
| SU-100 Thresher | 550 / 325 | 1.2x | turning drum: hurts infantry, breaks wire and hedgehogs, 0.75x turn |
| SU-100 Red Sickle | 750 / 325 | 1.2x | main gun charges 2 s, about 12 s between shots |

Rubin, Nakal and Red Sickle have a larger death blast. Charged guns are built in `ACPPTurretsMaster` from the main
gun's setup (`M_ChargedWeaponName`); a turret that loses its aim during the charge logs `RTS_CHARGE`.

Child Blueprints cannot change the literals in their parent's graphs, hence `URTSComponent::M_TankSubtypeVersion`
and `ACPPTurretsMaster::M_MainGunNameOverride`. The vehicle holds its own copy of the turret's defaults: after
adding a turret property, set the mount's child actor class again.

Test: `-RTSHarvestBatch2Test` on the same map as above.

### Yozh wall ram

Both Yozhs set `bM_RamBreaksHeavyWalls` on their `SpikedHull` (`Saved/AgentScripts/HarvestVariants/wall_ram.py`). They
then break, and plan through, the walls only heavy tanks get through otherwise (`bHeavyTanksOnly`, the Berlin ruin kit
B1-B6). The side rule is unchanged: only a human player's tank, never his own side's walls. The very large debris blocks
(`bAnySideHeavyBreaks`) still stop a Yozh: they are not walls, and their nav area is baked.

Test: `-RTSHarvestWallTest` on the same map sends both Yozhs and a plain T-34/85 at a ruin facade. The Yozhs break
through; the T-34/85 goes round and leaves it standing.

Each version has a `DT_TrainingOptions` row (`Train_<subtype>`) with title, text and a portrait from
`Textures/GameUI/UnitIcons/Rus`; the price is the tank data's cost. To redo a portrait or a row, see
`Saved/AgentScripts/HarvestVariants/portraits/`.

Not done: an icon for the charged-shot button, the Thresher's longer navigation footprint, a Soviet player faction with
a menu that offers these, and the co-op guest's view of the gun swap. The Yozh turret plates do not break off.
