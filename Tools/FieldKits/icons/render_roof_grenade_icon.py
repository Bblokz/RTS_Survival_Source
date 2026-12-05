"""Cycles render of the Roof Grenade Launcher field kit for its research icon (PBR icon pipeline, BarrageIcons rig).

Loads the game meshes exported by export_roof_grenade_icon_meshes.py (Saved/FieldKits/RoofGrenade/IconMeshes): the Puma
hull, wheels and turret, the kit gunner's soldier posed with a rifle aim and his grenade launcher, plus the textures their
materials use. The gunner stands in the turret roof hatch at the kit socket (turret-local -35, 0, -24 cm), as in game.
Writes a transparent PNG and <name>_points.json with the launcher muzzle and the target in pixels for the composer.

  blender.exe -b --factory-startup --python render_roof_grenade_icon.py -- <out_dir> [samples] [res] [view]
view: "vehicle" (whole Puma, three-quarter), "closeup" (turret and gunner) or "gunner" (gunner and launcher only).
"""
import json
import math
import os
import re
import sys

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Matrix, Vector

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BarrageIcons")
import pbr_icon_lib as lib  # noqa: E402

MESHES = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade/IconMeshes"
TEX = MESHES + "/tex"
# Runtime placement read from the test's MESH lines (cm, Unreal axes): turret component on the Puma actor.
TURRET_AT = (75.89, 1.0, 179.42)
# Kit socket KitGrenadeLauncher on the Puma turret collision mesh (gunner's feet).
SOCKET_AT = (-35.0, 0.0, -24.0)
# Launcher muzzle (socket L_0) in soldier space: launcher transform from the export log applied to L_0 (63.2, 0, 10.9).
MUZZLE_SOLDIER = (-23.8, 45.87 + 63.23, 156.43 + 10.89)

# view: camera azimuth (deg from vehicle front toward its right), elevation, ortho scale, camera target (cm, UE),
# gunner aim yaw (deg, UE, 0 = vehicle front, +90 = vehicle right), parts shown
VIEWS = {
    "vehicle": dict(azimuth=35.0, elevation=32.0, scale=6.6, target=(10.0, 0.0, 150.0), aim=80.0,
                    parts=("hull", "wheels", "turret", "gunner")),
    "closeup": dict(azimuth=40.0, elevation=24.0, scale=3.4, target=(20.0, 0.0, 250.0), aim=75.0,
                    parts=("hull", "wheels", "turret", "gunner")),
    "gunner": dict(azimuth=60.0, elevation=14.0, scale=2.3, target=(0.0, 0.0, 110.0), aim=150.0,
                   parts=("gunner",), standalone=True),
}


def ue(location_cm):
    """Unreal cm -> Blender metres (Y mirrored, as in the OBJ files)."""
    return Vector((location_cm[0] / 100.0, -location_cm[1] / 100.0, location_cm[2] / 100.0))


def texture_map():
    """part -> list of texture names, read from export.txt ("tex <part> slot <n> <material> -> <texture> (True)")."""
    result = {}
    path = os.path.join(MESHES, "export.txt")
    if not os.path.exists(path):
        return result
    for line in open(path, encoding="utf-8"):
        match = re.match(r"tex (\w+) slot (\d+) (\S+) -> (\S+) \((True|False)\)", line.strip())
        if match and match.group(5) == "True":
            result.setdefault(match.group(1), []).append(match.group(4))
    return result


def pick_texture(names, kind):
    patterns = {
        "base": [r"_D$", r"_D_", r"diffuse", r"basecolor", r"albedo", r"_BC$", r"_Color", r"_psd$"],
        "normal": [r"_N$", r"_N_", r"normal", r"_Nrm"],
    }[kind]
    for pattern in patterns:
        for name in names:
            if re.search(pattern, name, re.IGNORECASE):
                if kind == "base" and re.search(r"_N$|normal|_S$|_R$|_ORM|_M$|mask", name, re.IGNORECASE):
                    continue
                return name
    return None


def tex_node(nt, name, non_color):
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(os.path.join(TEX, name + ".png"), check_existing=True)
    if non_color:
        node.image.colorspace_settings.name = "Non-Color"
    return node


