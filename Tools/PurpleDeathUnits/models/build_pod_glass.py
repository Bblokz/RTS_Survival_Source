"""Builds M_PD_PodGlass, the glass of the Mortar Bloom's sac: the graph of the specimen glass with the shader of pod_shader.py. Run by run_ue.sh, headless.
The functions come from build_glass.py, which is only read; the master of the heads is not touched. Writes only Shared/M_PD_PodGlass."""
import os
import sys
import traceback

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models"
SOURCE = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass/build_glass.py"
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
code = open(SOURCE, encoding="utf-8").read().replace("\r\n", "\n")
assert code.count("\ntry:\n    if STEP") == 1
exec(compile(code[:code.index("\ntry:\n    if STEP")], SOURCE, "exec"), globals())
import pod_shader as P

NAME, HOME = "M_PD_PodGlass", "/Game/RTS_Survival/Units/PurpleDeath/Shared"      # HOME is read by material()
bad = 0
try:
    using = [i.get_path_name() for i in E.ObjectIterator(E.MaterialInstanceConstant) if i.get_editor_property("parent") and i.get_editor_property("parent").get_name() == NAME]
    if using:
        raise RuntimeError("in use by %s" % using)
    g = B.Graph(HOME, NAME, dict(blend_mode=E.BlendMode.BLEND_OPAQUE, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, two_sided=False, used_with_instanced_static_meshes=True,
                                 used_with_nanite=True, tangent_space_normal=False, used_with_skeletal_mesh=True))
    k = surface(g, P.PODS, P.PODS_IN, P.PODS_OUT, "Pods in red smoke behind glass", dict(space(g), WorldN=g.node("VertexNormalWS", -1500)))
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR)):
        g.prop(k, pin, p)
    g.finish()
    if set(B.to_save) != {HOME + "/" + NAME}:
        errors.append("would write elsewhere: %s" % B.to_save)
    if not errors:
        for p in set(B.to_save):
            if not A.save_asset(p, only_if_is_dirty=False):
                errors.append("save " + p)
except Exception:
    errors.append(traceback.format_exc())
for e in errors:
    E.log_error("PDU_FAIL %s" % e)
E.log("PDU_DONE bad=%d" % len(errors))
