# 15 cm Nebelwerfer 41 (German towed rocket launcher)

`Squad_Ger_Nebelwerfer`, trained at the barracks by the Breakthrough Doctrine and the Strike Division. Five Kar98k grenadiers bring a six-tube launcher, three of them man it.

All assets are in `Content/RTS_Survival/Blueprints/Squads/TeamWeapons/Nebelwerfer41/`.

| Asset | What it is |
|---|---|
| `Ger_SquadTW_Nebelwerfer` | the squad (team weapon controller) |
| `BP_TW_Nebelwerfer` | the launcher |
| `DestroyedTW_Nebelwerfer` | its wreck |
| `AnimBp_TW_Nebelwerfer` | the launcher's animation Blueprint |
| `Mesh/`, `Materials/` | launcher, rocket, crate and wreck; `MM_RTS_Env_TeamColor` instances |
| `WeaponAnims/`, `PackDeploy/`, `WheelAnims/` | launcher clips and montages |

## Behaviour

- **Weapon**: `Nebelwerfer_150MM_TW`. It has the Panzerwerfer's rocket, damage and range. A salvo is 6 rockets and a reload takes 18 s; the Panzerwerfer has 10 and 30 s, so both fire at the same sustained rate.
- **Rockets**: a rail rocket weapon (as on the BM-13). `SetupRailRocketWeapon` puts one rocket on each `RKT_0..5` socket. At runtime the magazine size is the number of sockets.
- **Firing order**: opposite tubes one after the other, as in the real drill, so the light carriage is not twisted.
- **Traverse**: ±12° on the carriage, then the crew turns it. Elevation −3° to 45°.
- **Deploying**: 4.5 s. Packed, the trails are closed and the front jack is up.
- **Barrage**: `SmallRocketBarrage` (`UTeamWeaponBarrage::GetBarrageType`).
- **Dig-in**: the shared team weapon pit, with the Mörser's wall mesh.

## Crew animations

Folder `Squads/SquadUnits/Anims/TeamWeaponAnims/Crew/Nebelwerfer`, assigned on `AnimBp_SquadUnit` for this squad only.

| Clip | Who |
|---|---|
| `Loader`, `Loader_L` | right and left loader; 18 s, three rockets each, taken from a crate and pushed into the tubes from behind |
| `Loader_Idle`, `Loader_L_Idle` | loaders while the launcher is loaded |
| `Gunner` | gunner at the sight |
| `Deploy_R/_L`, `Pack_R/_L` | 4.5 s, the crew spreading and closing the trails |

The rocket and the crate are props shown by `AnimNotifyState_TeamWeaponCrewProp` windows, so they exist only while the clip needs them.

## Sound

- **Near**: `Sounds/WeaponSounds/Rockets/Nebelwerfer150mm/S_FireWeapon_Nebelwerfer150mm`, eight variations. Each is an ignition crack, then the rising howl that gave the launcher its nickname.
- **Far**: `Sounds/WeaponSounds/FarLayers/Nebelwerfer150mm/S_Far_Nebelwerfer150mm`, four variations, registered in `DA_FarLaunchAudio`.
- Four directions were designed; C "Furnace" is wired in. `Saved/NebelwerferSound/listen.html` plays all four. To swap, run `python nw_master.py <A|B|C|D>` in `Source/Tools/NebelwerferSound`, then `ue_sound.sh`.

## Rebuilding

Tools are in `Source/Tools/Nebelwerfer`; every script prints `DONE OK` or the failures.

| Step | Script |
|---|---|
| Model, bake, rig, clips (Blender) | `D:/Blender/BlenderProjects/Marketplace/Scritps/AnimTeamWeapons/Nebelwerfer41/` |
| Import the art | `ue.sh nw_import_art.py` |
| Blueprints, squad, spawner row | `ue.sh nw_build_unit.py`, then `ue.sh nw_fix_subtypes.py` |
| Crew clips, montages, crew posts | `ue.sh nw_crew.py` |
| Faction screen, training icon | `ue.sh nw_faction_menu.py`, `ue.sh nw_training_icon.py` |
| Check everything after a fresh load | `ue.sh nw_verify_assets.py` |

Traps:
- Iterating `SkeletalMesh.materials` in Python gives struct copies. Rebuild the array, or the mesh keeps the grey grid material.
- The gun and wreck Blueprints name their squad subtype inside the construction script. A copy keeps the old gun's subtype until `nw_fix_subtypes.py` runs.

## Tests

- Crew, firing, moving: `Source/Tools/TeamWeaponQuality/run_twqc_crewanims.sh <label> Squad_Ger_Nebelwerfer`
- Dig-in: `Source/Tools/TeamWeaponDigIn/run_twdig.sh <label> <map> -TWDigInAllBlueprints -TWDigInOnly=Nebelwerfer`
- Barrage: the same with `-TWBarrageValidate -TWDigInOnly=Nebelwerfer`; add `-TWBarrageExpire` to let the barrage run out and count its shots (`barrage_fired`). Until 2026-12-22 this test held every gun's fire, so older passes say nothing about firing.
- Wreck: the crew test with `-TWQualitySquads=Squad_Ger_Nebelwerfer,Squad_Ger_LefH18 "-ExecCmds=py <full path>/nw_wreck_probe.py"`; look for `NW_WRECK RESULT`. The second squad keeps the game running after the launcher dies.
- `-B4HowitzerValidate` with this squad fails two checks by design of that scenario: it expects an enemy-owned gun and one shot per reload.

Results on 2026-12-22: crew 37/37, dig-in 33/33, barrage 6/6 (16 rockets in 15 s), wreck found, `RTS.Weapons` and `RTS.Training` automation tests all pass.
