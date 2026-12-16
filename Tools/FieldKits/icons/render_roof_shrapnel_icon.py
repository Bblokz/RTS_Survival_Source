"""Cycles render of a roof shrapnel kit station for its research icon (PBR icon pipeline, BarrageIcons rig), like
render_roof_grenade_icon.py.

Loads the game meshes from export_roof_shrapnel_icon_meshes.py (Saved/FieldKits/RoofShrapnel/IconMeshes): the station
parts, the posed gunner and the roof he stands on (Hetzer hull for the compact kit, King Tiger turret for the twin kit),
all in the gunner actor's space. Materials come from the textures the export logged per OBJ material slot; the station
paint is the kit's own atlas (Tools/ShrapnelArt/Build/T_RoofShrapnel_BC.png).
Writes a transparent PNG and <name>_points.json with the barrel muzzles in pixels for the composer.

  blender.exe -b --factory-startup --python render_roof_shrapnel_icon.py -- <out_dir> [samples] [res] [kit]
kit: compact or twin.
"""
import json
import math
import os
import re
import sys

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BarrageIcons")
import pbr_icon_lib as lib  # noqa: E402

MESHES = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofShrapnel/IconMeshes"
TEX = MESHES + "/tex"
STATION_PAINT = "D:/UE5Projects/RTS_Survival/Source/Tools/ShrapnelArt/Build/T_RoofShrapnel_BC.png"

# Same camera for both kits, so the icons differ by the station: front three-quarter from the gun's left, raised so
# the twin's two barrels separate. azimuth: deg from the gun's forward (+X) toward its right (UE +Y).
# target: cm in gunner space (feet at 0). scale: ortho width in metres. roof_cut: metres around the pivot kept of the
# roof mesh (a slice of roof under the station, not the whole vehicle).
KITS = {
    "compact": dict(azimuth=-38.0, elevation=24.0, scale=1.75, target=(-15.0, 0.0, 105.0), roof_cut=0.95,
                    pivot=(0.0, 0.0, 0.0)),
    "twin": dict(azimuth=-38.0, elevation=24.0, scale=2.3, target=(-20.0, 0.0, 125.0), roof_cut=1.2,
                 pivot=(0.0, 0.0, 0.0)),
}


def export_lines():
    path = os.path.join(MESHES, "export.txt")
    return open(path, encoding="utf-8").read().splitlines() if os.path.exists(path) else []


def textures_by_label():
    """'<obj> <slot label>' -> {parameter: texture name} for textures that exported."""
    result = {}
    for line in export_lines():
        match = re.match(r"tex (\S+) slot (\d+) (\S+) (\S+) -> (\S+) \(True\)", line.strip())
        if match:
            key = "%s %s_%s" % (match.group(1), match.group(2), match.group(3))
            result.setdefault(key, {})[match.group(4)] = match.group(5)
    return result


def pick(parameters, patterns, exclude=r"normal|_N$|rough|metal|mask|_ORM|_AO|height"):
    for pattern in patterns:
        for parameter, texture in parameters.items():
            if re.search(pattern, parameter, re.IGNORECASE) or re.search(pattern, texture, re.IGNORECASE):
                if exclude and (re.search(exclude, parameter, re.IGNORECASE) or
                                re.search(exclude, texture, re.IGNORECASE)):
                    continue
                return texture
    return None


def image_node(nt, path, non_color=False):
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(path, check_existing=True)
    if non_color:
        node.image.colorspace_settings.name = "Non-Color"
    return node


def textured(label, base_path, normal_path=None, rough=0.6, metal=0.2):
    material, nt, bsdf = lib.new_mat("Tex_" + label)
    nt.links.new(image_node(nt, base_path).outputs["Color"], bsdf.inputs["Base Color"])
    lib.rough_from_noise(nt, bsdf, rough - 0.1, rough + 0.1)
    lib.bsdf_set(bsdf, "Metallic", metal)
    if normal_path:
        node = image_node(nt, normal_path, True)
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
        nt.links.new(combine.outputs["Color"], normal_map.inputs["Color"])
        nt.links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
    return material


def material_for(obj_name, label, textures, fallbacks):
    parameters = textures.get("%s %s" % (obj_name, label), {})
    if "Shrapnel" in label:
        # In game every station part wears the barrel's material (AEmbeddedShrapnelTurret::BeginPlay): MI_RoofShrapnel.
        return textured("station", STATION_PAINT, os.path.join(TEX, "T_Shrapnel_N.png"), rough=0.55, metal=0.25)
    base = pick(parameters, [r"diffuse", r"basecolor", r"albedo", r"_D$", r"_BC$", r"color", r"camo", r"_psd"])
    if base is None:
        print("ROOFSHRAPNEL_ICON no texture for", obj_name, label, parameters)
        return fallbacks["soldier" if "soldier" in obj_name else "roof" if "roof" in obj_name else "steel"]
    normal = pick(parameters, [r"normal", r"_N$"], exclude=None)
    soldier = "soldier" in obj_name
    return textured(label, os.path.join(TEX, base + ".png"),
                    os.path.join(TEX, normal + ".png") if normal else None,
                    rough=0.75 if soldier else 0.6, metal=0.0 if soldier else 0.2)


