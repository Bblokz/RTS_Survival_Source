"""How far the landscape stands above or below the ramp decks, by distance from the parapet. python check_ramps.py [gen folder]"""
import array, json, math, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import esc_line as E
d = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/%s/' % (sys.argv[1] if len(sys.argv) > 1 else 'gen')
l = json.load(open(d + 'Ger_Warschau_layout.json'))['landscape']
H = array.array('H', open(d + 'Ger_Warschau_height.raw', 'rb').read())
def z(x, y):
    fx, fy = (x - l['corner'][0]) / l['quad_cm'], (y - l['corner'][1]) / l['quad_cm']
    i, j = int(fx), int(fy)
    t, u = fx - i, fy - j
    h = lambda a, b: (H[b * l['verts_x'] + a] - 32768) * 100 / 128
    return h(i, j) * (1 - t) * (1 - u) + h(i + 1, j) * t * (1 - u) + h(i, j + 1) * (1 - t) * u + h(i + 1, j + 1) * t * u
for r, R in E.ramps().items():
    print(r, 'width', R['width'], 'length', round(R['length']))
    for side in (-1, 1):
        for inn in (0, 30, 60, 100, 150, 200, 400):
            e = []
            for k in range(0, int(R['length']), 50):
                x, y, a = E.ramp_at(r, k)
                o = side * (R['width'] / 2 - inn)
                e.append((z(x - math.sin(a) * o, y + math.cos(a) * o) - E.ramp_height(r, k) - 2, k))
            print('  side %2d, %3d cm in: above deck max %4.0f at %d, points above %3d of %d, lowest %.0f' % (side, inn, *max(e), sum(v[0] > 0 for v in e), len(e), min(e)[0]))
