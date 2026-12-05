"""Places the factory quick access panel (UW_FactoryQuickAccessPanel) in MainGameUI_HUD, under the minimap and
resource panel where the training UI opens, and points it at the training menu's own plate and button art.

The panel builds its own widgets, so only the panel itself is added: as M_FactoryQuickAccessPanel, which
UMainGameUI binds (BindWidgetOptional). Its canvas slot copies the training UI's: anchored top-right, 368 units
down so its top hides under the minimap panel's rim (HudTopPanel, z 100), z 99 so it slides out from under it.

Headless (UECP must stay enabled, so only Fab is disabled):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/FactoryQuickAccess/place_factory_quick_access.py
      -nullrhi -unattended -DisablePlugins=Fab
Set FACTORY_QUICK_ACCESS_SAVE=1 to save; without it the script only reports. It saves only when the HUD compiles
without errors and the training UI, minimap panel and minimap are still in place.
"""
import json
import os

import unreal

HUD = "/Game/RTS_Survival/Blueprints/GameUI/MainGameUI_HUD"
PANEL_NAME = "M_FactoryQuickAccessPanel"
CANVAS_NAME = "MainUICanvas"
SLICES = "/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/Instances/"
LOOK = {
    "m_panel_plate": "MI9_RTS_T_Sidebar_TrainingPanel_128x128_u_n",
    "m_button_normal": "MI9_Theme02_T_Btn_SceneItem_n_32x32_f_n",
    "m_button_hovered": "MI9_Theme02_T_Btn_SceneItem_n_32x32_f_h",
    "m_button_pressed": "MI9_Theme02_T_Btn_SceneItem_p_32x32_f_p",
}
# Same top as the training UI border, so both sit in the same spot.
PANEL_TOP = 368.0
PANEL_Z_ORDER = 99
MUST_STAY = ["TrainingUI", "HudTopPanel", "M_MiniMap", "M_TrainingMenu", "M_TrainingBuildingColumn", "SizeBox_0"]
SAVE = os.environ.get("FACTORY_QUICK_ACCESS_SAVE") == "1"


REPORT = "D:/UE5Projects/RTS_Survival/Saved/FactoryQuickAccess/place_report.txt"


def log(message):
    # Commandlets drop LogPython's Log verbosity from the output, so the report also goes to a file.
    unreal.log_warning("RTS_FQA_PLACE " + str(message)[:3000])
    with open(REPORT, "a", encoding="utf-8") as handle:
        handle.write(str(message) + chr(10))


def tree():
    return unreal.load_object(None, "%s.MainGameUI_HUD:WidgetTree" % HUD)


def tree_widget(name):
    return unreal.find_object(None, "%s.MainGameUI_HUD:WidgetTree.%s" % (HUD, name))


def place_panel():
    widget_tree = tree()
    canvas = tree_widget(CANVAS_NAME)
    widget_tree.modify()
    canvas.modify()
    panel = tree_widget(PANEL_NAME)
    if not isinstance(panel, unreal.W_FactoryQuickAccessPanel):
        panel = unreal.new_object(unreal.W_FactoryQuickAccessPanel, widget_tree, PANEL_NAME)
        canvas.add_child_to_canvas(panel)
        log("added %s" % panel.get_path_name())
    for prop, asset_name in LOOK.items():
        asset = unreal.load_asset(SLICES + asset_name)
        if asset is None:
            log("MISSING art %s" % asset_name)
            return False
        panel.set_editor_property(prop, asset)
    slot = panel.slot
    slot.set_anchors(unreal.Anchors(minimum=unreal.Vector2D(1.0, 0.0), maximum=unreal.Vector2D(1.0, 0.0)))
    slot.set_alignment(unreal.Vector2D(1.0, 0.0))
    slot.set_auto_size(True)
    slot.set_position(unreal.Vector2D(0.0, PANEL_TOP))
    slot.set_z_order(PANEL_Z_ORDER)
    # UMainGameUI binds the panel by name, which needs it exposed as a variable.
    bridge = getattr(unreal, "UECPScriptBridge", None)
    if bridge is not None:
        result = bridge.dispatch("widget", "set_widget_is_variable", json.dumps(
            {"widget_path": HUD, "widget_name": PANEL_NAME, "is_variable": True}))
        log("set_widget_is_variable -> %s" % result[:300])
    else:
        log("no UECP bridge; is_variable not set")
    return True


def check_layout():
    ok = True
    for name in MUST_STAY + [PANEL_NAME]:
        widget = tree_widget(name)
        parent = widget.get_parent() if widget else None
        log("%s: %s, parent %s" % (name, "present" if widget else "MISSING", parent.get_name() if parent else None))
        ok = ok and widget is not None
    panel = tree_widget(PANEL_NAME)
    if panel:
        layout = panel.slot.get_editor_property("layout_data")
        offsets = layout.get_editor_property("offsets")
        log("panel slot: offsets L%.0f T%.0f R%.0f B%.0f z%d auto %s look %s" % (
            offsets.left, offsets.top, offsets.right, offsets.bottom, panel.slot.get_editor_property("z_order"),
            panel.slot.get_editor_property("auto_size"),
            [panel.get_editor_property(prop).get_name() if panel.get_editor_property(prop) else None for prop in LOOK]))
    return ok


os.makedirs(os.path.dirname(REPORT), exist_ok=True)
open(REPORT, "w", encoding="utf-8").close()
unreal.load_asset(HUD)
placed = place_panel()
blueprint = unreal.load_asset(HUD)
unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
bridge = getattr(unreal, "UECPScriptBridge", None)
errors = None
if bridge is not None:
    compiled = json.loads(bridge.dispatch("asset_management", "compile_blueprint", json.dumps({"blueprint_path": HUD})))
    log("compile: %s" % json.dumps(compiled)[:800])
    errors = compiled.get("error_count", compiled.get("errors"))
layout_ok = check_layout()
if SAVE and placed and layout_ok and (errors in (0, None, [])):
    saved = unreal.EditorAssetLibrary.save_asset(HUD, only_if_is_dirty=False)
    log("SAVED %s" % saved)
else:
    log("not saved (save=%s placed=%s layout_ok=%s errors=%s)" % (SAVE, placed, layout_ok, errors))
