"""Dumps the widget tree, canvas slots and animations of the HUD widget blueprints the factory quick access panel
attaches to. Headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this> -nullrhi
-unattended -DisablePlugins=Fab"""
import json
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FactoryQuickAccess/hud_tree.txt"
BLUEPRINTS = [
    "/Game/RTS_Survival/Blueprints/GameUI/MainGameUI_HUD",
    "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/W_BP_TrainingQuickNavButton",
]
lines = []
bridge = getattr(unreal, "UECPScriptBridge", None)


def out(text):
    lines.append(str(text))


def describe_slot(slot):
    if slot is None:
        return ""
    cls = slot.get_class().get_name()
    if cls == "CanvasPanelSlot":
        layout = slot.get_editor_property("layout_data")
        offsets = layout.get_editor_property("offsets")
        anchors = layout.get_editor_property("anchors")
        mn, mx = anchors.get_editor_property("minimum"), anchors.get_editor_property("maximum")
        align = layout.get_editor_property("alignment")
        return "Canvas anchors(%.2f,%.2f)-(%.2f,%.2f) offs L%.1f T%.1f R%.1f B%.1f align(%.2f,%.2f) z%d auto%s" % (
            mn.x, mn.y, mx.x, mx.y, offsets.left, offsets.top, offsets.right, offsets.bottom, align.x, align.y,
            slot.get_editor_property("z_order"), slot.get_editor_property("auto_size"))
    try:
        pad = slot.get_editor_property("padding")
        return "%s pad(%.0f,%.0f,%.0f,%.0f)" % (cls, pad.left, pad.top, pad.right, pad.bottom)
    except Exception:
        return cls


def walk(widget, depth):
    if widget is None:
        return
    extra = ""
    try:
        extra = " vis=%s" % widget.get_editor_property("visibility")
    except Exception:
        pass
    try:
        rt = widget.get_editor_property("render_transform")
        tr = rt.get_editor_property("translation")
        if abs(tr.x) + abs(tr.y) > 0.01:
            extra += " rtT(%.0f,%.0f)" % (tr.x, tr.y)
    except Exception:
        pass
    if isinstance(widget, unreal.SizeBox):
        try:
            extra += " size(%s,%s)" % (widget.get_editor_property("width_override"), widget.get_editor_property("height_override"))
        except Exception:
            pass
    out("%s%s [%s] %s%s" % ("  " * depth, widget.get_name(), widget.get_class().get_name(), describe_slot(widget.slot), extra))
    if isinstance(widget, unreal.PanelWidget):
        for index in range(widget.get_children_count()):
            walk(widget.get_child_at(index), depth + 1)
    elif isinstance(widget, unreal.UserWidget):
        pass


for path in BLUEPRINTS:
    bp = unreal.load_asset(path)
    out("==== %s (%s)" % (path, bp))
    name = path.split("/")[-1]
    prefix = "%s.%s:WidgetTree." % (path, name)
    roots = [w for w in unreal.ObjectIterator(unreal.Widget)
             if w.get_path_name().startswith(prefix) and w.get_parent() is None and w.slot is None]
    for root in roots:
        walk(root, 0)
    gen = bp.generated_class() if hasattr(bp, "generated_class") else None
    try:
        anims = [a for a in unreal.ObjectIterator(unreal.WidgetAnimation) if a.get_path_name().startswith(path + ".")]
        for anim in anims:
            out("ANIM %s len=%s" % (anim.get_name(), anim.get_end_time() - anim.get_start_time()))
            for binding in anim.get_bindings():
                out("   bind %s tracks=%s" % (binding.get_display_name(), [t.get_class().get_name() + ":" + str(t.get_display_name()) for t in binding.get_tracks()]))
    except Exception as error:
        out("anim err %s" % error)

import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as handle:
    handle.write("\n".join(lines))
unreal.log("RTS_FQA_DUMP done %d lines" % len(lines))
