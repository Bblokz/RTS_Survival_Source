"""Writes Saved/Paris/landmarks/placement.json: the four landmarks on their layout places and the skyline round the map.
Run it only after the Blueprints exist: the map importer keeps its grey stand-ins while a class is missing."""
import json
import math
import random
HOME = '/Game/RTS_Survival/Blueprints/Environment/Paris/Landmarks/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/landmarks/placement.json'
RIM = 410.0         # past the landscape (|x| or |y| > 44100) there is no ground to seat on: the horizon plane tucks under z 417
MAIN = {'ecole': ('Ecole', -20900, -2300), 'orsay': ('Orsay', -7300, 16500), 'palais': ('Palais', 8800, 12500),
        'chaillot': ('Chaillot', 8600, -7600)}      # Chaillot's 18 degrees are in the mesh
# The named silhouettes, then a closed edge of house rows with a second line behind it (two rows deep each).
SKY = [('SacreCoeur', 66000, 15000, 0, 1.0), ('NotreDame', -5200, 53500, 0, 1.1), ('Chimneys', 57500, -29500, 0, 1.0), ('Chimneys', -24500, 57000, 200, 0.95),
       ('Factory', -56500, -27000, 12, 1.1), ('Chimneys', -58000, -12500, 170, 1.05), ('Factory', -20500, -56500, 100, 1.0), ('Chimneys', 24000, 57500, 40, 0.9)]


def edge():
    """House rows along the four sides just past the landscape (+-44100), a looser second line about 90 m behind."""
    rng, out = random.Random(77), []
    near = lambda x, y, r: any(math.hypot(x - a, y - b) < r for _, a, b, _, _ in SKY)
    for side in range(4):                                       # north, east, south, west
        for line, (dist, step, keep) in enumerate(((47600, 9000, 0.9), (57500, 9800, 0.8))):
            s = -dist + 1500.0 * line
            while s < dist:
                kind = rng.choice(('MansardRow_A', 'MansardRow_B', 'MansardRow_B', 'Blocks', 'MansardRow_A'))
                d = dist + rng.uniform(-600, 4200)
                d += 2200 if kind == 'Blocks' else 0          # a whole quarter reaches further in
                x, y = ((d, s), (s, d), (-d, s), (s, -d))[side]
                yaw = (0 if side % 2 == 0 else 90) + rng.choice((0, 180)) + rng.uniform(-24, 24)
                if rng.random() < keep and not near(x, y, 10500 if line else 6500) and not (side == 1 and abs(x + 5200) < 4200 and line == 0):
                    out.append((kind, round(x), round(y), round(yaw, 1), round(rng.uniform(0.85, 1.2), 2)))
                s += step * rng.uniform(0.85, 1.2)
    return out


SKY += edge()
# The metal in the two halls, final world positions (the set the Tiger test ran with, Orsay already turned by 180 degrees).
# The terrain package places these pieces; the list is not under "actors", so that nothing stands there twice.
HALL = [('Rails', 110, -1330, 90), ('Rails', -200, -1300, 91), ('Barrels', -600, -1150, 0), ('Ruin1', -420, 1330, 0)]
METAL = '/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_'
metal = []
for field, (cx, cy), turn in (('metal_palais', MAIN['palais'][1:], 0), ('metal_orsay', MAIN['orsay'][1:], 180)):
    k = 1 if turn == 0 else -1
    metal += [{'field': field, 'class': METAL + '%s.Resource_Metal_%s_C' % (n, n), 'at': [cx + k * dx, cy + k * dy], 'yaw': yaw + turn, 'scale': 1, 'ground': True} for n, dx, dy, yaw in HALL]
actors = [dict(label='PAR_LANDMARKS_' + n, **{'class': HOME + 'BP_ParisLmk_%s.BP_ParisLmk_%s_C' % (n, n)}, at=[x, y, 0], yaw=0, scale=1, ground=True, props={})
          for n, x, y in MAIN.values()]
for i, (n, x, y, yaw, s) in enumerate(SKY):
    assert max(abs(x) / 44100, abs(y) / 44100) > 1.0, n
    c = 'BP_ParisLmk_Far_' + n
    actors.append(dict(label='PAR_LANDMARKS_Sky_%02d_%s' % (i, n), **{'class': HOME + c + '.' + c + '_C'}, at=[x, y, RIM], yaw=yaw, scale=s, ground=False, props={}))
json.dump(dict(package='Landmarks', prefix='PAR_LANDMARKS_', actors=actors, hall_metal=metal), open(OUT, 'w'), indent=1)
print(len(actors), 'actors', len(metal), 'metal pieces')
for m in metal:
    print(m['field'], m['class'].rsplit('_', 2)[1], m['at'], m['yaw'])
