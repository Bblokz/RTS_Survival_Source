"""Renders the icons of wb_icon_designs.py, one after the other, on the processor.

  "D:/Blender/BlenderSoftware/4.0/blender.exe" -b --factory-startup -t 8 --python wb_icon_render.py -- <out dir> [samples] [size] [Name,Name]
Then: python wb_icon_finish.py <out dir>
"""
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import wb_icon_designs as designs  # noqa: E402
import wb_icon_lib as lib  # noqa: E402

THREADS = 8
arguments = sys.argv[sys.argv.index("--") + 1:]
folder = os.path.abspath(arguments[0])
samples = int(arguments[1]) if len(arguments) > 1 else 96
size = int(arguments[2]) if len(arguments) > 2 else 512
wanted = arguments[3].split(",") if len(arguments) > 3 else list(designs.ICONS)

os.makedirs(folder, exist_ok=True)
scene = lib.setup(samples, size, THREADS)
for name in wanted:
    lib.clear()
    designs.ICONS[name]()
    lib.lights()
    lib.fit_camera()
    scene.render.filepath = os.path.join(folder, name + ".png")
    bpy.ops.render.render(write_still=True)
    print("ICON", name, flush=True)