def textured_mat(label, names, fallback, rough=0.62, metal=0.15, tint=(1.0, 1.0, 1.0)):
    base = pick_texture(names, "base") if names else None
    if base is None:
        print("ROOFGRENADE_ICON no base texture for", label, names)
        return fallback
    material, nt, bsdf = lib.new_mat("Tex_" + label)
    color = tex_node(nt, base, False).outputs["Color"]
    if tint != (1.0, 1.0, 1.0):
        multiply = nt.nodes.new("ShaderNodeMixRGB")
        multiply.blend_type = "MULTIPLY"
        multiply.inputs["Fac"].default_value = 1.0
        multiply.inputs["Color2"].default_value = (*tint, 1.0)
        nt.links.new(color, multiply.inputs["Color1"])
        color = multiply.outputs["Color"]
    nt.links.new(color, bsdf.inputs["Base Color"])
    lib.rough_from_noise(nt, bsdf, rough - 0.1, rough + 0.1)
    lib.bsdf_set(bsdf, "Metallic", metal)
    normal = pick_texture(names, "normal")
    if normal:
        # DirectX -> OpenGL normal map: invert green.
        node = tex_node(nt, normal, True)
        separate = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(node.outputs["Color"], separate.inputs["Color"])
        invert = nt.nodes.new("ShaderNodeMath")
        invert.operation = "SUBTRACT"
        invert.inputs[0].default_value = 1.0
        nt.links.new(separate.outputs["Green"], invert.inputs[1])
        combine = nt.nodes.new("ShaderNodeCombineColor")
        nt.links.new(separate.outputs["Red"], combine.inputs["Red"])
        nt.links.new(invert.outputs["Value"], combine.inputs["Green"])
        nt.links.new(separate.outputs["Blue"], combine.inputs["Blue"])
        normal_map = nt.nodes.new("ShaderNodeNormalMap")
        normal_map.inputs["Strength"].default_value = 1.2
        nt.links.new(combine.outputs["Color"], normal_map.inputs["Color"])
        nt.links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
    print("ROOFGRENADE_ICON", label, "base", base, "normal", normal)
    return material


