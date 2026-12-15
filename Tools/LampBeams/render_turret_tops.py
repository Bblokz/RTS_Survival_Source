"""Top and side orthographic Workbench renders of the Panther turrets with a 10 cm grid, to find the commander's cupola.
Blender5.0.exe -b --factory-startup -P <this>. Writes Saved/ClaudeExports/LampBeams/source/top_<mesh>.png + side_<mesh>.png.
"""
import bpy
from mathutils import Vector

SOURCE = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/source/"
MESHES = ["SK_PantherD_Turret", "SM_PantherG_Turret", "SK_PantherII_Turret_SD"]


def grid_lines(extent, step, z, axis_pair):
    mesh = bpy.data.meshes.new("grid")
    verts, edges = [], []
    k = -extent
    while k <= extent + 1e-6:
        a, b = len(verts), len(verts) + 1
        if axis_pair == "xy":
            verts += [(k, -extent, z), (k, extent, z)]
            verts += [(-extent, k, z), (extent, k, z)]
        else:
            verts += [(k, z, -0.2), (k, z, 1.6)]
            verts += [(-extent, z, k), (extent, z, k)]
        edges += [(a, b), (a + 2, b + 2)]
        k += step
    mesh.from_pydata(verts, edges, [])
    obj = bpy.data.objects.new("grid", mesh)
    bpy.context.scene.collection.objects.link(obj)
    mod = obj.modifiers.new("w", "WIREFRAME")
    mod.thickness = 0.004
    return obj


for name in MESHES:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SOURCE + name + ".fbx")
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "SINGLE"
    scene.render.resolution_x = 1100
    scene.render.resolution_y = 1100
    grid_lines(1.5, 0.1, 1.5, "xy")
    grid_lines(1.5, 0.1, -1.5, "xz")
    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 3.0
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = Vector((0, 0, 10))
    cam.rotation_euler = (0, 0, 0)
    scene.render.filepath = SOURCE + "top_" + name + ".png"
    bpy.ops.render.render(write_still=True)
    cam.location = Vector((0, -10, 0.6))
    cam.rotation_euler = (1.5708, 0, 0)
    scene.render.filepath = SOURCE + "side_" + name + ".png"
    bpy.ops.render.render(write_still=True)
print("TOPS done")
