"""Raised Pak 40 pit, capture object: BP_CaptureGerPit_Pak40 shows SM_GerPit_Pak (now the raised drum) with a static
gun and props; lift what stood on the old pit deck by the deck height and widen the border ring round the feet.
PR_CAPTURE_APPLY=1 writes and saves, otherwise it only prints. Headless -run=pythonscript -nullrhi.
"""
import os
import unreal

C = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Pak40"
DECK_Z = 280.0
DECK_R = 600.0            # things inside this radius stood on the old deck
BORDER_HALF = 980.0       # ring centre line half size (feet reach ~880)
APPLY = os.environ.get("PR_CAPTURE_APPLY") == "1"
cls = unreal.EditorAssetLibrary.load_blueprint_class(C)
cdo = unreal.get_default_object(cls)


def log(m):
    unreal.log("PR_CAPTURE " + m)


def t2s(t):
    l, r, s = t.translation, t.rotation.rotator(), t.scale3d
    return "loc=(%.0f,%.0f,%.0f) rot=(%.0f,%.0f,%.0f) scale=(%.2f,%.2f,%.2f)" % (l.x, l.y, l.z, r.pitch, r.yaw, r.roll, s.x, s.y, s.z)


def lift(t):
    l = t.translation
    if (l.x * l.x + l.y * l.y) ** 0.5 < DECK_R:
        return unreal.Transform(unreal.Vector(l.x, l.y, l.z + DECK_Z), t.rotation.rotator(), t.scale3d)
    return t


for n in ("PitMeshAsset", "UseGun2", "GunMeshAsset", "PropMeshes", "DirtDecals"):
    v = cdo.get_editor_property(n)
    log("%s = %s" % (n, [x.get_name() if x else None for x in v] if isinstance(v, unreal.Array) else (v.get_name() if hasattr(v, "get_name") else v)))
for n in ("GunTransform", "Gun2Transform", "BorderTransform"):
    log("%s %s" % (n, t2s(cdo.get_editor_property(n))))
for n in ("PropTransforms", "DirtTransforms"):
    for i, t in enumerate(cdo.get_editor_property(n)):
        log("%s[%d] %s" % (n, i, t2s(t)))
if APPLY:
    for n in ("GunTransform", "Gun2Transform"):
        cdo.set_editor_property(n, lift(cdo.get_editor_property(n)))
    for n in ("PropTransforms", "DirtTransforms"):
        cdo.set_editor_property(n, [lift(t) for t in cdo.get_editor_property(n)])
    b = cdo.get_editor_property("BorderTransform")
    cdo.set_editor_property("BorderTransform", unreal.Transform(b.translation, b.rotation.rotator(),
                            unreal.Vector(b.scale3d.x, BORDER_HALF / 256.0, BORDER_HALF / 256.0)))
    aim = [unreal.Vector(p.x, p.y, p.z + DECK_Z) for p in cdo.get_editor_property("aim_offset_points")]
    cdo.set_editor_property("aim_offset_points", aim)
    for n in ("GunTransform", "BorderTransform"):
        log("after %s %s" % (n, t2s(cdo.get_editor_property(n))))
    log("saved %s" % unreal.EditorAssetLibrary.save_asset(C, only_if_is_dirty=False))
