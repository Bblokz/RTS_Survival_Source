"""Resolves hatch specs (hatch_specs.py, canonical frame) into contract plan files + previews + validation.

python make_plans.py [MeshName ...]     (no names: every spec)
  -> Saved/CrewEscape/Wrecks/plans/<MeshName>.json      [{socket_name, kind, location, rotation}]  (mesh-local)
  -> Saved/CrewEscape/Wrecks/previews/<MeshName>_top.png / _side.png / _rear.png
  -> Saved/CrewEscape/Wrecks/plans/_index.json           per mesh: basis, review tier, validation notes

Canonical frame: the spec's frame_yaw rotates the mesh so its front faces +X (canonical = Rz(frame_yaw) * local).
Turret wreck meshes are modelled knocked askew, so their frame_yaw is usually not 0.
"""
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geomlib as g  # noqa: E402
import hatch_specs  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
KINDS = ('TurretTop', 'TurretRear', 'HullTop', 'Belly', 'Rear', 'Side', 'Door', 'OpenTop')
EXIT_YAW = {'front': 0.0, 'right': 90.0, 'back': 180.0, 'left': -90.0}
ROOF_KINDS = ('TurretTop', 'HullTop', 'OpenTop')


def rot_z(deg):
    a = math.radians(deg)
    return np.array([[math.cos(a), -math.sin(a), 0.0], [math.sin(a), math.cos(a), 0.0], [0.0, 0.0, 1.0]])


def norm_yaw(deg):
    deg = (deg + 180.0) % 360.0 - 180.0
    return 180.0 if abs(deg + 180.0) < 1e-6 else deg


class MeshFrame:
    def __init__(self, name, spec):
        self.name = name
        self.spec = spec
        self.local_vertices, self.triangles = g.load_geo(name)
        self.frame_yaw = spec.get('frame_yaw', 0.0)
        self.to_canon = rot_z(self.frame_yaw)
        self.vertices = self.local_vertices @ self.to_canon.T
        body = spec.get('body')  # canonical (xmin, xmax, ymin, ymax) of the vehicle body, debris excluded
        v = self.vertices
        if body is None:
            body = (np.percentile(v[:, 0], 1), np.percentile(v[:, 0], 99),
                    np.percentile(v[:, 1], 1), np.percentile(v[:, 1], 99))
        self.body = body
        self._ground = spec.get('ground')

    def ground(self):
        if self._ground is None:
            half = max(abs(self.body[2]), abs(self.body[3]))
            self._ground = g.ground_z(self.vertices, self.triangles, (self.body[0], self.body[1]),
                                      (0.55 * half, half * 1.05), 2.0)
        return self._ground

    def to_local(self, point, yaw):
        local = self.to_canon.T @ np.asarray(point, dtype=np.float64)
        return local, norm_yaw(yaw - self.frame_yaw)


def resolve_socket(frame, item):
    """One spec item -> (canonical point, canonical yaw, note)."""
    kind = item['kind']
    v, t = frame.vertices, frame.triangles
    exit_dir = item.get('exit')
    note = ''
    if 'side' in item:
        side = item['side']
        sign = -1.0 if side == 'left' else 1.0
        x, z = item['x'], item['z']
        if 'inside_y' in item:
            # turret side doors: ray from inside the turret outward, so the first hit is the turret wall itself and
            # not a skirt (Schuerzen) or stowage rail hung outside it
            hit = g.surface_along(v, t, (x, item['inside_y'], z), (0, sign, 0))
        else:
            start_y = item.get('ray_y', sign * 2000.0)  # auto specs start just outside the body (skip masts, debris)
            hit = g.surface_along(v, t, (x, start_y, z), (0, -sign, 0))
        if hit is None:
            raise ValueError('%s: no side surface at x=%s z=%s' % (kind, x, z))
        if item.get('sill') is not None:
            # Door / Side: socket at the sill (bottom edge of the opening). The outer surface is re-cast 10 cm above
            # the sill, so a running board or the floor edge at exactly sill height does not move it
            sill = float(item['sill'])
            if 'inside_y' in item:
                above = g.surface_along(v, t, (x, item['inside_y'], sill + 10.0), (0, sign, 0))
            else:
                above = g.surface_along(v, t, (x, item.get('ray_y', sign * 2000.0), sill + 10.0), (0, -sign, 0))
            if above is not None and abs(above[1] - hit[1]) < 25.0:
                hit = above
            hit = np.array([hit[0], hit[1], sill])
            note = 'sill'
        point = hit + np.array([0.0, sign * item.get('out', 0.0), 0.0])
        exit_dir = exit_dir or side
    elif item.get('x') == 'rear':
        # Rear crawl exit: ground under the rear plate. Rear doors / turret rear hatches: on the rear surface.
        y = item.get('y', 0.0)
        probe_z = item.get('probe_z', frame.ground() + 60.0)
        hit = g.surface_along(v, t, (-3000.0, y, probe_z), (1, 0, 0))
        if hit is None:
            raise ValueError('%s: no rear surface at y=%s z=%s' % (kind, y, probe_z))
        z = frame.ground() if kind == 'Rear' else probe_z
        if item.get('sill') is not None:
            # rear door at the sill: rear surface re-cast 10 cm above it
            z = float(item['sill'])
            above = g.surface_along(v, t, (-3000.0, y, z + 10.0), (1, 0, 0))
            if above is not None and abs(above[0] - hit[0]) < 25.0:
                hit = above
        point = np.array([hit[0] - item.get('out', 0.0), y, z])
        exit_dir = exit_dir or 'back'
    elif kind == 'Belly' and item.get('x') == 'front':
        y = item.get('y', 0.0)
        probe_z = item.get('probe_z', frame.ground() + 60.0)
        hit = g.surface_along(v, t, (3000.0, y, probe_z), (-1, 0, 0))
        point = np.array([hit[0] - item.get('in', 60.0), y, frame.ground()])
        exit_dir = exit_dir or 'front'
    else:
        x, y = item['at']
        z = item.get('z', 'roof')
        if z == 'roof':
            top = g.top_z(v, t, x, y, below=item.get('below'))
            if top is None:
                raise ValueError('%s: nothing under (%s, %s)' % (kind, x, y))
            z = top
            note = 'z from roof ray'
        elif z == 'ground':
            z = frame.ground()
        point = np.array([x, y, z + item.get('lift', 0.0)])
        if exit_dir is None:
            if kind == 'Belly':
                exit_dir = 'front'
            elif kind == 'Rear':
                exit_dir = 'back'
            else:
                exit_dir = 'left' if y < 0 else 'right'
    yaw = EXIT_YAW[exit_dir] if isinstance(exit_dir, str) else float(exit_dir)
    return point, yaw, note


