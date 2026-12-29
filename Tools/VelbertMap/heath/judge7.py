"""Round 7: sheets and numbers from ue_<tag>/. python -B judge7.py <tag> -> ue_<tag>/s1.jpg (critic 3's edges), s2.jpg (rims, 115 m), s3.jpg (oaks, hole, field 3), numbers.txt"""
import os, subprocess, sys
from PIL import Image, ImageDraw
tag = sys.argv[1]; D = 'V:/RR_Velbert/heath/ue_%s/' % tag; HERE = os.path.dirname(os.path.abspath(__file__)) + '/'
for name, views in dict(s1=('form_hill', 'form_heath', 'border_2', 'border_ravine1', 'ravine1_usual', 'top_r3'), s2=('rim_spur', 'rim2', 'rim_burnt', 'lie1_115m'), s3=('milestone_2', 'oak_road', 'oak_north', 'hole_a', 'rad3_new')).items():
    have = [v for v in views if os.path.exists(D + v + '.png')]
    print(name, 'missing:', [v for v in views if v not in have])
    if not have: continue
    s = Image.new('RGB', (1920, 540 * ((len(have) + 1) // 2)))
    for i, v in enumerate(have):
        im = Image.open(D + v + '.png').convert('RGB').resize((960, 540), 1); ImageDraw.Draw(im).text((8, 6), v, fill='white'); s.paste(im, (960 * (i % 2), 540 * (i // 2)))
    s.save(D + name + '.jpg', quality=93)
out = ''
for c in (['capfall.py', tag, 'placement_r7.json'], ['lip_line6.py', tag, 'placement_r7.json']):
    r = subprocess.run([sys.executable, '-B', HERE + c[0]] + c[1:], capture_output=True, text=True, cwd=HERE); out += '== %s\n%s%s\n' % (c[0], r.stdout, r.stderr[-600:])
open(D + 'numbers.txt', 'w').write(out); print(out)
