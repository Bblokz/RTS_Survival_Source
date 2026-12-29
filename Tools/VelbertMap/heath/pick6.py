"""Round 6: which of the two new pieces stands where. wall_places*.json -> the same list with new names. South faces keep the plain cap, all others get the pale broken edge."""
import json, math, collections, sys
OUT = 'V:/RR_Velbert/heath/'


def renamed(places):
    out = []
    for p in places:
        if '_Wall_' in p['mesh'] and not p['mesh'].endswith('6'):
            bend = 0
            for k, b in (('Out22', -22.5), ('Out45', -45), ('In22', 22.5), ('In45', 45), ('End', -65)):
                bend = b if k in p['mesh'] else bend
            south = math.sin(math.radians(p['yaw'] + bend / 2))             # 1 = the face looks at the camera; mesh yaw: face normal = yaw + 90
            p = dict(p, mesh=p['mesh'] + ('_r6' if south > 0.62 else '_n6'))
        out.append(p)
    return out


if __name__ == '__main__':
    src, dst = (sys.argv[1:] + ['wall_places.json', 'wall_places6.json'])[:2] if len(sys.argv) > 2 else ('wall_places.json', 'wall_places6.json')
    r = renamed(json.load(open(OUT + src)))
    json.dump(r, open(OUT + dst, 'w'))
    print(len(r), collections.Counter(p['mesh'][-2:] + ' ' + p['kind'] for p in r), 'kinds', len({p['mesh'] for p in r}))
