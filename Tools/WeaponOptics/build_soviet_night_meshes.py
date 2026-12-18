"""Run in factory-startup Blender. All dimensions are metres in the imported weapon frame."""
import math
import sys
from pathlib import Path
from types import ModuleType

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import blender_scene as setup
import zeiss_concepts as concepts

ROOT = Path(setup.SOURCE_DIR).parent
OUT = ROOT / 'final_soviet'
SLOTS = ['WeaponAtlas', 'ZeissOptic', 'ZeissIRLens', 'ZeissIRBeam']
MOSIN = 'SM_InfWeapon_MosinScope'
# Heights are intercepts at X=0 before pitching the whole assembly about the receiver.
# Receiver centreline samples (mm): Fedorov 101-103, SVT 107-110, Mosin 119-123.
GUNS = {
    'SM_Rus_InfWeapon_Fedrov_Avotmat': dict(Label='Fedorov', AxisZ=.148, MountZ=.100,
                                            EyeX=-.141, MountXs=(-.055, .056), Slope=.035),
    'SM_Rus_InfWeapon_SVT-40': dict(Label='SVT40', AxisZ=.154, MountZ=.1055,
                                   EyeX=-.124, MountXs=(-.032, .085), Slope=.034),
    MOSIN: dict(Label='MosinSniper', AxisZ=.166, MountZ=.114,
                EyeX=-.079, MountXs=(.021, .133), Slope=.062),
}


def load_helpers():
    # The legacy module unconditionally calls main() on import. Exclude only that final call.
    path = HERE / 'build_zeiss_meshes.py'
    definitions, call, tail = path.read_text(encoding='utf-8-sig').rpartition('\nmain()')
    if not call or tail.strip():
        raise RuntimeError('Check the Zeiss entry point before loading its helpers')
    helpers = ModuleType('zeiss_helpers')
    exec(compile(definitions, str(path), 'exec'), vars(helpers))
    helpers.OUT_DIR = OUT.as_posix()
    return helpers


zeiss = load_helpers()


def strip_pu(weapon):
    mesh = bmesh.new()
    mesh.from_mesh(weapon.data)
    # The lower side plate is also present on the plain rifle (X scaled by 0.8).
    # Three shared vertices at the foot of the plate belong to the receiver as well.
    anchors = {39, 45, 1196}
    removed = {v for v in mesh.verts
               if (-.065 < v.co.x < .175 and v.co.z > .145)
               or (.058 < v.co.x < .174 and v.co.y > .025 and v.co.z > .103)}
    pending = list(removed)
    while pending:
        vertex = pending.pop()
        for edge in vertex.link_edges:
            other = edge.other_vert(vertex)
            if other.index not in anchors and other not in removed:
                removed.add(other)
                pending.append(other)
    if len(removed) != 405 or any(v.co.y < -.016 or v.co.z < .104 for v in removed):
        raise ValueError('Mosin topology changed, remeasure the PU mount')
    # The last PU foot triangle shares all three vertices with the rifle. Replace
    # it with the missing strip between the two receiver edges, using their UVs.
    mesh.verts.ensure_lookup_table()
    def triangle(indices):
        return mesh.faces.get([mesh.verts[i] for i in indices])

    foot = triangle((1196, 46, 45))
    upper = triangle((953, 971, 1196))
    lower = triangle((46, 971, 1357))
    patch = mesh.faces.new([mesh.verts[i] for i in (1196, 971, 46)])
    for loop in patch.loops:
        adjacent = lower if loop.vert.index == 46 else upper
        source = next(item for item in adjacent.loops if item.vert == loop.vert)
        for layer in mesh.loops.layers.uv.values():
            loop[layer].uv = source[layer].uv
    mesh.faces.remove(foot)
    bmesh.ops.delete(mesh, geom=list(removed), context='VERTS')
    mesh.to_mesh(weapon.data)
    mesh.free()
    weapon.data.update()


def bake_olive(scene, scope, label):
    paint = next(m for m in scope.data.materials if m.name.startswith('Bake_paint'))
    # Set the unworn input in scene-linear space, retaining Zeiss wear and grime.
    mix = next(n for n in paint.node_tree.nodes if n.type == 'MIX' and n.blend_type == 'MIX')
    mix.inputs[6].default_value = (*(((c + .055) / 1.055) ** 2.4 for c in (.20, .23, .15)), 1)
    textures = zeiss.bake_scope(scene, scope, label)
    for suffix, image in textures.items():
        path = OUT / f'T_SovietNightOptic_{label}_{suffix}.png'
        Path(image.filepath_raw).replace(path)
        image.filepath_raw = path.as_posix()
        image.name = path.stem
    return zeiss.scope_material(textures)


