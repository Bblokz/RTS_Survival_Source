"""Places the new description panel in the three description widgets and gives it room on the HUD.

  BP_W_TrainingDescription, W_BP_BXP_Description: TacticalIconRows under the title, DescriptionPanel where the text was,
      a 112 x 112 picture, and the box anchored to the bottom so that taller descriptions grow upward.
  BP_W_UnitDescription_Horizontal: TacticalIconRows and DescriptionPanel in a column left of the resistance and armor tables.
  MainGameUI_HUD: the info panel stands beside the training menu and grows upward. The training description gets its place
      from UW_TrainingDescription::PlaceBesideTrainingMenu when the game starts, whatever its slot here says.

Can be rerun. Without UNITDESC_SAVE=1 it only reports. Each Blueprint is saved only when it compiles without errors.
Run: UNITDESC_SAVE=1 run_headless.sh place_unit_descriptions.py [dev]     (UECP must stay enabled)
UNITDESC_ONLY=unit,hud limits it to some of: training, expansion, unit, hud.
"""
import json
import os
import time

import unreal

UI = "/Game/RTS_Survival/Blueprints/GameUI/"
TRAINING = UI + "TrainingUI/BP_W_TrainingDescription"
EXPANSION = UI + "BuildingUI/W_BP_BXP_Description"
UNIT = UI + "ActionUI/BP_W_UnitDescription_Horizontal"
HUD = UI + "MainGameUI_HUD"
CATALOG = UI + "UnitDescription/DA_UnitDescriptions"
SAVE = os.environ.get("UNITDESC_SAVE") == "1"
ONLY = [name for name in os.environ.get("UNITDESC_ONLY", "").split(",") if name]
SAVE_MINUTES = 3
PICTURE_SIZE = 112.0
# All training and expansion descriptions have one width; the longest line of tactical icon text fits.
PLATE_WIDTH = 640.0


def log(text):
    unreal.log_warning("UNITDESC " + str(text)[:2000])


def save_when_free(blueprint):
    """Running games keep the Blueprints open, so keep trying for a while."""
    give_up_at = time.time() + SAVE_MINUTES * 60
    while time.time() < give_up_at:
        if unreal.EditorAssetLibrary.save_asset(blueprint, only_if_is_dirty=False):
            return True
        time.sleep(10)
    return False


def find(blueprint, name):
    return unreal.find_object(None, "%s.%s:WidgetTree.%s" % (blueprint, blueprint.rsplit("/", 1)[1], name))


def new_widget(blueprint, widget_class, name):
    tree = unreal.load_object(None, "%s.%s:WidgetTree" % (blueprint, blueprint.rsplit("/", 1)[1]))
    tree.modify()
    return unreal.new_object(widget_class, tree, name)


def margin(left, top, right, bottom):
    return unreal.Margin(left=left, top=top, right=right, bottom=bottom)


def bind(blueprint, name):
    """The C++ class finds the widget by its variable name."""
    result = unreal.UECPScriptBridge.dispatch("widget", "set_widget_is_variable", json.dumps(
        {"widget_path": blueprint, "widget_name": name, "is_variable": True}))
    log("variable %s: %s" % (name, result[:160]))


def add_panel(blueprint, box, before, padding):
    """Adds DescriptionPanel to the box, in front of the named widgets, which are taken out and put back behind it."""
    panel = find(blueprint, "DescriptionPanel")
    if panel is None:
        box.modify()
        moved = [(child, child.slot.get_editor_property("padding"), child.slot.get_editor_property("size"),
                  child.slot.get_editor_property("horizontal_alignment"), child.slot.get_editor_property("vertical_alignment"))
                 for child in (find(blueprint, name) for name in before)]
        for child, *_ in moved:
            box.remove_child(child)
        panel = new_widget(blueprint, unreal.W_UnitDescriptionPanel, "DescriptionPanel")
        box.add_child(panel)
        for child, old_padding, size, horizontal, vertical in moved:
            slot = box.add_child(child)
            slot.set_padding(old_padding)
            slot.set_size(size)
            slot.set_horizontal_alignment(horizontal)
            slot.set_vertical_alignment(vertical)
    panel.set_editor_property("catalog", unreal.load_asset(CATALOG))
    panel.slot.set_padding(padding)
    bind(blueprint, "DescriptionPanel")


def add_tactical_rows(blueprint):
    rows = find(blueprint, "TacticalIconRows")
    title = find(blueprint, "RichTitle")
    if rows is None:
        box = title.get_parent()
        if not isinstance(box, unreal.VerticalBox):
            # Expansion widget: the title stands alone beside the picture, so it gets a box of its own first.
            row, padding = box, title.slot.get_editor_property("padding")
            row.modify()
            row.remove_child(title)
            box = new_widget(blueprint, unreal.VerticalBox, "TitleBox")
            row.add_child(box).set_padding(padding)
            box.add_child(title)
        box.modify()
        rows = new_widget(blueprint, unreal.W_TacticalIconRows, "TacticalIconRows")
        box.add_child(rows)
        box.slot.set_padding(margin(18, 14, 12, 4))
    rows.set_editor_property("catalog", unreal.load_asset(CATALOG))
    rows.slot.set_padding(margin(0, 6, 0, 0))
    bind(blueprint, "TacticalIconRows")


