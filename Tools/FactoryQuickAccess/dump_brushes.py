"""Dumps the brushes of the HUD panels the factory quick access panel matches. Headless pythonscript."""
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FactoryQuickAccess/brushes.txt"
lines = []


def brush_text(brush):
    res = brush.get_editor_property("resource_object")
    margin = brush.get_editor_property("margin")
    size = brush.get_editor_property("image_size")
    tint = brush.get_editor_property("tint_color").get_editor_property("specified_color")
    return "res=%s drawAs=%s margin(%.3f,%.3f,%.3f,%.3f) size(%s) tint(%.2f,%.2f,%.2f,%.2f)" % (
        res.get_path_name() if res else None, brush.get_editor_property("draw_as"), margin.left, margin.top,
        margin.right, margin.bottom, str(size), tint.r, tint.g, tint.b, tint.a)


def widget(bp_path, name):
    bp_name = bp_path.split("/")[-1]
    unreal.load_asset(bp_path)
    return unreal.find_object(None, "%s.%s:WidgetTree.%s" % (bp_path, bp_name, name))


HUD = "/Game/RTS_Survival/Blueprints/GameUI/MainGameUI_HUD"
for name in ["TrainingUI", "HudTopPanel"]:
    border = widget(HUD, name)
    lines.append("%s background: %s" % (name, brush_text(border.get_editor_property("background"))))
    lines.append("%s padding: %s  brushcolor %s" % (name, border.get_editor_property("padding"), border.get_editor_property("brush_color")))

NAV = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/W_BP_TrainingQuickNavButton"
button = widget(NAV, "M_NavButton")
style = button.get_editor_property("widget_style")
for state in ["normal", "hovered", "pressed", "disabled"]:
    lines.append("NavButton %s: %s" % (state, brush_text(style.get_editor_property(state))))
lines.append("NavButton bg color %s" % button.get_editor_property("background_color"))
text = widget(NAV, "M_NavFallbackText")
font = text.get_editor_property("font")
lines.append("Fallback font: %s size %s typeface %s color %s" % (font.get_editor_property("font_object").get_path_name() if font.get_editor_property("font_object") else None, font.get_editor_property("size"), font.get_editor_property("typeface_font_name"), text.get_editor_property("color_and_opacity")))

# The idle buttons' glass art and the training menu.
for name in ["M_IdleHarvesterButton"]:
    idle = widget(HUD, name)
    for prop in ["m_normal_texture", "m_hovered_texture", "m_pressed_texture", "m_button_size"]:
        try:
            value = idle.get_editor_property(prop)
            lines.append("%s %s = %s" % (name, prop, value.get_path_name() if hasattr(value, "get_path_name") else value))
        except Exception as error:
            lines.append("%s %s err %s" % (name, prop, error))

MENU = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/W_BP_TrainingMenu"
unreal.load_asset(MENU)
prefix = MENU + ".W_BP_TrainingMenu:WidgetTree."
for w in unreal.ObjectIterator(unreal.Widget):
    if not w.get_path_name().startswith(prefix):
        continue
    slot = w.slot
    lines.append("MENU %s [%s] parent=%s slot=%s" % (w.get_name(), w.get_class().get_name(), w.get_parent().get_name() if w.get_parent() else None, slot.get_class().get_name() if slot else None))
    if isinstance(w, unreal.TextBlock):
        f = w.get_editor_property("font")
        lines.append("    font %s size %s face %s color %s text '%s'" % (f.get_editor_property("font_object").get_path_name() if f.get_editor_property("font_object") else None, f.get_editor_property("size"), f.get_editor_property("typeface_font_name"), w.get_editor_property("color_and_opacity").get_editor_property("specified_color"), w.get_editor_property("text")))
    if isinstance(w, unreal.Border):
        lines.append("    bg " + brush_text(w.get_editor_property("background")))
    if isinstance(w, unreal.Image):
        lines.append("    img " + brush_text(w.get_editor_property("brush")))

import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, "w", encoding="utf-8").write("\n".join(lines))
unreal.log("RTS_FQA_BRUSHES done")
