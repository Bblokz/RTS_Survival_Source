"""Repair of 25 Dec: fills the child Blueprints (mesh, sound, limits) and draws the light beam before the fog of war. Then reads them back from new actors."""
os.environ["LIV2_IMPORT"] = "1"
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living"):
    if p not in sys.path: sys.path.insert(0, p)
import living2_build as LB
_beam = unreal.load_asset(LB.MATERIALS + "/M_ParisLiving2_Beam"); print("beam pass before", _beam.get_editor_property("translucency_pass"))
_beam.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF); LB.MEL.recompile_material(_beam); LB.save(LB.MATERIALS + "/M_ParisLiving2_Beam"); print("beam pass now", _beam.get_editor_property("translucency_pass"))
LB.fill_blueprints(False); print("errors", LB.B.REPORT["errors"])
for k in list(LB.KINDS) + list(LB.SPOT_KINDS):
    a = unreal.MissionMapTestLibrary.map_test_spawn_actor(W2, LB.generated(LB.HOME + "/BP_PAR_LIV2_" + k), unreal.Vector(0, 0, 20000), unreal.Rotator())
    m = [c.static_mesh.get_name() if c.static_mesh else None for c in a.get_components_by_class(unreal.StaticMeshComponent)]; s = a.get_components_by_class(unreal.AudioComponent)[0]
    print(k, m, s.get_editor_property("sound").get_name() if s.get_editor_property("sound") else None, [c.get_name() for c in s.get_editor_property("concurrency_set")], "size", [round(v) for v in a.get_actor_bounds(False)[1].to_tuple()]); a.destroy_actor()
for bird in ("Dove", "WhiteStork"):
    m = unreal.load_asset(LB.BIRDS + "%s/SM_%s_VAT" % (bird, bird)).get_material(0); b = m.get_base_material(); print(bird, m.get_name(), b.get_name(), b.get_editor_property("blend_mode"), b.get_editor_property("shading_model"), b.get_editor_property("translucency_pass"))