def build_plan(name, spec):
    frame = MeshFrame(name, spec)
    counters = {}
    plan = []
    canon_sockets = []
    for item in spec['sockets']:
        point, yaw, _ = resolve_socket(frame, item)
        kind = item['kind']
        index = counters.get(kind, 0)
        counters[kind] = index + 1
        local, local_yaw = frame.to_local(point, yaw)
        entry = {'socket_name': 'CrewHatch_%s_%d' % (kind, index), 'kind': kind,
                 'location': [round(float(c), 2) for c in local],
                 'rotation': [0.0, round(local_yaw, 2), 0.0]}
        plan.append(entry)
        canon_sockets.append(dict(entry, location=[float(c) for c in point], rotation=[0.0, yaw, 0.0]))
    return frame, plan, canon_sockets


def validate(frame, plan, spec):
    """Contract checks. Returns a list of problems (empty = pass)."""
    problems = []
    names = [p['socket_name'] for p in plan]
    if len(set(names)) != len(names):
        problems.append('duplicate socket names')
    by_kind = {}
    for p in plan:
        if p['kind'] not in KINDS:
            problems.append('unknown kind ' + p['kind'])
        if not p['socket_name'].startswith('CrewHatch_%s_' % p['kind']):
            problems.append('name/kind mismatch ' + p['socket_name'])
        by_kind.setdefault(p['kind'], []).append(int(p['socket_name'].rsplit('_', 1)[1]))
        if abs(p['rotation'][0]) > 1e-6 or abs(p['rotation'][2]) > 1e-6:
            problems.append('pitch/roll not zero on ' + p['socket_name'])
    for kind, numbers in by_kind.items():
        if sorted(numbers) != list(range(len(numbers))):
            problems.append('non-contiguous numbering for ' + kind)
    v, t = frame.local_vertices, frame.triangles
    centre = frame.to_canon.T @ np.array([(frame.body[0] + frame.body[1]) / 2, (frame.body[2] + frame.body[3]) / 2, 0])
    for p in plan:
        loc = np.array(p['location'])
        yaw = math.radians(p['rotation'][1])
        direction = np.array([math.cos(yaw), math.sin(yaw), 0.0])
        outward = loc[:2] - centre[:2]
        if p['kind'] in ('Belly',):
            pass  # crawls forward from under the hull: checked against the vehicle front in the canonical frame
        elif np.linalg.norm(outward) > 15 and np.dot(outward, direction[:2]) < -0.17 * np.linalg.norm(outward):
            # more than ~100 deg away from the outward direction (perpendicular exits from centre hatches are fine)
            problems.append('%s: X points towards the centre' % p['socket_name'])
        if p['kind'] in ROOF_KINDS + ('TurretRear', 'Side', 'Door'):
            # the first metre along X (slightly raised) should not run into a wall higher than the soldier
            start = loc + np.array([0, 0, 35.0]) + direction * 8.0
            hit = g.raycast(v, t, start, direction)
            if hit is not None and hit < 60.0:
                problems.append('%s: geometry %.0f cm ahead along X' % (p['socket_name'], hit))
        if p['kind'] in ('Rear', 'Belly'):
            # crawl exits: a low ray (20 cm up) along X must stay clear for 70 cm (fuel drums, dropped barrels, debris)
            start = loc + np.array([0, 0, 20.0]) + direction * (5.0 if p['kind'] == 'Rear' else 0.0)
            hit = g.raycast(v, t, start, direction)
            if p['kind'] == 'Belly':
                # under the hull: only the stretch beyond the hull front counts
                front = frame.to_canon.T @ np.array([frame.body[1], 0, 0])
                ahead = max(0.0, float(np.dot(front[:2] - loc[:2], direction[:2])))
                if hit is not None and hit > ahead + 2.0 and hit < ahead + 70.0:
                    problems.append('%s: crawl path blocked %.0f cm past the hull front' % (p['socket_name'], hit - ahead))
            elif hit is not None and hit < 70.0:
                # the wreck's own lower hull (inside the body box) is crawled out from under; only parts behind the
                # body box (fuel drums, dropped racks, debris) block the exit
                back = frame.to_canon.T @ np.array([frame.body[0], 0, 0])
                past_box = float(np.dot((start + direction * hit)[:2] - back[:2], direction[:2]))
                if past_box > 5.0:
                    problems.append('%s: crawl path blocked %.0f cm ahead' % (p['socket_name'], hit))
    role = spec.get('role')
    kinds = set(by_kind)
    if role == 'turret' and not kinds & {'TurretTop'}:
        problems.append('turret without TurretTop')
    if role == 'open_turret' and not kinds & {'OpenTop'}:
        problems.append('open turret without OpenTop')
    if role == 'tracked_hull' and not kinds & {'Belly', 'Rear'}:
        problems.append('tracked hull without Belly or Rear')
    return problems


