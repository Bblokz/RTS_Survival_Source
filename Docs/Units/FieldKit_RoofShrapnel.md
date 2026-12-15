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
