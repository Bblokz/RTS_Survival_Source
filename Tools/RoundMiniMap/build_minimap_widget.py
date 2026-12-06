"""Rebuilds W_BP_MiniMap for the round minimap: a canvas root with the map, the overlay layer (icons, pings, routes),
the glass pane, the glass border ring, and the zoom controls (concept A's lobed dial knob, its tick scale, the
labels 1..4, plus, minus, zoom text on its own plate) as separate widgets in the bottom-right corner, all inside one ZoomControls
canvas. Also sizes the minimap in MainGameUI_HUD (240 x 240) and moves the full-map
button out of the circle.

Every element is its own widget so it can be refined in the designer. UW_MiniMap binds them by name:
MiniMapImg, MapOverlayLayer, MiniMapGlassPane, MiniMapBorder, ZoomControls, ZoomDial, ZoomDialScale, ZoomInButton,
ZoomOutButton, ZoomLevelText. The labels ZoomDialLabel1..4 are not bound; they sit on the scale's major ticks.

Headless (UECP must stay enabled, so only Fab is disabled; the editor target must be built first):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/build_minimap_widget.py
      -nullrhi -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab
Set MINIMAP_LAYOUT_SAVE=1 to save; without it the script only reports. Saves only when both blueprints compile
without errors and every bound element is present.
"""
import json
import math
import os

import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap"
MINIMAP = FOLDER + "/W_BP_MiniMap"
HUD = "/Game/RTS_Survival/Blueprints/GameUI/MainGameUI_HUD"
MAP_MATERIAL = FOLDER + "/M_UI_MiniMap"
DIAL_MATERIAL = FOLDER + "/M_UI_MiniMapZoomDial"
DIAL_SCALE_MATERIAL = FOLDER + "/M_UI_MiniMapZoomDialScale"
# Glass picked by the owner on 2026-12-06: V2 Prismenring. UW_MiniMap sets InnerRadius on both at runtime.
BORDER_MATERIAL = FOLDER + "/RoundGlass/MI_MiniMapRoundBorder_V2"
PANE_MATERIAL = FOLDER + "/RoundGlass/MI_MiniMapRoundPane_V2"
FONT = "/Engine/EngineFonts/Roboto"
REPORT = "D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/build_minimap_widget_out.txt"
SAVE = os.environ.get("MINIMAP_LAYOUT_SAVE") == "1"

SIZE = 240.0
CREAM = unreal.LinearColor(0.83, 0.80, 0.72, 1.0)
# + and - use the glass domes of the idle-unit buttons (UISkins/_generator/glass_buttons.py; imported by
# import_zoom_glass_buttons.py): green plus like the idle trucks, red minus like the idle harvesters.
GLASS_BUTTONS = "/Game/RTS_Survival/Textures/GameUI/Skins/_Shared/GlassButtons/T_GlassButton_"
BUTTON_EDGE = unreal.LinearColor(0.55, 0.52, 0.46, 0.8)

# Zoom cluster in widget pixels (top-left anchors). The map circle has radius 0.925 * 120 = 111 around (120, 120) and
# the glass ring runs out to 120; like concept A the knob sits on the ring at the lower right, its scale and labels
# outside it. DIAL_START/END must match FMiniMapRoundSettings::DialStart/EndAngleDegrees (screen degrees,
# clockwise from pointing right); the scale material gets them from C++, the labels are placed here.
# The arc is centred on the corner diagonal (45 degrees) so every label lands outside the glass ring.
DIAL_CENTRE = (204.0, 204.0)
DIAL_SIZE = 34.0
DIAL_SCALE_SIZE = 52.0
DIAL_START = -25.0
DIAL_END = 115.0
DIAL_LABELS = ["1", "2", "3", "4"]
DIAL_LABEL_RADIUS = 26.0
DIAL_LABEL_SIZE = (10.0, 12.0)
BUTTON_SIZE = 23.0
# The domes overlap the outside of the glass ring a little; they keep clear of the map circle and the 1 / 4 labels.
MINUS_CENTRE = (228.0, 175.0)  # zoom out, by the 1x end of the scale
PLUS_CENTRE = (175.0, 228.0)  # zoom in, by the 4x end of the scale
# The readout sits on a small plate in the widget's corner, between the 2 and the 3, so it covers no map. The knob
# centre and label radius above leave that corner free. The readout shows just the number ("2.5"): with an "x" it
# only fits at size 7, which is unreadable at 720p.
# (Below the widget is no option: the HUD's resource SizeBox paints over that strip.)
READOUT_RECT = (217.5, 228.0, 22.0, 12.0)  # x, y, width, height of the plate; the text fills the same box
READOUT_FONT_SIZE = 8
PLATE_FILL = unreal.LinearColor(0.015, 0.016, 0.018, 0.85)

