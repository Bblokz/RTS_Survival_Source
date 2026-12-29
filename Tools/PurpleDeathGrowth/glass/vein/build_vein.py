"""Builds M_PD_GlassVein and MI_PD_GlassVein (glass lines of the worms). Shader code and defaults: vein_shader.py. Run by vein.sh, headless.
PDV_STEP=master: the master is built again from nothing, in a process in which the instance is not loaded.   PDV_STEP=instance.   Writes only to Units/PurpleDeath/Shared."""
import json, os, sys, traceback
import unreal as E
for k in ("PD_LIVE", "PD_TRIAL", "PD_ONLY"):
    os.environ.pop(k, None)
TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/"
sys.dont_write_bytecode = True
sys.path[:0] = [TOOLS, TOOLS + "glass/vein"]
import build_wet_look as B
import vein_shader as S
HOME, NAME = "/Game/RTS_Survival/Units/PurpleDeath/Shared", "GlassVein"
STEP = os.environ.get("PDV_STEP", "master")
A, MEL, MP, errors = E.EditorAssetLibrary, E.MaterialEditingLibrary, E.MaterialProperty, B.out["errors"]
TYPE = {1: B.F1, 2: B.F2, 3: B.F3, 4: B.F4}
HIGH = dict(LineRadius=30, Strand=0.6, Drop=0.8, Twist=5, Wander=0.4, DropSpacing=4, Speed=2, AlarmSpeed=5, StrandGlow=0.5, AlarmGlow=0.5, Smoke=2, Rough=0.5, Uneven=2, Alarm=1)


def master():
    if [i for i in E.ObjectIterator(E.MaterialInstanceConstant) if i.get_path_name().startswith(HOME + "/MI_PD_" + NAME)]:
        raise RuntimeError("the instance is loaded")
    g = B.Graph(HOME, "M_PD_" + NAME, dict(blend_mode=E.BlendMode.BLEND_OPAQUE, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, two_sided=False, tangent_space_normal=True, used_with_skeletal_mesh=True))
    given = dict(Uv=g.node("TextureCoordinate", -1500), Time=g.node("Time", -1500))
    for name, k, value in S.VEIN_IN:
        if name in given: continue
        group = "3 State (set by the game)" if name in S.STATE else "2 Movement" if name in ("DropSpacing", "Speed", "AlarmSpeed") else "1 Look"
        # A negative speed lets the red run the other way
        given[name] = g.node("VectorParameter", -1500, parameter_name=name, default_value=E.LinearColor(*value, 1), group=group) if k == 3 else \
            g.scalar(name, value, group, -HIGH[name] if name.endswith("Speed") else 0, HIGH[name])
    k = g.custom(B.WET + S.VEIN, B.F3, [(n, given[n]) for n, _, _ in S.VEIN_IN], -400, [(n, TYPE[k]) for n, k in S.VEIN_OUT], "Glass line with a red strand")
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Metal", MP.MP_METALLIC), ("Glow", MP.MP_EMISSIVE_COLOR)):
        g.prop(k, pin, p)
    g.finish()


def instance():
    path = HOME + "/MI_PD_" + NAME
    i = E.load_asset(path) if A.does_asset_exist(path) else B.TOOLS.create_asset("MI_PD_" + NAME, HOME, E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, E.load_asset(HOME + "/M_PD_" + NAME)); MEL.update_material_instance(i); B.save(path)


try:
    master() if STEP == "master" else instance()
    if any(p not in (HOME + "/M_PD_" + NAME, HOME + "/MI_PD_" + NAME) for p in B.to_save): errors.append("would write elsewhere: %s" % B.to_save)
    if not errors:
        for p in B.to_save: B.out["saved" if A.save_asset(p, only_if_is_dirty=False) else "errors"].append(p)
except Exception:
    errors.append(traceback.format_exc())
E.log("PDV " + json.dumps(B.out))
E.log("PDV_DONE step=%s errors=%d" % (STEP, len(errors)))
