"""Cycles render of the Radixite Repair Cell mesh for its research icon (PBR icon pipeline, Source/Tools/BarrageIcons).

Loads the cell from RadixRepairCell.blend (model_radix_repair_cell.py), gives it painted-steel and radixite-glow
materials close to the in-game ones and renders a transparent 1024 px PNG with the barrage icons' studio rig.

  blender.exe -b --factory-startup --python icon_render_cell.py -- <out_dir> [samples] [res] [view]
view: "quarter" (front-right three-quarter, default) or "high" (steeper, more of the glowing core from above).
"""
import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BarrageIcons")
import pbr_icon_lib as lib  # noqa: E402

CELL_BLEND = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell/RadixRepairCell.blend"
CELL_OBJECT = "SM_FieldKit_RadixRepairCell"
# In-game look: dark grey steel (German Dunkelgrau-like) with worn edges; radixite glow green.
STEEL_COLOR = (0.075, 0.08, 0.078)
GLOW_COLOR = (0.25, 1.0, 0.42)
GLOW_STRENGTH = 1.3
VIEWS = {
    # azimuth from +X (front) toward -Y (vehicle right in Blender), elevation, ortho scale
    "quarter": (38.0, 30.0, 0.78),
    "high": (30.0, 48.0, 0.76),
}


def load_cell():
    with bpy.data.libraries.load(CELL_BLEND, link=False) as (data_from, data_to):
        data_to.objects = [name for name in data_from.objects if name == CELL_OBJECT]
    cell = data_to.objects[0]
    lib.COLL.objects.link(cell)
    steel = lib.mat_paint("CellSteel", STEEL_COLOR, lo=0.42, hi=0.6, wear_metal=(0.42, 0.43, 0.44))
    glow = lib.mat_emit("CellGlow", GLOW_COLOR, GLOW_STRENGTH)
    cell.data.materials[0] = steel
    cell.data.materials[1] = glow
    return cell


def build(view):
    def build_fn():
        cell = load_cell()
        azimuth, elevation, ortho_scale = VIEWS[view]
        target = Vector((0.0, 0.0, 0.12))
        distance = 6.0
        direction = Vector((math.cos(math.radians(azimuth)) * math.cos(math.radians(elevation)),
                            -math.sin(math.radians(azimuth)) * math.cos(math.radians(elevation)),
                            math.sin(math.radians(elevation))))
        # Radixite light spilling on the deck under the cell.
        lib.add_area("CoreSpill", (0.0, 0.0, 0.11), 1.5, 0.25, GLOW_COLOR, target=(0.0, 0.0, 0.0))
        return lib.make_camera("Cam", True, ortho_scale, loc=tuple(target + direction * distance),
                               target=tuple(target))
    return build_fn


def main():
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    view = arguments[3] if len(arguments) > 3 else "quarter"
    sys.argv = sys.argv[:sys.argv.index("--") + 1] + arguments[:3] if "--" in sys.argv else sys.argv
    lib.run(f"RadixRepairCell_{view}", build(view), rim=(0.45, 1.0, 0.55))


main()
