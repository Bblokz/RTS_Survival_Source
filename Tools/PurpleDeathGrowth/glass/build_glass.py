"""Builds the three glass materials of the Purple Death test and their instances. Shader code and defaults: glass_shaders.py. Run by glass_mats.sh, headless.
PDG_STEP=masters: M_PDG_* are built again from nothing. Needs a process of its own, in which no instance of them is loaded.   PDG_STEP=instances: MI_PDG_*, numbers from the models.
Writes only to Tests/Glass. MF_PD_Skin and the wet textures are only read."""
import json, os, sys, traceback
import unreal as E
for k in ("PD_LIVE", "PD_TRIAL", "PD_ONLY"):
    os.environ.pop(k, None)
TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/"
sys.dont_write_bytecode = True
sys.path[:0] = [TOOLS, TOOLS + "glass"]
import build_wet_look as B
import glass_shaders as S

HOME = B.HOME + "/Tests/Glass"
MODELS = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/glass_test/models/"
STEP = os.environ.get("PDG_STEP", "masters")
A, MEL, MP, errors = E.EditorAssetLibrary, E.MaterialEditingLibrary, E.MaterialProperty, B.out["errors"]
TYPE = {1: B.F1, 2: B.F2, 3: B.F3, 4: B.F4}
FROM, TO, POS = E.MaterialVectorCoordTransformSource, E.MaterialVectorCoordTransform, E.MaterialPositionTransformSource


def material(name, **props):
    path = HOME + "/" + name
    loaded = [i.get_name() for i in E.ObjectIterator(E.MaterialInstanceConstant) if i.get_path_name().startswith(HOME)]
    if loaded:
        raise RuntimeError("instances are loaded, the master is in use: %s" % loaded)
    return B.Graph(HOME, name, dict(blend_mode=E.BlendMode.BLEND_OPAQUE, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, two_sided=False,
                                    used_with_instanced_static_meshes=True, used_with_nanite=True, **props))


def turn(g, src, pin, a, b, x=-300):
    t = g.node("Transform", x, transform_source_type=a, transform_type=b)
    g.wire(src, pin, t, "")
    return t


def skinned(g, yes, yes_pin, no, no_pin="", x=-450):
    """Static switch Skinned: off for still meshes (nothing changes there), on in the instances of the units with bones."""
    s = g.node("StaticSwitchParameter", x, parameter_name="Skinned", default_value=False, group="0 Mesh")
    g.wire(yes, yes_pin, s, "True")
    g.wire(no, no_pin, s, "False")
    return s


def space(g, bones=True):
    """Place, way to the camera and normal in the space of the mesh (of the instance), worked out per vertex. The first two are straight over a triangle, so nothing is lost.
    The place is the one before skinning, which is the same thing on a still mesh. Skinned: way and normal are turned back to the rest pose per pixel."""
    local = g.node("LocalPosition", -1700, local_origin=E.LocalPositionOrigin.INSTANCE_PRE_SKINNING)
    eye = g.node("TransformPosition", -1500, transform_source_type=POS.TRANSFORMPOSSOURCE_WORLD, transform_type=POS.TRANSFORMPOSSOURCE_INSTANCE)
    g.wire(g.node("CameraPositionWS", -1700), "", eye, "")
    way = g.custom("return Eye - Local;", B.F3, [("Eye", eye), ("Local", local)], -1200, text="To the camera")
    n = turn(g, g.node("VertexNormalWS", -1700), "", FROM.TRANSFORMSOURCE_WORLD, TO.TRANSFORM_INSTANCE, -1500)
    rest = g.interp(local)
    if not bones:
        return dict(Local=rest, ToCam=g.interp(way), LocalN=g.interp(n))
    g.frame = g.custom(S.REST_FRAME, B.F3, [("Rest", rest)], -900, [(p, TYPE[k]) for p, k in S.REST_FRAME_OUT], "Rest pose in the world")
    g.axes = [(p, (g.frame, p)) for p, _ in S.REST_FRAME_OUT]
    back = g.custom(S.TO_REST, B.F3, [("World", g.node("VertexNormalWS", -1100))] + g.axes, -700, text="Normal in the rest pose")
    return dict(Local=rest, ToCam=skinned(g, g.frame, "return", g.interp(way)), LocalN=skinned(g, back, "", g.interp(n)))


