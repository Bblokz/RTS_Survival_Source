"""Sets the strength of the two piece lights on every mission Blueprint to piece_lib.PIECE_LIGHTS (headless).

Only the candelas change; nothing is rebuilt. Log: Saved/WorldMapPieces/relight_pieces.txt
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import piece_lib as lib  # noqa: E402

MISSIONS = "/Game/RTS_Survival/WorldCampaign/MapObjects/Missions"
CANDELAS = {lib.PIECE_COMPONENT_PREFIX + name: candelas for name, _, candelas, _, _, _ in lib.PIECE_LIGHTS}


def relight(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    changed = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        template = lib._subobject_object(subsystem, handle)
        if template is None or not isinstance(template, unreal.SpotLightComponent):
            continue
        for light_name, candelas in CANDELAS.items():
            # Exact name or the name with the _GEN_VARIABLE suffix of a Blueprint template.
            if template.get_name() in (light_name, light_name + "_GEN_VARIABLE"):
                changed.append("%s %.0f -> %.0f" % (light_name, template.get_editor_property("intensity"), candelas))
                template.set_editor_property("intensity", candelas)
    if changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        lib.save(blueprint)
        lib.log("%s: %s" % (blueprint.get_name(), ", ".join(changed)))


def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    for data in registry.get_assets_by_path(MISSIONS, recursive=True):
        if str(data.asset_class_path.asset_name) == "Blueprint":
            relight(data.get_asset())


lib.LINES.clear()
try:
    main()
except Exception:
    lib.log(traceback.format_exc())
lib.write_log("relight_pieces.txt")