# MainGameUI_HUD: the minimap and the full-map button, anchored top-right.
HUD_MINIMAP_POSITION = (-255.0, 24.0)
HUD_MINIMAP_SIZE = (SIZE, SIZE)
HUD_MAP_BUTTON_POSITION = (-49.0, 24.0)
HUD_MAP_BUTTON_SIZE = (34.0, 34.0)

BOUND = ["MiniMapImg", "MapOverlayLayer", "MiniMapGlassPane", "MiniMapBorder", "ZoomControls", "ZoomDial",
         "ZoomDialScale", "ZoomInButton", "ZoomOutButton", "ZoomLevelText"]
LABEL_SHADOW = unreal.LinearColor(0.0, 0.0, 0.0, 0.85)
BRIDGE = unreal.UECPScriptBridge


def log(message):
    unreal.log_warning("RTS_ROUND_MM " + str(message)[:3000])
    with open(REPORT, "a", encoding="utf-8") as handle:
        handle.write(str(message) + chr(10))


def call(category, action, arguments):
    result = BRIDGE.dispatch(category, action, json.dumps(arguments))
    log("%s.%s -> %s" % (category, action, result[:600]))
    try:
        return json.loads(result)
    except Exception:
        return {"raw": result}


def tree_widget(asset_path, name):
    asset_name = asset_path.rsplit("/", 1)[1]
    return unreal.find_object(None, "%s.%s:WidgetTree.%s" % (asset_path, asset_name, name))


def top_left(x, y, w, h):
    return {"position": [x, y], "size": [w, h], "anchors": "top_left"}


def layout():
    plain = top_left(0, 0, SIZE, SIZE)
    return [{"name": "MiniMapRoot", "type": "CanvasPanel", "children": [
        {"name": "MiniMapImg", "type": "Image", "slot": plain},
        {"name": "MiniMapGlassPane", "type": "Image", "slot": plain},
        {"name": "MiniMapBorder", "type": "Image", "slot": plain},
        {"name": "ZoomControls", "type": "CanvasPanel", "slot": plain, "children": [
            {"name": "ZoomDialScale", "type": "Image", "slot": plain},
            {"name": "ZoomDial", "type": "Image", "slot": plain},
        ] + [{"name": "ZoomDialLabel%s" % label, "type": "TextBlock", "slot": plain, "properties": {"text": label}}
             for label in DIAL_LABELS] + [
            {"name": "ZoomInButton", "type": "Button", "slot": plain},
            {"name": "ZoomOutButton", "type": "Button", "slot": plain},
            {"name": "ZoomLevelPlate", "type": "Image", "slot": plain},
            {"name": "ZoomLevelText", "type": "TextBlock", "slot": plain, "properties": {"text": "1"}},
        ]},
    ]}]


def set_slot(widget, anchor_min, anchor_max, alignment, position, size, z_order):
    slot = widget.slot
    slot.set_anchors(unreal.Anchors(minimum=unreal.Vector2D(*anchor_min), maximum=unreal.Vector2D(*anchor_max)))
    slot.set_alignment(unreal.Vector2D(*alignment))
    slot.set_position(unreal.Vector2D(*position))
    slot.set_size(unreal.Vector2D(*size))
    slot.set_z_order(z_order)


def fill_slot(widget, z_order):
    # Stretch anchors: position/size are the left/top/right/bottom offsets, all zero.
    set_slot(widget, (0.0, 0.0), (1.0, 1.0), (0.0, 0.0), (0.0, 0.0), (0.0, 0.0), z_order)


def box_slot(widget, x, y, w, h, z_order):
    set_slot(widget, (0.0, 0.0), (0.0, 0.0), (0.0, 0.0), (x, y), (w, h), z_order)


def centred_slot(widget, centre, w, h, z_order):
    box_slot(widget, centre[0] - w / 2.0, centre[1] - h / 2.0, w, h, z_order)


def label_shadow(text_block):
    text_block.set_editor_property("shadow_offset", unreal.Vector2D(1.0, 1.0))
    text_block.set_editor_property("shadow_color_and_opacity", LABEL_SHADOW)


