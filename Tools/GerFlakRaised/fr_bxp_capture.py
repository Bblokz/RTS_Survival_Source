"""Raised Flak 37 pit: lift the gun and its widgets in Ger_BXP_GerPit_Flak37 by the plinth (1 m) and fit
BP_CaptureGerPit_Flak37 to the plinth (gun, props, aim points up; capture spots and border ring outside it).
The TrenchAnchors component stays: it reads TrenchPort_Rear, now at the plinth's rear face.
Headless -run=pythonscript -nullrhi; FR_BXP lines in the log."""
import math
import unreal

G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
BXP = G + "Ger_BXP_GerPit_Flak37"
CAP = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Flak37"
LIFT = 100.0
HW = 645.0               # plinth half width
SPOT_R = 820.0           # capture spots on the ground outside the plinth
BORDER_HALF = 800.0
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
log = lambda m: unreal.log("FR_BXP " + m)


def comps(bp):
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o is not None:
            out[o.get_name().replace("_GEN_VARIABLE", "")] = o
    return out


def up(o, dz=LIFT):
    l = o.get_editor_property("relative_location")
    o.set_editor_property("relative_location", unreal.Vector(l.x, l.y, l.z + dz))
    log("  %s z %.0f -> %.0f" % (o.get_name(), l.z, l.z + dz))


def on_plinth(x, y):
    return abs(x) < HW - 10 and abs(y) < HW - 10 and not (x < -385 and abs(y) < 115)


bp = unreal.load_asset(BXP)
c = comps(bp)
log("bxp comps " + ", ".join(sorted(c)))
for n in ("Howitzer", "ProgressBarWidget", "bpSelectionArea"):
    up(c[n])
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
log("bxp saved %s" % unreal.EditorAssetLibrary.save_asset(BXP, only_if_is_dirty=False))

cap = unreal.load_asset(CAP)
cc = comps(cap)
cp = cc["CapturePoints"]
radii = [math.hypot(cp.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT).translation.x,
                    cp.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT).translation.y)
         for n in cp.get_all_socket_names()]
s = SPOT_R / max(1.0, min(radii))
cp.set_editor_property("relative_scale3d", unreal.Vector(s, s, 1.0))
log("capture spots r %s -> scale %.2f" % ([round(r) for r in radii], s))
cdo = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(CAP))


def lift(t, name):
    l = t.translation
    if on_plinth(l.x, l.y):
        log("  %s (%.0f,%.0f,%.0f) +%.0f" % (name, l.x, l.y, l.z, LIFT))
        return unreal.Transform(unreal.Vector(l.x, l.y, l.z + LIFT), t.rotation.rotator(), t.scale3d)
    log("  %s (%.0f,%.0f,%.0f) stays" % (name, l.x, l.y, l.z))
    return t


for n in ("GunTransform", "Gun2Transform"):
    cdo.set_editor_property(n, lift(cdo.get_editor_property(n), n))
for n in ("PropTransforms", "DirtTransforms"):
    cdo.set_editor_property(n, [lift(t, "%s[%d]" % (n, i)) for i, t in enumerate(cdo.get_editor_property(n))])
cdo.set_editor_property("aim_offset_points", [unreal.Vector(p.x, p.y, p.z + LIFT) for p in cdo.get_editor_property("aim_offset_points")])
b = cdo.get_editor_property("BorderTransform")
log("border scale was %s" % b.scale3d)
cdo.set_editor_property("BorderTransform", unreal.Transform(b.translation, b.rotation.rotator(),
                        unreal.Vector(b.scale3d.x, BORDER_HALF / 256.0, BORDER_HALF / 256.0)))
unreal.BlueprintEditorLibrary.compile_blueprint(cap)
log("capture saved %s" % unreal.EditorAssetLibrary.save_asset(CAP, only_if_is_dirty=False))
