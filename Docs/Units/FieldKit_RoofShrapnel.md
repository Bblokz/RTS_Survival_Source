# Roof Shrapnel Cannon field kit

Both German factions can research this mission-only upgrade at the Light Steel Forge's Radix Fuel Expansion in slot 12. The proposed cost matches the roof grenadier kit (900 radixite and 250 vehicle parts).

The effect uses the existing embedded gunner technology. Tank_PzIV_70 covers the standard, Ambush and Siege Jagdpanzer IV/70. Tank_Hetzer covers the standard, Flame and Mortar Hetzer. The two base Blueprints own the mount, so child variants must not add another one. Five hull meshes provide the KitRoofShrapnel socket. Its origin is the station pivot at the height of the Scavenger's feet.

The Scavenger independently engages nearby infantry. The RoofShrapnel data entry controls balance separately from WallShrapnel. It uses the direct fan, firing sound and tracer material from the wall turret. The shield and ring inherit the compact model's paint, a child of M_IS-3 with a German diffuse atlas. Existing vehicle armament remains available.

## Reauthoring

1. Run python Source/Tools/ShrapnelArt/surface.py --roof to generate the German atlas. The normal and packed mask maps come from the wall turret.
2. Run Source/Tools/FieldKits/setup_field_kit_roof_shrapnel.py through the Unreal Python commandlet to update the gunner, sockets, mounts and effect.
3. Run the same script with -RoofShared to install research, icon, button and controller entry. Use -RoofIcon for an icon-only refresh. Serialize shared asset writes with other kit authors via Saved/AgentLocks/fieldkit_shared_assets.lockdir.

## Verification

Run the Development editor on /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall with -game -FieldKitRoofShrapnelValidate. Add -RenderOffscreen -FKCapture=<output-directory> for views of each vehicle. The shared roof kit fixture reports RTS_ROOFGRENADE_TEST RESULT. Check that research_path is tech_manager. Run -FieldKitRoofGrenadeValidate separately for the existing kit.

## Twin roof shrapnel cannon (heavy vehicles)

The owner picked concept RH_B on 2026-12-15 (sheets in `Saved/RoofShrapnelHeavy/Concepts/v01`, tools in
`Source/Tools/RoofShrapnelHeavy`). It is a separate field kit, `Tech_FieldKit_HeavyRoofShrapnel`, for every King Tiger
and Jagdpanther variant:

| Host Blueprint | Mount | Variants that inherit it |
|---|---|---|
| `Ger_Vehicle_TigerII` | turret roof, pivot 70 cm behind the turret centre (`_KingTiger_MainTurretMesh`, Rocketeer `SM_TigerII_Rocketeer_MainTurretMesh`) | 105, Rocketeer |
| `Ger_Vehicle_JagdPanther` | casemate roof, pivot at vehicle x +10 (`SM_JagdPanther_Hull`, Pfeil `SM_JagdPanther_Pfeil_Hull`); Bollwerk: armoured rear deck, x -230 (`SM_JagdPanther_Bollwerk_Hull`), because its small turret takes the casemate's front left | Bollwerk, Pfeil |
| `Ger_Vehicle_JagdPanther_Flamer` | casemate roof, x +10 (`SM_JagdPanther_Hull`) | none (not a JagdPanther child) |

The gunner circles the pivot at 87 cm as the gun traverses, so each spot keeps that circle on the roof. Roof heights
come from `Tools/RoofShrapnelTwin/rt_profile.py` (traces along each host). Trap: the Jagdpanther's selection box
(225 cm) sits above the real casemate roof behind x -90, and the Rocketeer's turret mesh has no complex collision, so
the sockets step only accepts hits on `MainMesh`, `Hull` or `Turret` and gives the Rocketeer the King Tiger's height.

- **Station:** `AEmbeddedTwinShrapnelTurret` (C++, `EmbeddedShrapnelTurret.h`), Blueprint `Ger_EIT_TwinRoofShrapnel`.
  It uses the wall turret's parts at 0.55 scale (the compact kit is 0.38). Two slides sit on one swivel widened 1.3x
  sideways, a cradle plate (`SM_RoofShrapnelTwin_Cradle`, made by `Tools/RoofShrapnelTwin/rt_cradle.py`) ties them,
  and two ready canisters stand behind the breech. The barrels fire in turn.
- **Gunner:** the same Scavenger, standing 55 cm deep in a roof hatch, 87 cm behind the gun pivot. The actor origin
  (socket `KitTwinRoofShrapnel`) is his feet; the base sits on the roof.
- **Weapon:** `EWeaponName::HeavyRoofShrapnel`: range 1250, damage 38 per pellet, reload 2.5 s (each barrel 5 s).
  Infantry only, like the compact kit.
- **Placeholders, not agreed with the owner:** the balance above, research at the Radix Fuel Expansion slot 13 and the
  cost (900 radixite, 250 vehicle parts, copied from the compact kit).
- **Icon:** `T_TechIcon_FieldKitTwinRoofShrapnel`. Both kits' icons are renders of the real station (see "Icons").

### Reauthoring

1. `rt_cradle.py` in Blender, then `setup_field_kit_heavy_roof_shrapnel.py art` in its own editor run (the C++ station
   finds the cradle mesh when the module loads).
2. `setup_field_kit_heavy_roof_shrapnel.py` (gunner, sockets, mounts, effect). The sockets step spawns each of the
   seven variants, traces the roof at the mount spot and converts the point to the mount mesh's local space.
3. `setup_field_kit_heavy_roof_shrapnel.py shared` (icon, research, buttons, techmap) under
   `Saved/AgentLocks/fieldkit_shared_assets.lockdir`.

### Verification

Same fixture as the compact kit, with `-FieldKitHeavyRoofShrapnelValidate` (seven hosts, a Panther G control and a King
Tiger built after the research). Views are lifted 1.3x for the taller hosts. Far squads stand at 17 m and are held at
15 m (compact kit: 15 and 13 m); with 13 m a neighbour's far soldier entered the 12.5 m range, was picked, and was then
put back at 15 m, which failed `targets_only_within_10m`. The sockets step needs a rendering editor (spawning actors
under `-nullrhi` crashes in the viewport placement code).

## Icons

Both icons (`T_TechIcon_FieldKitRoofShrapnel`, `T_TechIcon_FieldKitTwinRoofShrapnel`) are Cycles renders of the game
meshes, made like the Roof Grenade Launcher icon (`Tools/FieldKits/icons`):
1. `export_roof_shrapnel_icon_meshes.py` (rendering editor: it spawns both gunner Blueprints, so the twin's second
   barrel has its mesh) writes the station parts, the gunner in the embedded gunner's aim pose and the roof under him
   (Hetzer hull, King Tiger turret) as OBJ, plus their textures, to `Saved/FieldKits/RoofShrapnel/IconMeshes`.
2. `render_roof_shrapnel_icon.py -- <out> <samples> <res> compact|twin` (Blender 4.0). Every station part gets the
   barrel's paint (`T_RoofShrapnel_BC`), as `AEmbeddedShrapnelTurret::BeginPlay` does in game.
3. `compose_roof_shrapnel_icon.py`: orange hex, cut-out render, a launch flash per barrel; writes
   `RoofShrapnel_Compare.png` (old vs new). Copy the two PNGs next to the scripts.
4. `import_roof_shrapnel_icons.py` (headless) imports both under the shared-assets lock.
The old flat icons are kept in `Saved/FieldKits/RoofShrapnel/Icons/old`.
