"""Finishes scale step 2 on the medium tank division Blueprint, whose save failed while an editor held the file.

Sets the influence radius from 1280 (after step 1) to 1702.4 (after step 2); does nothing when it is already there.
Log: Saved/WorldMapPieces/fix_division_influence.txt
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import piece_lib as lib  # noqa: E402

PATH = "/Game/RTS_Survival/WorldCampaign/Divisions/TankDivisions/BP_Division_SovietMediumTanks"
AFTER_STEP_1 = 1280.0
AFTER_STEP_2 = 1280.0 * 1.33

lib.LINES.clear()
blueprint = unreal.load_asset(PATH)
defaults = unreal.get_default_object(blueprint.generated_class())
value = defaults.get_editor_property("m_influence_area_radius")
if abs(value - AFTER_STEP_1) < 0.5:
    blueprint.modify()
    defaults.set_editor_property("m_influence_area_radius", AFTER_STEP_2)
    lib.save(blueprint)
    lib.log("influence radius %.1f -> %.1f" % (value, AFTER_STEP_2))
else:
    lib.log("influence radius is %.1f, nothing to do" % value)
lib.write_log("fix_division_influence.txt")