def material_brush(widget, material_path):
    material = unreal.load_asset(material_path)
    if material is None:
        log("MISSING material %s" % material_path)
        return
    brush = widget.get_editor_property("brush")
    brush.set_editor_property("resource_object", material)
    brush.set_editor_property("draw_as", unreal.SlateBrushDrawType.IMAGE)
    widget.set_editor_property("brush", brush)


def font(text_block, typeface, size):
    info = text_block.get_editor_property("font")
    info.set_editor_property("font_object", unreal.load_asset(FONT))
    info.set_editor_property("typeface_font_name", typeface)
    info.set_editor_property("size", size)
    text_block.set_editor_property("font", info)
    text_block.set_editor_property("color_and_opacity", unreal.SlateColor(CREAM))


def rounded(tint, outline):
    brush = unreal.SlateBrush()
    brush.set_editor_property("draw_as", unreal.SlateBrushDrawType.ROUNDED_BOX)
    brush.set_editor_property("tint_color", unreal.SlateColor(tint))
    outline_settings = brush.get_editor_property("outline_settings")
    outline_settings.set_editor_property("rounding_type", unreal.SlateBrushRoundingType.HALF_HEIGHT_RADIUS)
    outline_settings.set_editor_property("width", 1.0)
    outline_settings.set_editor_property("color", unreal.SlateColor(outline))
    brush.set_editor_property("outline_settings", outline_settings)
    return brush


def glass_brush(name, state):
    brush = unreal.SlateBrush()
    texture = unreal.load_asset(GLASS_BUTTONS + "%s_%s" % (name, state))
    if texture is None:
        log("MISSING glass button texture %s_%s" % (name, state))
    brush.set_editor_property("resource_object", texture)
    brush.set_editor_property("draw_as", unreal.SlateBrushDrawType.IMAGE)
    return brush


def style_button(button, glass_name):
    # The sign is part of the dome texture, so the button has no content.
    style = button.get_editor_property("widget_style")
    style.set_editor_property("normal", glass_brush(glass_name, "n"))
    style.set_editor_property("hovered", glass_brush(glass_name, "h"))
    style.set_editor_property("pressed", glass_brush(glass_name, "p"))
    style.set_editor_property("normal_padding", unreal.Margin(0, 0, 0, 0))
    style.set_editor_property("pressed_padding", unreal.Margin(0, 0, 0, 0))
    button.set_editor_property("widget_style", style)


