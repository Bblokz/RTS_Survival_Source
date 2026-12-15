"""Run with Blender -b -P bake_rotors.py. Build static meshes and 64-frame local displacement VAT."""
import math
from pathlib import Path
import bpy
import bmesh
import numpy as np

MODEL = Path('D:/Blender/BlenderProjects/BlenderTanks/Planes/RadixiteVTOL/Model')
OUT = Path(__file__).resolve().parents[3] / 'Saved/RadixiteVTOL'
OUT.mkdir(exist_ok=True, parents=True)
# Reuse production geometry without launching its render/export pass.
source = MODEL / 'prod_build.py'
prod = {'__file__': str(source)}
exec(source.read_text(encoding='utf-8-sig').rsplit('\nmain()', 1)[0], prod)
WIDTH = 256
FRAMES = 64


def bake(key, cy, x, inner, outer, count):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    obj, _, info = prod['build'](key)
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    if key == 'ju390':
        # Remove the old pitched boxes ahead of the fixed stators.
        blades = [v for v in bm.verts if 0.03 < v.co.x < 0.13 and
                  0.11 < math.hypot(abs(v.co.y)-cy, v.co.z) < 0.46]
        assert len(blades) == 11*8*2, len(blades)
        bmesh.ops.delete(bm, geom=blades, context='VERTS')
    mesh.materials.append(bpy.data.materials.new('Rotor'))
    uv = bm.loops.layers.uv.new('RotorVAT')
    offsets = np.zeros((FRAMES, WIDTH, 4), dtype=np.float32)
    offsets[:, :, 3] = 1
    column = 0
    for side in (-1, 1):
        for blade in range(count):
            corners = []
            for radius, sweep, half_width, pitch in [(inner, 0, .014, .023), (outer, .14, .032, .014)]:
                for edge in (-1, 1):
                    angle = math.tau*blade/count + sweep + edge*half_width/radius
                    y, z = radius*math.cos(angle), radius*math.sin(angle)
                    vertex = bm.verts.new((x+edge*pitch, side*(cy+y), z))
                    corners.append(vertex)
                    for frame in range(FRAMES):
                        a = angle + math.tau*frame/FRAMES
                        offsets[frame, column, 1:3] = (-100*side*(radius*math.cos(a)-y), 100*(radius*math.sin(a)-z))
                    column += 1
            face = bm.faces.new([corners[i] for i in (0, 1, 3, 2)])
            face.material_index = 3
            for loop in face.loops:
                i = corners.index(loop.vert)
                loop[uv].uv = ((column-4+i+.5)/WIDTH, 1-i//2)
    bm.to_mesh(mesh)
    bm.free()
    name = info['mesh'] + '_VAT'
    prod['export'](obj, str(OUT / (name+'.fbx')))
    image = bpy.data.images.new(name, WIDTH, FRAMES, float_buffer=True)
    image.colorspace_settings.name = 'Non-Color'
    image.pixels.foreach_set(offsets[::-1].copy().ravel())
    image.filepath_raw = str(OUT / (name+'.exr'))
    image.file_format = 'OPEN_EXR'
    image.save()
    print('Baked', name, column, 'rotor vertices')


bake('ju390', 1.20, .09, .108, .431, 11)
bake('pe8', 1.24, .873, .092, .291, 9)
