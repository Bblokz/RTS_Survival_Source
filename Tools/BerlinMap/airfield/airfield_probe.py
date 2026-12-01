"""Read-only probe of the AIRPAD_Pad_* area on Ger_Berlin for the airfield cleanup (2026-12-01): every actor with its
world bounds box (no ISM owners), every instanced-mesh instance with its bounds, decals, and a landscape height grid.
Writes Saved/BerlinAirfield/probe.json. Run in a -nullrhi pythonscript commandlet (load_map, never saves)."""
import json
import math
import os
import unreal

MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAirfield/probe.json'
HALF = 9000.0   # probe square half size round the pad centroid, cm
GRID = 200.0

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
pads = [a for a in actors if a.get_actor_label().startswith('AIRPAD_Pad_')]
cx = sum(a.get_actor_location().x for a in pads) / len(pads)
cy = sum(a.get_actor_location().y for a in pads) / len(pads)
out = {'centre': [cx, cy], 'half': HALF, 'pads': [], 'actors': [], 'instances': [], 'heights': []}


def inside(x, y):
    return abs(x - cx) <= HALF and abs(y - cy) <= HALF


for a in actors:
    label = a.get_actor_label()
    cls = a.get_class().get_name()
    loc = a.get_actor_location()
    isms = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
    if isms:
        for comp in isms:
            mesh = comp.static_mesh
            if mesh is None:
                continue
            bb = mesh.get_bounding_box()
            for i in range(comp.get_instance_count()):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                if not inside(p.x, p.y):
                    continue
                s = t.scale3d
                r = max(abs(bb.max.x - bb.min.x) * abs(s.x), abs(bb.max.y - bb.min.y) * abs(s.y)) * 0.5
                out['instances'].append({'owner': label, 'comp': comp.get_name(), 'mesh': mesh.get_name(), 'i': i,
                                         'x': round(p.x), 'y': round(p.y), 'z': round(p.z), 'r': round(r),
                                         'yaw': round(t.rotation.rotator().yaw, 1)})
        continue
    if not inside(loc.x, loc.y):
        continue
    origin, extent = a.get_actor_bounds(False)
    entry = {'label': label, 'class': cls, 'x': round(loc.x), 'y': round(loc.y), 'z': round(loc.z),
             'yaw': round(a.get_actor_rotation().yaw, 1), 'folder': str(a.get_folder_path()),
             'bx': round(origin.x), 'by': round(origin.y), 'ex': round(extent.x), 'ey': round(extent.y),
             'ez': round(extent.z)}
    if cls == 'DecalActor':
        dc = a.decal
        mat = dc.get_decal_material()
        entry['mat'] = mat.get_name() if mat else None
        entry['size'] = [round(v) for v in (dc.decal_size.x, dc.decal_size.y, dc.decal_size.z)]
        entry['scale'] = [round(v, 2) for v in (a.get_actor_scale3d().x, a.get_actor_scale3d().y, a.get_actor_scale3d().z)]
    if label.startswith('AIRPAD_'):
        out['pads'].append(entry)
    out['actors'].append(entry)

n = int(2 * HALF / GRID) + 1
for j in range(n):
    row = []
    for i in range(n):
        x, y = cx - HALF + i * GRID, cy - HALF + j * GRID
        z = None
        for hit in unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                         unreal.DrawDebugTrace.NONE, True) or []:
            t = hit.to_tuple()
            if t[9] and 'Landscape' in t[9].get_class().get_name():
                z = round(t[4].z)
                break
        row.append(z)
    out['heights'].append(row)

os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w').write(json.dumps(out))
unreal.log('AIRFIELD_PROBE actors=%d instances=%d' % (len(out['actors']), len(out['instances'])))
