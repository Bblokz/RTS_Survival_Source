"""Compose Soviet recon v01 sheets (system Python + PIL). python compose_v01.py
Writes Concepts/v01/<ID>_<Name>.png (1920x1080) and RusRecon_v01_overview.png."""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
V01 = os.path.join(os.path.dirname(HERE), 'Concepts', 'v01')
RAW = os.path.join(V01, 'raw')
F = r'C:/Windows/Fonts/'


class _Stub:
    pass


# the design texts live in designs.py, which imports bpy via recon_kit: read them without Blender
sys.modules['recon_kit'] = _Stub()
sys.modules['recon_kit'].Part = object
sys.modules['mathutils'] = _Stub()
sys.modules['mathutils'].Vector = tuple
sys.path.insert(0, HERE)
import designs  # noqa: E402

BG, INK, SUB, ACC = (24, 20, 18), (236, 230, 220), (180, 170, 156), (240, 170, 80)


def font(n, s):
    return ImageFont.truetype(F + n, s)


def fit(im, w, h):
    r = min(w / im.width, h / im.height)
    return im.resize((int(im.width * r), int(im.height * r)), Image.LANCZOS)


def sheet(cid):
    d = designs.DESIGNS[cid]
    S = Image.new('RGB', (1920, 1080), BG)
    g = ImageDraw.Draw(S)
    g.text((24, 16), cid, font=font('segoeuib.ttf', 40), fill=INK)
    g.text((72, 16), d['name'], font=font('segoeuib.ttf', 40), fill=INK)
    g.text((72 + g.textlength(d['name'], font=font('segoeuib.ttf', 40)) + 20, 30), '-  ' + d['sub'],
           font=font('segoeui.ttf', 26), fill=SUB)
    g.text((1500, 30), 'Soviet recon plane  ·  round v01', font=font('segoeui.ttf', 22), fill=SUB)
    main = fit(Image.open(os.path.join(RAW, cid + '_main.png')), 1200, 1000)
    S.paste(main.crop((0, 0, 1200, 850)), (0, 72))
    g.rectangle((0, 922, 1200, 1080), fill=(30, 25, 22))
    g.text((20, 932), 'In flight, RTS view (props shown as a faint blur disc)', font=font('segoeuib.ttf', 21), fill=ACC)
    for i, t in enumerate(d['text']):
        g.text((20, 966 + i * 30), t, font=font('segoeui.ttf', 20), fill=INK)
    for key, label, y, h in (('side', 'Side view', 76, 270), ('top', 'Top view (nose up)', 380, 360),
                             ('far', 'Game camera distance (approx.)', 772, 290)):
        g.text((1212, y), label, font=font('segoeuib.ttf', 19), fill=INK)
        im = Image.open(os.path.join(RAW, '%s_%s.png' % (cid, key)))
        if key == 'far':
            im = im.crop((290, 160, 990, 560))
        S.paste(fit(im, 700, h - 30), (1212, y + 28))
    out = os.path.join(V01, '%s_%s.png' % (cid, d['name'].replace('-', '')))
    S.save(out)
    return out


def overview():
    S = Image.new('RGB', (1920, 1110), BG)
    g = ImageDraw.Draw(S)
    g.text((24, 14), 'Soviet recon plane - six designs (round v01): pick one to refine', font=font('segoeuib.ttf', 32),
           fill=INK)
    for i, cid in enumerate('ABCDEF'):
        d = designs.DESIGNS[cid]
        im = Image.open(os.path.join(RAW, cid + '_main.png'))
        im = im.crop((100, 60, 1100, 900)).resize((620, 520), Image.LANCZOS)
        x, y = 16 + (i % 3) * 634, 70 + (i // 3) * 520
        S.paste(im, (x, y))
        g.rectangle((x, y, x + 620, y + 40), fill=(24, 20, 18))
        g.text((x + 10, y + 4), '%s  %s' % (cid, d['name']), font=font('segoeuib.ttf', 24), fill=INK)
        g.text((x + 20 + g.textlength('%s  %s' % (cid, d['name']), font=font('segoeuib.ttf', 24)), y + 10),
               d['sub'], font=font('segoeui.ttf', 18), fill=SUB)
    S.save(os.path.join(V01, 'RusRecon_v01_overview.png'))


if __name__ == '__main__':
    for c in 'ABCDEF':
        print(sheet(c))
    overview()
