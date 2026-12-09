"""Turns the textures ue_export_trench_icon_sources.py wrote into real 8-bit PNGs: the export writes Radiance HDR
data under a .png name. Runs BarrageIcons/designs/mesh/convert_hdr_textures.py with its folder replaced by
Saved/TrenchPositionIcons/src. Files that already are PNGs are left alone.

  python convert_trench_icon_textures.py
"""
import os
import re

SRC = 'D:/UE5Projects/RTS_Survival/Saved/TrenchPositionIcons/src'
HERE = os.path.dirname(os.path.abspath(__file__))
CONVERTER = os.path.join(HERE, '..', 'BarrageIcons', 'designs', 'mesh', 'convert_hdr_textures.py')
with open(CONVERTER, encoding='utf-8') as handle:
    source = handle.read()
source, replaced = re.subn(r'^SRC = .*$', 'SRC = %r' % SRC, source, count=1, flags=re.M)
if replaced != 1:
    raise RuntimeError('convert_hdr_textures.py has no SRC line to replace')
exec(compile(source, CONVERTER, 'exec'), {'__name__': '__main__', '__file__': CONVERTER})
