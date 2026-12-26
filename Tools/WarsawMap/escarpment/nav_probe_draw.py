"""probe.json -> probe.png: green infantry only, yellow light, orange medium, blue all classes; red outlines = actors near; black = walks."""
import json, sys
from PIL import Image, ImageDraw
O = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/escarpment/test/'
D = json.load(open(O + 'probe.json'))
K = 5
ims = []
for n in (sys.argv[1:] or ['North', 'Mid', 'South', 'Mostowa']):
    x0, x1, y0, y1 = D[n]['win']
    im = Image.new('RGB', ((x1 - x0) // K, (y1 - y0) // K), 'white')
    dr = ImageDraw.Draw(im)
    g = D[n]['grid']
    for j in range(len(g['Character'])):
        for i in range(len(g['Character'][0])):
            v = [g[a][j][i] == '1' for a in ('Character', 'LightTank', 'MediumTank', 'HeavyTank')]
            c = (120, 160, 255) if v[3] else (255, 190, 110) if v[2] else (250, 240, 120) if v[1] else (150, 225, 150) if v[0] else (225, 225, 225)
            dr.rectangle([i * 50 // K, j * 50 // K, i * 50 // K + 9, j * 50 // K + 9], fill=c)
    T = lambda p: ((p[0] - x0) / K, (p[1] - y0) / K)
    for q in D[n]['near']:
        a, b = T((q[1] - q[4], q[2] - q[5])), T((q[1] + q[4], q[2] + q[5]))
        dr.rectangle([a, b], outline='red')
        dr.text((max(2, a[0] + 2), max(2, a[1] + 2)), q[0].replace('WAR_', ''), fill='red')
    for w in D['walks']:
        if w['pts']:
            dr.line([T(p) for p in w['pts']], fill='black' if w['agent'] == 'Character' else 'purple', width=2)
    dr.text((5, im.height - 14), n, fill='black')
    ims.append(im)
W = Image.new('RGB', (sum(i.width for i in ims) + 30, max(i.height for i in ims)), 'gray')
x = 0
for i in ims:
    W.paste(i, (x, 0)); x += i.width + 10
W.save(O + 'probe.png'); print(W.size)
