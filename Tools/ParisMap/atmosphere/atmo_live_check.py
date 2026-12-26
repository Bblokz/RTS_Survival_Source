"""Reads the live fog and smoke fresh from disk, on the fresh map; saves nothing.   bash run_cmdlet.sh <this file> live_check"""
import unreal

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
say = lambda *a: unreal.log_warning("PARATMO LIVE " + " ".join(str(x) for x in a))      # noqa: E731
unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
actors, used = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors(), {}
for a in actors:
    if a.get_actor_label().startswith("PAR_ATMO_"):
        for c in a.get_components_by_class(unreal.NiagaraComponent):
            n = c.get_editor_property("asset").get_name()
            used[n] = used.get(n, 0) + 1
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m, t = c.get_editor_property("static_mesh"), c.get_material(0)
            if m is None:
                k = "%s.%s" % (a.get_class().get_name(), c.get_name())
                used["no mesh: " + k] = used.get("no mesh: " + k, 0) + 1
                continue
            get = unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value
            b = m.get_bounding_box()
            say(a.get_actor_label(), m.get_name(), "points", unreal.EditorStaticMeshLibrary.get_number_verts(m, 0), "height", round(b.min.z), round(b.max.z), t.get_name(), {k: round(get(t, k), 2) for k in ("CourtOpen", "CourtMost")})
say("actors", len(actors), "effects in use", used)
opt = unreal.AssetRegistryDependencyOptions()
say("temporary parts on the map:", [str(d) for d in unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies("/Game/RTS_Survival/Maps/COOP/Coop_Paris", opt) if "TMP_" in str(d)] or "none")
s = unreal.get_default_object(unreal.load_class(None, "/Script/RTS_Survival.RTSAmbientFxSettings"))
try:
    say("maps without dust devils:", [str(m) for m in s.get_editor_property("excluded_maps")])
except Exception as e:  # noqa: BLE001
    say("maps without dust devils: not readable from Python", str(e)[:120])
say("DONE")
