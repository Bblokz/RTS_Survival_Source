# exports recordings of the project to wav (read only)
import re, os, unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/sound/raw/"
RX = re.compile(r"""^(bone_break.*|foley_leather_stretch.*|bow_crossbow_arrow_draw_stretch.*|bow_crossbow_arrow_shoot_type[123].*|bullet_impact_body_(flesh|thump).*|bullet_impact_mud.*
|bullet_impact_rock.*|bullet_impact_concrete_brick.*|bullet_impact_wood_(heavy|light).*|bullet_impact_metal_heavy.*|metal_low_creak.*|metal_scrape_deep.*|metal_drum_impact.*|metal_tin_impacts_wobble.*|metal_tin_impacts_deep.*
|door_creak_long.*|door_creak_med.*|door_old_wooden_squeak.*|door_A_creak.*|footstep_mud.*|footstep_water_(land|splash_heavy).*|footstep_gravel_slide.*|footstep_concrete_slide.*|footstep_ice_crack.*|footstep_ice_crunchy_land.*
|knife_cutting.*|knife_hit.*|snake_hiss.*|sword_impact_body.*|whoosh_.*|cinematic_.*|water_drop.*|water_splash.*|goat_call.*|bird_black_swan.*|bird_crow_call_squawk_growl.*|cave_ambience.*|foley_object_push.*|foley_combat_fight_grab.*
|thunder_.*|train_horn.*|dog_bark.*|metal_sheet_impacts.*|explosion_deep_low.*|bullet_flyby_deep.*|bullet_flyby_slow.*|wind_cold_howling_haunted_loop_0[12].*|gas_leak_short.*|hydraulic_strut.*|chair_frame_metal.*|foley_sports_bag_mov.*
|S_GH_RootBreath_Loop|S_GH_ChimneyMoan_Loop|S_GH_TankDrip.*|S_BerlinSpot_(GirderGroan|RubbleTrickle|RadTreeWhisper|FuselageRattle).*|S_SmallStoneObj_Collapse.*|S_KU_Crush_(Rock|ScrapMetal|Stump|Reeds|FenceWood).*|HeavyMetalObj_Collapse.*|S_Cactus.*|S_Tree_Destruction.*
|S_RadixDecal.*|Crane_.*|S_(SmallArms|SmallCaliber)_Impact_?Flesh.*|MediumCaliber_StoneImpact_[123]|MediumCaliber_StoneImpact_Punch.*|LargeConcreteBuildingCollapse.*|MediumConcreteBuildingCollapse.*|TowerCollapse.*|S_TankEngine_MediumIdle.*|S_Medium_Tank_Driving_Slow|S_Engine_GasHeavy.*|S_KingTiger_Idle
|SW_GasMask|Horror_SmallAmbient_[1234]|creak|RunOverScream.*|S_PurpleDeath_.*|S_ParisLiving_.*|Radixite.*Breath.*|MetalDebrisCollapse.*)$""".replace("\n", ""))
ar = unreal.AssetRegistryHelpers.get_asset_registry(); ar.search_all_assets(True)
f = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "SoundWave")], recursive_paths=["/Game"], recursive_classes=True)
n = 0
for a in ar.get_assets(f):
    name = str(a.asset_name)
    if not RX.match(name) or os.path.exists(OUT + name + ".wav"):
        continue
    w = a.get_asset()
    t = unreal.AssetExportTask()
    t.object, t.filename, t.automated, t.prompt, t.replace_identical = w, OUT + name + ".wav", True, False, True
    t.exporter = unreal.SoundExporterWAV()
    if not unreal.Exporter.run_asset_export_task(t):
        unreal.log("PDSND no wav: " + name)
    else:
        n += 1
unreal.log("PDSND DONE exported %d" % n)
