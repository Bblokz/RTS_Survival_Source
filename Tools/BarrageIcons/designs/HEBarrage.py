"""HE barrage (T_AimAbility_HEBarrage): the reference D2 icon the owner picked on 2026-11-29.
Three 10.5 cm HE shells (field grey, yellow HE band, alu fuze, copper driving band), bare projectiles with flame plumes,
diving at -135 deg onto the glowing crosshair; big lead shell last.
Run: blender.exe -b --factory-startup --python designs/HEBarrage.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def build():
    def he(prefix, s):
        return L.shell(prefix, "fieldgrey", "yellow", case=False, scale=s)

    L.dive_scene(he, [(0.85, -0.05, 1.0, 0.85), (-0.05, 0.85, 1.1, 0.85), (0.3, 0.3, 2.3, 1.6)])
    return L.default_camera()


L.run("HEBarrage", build)