def surface(g, code, ins, outs, text, given, kind=B.F3, tail=""):
    """One Custom node; inputs that are not given become parameters with the default of glass_shaders.py."""
    wires = []
    for name, k, value in ins:
        if name not in given:
            if k == "T":
                given[name] = g.tex(value)
            elif k == 3:
                given[name] = g.node("VectorParameter", -1500, parameter_name=name, default_value=E.LinearColor(*value, 1), group="1 Look")
            else:
                given[name] = g.scalar(name, value, high=max(1.0, value * 4))
        wires.append((name, given[name]))
    return g.custom(B.WET + code + tail, kind, wires, -400, [(n, TYPE[k]) for n, k in outs], text)


def specimen():
    g = material("M_PDG_SpecimenGlass", tangent_space_normal=False, used_with_skeletal_mesh=True)
    k = surface(g, S.SPECIMEN, S.SPECIMEN_IN, S.SPECIMEN_OUT, "Clear head with a wound thread", dict(space(g), WorldN=g.node("VertexNormalWS", -1500)))
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR)):
        g.prop(k, pin, p)
    g.finish()


def volcanic():
    g = material("M_PDG_VolcanicGlass", tangent_space_normal=False, used_with_skeletal_mesh=True)
    given = space(g)
    k = surface(g, S.VOLCANIC, S.VOLCANIC_IN, S.VOLCANIC_OUT, "Chips and oil film", given, tail="return Oil;")
    n = turn(g, k, "Normal", FROM.TRANSFORMSOURCE_INSTANCE, TO.TRANSFORM_WORLD)
    n = skinned(g, g.custom(S.FROM_REST, B.F3, [("Turned", (k, "Normal"))] + g.axes, -300, text="Back to the world"), "", n, x=-200)
    e = surface(g, S.VOLCANIC_END, S.VOLCANIC_END_IN, S.VOLCANIC_END_OUT, "Black glass", dict(given, Oil=k, TurnedN=n))
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Metal", MP.MP_METALLIC)):
        g.prop(e, pin, p)
    g.finish()


def bomb():
    g = material("M_PDG_BombGlass")
    T = E.MaterialSamplerType
    normal = g.node("TextureSampleParameter2D", -1100, parameter_name="NormalMap", sampler_type=T.SAMPLERTYPE_NORMAL, texture=E.load_asset(B.ORG + "/Textures/T_PD_NestBody_N"), group="1 Look")
    masks = g.node("TextureSampleParameter2D", -1100, parameter_name="MaskMap", sampler_type=T.SAMPLERTYPE_MASKS, texture=E.load_asset(B.ORG + "/Textures/T_PD_NestBody_M"), group="1 Look")
    # The living skin, fed as in M_PD_OrganismWet, without its movement
    beat = g.custom("float X = frac(Time * Rate - Order * 0.18); return smoothstep(0.0, 0.28, X) * (1 - smoothstep(0.28, 0.95, X));", B.F1,
                    [("Time", g.node("Time", -1500)), ("Rate", g.scalar("SwellRate", 0.35, "2 Movement", 0, 2)), ("Order", (g.node("VertexColor", -1500), "A"))], -900, text="Beat")
    skin = g.node("MaterialFunctionCall", -700)
    skin.set_material_function(E.load_asset(B.MATS + "/Functions/MF_PD_Skin"))
    for name, src, pin in (("Masks", masks, "RGBA"), ("NormalMap", normal, "RGB"), ("Wither", g.scalar("Wither", 0.0, "3 State (set by the game)"), ""), ("Beat", beat, "")):
        g.wire(src, pin, skin, name)
    given = dict(space(g, bones=False), World=g.pos(False), Open=(masks, "R"))
    for n, k, v in S.BOMB_IN:                                     # the game sets these, so they get a group of their own
        if n in ("Burn", "BurnRadius", "BurnEdge"):
            given[n] = g.scalar(n, v, "3 State (set by the game)", 0, dict(Burn=1, BurnRadius=2000, BurnEdge=300)[n])
        elif n == "BurnOrigin":
            given[n] = g.node("VectorParameter", -1500, parameter_name=n, default_value=E.LinearColor(0, 0, 0, 0), group="3 State (set by the game)")
    k = surface(g, S.BOMB, S.BOMB_IN, S.BOMB_OUT, "Char and bottle glass", given)
    t = turn(g, k, "Bent", FROM.TRANSFORMSOURCE_INSTANCE, TO.TRANSFORM_TANGENT)
    e = surface(g, S.BOMB_END, S.BOMB_END_IN, S.BOMB_END_OUT, "Over the skin", dict(Dead=k, State=(k, "State"), BentT=t, NormalMap=(normal, "RGB"), Open=(masks, "R"), Skin=(skin, "BaseColor"), SkinN=(skin, "Normal"),
                SkinRough=(skin, "Roughness"), SkinSpec=(skin, "Specular"), SkinAo=(skin, "AO"), SkinGlow=(skin, "Emissive")))
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Ao", MP.MP_AMBIENT_OCCLUSION), ("Metal", MP.MP_METALLIC), ("Glow", MP.MP_EMISSIVE_COLOR)):
        g.prop(e, pin, p)
    g.finish()