def all_specs(names=None):
    """Manual specs (hatch_specs.SPECS) win; every other crew-leavable mesh gets an automatic spec."""
    import auto_specs
    inventory = json.load(open(ROOT + 'inventory.json'))
    meshes = {m['name']: m for m in inventory['unique_meshes'] if m['crew_leavable']}
    wanted = names or sorted(meshes)
    specs = {}
    for name in wanted:
        if name in hatch_specs.SPECS:
            specs[name] = dict(hatch_specs.SPECS[name])
            continue
        if name not in meshes:
            raise KeyError('not a crew-leavable mesh in inventory.json: ' + name)
        spec = auto_specs.auto_spec(name, meshes[name])
        if spec is not None and name in hatch_specs.PATCHES:
            patch = hatch_specs.PATCHES[name]
            spec['sockets'] = [i for i in spec['sockets'] if i['kind'] not in patch.get('replace', [])] + [
                dict(i) for i in patch.get('add', [])]
            for item in spec['sockets']:
                item.update(patch.get('modify', {}).get(item['kind'], {}))
            spec['basis'] += ' | ' + patch['basis']
            spec['review'] = 'full'
            spec['flag'] = None
        if spec is not None:
            specs[name] = spec
    return specs


def run(names=None, render=True):
    os.makedirs(ROOT + 'plans', exist_ok=True)
    os.makedirs(ROOT + 'previews', exist_ok=True)
    index_path = ROOT + 'plans/_index.json'
    index = json.load(open(index_path)) if os.path.exists(index_path) else {}
    specs = all_specs(names)
    for name in sorted(specs):
        spec = specs[name]
        try:
            frame, plan, canon = build_plan(name, spec)
        except Exception as exc:
            index[name] = {'static_mesh': spec.get('static_mesh'), 'error': repr(exc), 'basis': spec.get('basis')}
            print('%-50s ERROR %r' % (name, exc))
            continue
        problems = validate(frame, plan, spec)
        with open(ROOT + 'plans/%s.json' % name, 'w') as handle:
            json.dump(plan, handle, indent=1)
        marks = spec.get('marks', [])
        if not render:
            index[name] = {'static_mesh': spec.get('static_mesh'), 'role': spec.get('role'),
                           'family': spec.get('family'), 'frame_yaw': frame.frame_yaw, 'basis': spec.get('basis'),
                           'review': spec.get('review'), 'flag': spec.get('flag'), 'problems': problems,
                           'sockets': len(plan)}
            print('%-50s %2d sockets  %s' % (name, len(plan), '; '.join(problems) if problems else 'ok'))
            continue
        g.render_views(frame.local_vertices, frame.triangles, plan, name, ROOT + 'previews/' + name,
                       extra_marks=marks, window=spec.get('window'))
        if spec.get('frame_yaw'):
            g.render_views(frame.vertices, frame.triangles, canon, name + ' (canonical, front=+X)',
                           ROOT + 'previews/' + name + '_canon', window=spec.get('window_canon'))
        index[name] = {'static_mesh': spec.get('static_mesh'), 'role': spec.get('role'),
                       'family': spec.get('family'), 'frame_yaw': frame.frame_yaw, 'ground_z': round(frame.ground(), 2) if any(
                           s['kind'] in ('Belly', 'Rear') for s in plan) else None,
                       'basis': spec.get('basis'), 'review': spec.get('review'), 'flag': spec.get('flag'),
                       'problems': problems, 'sockets': len(plan)}
        print('%-50s %2d sockets  %s' % (name, len(plan), '; '.join(problems) if problems else 'ok'))
    with open(index_path, 'w') as handle:
        json.dump(index, handle, indent=1, sort_keys=True)


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    run(args or None, render='--no-render' not in sys.argv)
