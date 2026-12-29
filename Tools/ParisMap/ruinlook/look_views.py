"""Fixed views for the ruin look: line 1 "x,y,z,pitch,yaw;..." for -PerfProbeViews, line 2 the names. LOOK_VIEWS="a1 b1" keeps only these."""
import math
import os


def cam(name, x, y, arm, pitch=60.0, yaw=-90.0, z=0.0):
    p, w = math.radians(pitch), math.radians(yaw)
    return name, x - arm * math.cos(p) * math.cos(w), y - arm * math.cos(p) * math.sin(w), z + arm * math.sin(p), -pitch, yaw


VIEWS = [cam('a1_street_52m', -13800, 19000, 5200), cam('a2_street_30m', -13800, 19000, 3000), cam('a3_street_18m', -14600, 19000, 1800, 50, -90, 300),
         cam('a4_street_shade', -13800, 19000, 3000, 55, 90), cam('b1_kleber_30m', 11000, -10500, 3000), cam('b2_kleber_north', 11000, -10500, 3000, 50, 0),
         cam('b3_kleber_south', 11000, -10500, 3000, 50, 180), cam('c1_roofs_52m', 19500, -2400, 5200), cam('c2_yards_30m', 19500, -2400, 3000),
         cam('c3_yards_18m', 14938, -13406, 1800, 50, -90, 200), cam('c4_yards_30m', -17722, -19079, 3000),
         cam('d1_arc', 13800, 3200, 4600, 55), cam('d2_invalides', -14000, 8000, 4600, 55), cam('d3_orsay', -6900, 16400, 4200, 55), cam('d4_ecole', -20000, -2300, 4600, 50, 180),
         cam('e1_quay', -800, 12600, 3600, 50, 180), cam('e2_birhakeim', -3850, -20000, 4600, 50), cam('w1_widest', -11000, 20000, 5200, 52, -90)]
if __name__ == '__main__':
    only = os.environ.get('LOOK_VIEWS', '').split()
    v = [c for c in VIEWS if not only or c[0].split('_')[0] in only]
    print(';'.join('%.0f,%.0f,%.0f,%.1f,%.1f' % c[1:] for c in v))
    print(' '.join(c[0] for c in v))