def instances():
    head = dict(centre_cm=(0, 0, 192.96), radii_cm=(57.2, 57.2, 72.8)); source = "values of 29 December"
    for f, read in ((MODELS + "mesh_table.json", lambda d: dict(centre_cm=d["SM_PDG_Crawler"]["HeadCentre"], radii_cm=d["SM_PDG_Crawler"]["HeadRadii"])), (MODELS + "Work/SM_PDG_Crawler.json", lambda d: d["head"])):
        try:
            head, source = read(json.load(open(f))), f.split("/")[-1]; break
        except (OSError, KeyError, TypeError, ValueError) as problem:
            B.out.setdefault("not read", []).append("%s: %r" % (f.split("/")[-1], problem))
    B.out["head"] = [source, head]
    own = {}
    for kind in "NM":                                             # the patch's own textures, once the models are imported
        for place in ("", "/Textures", "/Meshes"):
            if A.does_asset_exist(HOME + place + "/T_PDG_Growth_" + kind):
                own[dict(N="NormalMap", M="MaskMap")[kind]] = E.load_asset(HOME + place + "/T_PDG_Growth_" + kind)
    B.out["growth textures"] = {k: v.get_path_name() for k, v in own.items()} or "of the nest body, as long as T_PDG_Growth_N/_M are not imported"
    # One UV unit of the patch covers 22 m, of the nest body about a third of that: the slime film keeps its real size.
    for name, master, numbers, vectors, textures in (("MI_PDG_CrawlerHead", "M_PDG_SpecimenGlass", {}, dict(HeadCentre=head["centre_cm"], HeadRadii=head["radii_cm"]), {}),
                                                     ("MI_PDG_RamPlate", "M_PDG_VolcanicGlass", {}, {}, {}), ("MI_PDG_Growth", "M_PDG_BombGlass", dict(FilmTiling=8.0), {}, own)):
        path = HOME + "/" + name
        i = E.load_asset(path) if A.does_asset_exist(path) else B.TOOLS.create_asset(name, HOME, E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(i, E.load_asset(HOME + "/" + master))
        # An answer of False here also means "unchanged", so the values are read back.
        for k, v in numbers.items():
            MEL.set_material_instance_scalar_parameter_value(i, k, v)
            if abs(MEL.get_material_instance_scalar_parameter_value(i, k) - v) > 0.001: errors.append("%s.%s" % (name, k))
        for k, v in vectors.items():
            MEL.set_material_instance_vector_parameter_value(i, k, E.LinearColor(*v, 1))
            if abs(MEL.get_material_instance_vector_parameter_value(i, k).b - v[2]) > 0.01: errors.append("%s.%s" % (name, k))
        for k, v in textures.items():
            MEL.set_material_instance_texture_parameter_value(i, k, v)
        MEL.update_material_instance(i)
        B.save(path)


try:
    if STEP == "masters":
        specimen(); volcanic(); bomb()
    else:
        instances()
    if any(not p.startswith(HOME + "/M") for p in B.to_save):
        errors.append("would write elsewhere: %s" % B.to_save)
    if not errors:                                                # everything or nothing
        for p in B.to_save:
            B.out["saved" if A.save_asset(p, only_if_is_dirty=False) else "errors"].append(p)
except Exception:
    errors.append(traceback.format_exc())
E.log("PDG " + json.dumps(B.out))
E.log("PDG_DONE step=%s errors=%d" % (STEP, len(errors)))
