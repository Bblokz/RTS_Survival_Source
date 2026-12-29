"""Makes TMP_ParisAtmoOpen from the test map TMP_ParisAtmo: the fog with its try shape and try material, and the torn smoke (atmo_build.py only=fogtryshape, only=fogtry, only=smoketry).
Everything else is the saved map.  Saves only this copy.   bash run_cmdlet.sh <this file> court_maps"""
import unreal

FOLDER = "/Game/RTS_Survival/Maps/COOP/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
world = unreal.EditorLoadingAndSavingUtils.load_map(FOLDER + "TMP_ParisAtmo")
assert world.get_path_name().startswith(FOLDER + "TMP_ParisAtmo.")
mine = {a.get_actor_label(): a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if a.get_actor_label().startswith("PAR_ATMO_")}
for level in ("Low", "High"):
    part = mine["PAR_ATMO_Fog_" + level].static_mesh_component
    part.set_static_mesh(unreal.load_asset(HOME + "TMP_SM_ParisAtmo_Fog_" + level))      # answers False when it already is that mesh
    part.set_material(0, unreal.load_asset(HOME + "TMP_MI_ParisAtmo_FogOpen_" + level))
    assert part.static_mesh.get_name() == "TMP_SM_ParisAtmo_Fog_" + level and part.get_material(0).get_name() == "TMP_MI_ParisAtmo_FogOpen_" + level
count = {}
for actor in mine.values():
    for part in actor.get_components_by_class(unreal.NiagaraComponent):
        name = part.get_editor_property("asset").get_name()
        if name in ("NS_ParisAtmo_Smoulder_Shell", "NS_ParisAtmo_Smoulder_Heavy", "NS_ParisAtmo_Smoulder_Wisp"):
            part.set_asset(unreal.load_asset(HOME + "TMP_" + name))
            assert part.get_editor_property("asset").get_name() == "TMP_" + name
            count[name] = count.get(name, 0) + 1
unreal.log_warning("PARATMO torn smoke %s" % count)
# TMP_ParisAtmo is a copy of round 7, before Smoke_Shell_14 was taken out (26 Dec): 32 Shell there, 31 in atmo_spots.json
assert count == {"NS_ParisAtmo_Smoulder_Shell": 32, "NS_ParisAtmo_Smoulder_Heavy": 6, "NS_ParisAtmo_Smoulder_Wisp": 27}
unreal.log_warning("PARATMO saved Open %s" % unreal.EditorLoadingAndSavingUtils.save_map(world, FOLDER + "TMP_ParisAtmoOpen"))
unreal.log_warning("PARATMO DONE")
