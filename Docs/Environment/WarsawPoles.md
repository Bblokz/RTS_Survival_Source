# Warsaw Poles (soldiers, squads, portraits, flags)

The children and last veterans of the 1944 Uprising, 32 years on (1976). Equal partners: own weapons, own pride, white-red armband on the **right** arm. Contract: `Docs/Campaign/WarsawBuild.md` section 5.

## What it is made of
All under `/Game/RTS_Survival/Blueprints/Squads/Pol/` unless noted.

| Asset | What |
|---|---|
| `Squad_Pol_Rifles` | 5: two Blyskawica SMGs, two Kar98, one Mosin. `ESquadSubtype::Squad_Pol_Rifles`, 225 Radixite, stress Regular |
| `Squad_Pol_Support` | 5: MG 34, PIAT, three rifles. `Squad_Pol_Support`, 325 Radixite, stress Hardened, counts as anti-tank |
| `Units/Pol_Inf_*` | 8 soldiers = body x weapon, copied from the German rifle / MP 40 / MG 34 soldier (same animations) |
| `BP_Solo_Pol_Zawada` | Hanna Zawada as one placed soldier with a Blyskawica, for a scene in the brewery yard; not in a squad |
| `Soldiers/{Mesh,Material,Textures}` | the bodies in use |
| `Soldiers/Mesh/SK_WAR_Pole_*` | Worker, Veteran (old man), Loader, Courier (woman), OldWoman, Zawada. `InfantryMaster_Skeleton`, Scavenger physics asset, two LODs |
| `../SquadUnits/CorpsePoses/DA_CorpsePoses_Warsaw*` | one corpse library per body, 72 poses `Poses/SM_CorpsePose_Warsaw*` |
| `Weapons/Pol_Weapon_Blyskawica`, `Pol_Weapon_PIAT` | MP 40 / Bazooka copies with own mesh and `EWeaponName::Blyskawica_9MM` / `PIAT_83MM` |
| `Material/M_WAR_Pole` | copy of the Rail Trooper material that corpses (instanced meshes) may use; parent of all material instances here |
| `Environment/Warsaw/Poles/Mesh/SM_WAR_POL_*` | flags, banners, bunting, armbands, armband crate; `FlagWind` moves (VAT) |
| `Textures/GameUI/WarsawPortraits/SB_Portrait_PoleZawada`, `SB_Portrait_PoleFighter` | talking portraits: Hanna Zawada; one shared face for the pocket fighters |

**Numbers.** Health, speed and abilities are those of the basic German infantry (Jager Trupp). Blyskawica = MP 40 with accuracy -5. PIAT = Bazooka with 6 s reload (5) and calibre 83.

## Using it
- Pocket defenders: spawn the squad class for player 1; `UWarsawPolesPart` takes the control away. There is no separate uncontrollable Blueprint.
- Training option or `AsyncSpawnOptionAtLocation`: needs the two rows in `RTS_BP_RTSAsyncSpawner` (`SetupGerSquads`).
- The team colour shows on the **left** arm only; the white-red armband sits where the right band would be. Helmets keep their painted band, so they get no team stripe.
- `SM_WAR_POL_FlagWind`: mast 8.5 m, cloth flies to +X. Two flags beside each other: give one custom primitive data 17 (phase, seconds). Data 19 = 1 hangs still.
- Banners hang from their origin, front to +X; the back reads correctly too. **White is on the viewer's left on anything that hangs vertically, and above the red on anything horizontal.**
- `BannerSign` carries the Kotwica: only on the pockets' own banners, never damaged on purpose, never under a Harvest flag or in the "fallen" state. Its use is the owner's decision. `BannerPlain` has no sign and is safe everywhere.
- The mouth of a portrait is always covered: it cannot be animated. `W_BP_Portrait` maps `PolishLeader` to Zawada and `PolishFighter` to the shared fighter. Bednarz, Iskra and Kret have no face of their own: use `PolishFighter`.
- Zawada's look (level brows, half lowered lids) is set by `LIDS`, `BROWS` and `GAZE` in `zawada_portrait.py`.
- A long coat is weighted to both thighs and, below the knee, to the shins (`Kit.skirt` in `kit.py`), so it falls with the legs. Check a changed coat sitting, kneeling and dead.
- Voices are the German soldiers' own: a stand-in until Polish lines exist.

## Rebuild
```
Blender: WarsawPoles/Tools/poles_build.py -- "Worker,Loader" 1024 | -- "Zawada,Fighter" 2048 --hi | items.py | zawada_portrait.py -- Zawada --eevee
DISABLE=Fab sh Source/Tools/WarsawMap/poles/run_headless.sh <abs path>/build_poles.py build      POLES_ONLY=weapons,units = some steps; POLES_ONLY=look = only the bodies
sh Source/Tools/WarsawMap/poles/run_headless.sh <abs path>/build_portraits.py portraits
sh Source/Tools/WarsawMap/poles/run_ragdoll.sh bake | Squad_Pol_Rifles           corpse poses | four kills
sh Source/Tools/WarsawMap/poles/run_test.sh fight | map | pictures [dev]     map = the pocket points on a private copy of Ger_Warschau
```
`after_restart.sh` adds the two spawner rows and the two portrait entries and checks them on disk; it does nothing if they are there, and refuses while a program holds the files (`who_holds.py <file>` names it). `after_restart.sh wait <minutes> [dev|dbg]` stays loaded and saves each file in its first free moment, but never over a file that changed since loading, nor with a build that lacks a unit type of the file. `after_restart.sh test` does the same on copies. Pictures of the dead: `POLES_DEAD=1 run_test.sh pictures dev`.
A changed soldier mesh needs a new corpse bake.

**Held files.** Every running game loads all corpse libraries, and with them the soldiers' materials and textures, so a new look cannot be saved over the old one while any game runs (save error 32). Then change `LOOK` in `build_poles.py`, the paths and the names in `corpse_meshes.txt` and `check_assets.py`, run `POLES_ONLY=look`, bake, and delete the old folder later.

**Unused since 25 December 2026** (first look, kept because games held it): `Pol/Mesh`, `Pol/Textures`, `Pol/Material/MI_WAR_Pole_*` (not `M_WAR_Pole`), `CorpsePoses/DA_CorpsePoses_WarPole*` and `DA_CorpsePoses_Pole*` with their poses `Poses/SM_CorpsePose_WarPole*` and `SM_CorpsePose_Pole*`. `check_assets.py` proves that the squads, Zawada and the libraries in use do not reach them.

**Pictures.** `pictures` takes the three yards first, then the small map; bodies are gone 30 seconds after death, so they come first there. `POLES_DEAD=1` takes only the bodies. `POLES_ONEPASS=1` with `map` tests only the points the map has; without it a second pass also tries the nearest free place for each point.

**Map test.** The mission fills the first three Defender points of a yard itself (`WarsawPolesPart.cpp`); the test fills the other three. Navigation questions from Python must name the navmesh (`RecastNavMesh-Character`), else every answer is no. Houses are of type Destructible and let soldiers pass, so an overlap test does not see them: `in_mesh` asks the visible triangles.
 Blender sources: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPoles`.