def build_minimap():
    call("widget", "create_widget_from_layout", {"widget_path": MINIMAP, "layout": layout(), "replace": True,
                                                  "canvas_size": "%d,%d" % (SIZE, SIZE),
                                                  "design_mode": "Custom"})
    root = tree_widget(MINIMAP, "MiniMapRoot")
    if root is None:
        log("MISSING root canvas after layout")
        return False
    root.set_editor_property("clipping", unreal.WidgetClipping.CLIP_TO_BOUNDS)
    root.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)

    widget_tree = unreal.load_object(None, "%s.W_BP_MiniMap:WidgetTree" % MINIMAP)
    widget_tree.modify()
    root.modify()
    overlay = tree_widget(MINIMAP, "MapOverlayLayer")
    if overlay is None:
        overlay = unreal.new_object(unreal.MiniMapOverlayLayer, widget_tree, "MapOverlayLayer")
        root.add_child_to_canvas(overlay)
    overlay.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    image = tree_widget(MINIMAP, "MiniMapImg")
    material_brush(image, MAP_MATERIAL)
    image.set_editor_property("render_transform_pivot", unreal.Vector2D(0.5, 0.5))
    image.set_visibility(unreal.SlateVisibility.VISIBLE)
    fill_slot(image, 0)
    fill_slot(overlay, 1)

    pane = tree_widget(MINIMAP, "MiniMapGlassPane")
    material_brush(pane, PANE_MATERIAL)
    pane.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    fill_slot(pane, 2)
    border = tree_widget(MINIMAP, "MiniMapBorder")
    material_brush(border, BORDER_MATERIAL)
    border.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    fill_slot(border, 3)

    # One container for the whole zoom cluster; it only passes hits on to the knob and the buttons.
    controls = tree_widget(MINIMAP, "ZoomControls")
    controls.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    fill_slot(controls, 5)

    scale = tree_widget(MINIMAP, "ZoomDialScale")
    material_brush(scale, DIAL_SCALE_MATERIAL)
    scale.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    centred_slot(scale, DIAL_CENTRE, DIAL_SCALE_SIZE, DIAL_SCALE_SIZE, 0)
    dial = tree_widget(MINIMAP, "ZoomDial")
    material_brush(dial, DIAL_MATERIAL)
    dial.set_visibility(unreal.SlateVisibility.VISIBLE)
    centred_slot(dial, DIAL_CENTRE, DIAL_SIZE, DIAL_SIZE, 1)

    for index, label in enumerate(DIAL_LABELS):
        angle = math.radians(DIAL_START + (DIAL_END - DIAL_START) * index / (len(DIAL_LABELS) - 1))
        centre = (DIAL_CENTRE[0] + DIAL_LABEL_RADIUS * math.cos(angle),
                  DIAL_CENTRE[1] + DIAL_LABEL_RADIUS * math.sin(angle))
        text = tree_widget(MINIMAP, "ZoomDialLabel%s" % label)
        font(text, "Bold", 8)
        label_shadow(text)
        text.set_editor_property("justification", unreal.TextJustify.CENTER)
        text.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
        centred_slot(text, centre, DIAL_LABEL_SIZE[0], DIAL_LABEL_SIZE[1], 2)

    plus = tree_widget(MINIMAP, "ZoomInButton")
    style_button(plus, "ZoomIn")
    centred_slot(plus, PLUS_CENTRE, BUTTON_SIZE, BUTTON_SIZE, 3)
    minus = tree_widget(MINIMAP, "ZoomOutButton")
    style_button(minus, "ZoomOut")
    centred_slot(minus, MINUS_CENTRE, BUTTON_SIZE, BUTTON_SIZE, 3)

    plate = tree_widget(MINIMAP, "ZoomLevelPlate")
    plate.set_editor_property("brush", rounded(PLATE_FILL, BUTTON_EDGE))
    plate.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    box_slot(plate, *READOUT_RECT, 3)
    zoom_text = tree_widget(MINIMAP, "ZoomLevelText")
    font(zoom_text, "Bold", READOUT_FONT_SIZE)
    zoom_text.set_editor_property("justification", unreal.TextJustify.CENTER)
    zoom_text.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    box_slot(zoom_text, READOUT_RECT[0], READOUT_RECT[1] - 0.5, READOUT_RECT[2], READOUT_RECT[3], 4)

    for name in BOUND:
        call("widget", "set_widget_is_variable", {"widget_path": MINIMAP, "widget_name": name, "is_variable": True})
    return True


def place_in_hud():
    minimap = tree_widget(HUD, "M_MiniMap")
    button = tree_widget(HUD, "M_OpenFullMapButton")
    if minimap is None or button is None:
        log("MISSING hud minimap=%s button=%s" % (minimap, button))
        return False
    for widget, position, size in ((minimap, HUD_MINIMAP_POSITION, HUD_MINIMAP_SIZE),
                                   (button, HUD_MAP_BUTTON_POSITION, HUD_MAP_BUTTON_SIZE)):
        widget.modify()
        widget.slot.set_position(unreal.Vector2D(*position))
        widget.slot.set_size(unreal.Vector2D(*size))
    return True


def compile_errors(path):
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path))
    result = call("asset_management", "compile_blueprint", {"blueprint_path": path})
    return result.get("error_count", result.get("errors"))


def report(path):
    log("TREE " + BRIDGE.dispatch("widget", "get_widget_hierarchy", json.dumps({"widget_path": path}))[:4000])


open(REPORT, "w", encoding="utf-8").close()
unreal.load_asset(MINIMAP)
unreal.load_asset(HUD)
built = build_minimap()
placed = place_in_hud()
present = all(tree_widget(MINIMAP, name) is not None for name in BOUND)
minimap_errors = compile_errors(MINIMAP)
hud_errors = compile_errors(HUD)
report(MINIMAP)
log("built=%s placed=%s present=%s errors minimap=%s hud=%s" % (built, placed, present, minimap_errors,
                                                                  hud_errors))
if SAVE and built and placed and present and minimap_errors in (0, None, []) and hud_errors in (0, None, []):
    log("SAVED minimap=%s hud=%s" % (unreal.EditorAssetLibrary.save_asset(MINIMAP, only_if_is_dirty=False),
                                     unreal.EditorAssetLibrary.save_asset(HUD, only_if_is_dirty=False)))
else:
    log("not saved (save=%s)" % SAVE)
