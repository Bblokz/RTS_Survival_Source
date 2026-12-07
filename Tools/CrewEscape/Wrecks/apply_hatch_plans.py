"""Headless Unreal (-run=pythonscript -nullrhi): writes CrewHatch_* sockets from plan files onto their static meshes.

Do not run this directly; use run_apply.sh, which sets:
  CEW_MODE   apply | verify | verify_then_apply
  CEW_PLANS  ';'-separated plan file paths (Saved/CrewEscape/Wrecks/plans/<MeshName>.json)
  CEW_REPORT path of the JSON report to write
  CEW_PRE_VERIFY optional ';'-separated plan files to verify before the mode runs (persistence proofs)

Per mesh (mesh path looked up by plan name in Saved/CrewEscape/Wrecks/inventory.json):
  verify: compares the mesh's CrewHatch_* sockets with the plan (name, location 0.05 cm, rotation 0.05 deg).
  apply : idempotent. Updates CrewHatch_* sockets that exist, adds missing ones, removes CrewHatch_* sockets that
          are not in the plan. Other sockets (T_0, Exp1, EngineFire, ...) are never touched. When nothing differs the
          mesh is not saved. Otherwise the .uasset is backed up once to Saved/CrewEscape/Wrecks/backup/, saved, and
          the save is confirmed by the file's modification time (a package held by another process fails silently).
"""
import json
import os
import shutil
import time
import traceback

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
PROJECT_CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
PREFIX = 'CrewHatch_'
LOC_TOL = 0.05
ROT_TOL = 0.05


def log(msg):
    unreal.log('CEW_APPLY ' + msg)


def mesh_paths_by_name():
    paths = {}
    inventory = ROOT + 'inventory.json'
    if os.path.exists(inventory):
        for mesh in json.load(open(inventory))['unique_meshes']:
            paths[mesh['name']] = mesh['static_mesh']
    return paths


def package_file(object_path):
    package = object_path.split('.')[0]
    if not package.startswith('/Game/'):
        raise ValueError('not a /Game asset: ' + object_path)
    return PROJECT_CONTENT + package[len('/Game/'):] + '.uasset'


def socket_state(socket):
    loc = socket.get_editor_property('relative_location')
    rot = socket.get_editor_property('relative_rotation')
    scale = socket.get_editor_property('relative_scale')
    return {'name': str(socket.get_editor_property('socket_name')), 'tag': str(socket.get_editor_property('tag')),
            'location': [loc.x, loc.y, loc.z], 'rotation': [rot.pitch, rot.yaw, rot.roll],
            'scale': [scale.x, scale.y, scale.z]}


def all_sockets(mesh):
    # StaticMesh.Sockets is protected in Python; untagged sockets are listed by the empty tag.
    return list(mesh.get_sockets_by_tag(''))


def angle_diff(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def matches(state, entry):
    return (all(abs(state['location'][i] - entry['location'][i]) <= LOC_TOL for i in range(3)) and
            all(angle_diff(state['rotation'][i], entry['rotation'][i]) <= ROT_TOL for i in range(3)) and
            all(abs(s - 1.0) <= 1e-4 for s in state['scale']))


def mesh_summary(mesh):
    box = mesh.get_bounding_box()
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    return {'lod0_vertices': subsystem.get_number_verts(mesh, 0), 'lods': subsystem.get_lod_count(mesh),
            'bbox': [round(c, 3) for c in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)],
            'other_sockets': sorted(socket_state(s)['name'] for s in all_sockets(mesh)
                                    if not socket_state(s)['name'].startswith(PREFIX))}


def verify(mesh, plan):
    current = {s['name']: s for s in (socket_state(x) for x in all_sockets(mesh)) if s['name'].startswith(PREFIX)}
    planned = {e['socket_name']: e for e in plan}
    return {'missing': sorted(set(planned) - set(current)), 'extra': sorted(set(current) - set(planned)),
            'mismatch': sorted(n for n in set(planned) & set(current) if not matches(current[n], planned[n])),
            'present': sorted(current)}