def attachment(scene, name, gun):
    scope, lens = zeiss.build_scope(name)
    material = bake_olive(scene, scope, gun['Label'])
    scope.data.materials.clear()
    scope.data.materials.append(material)
    green = zeiss.lens_material()
    shader = green.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = (.006, .05, .012, 1)
    shader.inputs['Emission Color'].default_value = (.12, 1, .25, 1)
    lens.data.materials.clear()
    lens.data.materials.append(green)
    light = zeiss.beam_material()
    emission = next(n for n in light.node_tree.nodes if n.type == 'EMISSION')
    emission.inputs['Color'].default_value = (.15, 1, .3, 1)
    # Keep the original Blender V=0 lens ring. Unreal flips V on FBX import.
    beam = zeiss.build_beam(name, light)
    # FBX skips tangent export for the entire mesh if any round cap remains an n-gon.
    for obj in (scope, lens):
        mesh = bmesh.new()
        mesh.from_mesh(obj.data)
        bmesh.ops.triangulate(mesh, faces=[f for f in mesh.faces if len(f.verts) > 4])
        mesh.to_mesh(obj.data)
        mesh.free()
        obj.data.update()
    pivot = Matrix.Translation((0, 0, gun['MountZ']))
    pitch = Matrix.Rotation(-math.atan(gun['Slope']), 4, 'Y')
    for part in (scope, lens, beam):
        zeiss.add_uv_if_missing(part)
        part.matrix_world = pivot @ pitch @ pivot.inverted() @ part.matrix_world
    return scope, lens, beam


def report(tag, obj, name):
    coords = [v.co for v in obj.data.vertices]
    def bound(fn):
        return tuple(round(fn(v[i] for v in coords), 6) for i in range(3))
    print(f'{tag} {name} slots={[m.name for m in obj.data.materials]} verts={len(coords)} '
          f'min={bound(min)} max={bound(max)}', flush=True)


def build(name, gun):
    label = gun['Label']
    scene = setup.reset_scene()
    weapon = setup.import_weapon(name)
    weapon.data.materials[0].name = SLOTS[0]
    report('DEFAULT_MESH', weapon, name)
    if name == MOSIN:
        strip_pu(weapon)
    original = sorted(v.co[:] for v in weapon.data.vertices)
    parts = attachment(scene, name, gun)
    for part in parts:
        part.data.uv_layers[0].name = weapon.data.uv_layers[0].name
    bpy.context.view_layer.update()
    final = zeiss.join([weapon, *parts], name + '_Night')
    assert [m.name for m in final.data.materials] == SLOTS
    indices = {i for face in final.data.polygons if face.material_index == 0 for i in face.vertices}
    assert sorted(final.data.vertices[i].co[:] for i in indices) == original
    zeiss.export_fbx(final, (OUT / (final.name + '.fbx')).as_posix())
    report('SOVIET_NIGHT_MESH', final, final.name)
    zeiss.render_preview(scene, final, label)
    camera = setup.add_camera(scene, Vector((gun['EyeX'] + .14, 0, gun['MountZ'] + .046)),
                              1.5, 90 if name == MOSIN else -90, 0)
    if name == MOSIN:
        # Light the former PU plate side for inspection without changing the hero preview.
        scene.objects['Sun'].rotation_euler.z += math.pi
        scene.world.node_tree.nodes['Background'].inputs['Strength'].default_value = .7
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = .57
    scene.cycles.samples = 32
    setup.render(scene, (OUT / f'check_{label}_side.png').as_posix(), 1200, 720)
    if label == 'Fedorov':
        zeiss.render_icon(scene, label)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    setup.SOURCE_DIR = (ROOT / 'source_soviet').as_posix() + '/'
    setup.TEXTURES.update(dict.fromkeys(GUNS, 'T_Rus_Infweapons_Diffuse.tga'))
    concepts.GUNS.update(GUNS)
    for gun_name, placement in GUNS.items():
        build(gun_name, placement)