def grow_upward(blueprint):
    slot = find(blueprint, "SizeBox_31").slot
    slot.set_anchors(unreal.Anchors(minimum=unreal.Vector2D(0, 1), maximum=unreal.Vector2D(0, 1)))
    slot.set_alignment(unreal.Vector2D(0, 1))
    slot.set_position(unreal.Vector2D(0, 0))
    slot.set_auto_size(True)


def left_title(blueprint):
    title = find(blueprint, "RichTitle")
    title.set_editor_property("justification", unreal.TextJustify.LEFT)
    title.slot.set_horizontal_alignment(unreal.HorizontalAlignment.H_ALIGN_FILL)
    # The title column takes the room between the picture and the costs.
    title.get_parent().slot.set_size(unreal.SlateChildSize(value=1.0, size_rule=unreal.SlateSizeRule.FILL))
    title.get_parent().slot.set_horizontal_alignment(unreal.HorizontalAlignment.H_ALIGN_FILL)
    find(blueprint, "SizeBox_31").set_width_override(PLATE_WIDTH)


def shrink_picture(blueprint):
    box = find(blueprint, "M_ItemSizeBox")
    box.set_width_override(PICTURE_SIZE)
    box.set_height_override(PICTURE_SIZE)


def edit_option_widget(blueprint):
    add_tactical_rows(blueprint)
    add_panel(blueprint, find(blueprint, "VerticalBox_70"), ["RichBuildTime"], margin(20, 8, 20, 0))
    find(blueprint, "RichBuildTime").slot.set_padding(margin(25, 8, 25, 14))
    left_title(blueprint)
    grow_upward(blueprint)
    shrink_picture(blueprint)


def move_into(box, child, padding):
    child.get_parent().modify()
    child.get_parent().remove_child(child)
    box.add_child(child).set_padding(padding)


def edit_unit_widget(blueprint):
    """Under the title bar two columns: what the unit is and does, and the resistance and armor tables."""
    add_panel(blueprint, find(blueprint, "HorizontalBox_82"), ["HullArmorBox", "TurretArmorBox"], margin(0, 0, 20, 4))
    if find(blueprint, "DescriptionColumns") is None:
        body = find(blueprint, "VerticalBox_33")
        body.modify()
        columns = new_widget(blueprint, unreal.HorizontalBox, "DescriptionColumns")
        body.add_child(columns)
        left = new_widget(blueprint, unreal.VerticalBox, "DescriptionColumn")
        columns.add_child(left)
        tables = new_widget(blueprint, unreal.VerticalBox, "TablesColumn")
        columns.add_child(tables)
        move_into(left, find(blueprint, "AmmoTypeBox"), margin(0, 0, 0, 0))
        rows = new_widget(blueprint, unreal.W_TacticalIconRows, "TacticalIconRows")
        left.add_child(rows)
        for name in ("DescriptionPanel", "UnitDescription"):
            move_into(left, find(blueprint, name), margin(0, 0, 0, 0))
        move_into(tables, find(blueprint, "Border_2"), margin(0, 0, 0, 8))
        move_into(tables, find(blueprint, "HorizontalBox_82"), margin(14, 0, 0, 0))
    # The frame is drawn over the outer 20 units of the panel.
    find(blueprint, "DescriptionColumn").slot.set_padding(margin(24, 8, 18, 18))
    find(blueprint, "TablesColumn").slot.set_padding(margin(0, 8, 24, 18))
    rows = find(blueprint, "TacticalIconRows")
    rows.set_editor_property("catalog", unreal.load_asset(CATALOG))
    rows.slot.set_padding(margin(0, 0, 0, 6))
    bind(blueprint, "TacticalIconRows")


def edit_hud(blueprint):
    description = find(blueprint, "BP_W_TrainingDescription")
    offsets = description.slot.get_editor_property("layout_data").get_editor_property("offsets")
    log("training description was L%.0f T%.0f R%.0f B%.0f" % (offsets.left, offsets.top, offsets.right, offsets.bottom))
    description.slot.set_position(unreal.Vector2D(-993.0, offsets.top))
    panel = find(blueprint, "BottomPanelCanvas")
    log("BottomPanelCanvas slot %s z was %s" % (panel.slot.get_class().get_name(), panel.slot.get_editor_property("z_order")))
    panel.slot.set_z_order(100)
    info = find(blueprint, "BP_W_UnitDescription_Horizontal")
    offsets = info.slot.get_editor_property("layout_data").get_editor_property("offsets")
    log("unit description was L%.0f T%.0f R%.0f B%.0f" % (offsets.left, offsets.top, offsets.right, offsets.bottom))
    info.slot.set_alignment(unreal.Vector2D(1.0, 1.0))
    # The training menu takes the right 303 units when the selected unit trains others.
    info.slot.set_position(unreal.Vector2D(-311.0, -322.0))


for name, path, edit in (("training", TRAINING, edit_option_widget), ("expansion", EXPANSION, edit_option_widget),
                         ("unit", UNIT, edit_unit_widget), ("hud", HUD, edit_hud)):
    if ONLY and name not in ONLY:
        continue
    unreal.load_asset(path)
    edit(path)
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path))
    result = json.loads(unreal.UECPScriptBridge.dispatch(
        "asset_management", "compile_blueprint", json.dumps({"blueprint_path": path})))
    errors = result.get("error_count", result.get("errors"))
    log("%s compile %s" % (path.rsplit("/", 1)[1], json.dumps(result)[:300]))
    if SAVE and errors in (0, None, []):
        log("saved %s" % save_when_free(path))
    else:
        log("not saved (save=%s errors=%s)" % (SAVE, errors))
