"""How a Warsaw house comes down: it sinks completely, its remnant (low broken walls, rubble, pieces of its own roof) stays.

Used by war_kit_build.py, war_death_build.py and war_headless_test.py (set "look"). Run directly it is the check in numbers:
  python war_death.py     per house: highest point after the sink (must be below the ground), remnant against the plot, dust points
Order: 0 s the house starts to sink and a burst comes out of it; 0.1 s dust from points all round the walls, up to half the height;
0.35 s the remnant appears inside the walls, which then sink away from it; bursts go on until the house is under and is removed.
Berlin sinks 1.2-2.6 m/s and keeps 35-65 % of an open ruin. Here most houses have a roof, and a sinking house keeps its top: so all of it goes.
"""
import json
import math

BUILD_INFO = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawTenements/build_info.json'
DUSTY = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Dusty'       # dark dust, no stones, about 5 s
MAX_SCALE = 1.07                         # largest actor scale place.py uses; the sink is in world cm
SPEED = 480.0                            # cm/s
RING_OUT, RING_STEP = 60.0, 520.0        # dust points: distance from the walls, spacing
DUST_SHARE = 1                           # every n-th point only; chosen by war_fall_test.py cost


def death(info):
    """info: a row of build_info.json. Plain numbers; see assign(). x = depth (front +), y = width, as in Unreal."""
    top, hx, hy = info['bounds'][5], info['d'] * 50.0, info['w'] * 50.0
    tilt = (3.0, 6.0)
    lift = math.hypot(hx, hy) * math.sin(math.radians(tilt[1]))                      # the tilt raises one corner by this much
    sink = round((top + lift) * MAX_SCALE + 60)
    time = round(max(2.4, sink / SPEED), 1)
    points = []
    levels = [0.0] + [z for z in (380.0, 760.0) if z <= top * 0.5]
    for n, z in enumerate(levels):
        a, b = hx + RING_OUT, hy + RING_OUT
        count = max(6, round(4 * (a + b) / (RING_STEP * (1 + 0.25 * n))))
        for k in range(count):
            s = (k + 0.5 * (n % 2)) / count * 4 * (a + b)
            for ln, start, step in ((2 * b, (a, -b), (0, 1)), (2 * a, (a, b), (-1, 0)), (2 * b, (-a, b), (0, -1)), (2 * a, (-a, -b), (1, 0))):
                if s <= ln:
                    points.append((round(start[0] + step[0] * s), round(start[1] + step[1] * s), round(z)))
                    break
                s -= ln
    points = points[::DUST_SHARE]
    return dict(top=top, sink=sink, time=time, tilt=tilt, yaw=(1.0, 3.0), after=round((top + lift) * MAX_SCALE - sink), points=points, levels=levels,
                scale=1.25, ring_scale=1.0, interval=round(max(0.7, time / 5), 2), dust_z=round(min(700.0, top * 0.30)), spread=(round(hx * 0.6), round(hy * 0.6)),
                ring_at=0.10, remnant_after=0.25)


def assign(target, row):
    """Writes the row to a class default object or to a placed house."""
    import unreal
    x = lambda v: unreal.Vector(v, v, v)  # noqa: E731
    spot = lambda p: unreal.Transform(unreal.Vector(*p), unreal.Rotator(), unreal.Vector(1, 1, 1))  # noqa: E731
    for key, value in dict(LeaveRemnant=False, SinkDeltaZ=float(row['sink']), SinkTime=row['time'], SinkMinTilt=row['tilt'][0], SinkMaxTilt=row['tilt'][1],
                           SinkMinYaw=row['yaw'][0], SinkMaxYaw=row['yaw'][1], HeapDustDelay=row['ring_at'], HeapDustLead=row['remnant_after'],
                           DustPulseInterval=row['interval'], DustSpreadX=float(row['spread'][0]), DustSpreadY=float(row['spread'][1]),
                           DeathVfxOffset=unreal.Vector(0, 0, row['dust_z']), DeathDustScale=x(row['scale']), DeathHeapDustScale=x(row['ring_scale']), DeathDustSpeed=1.0,
                           DeathDustVfx=unreal.load_asset(DUSTY), DeathHeapsLarge=[spot((0, 0, 0))], DeathHeapsSmall=[spot(p) for p in row['points']]).items():
        target.set_editor_property(key, value)


def pieces():
    return json.load(open(BUILD_INFO))


def houses():
    return {s['id']: s for s in pieces().values() if s['type'] == 'ruin'}


if __name__ == '__main__':
    INFO, bad = pieces(), []
    for key, s in sorted(houses().items()):
        r, m = death(s), INFO['SM_WAR_' + s['remnant']]
        f = INFO[s['foot']]['bounds']
        b = m['bounds']
        out = max(b[3] - s['d'] * 50, -b[0] - s['d'] * 50, b[4] - s['w'] * 50, -b[1] - s['w'] * 50)          # how far the remnant leaves the plot
        front = b[3] - s['d'] * 50
        note = [n for n, wrong in (('above ground', r['after'] >= 0), ('front spill over the apron', b[3] > f[3] + 1), ('late', r['ring_at'] + .4 > r['time'] * .35), ('remnant taller than the house', b[5] > r['top'])) if wrong]
        bad += [key] if note else []
        print('%-6s top %5.0f  sinks %5.0f in %.1f s  highest point after %4d cm  remnant %-20s %3.0f cm high, %2.0f cm past the plot, front %2.0f  dust %2d points up to %3.0f cm  %s' % (
            key, r['top'], r['sink'], r['time'], r['after'], s['remnant'], b[5], out, front, len(r['points']), r['levels'][-1], ', '.join(note) or 'ok'))
    print('%d houses, %d remnants, wrong: %s' % (len(houses()), sum(s['type'] == 'remnant' for s in INFO.values()), bad))