def mat_camo(name):
    """German three-tone camo (dark yellow, olive, red-brown) in object space, as on the in-game Puma, with worn edges.
    Stands in for the game textures: their export needs the material's compiled shaders, which -nullrhi lacks."""
    material, nt, bsdf = lib.new_mat(name)
    coordinates = nt.nodes.new("ShaderNodeTexCoord")
    blotches = lib.noise(nt, 0.9, 3.0)
    blotches.inputs["Roughness"].default_value = 0.45
    nt.links.new(coordinates.outputs["Object"], blotches.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.interpolation = "CONSTANT"
    elements = ramp.color_ramp.elements
    elements[0].position = 0.0
    elements[0].color = (0.40, 0.31, 0.15, 1.0)
    elements[1].position = 0.57
    elements[1].color = (0.13, 0.15, 0.07, 1.0)
    brown = elements.new(0.64)
    brown.color = (0.23, 0.10, 0.05, 1.0)
    back = elements.new(0.71)
    back.color = (0.40, 0.31, 0.15, 1.0)
    nt.links.new(blotches.outputs["Fac"], ramp.inputs["Fac"])
    wear = lib.noise(nt, 14.0, 10.0)
    wear_ramp = nt.nodes.new("ShaderNodeValToRGB")
    wear_ramp.color_ramp.elements[0].position = 0.68
    wear_ramp.color_ramp.elements[1].position = 0.73
    nt.links.new(wear.outputs["Fac"], wear_ramp.inputs["Fac"])
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.inputs["Color2"].default_value = (0.42, 0.42, 0.43, 1.0)
    nt.links.new(ramp.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(wear_ramp.outputs["Color"], mix.inputs["Fac"])
    nt.links.new(mix.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(wear_ramp.outputs["Color"], bsdf.inputs["Metallic"])
    lib.rough_from_noise(nt, bsdf, 0.5, 0.7, 9.0)
    lib.bump(nt, bsdf, 0.03, 40.0)
    return material


def import_obj(name, material):
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(filepath=os.path.join(MESHES, name + ".obj"), forward_axis="Y", up_axis="Z")
    objects = [obj for obj in bpy.data.objects if obj not in before]
    for obj in objects:
        for collection in list(obj.users_collection):
            collection.objects.unlink(obj)
        lib.COLL.objects.link(obj)
        obj.data.materials.clear()
        obj.data.materials.append(material)
        for polygon in obj.data.polygons:
            polygon.use_smooth = True
    return objects[0]


def build(view):
    def build_fn():
        settings = VIEWS[view]
        textures = texture_map()
        paint = mat_camo("PumaCamo")
        uniform = lib.mat_paint("Uniform", (0.11, 0.115, 0.095), lo=0.6, hi=0.8, wear_metal=(0.2, 0.2, 0.2))
        steel = lib.MATS["gunmetal"]
        puma = textured_mat("puma", textures.get("puma_hull", []) + textures.get("puma_turret", []), paint)
        wheel_mat = textured_mat("wheels", textures.get("puma_wheels", []), steel)
        soldier_mat = textured_mat("soldier", textures.get("soldier", []), uniform, rough=0.75, metal=0.0)
        launcher_mat = textured_mat("launcher", textures.get("launcher", []), steel, rough=0.5, metal=0.3)

        standalone = settings.get("standalone", False)
        gunner_root = bpy.data.objects.new("GunnerRoot", None)
        lib.COLL.objects.link(gunner_root)
        if standalone:
            gunner_root.location = Vector((0.0, 0.0, 0.0))
        else:
            hull = import_obj("puma_hull", puma)
            import_obj("puma_wheels", wheel_mat)
            turret = import_obj("puma_turret", textured_mat("turret", textures.get("puma_turret", []), puma))
            turret.location = ue(TURRET_AT)
            gunner_root.location = ue(TURRET_AT) + ue(SOCKET_AT)
            del hull
        # Soldier mesh aims along Unreal +Y (Blender -Y); the gunner Blueprint turns it -90 so he faces the actor's +X.
        # aim (UE yaw) -> Blender yaw is -aim; +90 brings the soldier's Blender -Y onto +X.
        gunner_root.rotation_euler = (0.0, 0.0, math.radians(90.0 - settings["aim"]))
        soldier = import_obj("soldier", soldier_mat)
        launcher = import_obj("launcher", launcher_mat)
        for obj in (soldier, launcher):
            obj.parent = gunner_root
        muzzle = bpy.data.objects.new("Muzzle", None)
        lib.COLL.objects.link(muzzle)
        muzzle.parent = gunner_root
        muzzle.location = ue(MUZZLE_SOLDIER)

        azimuth, elevation = math.radians(settings["azimuth"]), math.radians(settings["elevation"])
        target = ue(settings["target"])
        # azimuth from vehicle front (Blender +X) toward its right (Unreal +Y = Blender -Y)
        direction = Vector((math.cos(azimuth) * math.cos(elevation), -math.sin(azimuth) * math.cos(elevation),
                            math.sin(elevation)))
        camera = lib.make_camera("Cam", True, settings["scale"], loc=tuple(target + direction * 20.0),
                                 target=tuple(target))
        camera.data.clip_end = 100.0
        BUILT["camera"] = camera
        BUILT["muzzle"] = muzzle
        BUILT["gunner_root"] = gunner_root
        return camera
    return build_fn


BUILT = {}


def write_points(out_dir, name):
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    camera = BUILT["camera"]
    res = scene.render.resolution_x
    muzzle_world = BUILT["muzzle"].matrix_world.translation
    aim_world = BUILT["gunner_root"].matrix_world.to_3x3() @ Vector((0.0, -1.0, 0.0))

    def pixel(point):
        ndc = world_to_camera_view(scene, camera, point)
        return [ndc.x * res, (1.0 - ndc.y) * res]

    # A ground target 9 m along the aim (the kit fires at infantry within 10 m), for the composer's arc.
    ground = Vector((muzzle_world.x + aim_world.x * 9.0, muzzle_world.y + aim_world.y * 9.0, 0.0))
    points = {"res": res, "muzzle": pixel(muzzle_world), "ground_9m": pixel(ground),
              "gunner_feet": pixel(BUILT["gunner_root"].matrix_world.translation)}
    with open(os.path.join(out_dir, name + "_points.json"), "w", encoding="utf-8") as handle:
        json.dump(points, handle, indent=1)
    print("ROOFGRENADE_ICON points", points)


def main():
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    view = arguments[3] if len(arguments) > 3 else "vehicle"
    sys.argv = sys.argv[:sys.argv.index("--") + 1] + arguments[:3] if "--" in sys.argv else sys.argv
    name = f"RoofGrenade_{view}"
    lib.run(name, build(view), rim=(1.0, 0.55, 0.3))
    write_points(arguments[0], name)


main()
