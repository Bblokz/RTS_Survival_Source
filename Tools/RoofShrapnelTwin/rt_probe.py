"""Read-only probe of King Tiger and Jagdpanther variants for the twin roof shrapnel kit."""
import unreal as u
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
HOSTS = [VEH + p for p in ("TigerII/Ger_Vehicle_TigerII", "TigerII/Ger_Vehicle_TigerII_105", "TigerII/Ger_Vehicle_TigerII_Rocketeer",
         "JagdPanther/Ger_Vehicle_JagdPanther", "JagdPanther/Bollwerk/Ger_Vehicle_JagdPanther_Bollwerk",
         "JagdPanther/Flamer/Ger_Vehicle_JagdPanther_Flamer", "JagdPanther/Pfeil/Ger_Vehicle_JagdPanther_Pfeil")]
L = u.SubobjectDataBlueprintFunctionLibrary
S = u.get_engine_subsystem(u.SubobjectDataSubsystem)
def log(m): u.log("RT_PROBE " + m)
def mesh_name(c):
    for a in ("static_mesh", ):
        try:
            m = c.get_editor_property(a); return m.get_path_name() if m else "None"
        except Exception: pass
    try:
        m = c.get_skeletal_mesh_asset(); return m.get_path_name() if m else "None"
    except Exception: return "?"
def bounds(path):
    a = u.load_asset(path.split(".")[0]) if path not in ("None", "?") else None
    if isinstance(a, u.StaticMesh):
        b = a.get_bounding_box(); return "min %s max %s" % (b.min, b.max)
    if isinstance(a, u.SkeletalMesh):
        b = a.get_bounds(); return "origin %s ext %s" % (b.origin, b.box_extent)
    return ""
def comps(bp, indent):
    for h in S.k2_gather_subobject_data_for_blueprint(bp):
        d = L.get_data(h)
        t = L.get_object_for_blueprint(d, bp) or L.get_object(d)
        if t is None: continue
        cls = t.get_class().get_name()
        line = "%s%s %s inh=%d" % (indent, L.get_variable_name(d), cls, L.is_inherited_component(d))
        if isinstance(t, u.MeshComponent):
            mn = mesh_name(t); line += " mesh=%s rel=%s %s | %s" % (mn, t.get_editor_property("relative_location"), t.get_editor_property("relative_scale3d"), bounds(mn))
        if isinstance(t, u.ChildActorComponent):
            c = t.get_editor_property("child_actor_class")
            line += " child=%s rel=%s attach=%s" % (c.get_path_name() if c else None, t.get_editor_property("relative_location"), t.get_attach_socket_name())
        if cls == "EmbeddedTurretMountComponent":
            line += " socket=%s tech=%s" % (t.get_editor_property("MountSocketName"), t.get_editor_property("RequiredTechnology"))
        log(line)
        if isinstance(t, u.ChildActorComponent) and t.get_editor_property("child_actor_class") and indent == "  ":
            gen = t.get_editor_property("child_actor_class")
            path = gen.get_path_name().rsplit(".", 1)[0]
            sub = u.load_asset(path)
            if isinstance(sub, u.Blueprint):
                comps(sub, "      ")
for p in HOSTS:
    bp = u.load_asset(p)
    gen = u.BlueprintEditorLibrary.generated_class(bp)
    parent = gen.get_super_class() if hasattr(gen, "get_super_class") else None
    log("HOST %s parent=%s" % (p.split("/")[-1], parent.get_path_name() if parent else None))
    cdo = u.get_default_object(gen)
    for c in cdo.get_components_by_class(u.ActorComponent) if hasattr(cdo, "get_components_by_class") else []:
        pass
    comps(bp, "  ")
u.SystemLibrary.quit_editor()
