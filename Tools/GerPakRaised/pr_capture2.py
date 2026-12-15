"""Raised Pak 40 pit, capture object round 2: the capture spots (sockets of the shared SM_GerPitCapture_Points) and
the dirt decals were placed round the old ground-level pit; push them out beyond the drum's slab feet (~880).
PR_CAPTURE_APPLY=1 writes and saves. Headless -run=pythonscript -nullrhi.
"""
import math
import os
import unreal

C = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Pak40"
POINTS = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/Meshes/SM_GerPitCapture_Points"
SPOT_R = 1000.0     # capture spots outside the feet
DIRT_R = 960.0      # dirt decals on the ground behind the drum
DECK_Z = 280.0
APPLY = os.environ.get("PR_CAPTURE_APPLY") == "1"
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary


def log(m):
    unreal.log("PR_CAPTURE2 " + m)


mesh = unreal.load_asset(POINTS)
if mesh is None:
    for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_package_name(POINTS) or []:
        log("asset %s" % a)
names = []
radii = []
for i in range(64):
    pass
sock_names = [s for s in ("CapturePoint_0",)]
# sockets: probe by component on the Blueprint (mesh 'sockets' is protected)
bp = unreal.load_asset(C)
comps = {}
for h in sds.k2_gather_subobject_data_for_blueprint(bp):
    o = lib.get_object(lib.get_data(h))
    if o is not None:
        comps[o.get_name().replace("_GEN_VARIABLE", "")] = o
cp = comps["CapturePoints"]
log("CapturePoints mesh=%s scale=%s visible=%s hidden_in_game=%s" % (cp.get_editor_property("static_mesh").get_name(),
    cp.get_editor_property("relative_scale3d"), cp.get_editor_property("visible"), cp.get_editor_property("hidden_in_game")))
for n in cp.get_all_socket_names():
    t = cp.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT)
    r = math.hypot(t.translation.x, t.translation.y)
    radii.append(r)
    log("socket %s loc=(%.0f,%.0f,%.0f) r=%.0f" % (n, t.translation.x, t.translation.y, t.translation.z, r))
cdo = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(C))
dirt = cdo.get_editor_property("DirtTransforms")
for i, t in enumerate(dirt):
    log("dirt[%d] loc=(%.0f,%.0f,%.0f)" % (i, t.translation.x, t.translation.y, t.translation.z))
if APPLY and radii:
    s = SPOT_R / max(1.0, min(radii))
    cp.set_editor_property("relative_scale3d", unreal.Vector(s, s, 1.0))
    log("CapturePoints scale -> %.3f" % s)
    out = []
    for t in dirt:
        l = t.translation
        z = l.z - DECK_Z if l.z >= DECK_Z - 1 else l.z
        r = math.hypot(l.x, l.y)
        k = DIRT_R / r if r > 1 else 1.0
        out.append(unreal.Transform(unreal.Vector(l.x * k, l.y * k, z), t.rotation.rotator(), t.scale3d))
    cdo.set_editor_property("DirtTransforms", out)
    for i, t in enumerate(out):
        log("dirt after[%d] loc=(%.0f,%.0f,%.0f)" % (i, t.translation.x, t.translation.y, t.translation.z))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    log("saved %s" % unreal.EditorAssetLibrary.save_asset(C, only_if_is_dirty=False))
