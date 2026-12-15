"""Raised Pak 40 pit: edits Ger_BXP_GerPit_Pak40 in place (the gun stands on the drum deck; selection, decal,
progress bar and nav modifier sized for the drum and its feet; trench anchors removed: the raised pit has no trench
port). Also lists BP_CaptureGerPit_Pak40's components. Headless -run=pythonscript -nullrhi. PR_BXP lines in the log.
"""
import json

import unreal

G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
BXP = G + "Ger_BXP_GerPit_Pak40"
CAPTURE = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Pak40"
DECK_Z = 280.0
DRUM_R = 650.0
FEET_R = 880.0
TOP_Z = 400.0
DECAL_UNITS = 32.0
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary


def log(m):
    unreal.log("PR_BXP " + m)


def handles(bp):
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o is not None:
            out[o.get_name().replace("_GEN_VARIABLE", "")] = (h, o)
    return out


def describe(bp):
    rows = []
    for name, (h, o) in handles(bp).items():
        row = name + ":" + o.get_class().get_name()
        if isinstance(o, unreal.SceneComponent):
            l = o.get_editor_property("relative_location")
            row += " loc=(%.0f,%.0f,%.0f)" % (l.x, l.y, l.z)
        if isinstance(o, unreal.StaticMeshComponent):
            m = o.get_editor_property("static_mesh")
            row += " mesh=" + (m.get_name() if m else "None")
        if isinstance(o, unreal.ChildActorComponent):
            c = o.get_editor_property("child_actor_class")
            row += " child=" + (c.get_name() if c else "None")
        rows.append(row)
    return rows


bp = unreal.load_asset(BXP)
h = handles(bp)
log("before " + json.dumps(describe(bp)))
h["Howitzer"][1].set_editor_property("relative_location", unreal.Vector(0, 0, DECK_Z + 4))
sel = h["bpSelectionArea"][1]
sel.set_editor_property("box_extent", unreal.Vector(DRUM_R * 0.92, DRUM_R * 0.92, TOP_Z * 0.5))
sel.set_editor_property("relative_location", unreal.Vector(0, 0, TOP_Z * 0.5))
sel.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
s = 2.0 * (DRUM_R + 50.0) / DECAL_UNITS
h["SelectedDecal"][1].set_editor_property("relative_scale3d", unreal.Vector(1, s, s))
h["ProgressBarWidget"][1].set_editor_property("relative_location", unreal.Vector(0, 0, TOP_Z + 230.0))
try:
    h["NavModifier"][1].set_editor_property("failsafe_extent", unreal.Vector(FEET_R, FEET_R, TOP_Z))
except Exception as ex:
    log("nav modifier extent: %s" % ex)
if "TrenchAnchors" in h:
    root = sds.k2_gather_subobject_data_for_blueprint(bp)[0]
    removed = sds.delete_subobject(root, h["TrenchAnchors"][0], bp)
    log("removed TrenchAnchors -> %s" % removed)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
log("after " + json.dumps(describe(bp)))
log("saved %s" % unreal.EditorAssetLibrary.save_asset(BXP, only_if_is_dirty=False))
cap = unreal.load_asset(CAPTURE)
log("capture " + json.dumps(describe(cap)))
log("capture parent " + str(cap.get_editor_property("parent_class")))
