"""CinderAsh: the seventh painted layer of M_RTS_Landscape_DesertPaintable (owner's pick 2026-12-22, sketch 02).

Warm grey-brown ash drifted into ripples, with black clinker. World space (CinderAsh_Tiling cm per tile), a 4.3x larger
copy of the same colour texture hides the repeat, so the layer costs two textures. A landscape that does not paint it
compiles it out: the other maps on this master pay nothing. Run in a commandlet, never in an editor with a map open:

    UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -AllowCommandletRendering

First run ls_ash_layerinfo.py (textures + layer info). Saves only when every check passes. Tune CinderAsh_Tint,
CinderAsh_Roughness, CinderAsh_FarMix and CinderAsh_Tiling on the map's instance. Ash is soft ground: tanks leave ruts.
"""
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
import ls_darkearth_build as base  # noqa: E402
import ls_graph as G  # noqa: E402
from ls_graph import C, N  # noqa: E402

DIR = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable/"
base.MAT_PATH = DIR + "M_RTS_Landscape_DesertPaintable"
base.LAYER, base.DESC, base.SOFT_DESC, base.GROUP = "CinderAsh", "LSCinderAsh", "LSCinderAshSoft", "Cinder Ash"
ST = unreal.MaterialSamplerType


def build_layer(material):
    G.begin(material, base.DESC, base.GROUP)
    x, y = -5200, 5200
    G.comment("Cinder ash layer (CinderAsh). Built by ls_ash_build.py; tune the CinderAsh_* parameters on the instance.",
              x - 80, y - 140, 2500, 760, G.LAYER_COLOR)
    world = G.mask(N("WorldPosition", x, y), "", "RG", x + 240, y)
    near_uv = G.op("Divide", world, "", G.S("CinderAsh_Tiling", 800.0, x + 240, y + 140), "", x + 460, y)
    far_uv = N("Divide", x + 460, y + 200, const_b=4.3)
    C(near_uv, "", far_uv, "A")
    color = N("TextureObjectParameter", x + 460, y + 380, parameter_name="CinderAsh_BaseColor", group=base.GROUP,
              texture=unreal.load_asset(DIR + "CinderAsh/T_CinderAsh_D"), sampler_type=ST.SAMPLERTYPE_COLOR)
    normal = N("TextureObjectParameter", x + 460, y - 100, parameter_name="CinderAsh_Normal", group=base.GROUP,
               texture=unreal.load_asset(DIR + "CinderAsh/T_CinderAsh_N"), sampler_type=ST.SAMPLERTYPE_NORMAL)
    near = base.sample(color, near_uv, ST.SAMPLERTYPE_COLOR, x + 800, y + 100)
    far = base.sample(color, far_uv, ST.SAMPLERTYPE_COLOR, x + 800, y + 360)
    bump = base.sample(normal, near_uv, ST.SAMPLERTYPE_NORMAL, x + 800, y - 160)
    mixed = G.lerp(near, "RGB", far, "RGB", G.S("CinderAsh_FarMix", 0.45, x + 1060, y + 420), "", x + 1260, y + 160)
    tint = G.V("CinderAsh_Tint", unreal.LinearColor(1.0, 0.74, 0.58, 1.0), x + 1260, y + 340)
    tinted = G.mul(mixed, "", G.mask(tint, "", "RGB", x + 1480, y + 340), "", x + 1700, y + 160)
    make = N("MakeMaterialAttributes", x + 1980, y)
    C(tinted, "", make, "BaseColor")
    C(bump, "RGB", make, "Normal")
    C(G.S("CinderAsh_Roughness", 0.94, x + 1700, y + 420), "", make, "Roughness")
    C(G.const(0.2, x + 1700, y + 520), "", make, "Specular")
    C(make, "", base.layer_blend(material), "Layer " + base.LAYER)


def stats(label):
    out = {}
    for name in ("M_RTS_Landscape_DesertPaintable", "MI_RTS_Landscape_DesertPaintable"):
        s = G.mel.get_statistics(unreal.load_asset(DIR + name))
        out[name] = (s.num_pixel_shader_instructions, s.num_pixel_texture_samples, s.num_samplers)
    print("ASH stats", label, out)
    return out


def main():
    before = stats("before")
    base.build_layer = build_layer
    failures = list(base.run())
    after = stats("after")
    if any(v[0] <= 0 or v[2] < 0 for v in after.values()):
        failures.append("a permutation does not compile")
    if os.environ.get("ASH_SAVE") == "1" and not failures:
        base.save()
    print("ASH RESULT", "PASS" if not failures else failures, "unpainted cost changed:", before != after)


main()