def set_socket(socket, entry):
    loc = entry['location']
    pitch, yaw, roll = entry['rotation']
    socket.set_editor_property('socket_name', unreal.Name(entry['socket_name']))
    socket.set_editor_property('relative_location', unreal.Vector(loc[0], loc[1], loc[2]))
    socket.set_editor_property('relative_rotation', unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
    socket.set_editor_property('relative_scale', unreal.Vector(1.0, 1.0, 1.0))
    socket.set_editor_property('tag', '')


def apply(mesh, plan, object_path):
    result = {'updated': [], 'added': [], 'removed': [], 'saved': False}
    check = verify(mesh, plan)
    if not (check['missing'] or check['extra'] or check['mismatch']):
        result['status'] = 'unchanged'
        return result
    mesh.modify()
    by_name = {socket_state(s)['name']: s for s in all_sockets(mesh)}
    for entry in plan:
        socket = by_name.get(entry['socket_name'])
        if socket is not None:
            if entry['socket_name'] in check['mismatch']:
                socket.modify()
                set_socket(socket, entry)
                result['updated'].append(entry['socket_name'])
            continue
        socket = unreal.new_object(unreal.StaticMeshSocket, outer=mesh)
        set_socket(socket, entry)
        mesh.add_socket(socket)
        result['added'].append(entry['socket_name'])
    for name in check['extra']:
        mesh.remove_socket(by_name[name])
        result['removed'].append(name)
    after = verify(mesh, plan)
    result['in_memory_check'] = after
    if after['missing'] or after['extra'] or after['mismatch']:
        result['status'] = 'in_memory_mismatch'
        return result
    path = package_file(object_path)
    backup_dir = ROOT + 'backup/'
    os.makedirs(backup_dir, exist_ok=True)
    backup = backup_dir + os.path.basename(path)
    if not os.path.exists(backup):
        shutil.copy2(path, backup)
    before_mtime = os.path.getmtime(path)
    time.sleep(1.1)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    after_mtime = os.path.getmtime(path)
    result['save_returned'] = bool(saved)
    result['mtime_before'] = before_mtime
    result['mtime_after'] = after_mtime
    result['saved'] = bool(saved) and after_mtime > before_mtime
    result['status'] = 'saved' if result['saved'] else 'SAVE_NOT_CONFIRMED'
    return result


def main():
    mode = os.environ.get('CEW_MODE', 'verify')
    plan_files = [p for p in os.environ.get('CEW_PLANS', '').split(';') if p]
    report_path = os.environ.get('CEW_REPORT', ROOT + 'apply_report.json')
    paths = mesh_paths_by_name()
    report = {'mode': mode, 'meshes': {}, 'pre_verify': {}}
    # Optional: verify other plan files first (e.g. the state a previous process saved), before applying.
    for plan_file in [p for p in os.environ.get('CEW_PRE_VERIFY', '').split(';') if p]:
        name = os.path.splitext(os.path.basename(plan_file))[0]
        mesh = unreal.load_asset(paths[name].split('.')[0])
        report['pre_verify'][name] = {'plan_file': plan_file, 'verify': verify(mesh, json.load(open(plan_file))),
                                      'summary': mesh_summary(mesh)}
        log('PRE_VERIFY %s %s' % (name, json.dumps(report['pre_verify'][name]['verify'])))
    for plan_file in plan_files:
        name = os.path.splitext(os.path.basename(plan_file))[0]
        entry = {'plan_file': plan_file}
        report['meshes'][name] = entry
        try:
            plan = json.load(open(plan_file))
            object_path = paths[name]
            entry['static_mesh'] = object_path
            mesh = unreal.load_asset(object_path.split('.')[0])
            entry['before'] = mesh_summary(mesh)
            entry['sockets_before'] = [socket_state(s) for s in all_sockets(mesh)]
            if mode in ('verify', 'verify_then_apply'):
                entry['verify'] = verify(mesh, plan)
            if mode in ('apply', 'verify_then_apply'):
                entry['apply'] = apply(mesh, plan, object_path)
                entry['after'] = mesh_summary(mesh)
                entry['sockets_after'] = [socket_state(s) for s in all_sockets(mesh)]
            log('%s %s %s' % (name, json.dumps(entry.get('verify')), json.dumps(
                {k: v for k, v in entry.get('apply', {}).items() if k != 'in_memory_check'})))
        except Exception:
            entry['error'] = traceback.format_exc()
            log('%s ERROR %s' % (name, entry['error']))
        with open(report_path, 'w') as handle:  # after every mesh: a crash mid-run keeps the finished entries
            json.dump(report, handle, indent=1)
    with open(report_path, 'w') as handle:
        json.dump(report, handle, indent=1)
    log('DONE mode=%s meshes=%d report=%s' % (mode, len(plan_files), report_path))


main()
