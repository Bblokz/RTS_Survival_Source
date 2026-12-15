"""Cut-out render for the Schiessbecher kit research icon (Blender5.0.exe -b --factory-startup --python <this>):
the cup-launcher Kar98k raised at 45 degrees with a Gewehr-Sprenggranate seated in the cup, on the German weapon atlas,
lit like the Zeiss icon. Writes Saved/RifleGrenade/final/icon_render.png (transparent film); the hex plate is added by
Source/Tools/FieldKits/icons/compose_rifle_grenade_icon.py."""
import math
import sys

import bpy
from mathutils import Euler, Vector

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WeaponOptics')
import blender_scene as scene_setup  # noqa: E402

FINAL = 'D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/final'
ATLAS = 'T_Ger_InfWeapons_Base_atlas.tga'
RAISE_DEGREES = 40.0
# The grenade at its game size next to the rifle: the 150 cm Kar98k mesh shows ~110 cm in game, the grenade 1.6x.
GRENADE_SCALE_TO_RIFLE = 1.6 / (110.0 / 150.0)


def import_fbx(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path)
    meshes = [obj for obj in bpy.data.objects if obj not in before and obj.type == 'MESH']
    for obj in [obj for obj in bpy.data.objects if obj not in before and obj.type != 'MESH']:
        bpy.data.objects.remove(obj)
    return meshes[0]


def main():
    scene = scene_setup.reset_scene()
    material = scene_setup.make_weapon_material(ATLAS, 'WeaponAtlas')
    rifle = import_fbx(FINAL + '/SM_Ger_InfWeapon_Kar_Schiessbecher.fbx')
    grenade = import_fbx(FINAL + '/SM_Ger_GewehrSprengGranate.fbx')
    for obj in (rifle, grenade):
        obj.data.materials.clear()
        obj.data.materials.append(material)
    bpy.context.view_layer.update()
    xs = [(rifle.matrix_world @ v.co).x for v in rifle.data.vertices]
    tip = max(xs)
    near = [rifle.matrix_world @ v.co for v in rifle.data.vertices if (rifle.matrix_world @ v.co).x > tip - 0.002]
    mouth = Vector((tip, sum(p.y for p in near) / len(near), sum(p.z for p in near) / len(near)))
    grenade.scale = grenade.scale * GRENADE_SCALE_TO_RIFLE
    grenade.location = mouth
    # Raise rifle and grenade together about the grip.
    pivot = bpy.data.objects.new('Pivot', None)
    scene.collection.objects.link(pivot)
    pivot.location = Vector((0.0, 0.0, 0.0))
    for obj in (rifle, grenade):
        obj.parent = pivot
    pivot.rotation_euler = Euler((0.0, -math.radians(RAISE_DEGREES), 0.0))
    bpy.context.view_layer.update()
    low, high = scene_setup.world_bounds([rifle, grenade])
    centre = (low + high) * 0.5
    scene_setup.add_game_lighting(scene, low.z - 0.05)
    for obj in list(scene.objects):
        if obj.type == 'MESH' and obj.name.startswith('Plane'):
            obj.hide_render = True
    scene.render.film_transparent = True
    size = max(high.x - low.x, high.z - low.z)
    scene_setup.add_camera(scene, centre, size * 2.4, -90.0, 6.0, lens=50.0)
    scene.cycles.samples = 128
    scene_setup.render(scene, FINAL + '/icon_render.png', 1080, 1080)
    print('RIFLE_GRENADE_ICON_RENDER', tuple(low), tuple(high))


main()
