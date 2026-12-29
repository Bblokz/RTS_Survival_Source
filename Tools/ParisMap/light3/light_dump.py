"""Read only: every light value of Coop_Paris (loaded, not saved) -> Saved/Paris/light3/today.json, and the ground heights at the places of the pictures."""
import json
import unreal as U
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/light3/today.json"
U.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
sub = U.get_editor_subsystem(U.EditorActorSubsystem)
out = {}


def props(o, names):
    r = {}
    for n in names:
        try:
            v = o.get_editor_property(n)
            r[n] = v.get_path_name() if isinstance(v, U.Object) else str(v)
        except Exception as e:  # noqa: BLE001
            r[n] = "ERR %s" % str(e)[:60]
    return r


for a in sub.get_all_level_actors():
    n, label = a.get_class().get_name(), a.get_actor_label()
    if n in ("DirectionalLight", "SkyLight"):
        c = a.light_component
        out[label] = dict(rot=str(a.get_actor_rotation()), **props(c, ["mobility", "intensity", "light_color", "use_temperature", "temperature", "cast_shadows", "light_function_material", "light_function_scale", "light_function_fade_distance",
            "disabled_brightness", "light_source_angle", "light_source_soft_angle", "dynamic_shadow_distance_movable_light", "dynamic_shadow_cascades", "cascade_distribution_exponent", "indirect_lighting_intensity", "volumetric_scattering_intensity",
            "atmosphere_sun_light", "shadow_amount", "contact_shadow_length", "source_type", "cubemap", "source_cubemap_angle", "real_time_capture", "lower_hemisphere_is_black", "lower_hemisphere_color", "occlusion_tint", "min_occlusion",
            "occlusion_max_distance", "occlusion_contrast", "distance_field_shadow_distance", "cast_cloud_shadows", "specular_scale"]))
    elif n == "PostProcessVolume":
        s = a.settings
        out[label] = dict(unbound=a.get_editor_property("unbound"), priority=a.get_editor_property("priority"), blend=a.get_editor_property("blend_weight"))
        for k in dir(s):
            if k.startswith("override_"):
                try:
                    if s.get_editor_property(k):
                        out[label][k[9:]] = str(s.get_editor_property(k[9:]))
                except Exception:  # noqa: BLE001
                    pass
        out[label]["blendables"] = str(s.get_editor_property("weighted_blendables"))[:800]
    elif label.startswith("SKIRT") or n in ("ExponentialHeightFog", "SkyAtmosphere", "VolumetricCloud"):
        for c in a.get_components_by_class(U.StaticMeshComponent):
            m = c.get_material(0)
            out[label] = dict(mesh=c.static_mesh.get_path_name(), material=m.get_path_name() if m else None)
            if isinstance(m, U.MaterialInstanceConstant):
                L = U.MaterialEditingLibrary
                base = m.get_base_material()
                out[label].update(base=base.get_path_name(), scalars={str(p): L.get_material_instance_scalar_parameter_value(m, p) for p in L.get_scalar_parameter_names(base)},
                                  vectors={str(p): str(L.get_material_instance_vector_parameter_value(m, p)) for p in L.get_vector_parameter_names(base)})
    elif n == "BP_FogOfWar_Manager_C":
        for c in a.get_components_by_class(U.ActorComponent):
            out.setdefault("fow", []).append([c.get_name(), c.get_class().get_name()])
m = U.load_asset("/Game/RTS_Survival/Materials/Sky/M_Clouds_Default")
out["clouds"] = dict(cls=m.get_class().get_name())
L = U.MaterialEditingLibrary
base = m.get_base_material()
out["clouds"].update(base=base.get_path_name(), scalars={str(p): L.get_material_default_scalar_parameter_value(base, p) for p in L.get_scalar_parameter_names(base)}, vectors={str(p): str(L.get_material_default_vector_parameter_value(base, p)) for p in L.get_vector_parameter_names(base)})
mpc = U.load_asset("/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/MPC_ParisAtmosphere")
out["mpc"] = [[str(q.get_editor_property("parameter_name")), str(q.get_editor_property("default_value"))] for k in ("scalar_parameters", "vector_parameters") for q in mpc.get_editor_property(k)]
fog = [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("PAR_ATMO_Fog")]
for a in fog:
    m = a.static_mesh_component.get_material(0)
    b = m.get_base_material()
    out[a.get_actor_label()] = dict(mat=m.get_path_name(), scalars={str(p): L.get_material_instance_scalar_parameter_value(m, p) for p in L.get_scalar_parameter_names(b)}, vectors={str(p): str(L.get_material_instance_vector_parameter_value(m, p)) for p in L.get_vector_parameter_names(b)})
lamps = {}
for a in sub.get_all_level_actors():
    for c in a.get_components_by_class(U.PointLightComponent):
        q = c.get_world_location()
        lamps.setdefault(a.get_class().get_name(), []).append([a.get_actor_label(), c.get_class().get_name(), [round(q.x), round(q.y), round(q.z)], c.intensity, c.attenuation_radius, str(c.light_color), c.cast_shadows])
out["lamps"] = {k: v[:60] for k, v in lamps.items()}
fw = U.load_asset("/Game/RTS_Survival/Blueprints/FowSystem/Materials/PostProcess/MPP_FogOfWar_01")
out["fow_material"] = str(fw.get_editor_property("blendable_location"))
json.dump(out, open(OUT, "w"), indent=1)
U.log_warning("PARATMO DUMP DONE")
