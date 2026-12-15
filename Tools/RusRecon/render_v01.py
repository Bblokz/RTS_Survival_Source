"""Soviet recon plane concepts, round v01.
  blender -b --python render_v01.py -- preview|full A B C ...
Writes Concepts/v01/raw/<ID>_{main,side,top,far}.png
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

import recon_kit as R  # noqa: E402
import designs  # noqa: E402
import vtol_kit as K  # noqa: E402

OUT = os.path.join(os.path.dirname(HERE), 'Concepts', 'v01')
FLY = 7.0          # height above the sand for the airborne shots


def run(mode, cid):
    d = designs.DESIGNS[cid]
    R.reset()
    cparts, mparts = d['fn']()
    R.build('Body_' + cid, [cparts], mirror=False)
    R.build('Side_' + cid, [mparts], mirror=True)
    ground = R.scene(-FLY)
    span = d['span']
    centre = Vector((0, 0, -FLY * 0.45))
    cam_main = K.rts_cam(centre, span * 2.35, lens=50, pitch=48, yaw=-138)
    if mode == 'preview':
        R.render(os.path.join(OUT, 'prev', cid + '_main.png'), cam_main, (960, 800), 16)
        return
    R.render(os.path.join(OUT, 'raw', cid + '_main.png'), cam_main, (1200, 1000), 80)
    cam_far = K.rts_cam(Vector((0, 0, 0)), 150, lens=50, pitch=55, yaw=-140, name='CamFar')
    R.render(os.path.join(OUT, 'raw', cid + '_far.png'), cam_far, (1280, 720), 40)
    ground.hide_render = True
    side = K.camera('CamSide', Vector((-0.5, -80, 0.6)), Vector((-0.5, 0, 0.6)), ortho=max(15.0, span * 0.78))
    R.render(os.path.join(OUT, 'raw', cid + '_side.png'), side, (700, 300), 48)
    top = K.camera('CamTop', Vector((-0.6, 0, 80)), Vector((-0.6, 0, 0)), ortho=span * 1.08)
    top.rotation_euler = (0, 0, math.radians(-90))
    R.render(os.path.join(OUT, 'raw', cid + '_top.png'), top, (700, 420), 48)


if __name__ == '__main__':
    argv = sys.argv[sys.argv.index('--') + 1:]
    for cid in argv[1:]:
        run(argv[0], cid)
