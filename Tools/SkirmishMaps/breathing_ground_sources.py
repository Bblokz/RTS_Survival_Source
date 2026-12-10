"""Generate the Blender meshes and mono Foley used by the Radixite breathing ground."""

import math
import random
import wave
from array import array
from pathlib import Path

import bpy


OUTPUT = Path(__file__).resolve().parents[3] / "Saved" / "RadixiteBreathingGround" / "Source"
OUTPUT.mkdir(parents=True, exist_ok=True)
SAMPLE_RATE = 24000


def material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def box(name, size, center, surface, bevel):
    bpy.ops.mesh.primitive_cube_add(size=1, location=center)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.data.materials.append(surface)
    modifier = obj.modifiers.new("Edge wear", "BEVEL")
    modifier.width = bevel
    modifier.segments = 2
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    return obj


def export(name, parts):
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    bpy.context.scene.cursor.location = (0, 0, 0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.export_scene.fbx(filepath=str(OUTPUT / f"{name}.fbx"), use_selection=True,
                            mesh_smooth_type="FACE", add_leaf_bones=False, apply_unit_scale=True)


def meshes():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    stone = material("WetConcrete")
    tile = box("Slab", (0.826, 0.634, 0.092), (0, 0, -0.046), stone, 0.016)
    for vertex in tile.data.vertices:
        point = vertex.co
        point.x += 0.007 * math.sin(point.y * 19.0 + point.z * 41.0)
        point.y += 0.004 * math.sin(point.x * 32.0 + point.z * 28.0)
    export("SM_RadixitePressureSlab", [tile])

    rust, shadow = material("DrainRust"), material("DrainShadow")
    parts = [box("Slot backing", (3.53, 0.21, 0.014), (0, 0, 0.008), shadow, 0.001)]
    for side in (-1, 1):
        parts.append(box("Frame side", (3.57, 0.028, 0.026), (0, side * 0.101, 0.020), rust, 0.004))
        parts.append(box("Frame end", (0.026, 0.21, 0.026), (side * 1.77, 0, 0.020), rust, 0.004))
    for index in range(41):
        center = (index - 20) * 0.085
        parts.append(box("Grate bar", (0.052, 0.191, 0.019), (center, 0, 0.020), rust, 0.003))
    export("SM_RadixitePressureDrain", parts)


def sound(name, duration, seed, clack_times=()):
    randomizer = random.Random(seed)
    samples = array("h")
    slow = 0.0
    grit = 0.0
    for index in range(int(duration * SAMPLE_RATE)):
        time = index / SAMPLE_RATE
        white = randomizer.uniform(-1.0, 1.0)
        slow += (white - slow) * 0.035
        grit += (white - grit) * 0.34
        onset = 0.55 if clack_times else 0.68
        age = max(0.0, time - onset)
        breath = (1.0 - math.exp(-7.0 * age)) * math.exp(-1.95 * age)
        breath *= 0.71 + 0.29 * math.sin(14.0 * time + 0.9 * math.sin(6.7 * time))
        value = (slow * 0.48 + (grit - slow) * 0.50) * breath
        for clack_index, clack_end in enumerate(clack_times):
            strike_age = time - clack_end
            if 0.0 <= strike_age < 0.26:
                frequency = 109.0 + 13.0 * clack_index
                ring = 0.22 * math.sin(math.tau * frequency * strike_age) * math.exp(-29.0 * strike_age)
                ring += 0.11 * math.sin(math.tau * (frequency * 5.32) * strike_age) * math.exp(-63.0 * strike_age)
                value += ring + 0.21 * white * math.exp(-88.0 * strike_age)
        fade = min(1.0, (duration - time) * 9.0)
        samples.append(round(32767 * max(-1.0, min(1.0, value * fade))))
    with wave.open(str(OUTPUT / f"{name}.wav"), "wb") as file:
        file.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "not compressed"))
        file.writeframes(samples.tobytes())


meshes()
sound("S_RadixiteDustSigh", 3.35, 44)
sound("S_RadixitePressureTiles", 3.35, 81, tuple(1.43 + index * 0.36 for index in range(4)))