def import_obj(name):
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(filepath=os.path.join(MESHES, name + ".obj"), forward_axis="Y", up_axis="Z")
    objects = [obj for obj in bpy.data.objects if obj not in before]
    for obj in objects:
        for collection in list(obj.users_collection):
            collection.objects.unlink(obj)
        lib.COLL.objects.link(obj)
        for polygon in obj.data.polygons:
            polygon.use_smooth = True
    return objects


def cut_roof(obj, centre, radius):
    """Keeps the roof faces within radius (xy) of the station; the rest of the vehicle goes."""
    import bmesh
    mesh = bmesh.new()
    mesh.from_mesh(obj.data)
    doomed = [face for face in mesh.faces
              if (Vector((face.calc_center_median().x, face.calc_center_median().y)) - centre).length > radius]
    bmesh.ops.delete(mesh, geom=doomed, context="FACES")
    mesh.to_mesh(obj.data)
    mesh.free()


BUILT = {}


def build(kit):
    def build_fn():
        settings = KITS[kit]
        textures = textures_by_label()
        fallbacks = {
            "soldier": lib.mat_paint("Uniform", (0.11, 0.115, 0.095), lo=0.6, hi=0.8, wear_metal=(0.2, 0.2, 0.2)),
            "roof": lib.mat_paint("Roof", (0.40, 0.31, 0.15), lo=0.5, hi=0.7),
            "steel": lib.MATS["gunmetal"],
        }
        names = sorted({line.split()[1].rstrip(":") for line in export_lines()
                        if line.startswith("wrote %s_" % kit)})
        muzzles = []
        for name in names:
            if name.endswith("RoofTracers"):
                # Instanced shrapnel streaks: no instances until it fires.
                continue
            for obj in import_obj(name):
                for slot in obj.material_slots:
                    label = slot.material.name if slot.material else ""
                    label = re.sub(r"\.\d+$", "", label)
                    slot.material = material_for(name, label, textures, fallbacks)
                if name.endswith("_roof"):
                    cut_roof(obj, Vector(settings["pivot"][:2]), settings["roof_cut"])
                if re.search(r"WeaponMesh|RoofBarrelRight", name):
                    # Muzzle: the barrel's far end along +X (the station's forward) at its own mean height.
                    xs = [obj.matrix_world @ v.co for v in obj.data.vertices]
                    tip = max(xs, key=lambda p: p.x)
                    mean = sum(xs, Vector()) / len(xs)
                    muzzles.append(Vector((tip.x, mean.y, mean.z)))
        BUILT["muzzles"] = muzzles

        azimuth, elevation = math.radians(settings["azimuth"]), math.radians(settings["elevation"])
        target = Vector((settings["target"][0] / 100, -settings["target"][1] / 100, settings["target"][2] / 100))
        direction = Vector((math.cos(azimuth) * math.cos(elevation), -math.sin(azimuth) * math.cos(elevation),
                            math.sin(elevation)))
        camera = lib.make_camera("Cam", True, settings["scale"], loc=tuple(target + direction * 20.0),
                                 target=tuple(target))
        camera.data.clip_end = 100.0
        BUILT["camera"] = camera
        return camera
    return build_fn


def write_points(out_dir, name):
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    res = scene.render.resolution_x

    def pixel(point):
        ndc = world_to_camera_view(scene, BUILT["camera"], point)
        return [ndc.x * res, (1.0 - ndc.y) * res]

    forward = [pixel(m + Vector((1.0, 0.0, 0.0))) for m in BUILT["muzzles"]]
    points = {"res": res, "muzzles": [pixel(m) for m in BUILT["muzzles"]], "forward": forward}
    with open(os.path.join(out_dir, name + "_points.json"), "w", encoding="utf-8") as handle:
        json.dump(points, handle, indent=1)
    print("ROOFSHRAPNEL_ICON points", points)


def main():
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    kit = arguments[3] if len(arguments) > 3 else "twin"
    sys.argv = sys.argv[:sys.argv.index("--") + 1] + arguments[:3] if "--" in sys.argv else sys.argv
    name = f"RoofShrapnel_{kit}"
    lib.run(name, build(kit), rim=(1.0, 0.55, 0.3))
    write_points(arguments[0], name)


main()
