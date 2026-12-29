"""Everything of the kit's meshes that the maps and the game rely on. Run before and after an import, then compare:
  ... ue ruins-look --debuggame -- sh ruinlook_cmd.sh mesh_table.py table -nullrhi TABLE_TAG=before        python mesh_table.py before after
Writes Saved/Paris/ruins2/look/mesh_table_<tag>.json"""
import json
import os
import sys

W = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/mesh_table_'


def get(o, name):
    try:
        return o.get_editor_property(name)
    except Exception:  # noqa: BLE001  not open to Python: say so in the table
        return 'unreadable'


def hull_boxes(geom):
    """Size and place of every convex hull, whole centimetres."""
    out = []
    for h in (geom.get_editor_property('convex_elems') if geom else []):
        b = get(h, 'elem_box')
        out.append([round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)] if hasattr(b, 'min') else b)
    return out


def write(tag):
    import unreal
    out = {}
    home = '/Game/RTS_Survival/Blueprints/Environment/Paris/'
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    paths = [home + 'Haussmann/' + p for p in ('Meshes', 'Footprints', 'Debris')] + [home + 'Terrain/Meshes', home + 'Seine/Meshes', home + 'ArcInvalides/Meshes']
    reg.scan_paths_synchronous(paths, True)
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for path in paths:
        for a in reg.get_assets_by_path(path, recursive=True):
            m = a.get_asset()
            if not isinstance(m, unreal.StaticMesh):
                continue
            b, body = m.get_bounding_box(), m.get_editor_property('body_setup')
            geom = body.get_editor_property('agg_geom') if body else None
            inst = body.get_editor_property('default_instance') if body else None
            out[str(a.package_name)] = dict(
                bounds=[round(v, 1) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)],
                slots=[[str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface').get_name() if s.get_editor_property('material_interface') else None]
                       for s in m.get_editor_property('static_materials')],
                hulls=len(geom.get_editor_property('convex_elems')) if geom else 0, boxes=len(geom.get_editor_property('box_elems')) if geom else 0,
                hull_boxes=hull_boxes(geom),
                complexity=str(sms.get_collision_complexity(m)),
                profile=str(inst.get_editor_property('collision_profile_name')) if inst else None,
                trace=str(body.get_editor_property('collision_trace_flag')) if body else None,
                nav=str(get(m, 'has_navigation_data')),
                nanite=bool(m.get_editor_property('nanite_settings').enabled), lightmap=m.get_editor_property('light_map_coordinate_index'),
                sockets=sorted(str(s.get_editor_property('socket_name')) for s in m.get_sockets_by_tag('')),
                tris=[m.get_num_triangles(i) for i in range(m.get_num_lods())])
    text = json.dumps(out, indent=1)                       # whole or not at all
    open(W + tag + '.json', 'w').write(text)
    unreal.log_warning('RUINLOOK TABLE %s: %d meshes' % (tag, len(out)))


def compare(one, two):
    a, b = json.load(open(W + one + '.json')), json.load(open(W + two + '.json'))
    faults = 0
    print('%-34s %-8s %-6s %-6s %s' % ('mesh', 'bounds', 'hulls', 'slots', 'triangles per LOD: %s -> %s' % (one, two)))
    for k in sorted(set(a) | set(b)):
        if k not in a or k not in b:
            print(k, 'only in', one if k in a else two)
            continue
        x, y = a[k], b[k]
        off = max(abs(p - q) for p, q in zip(x['bounds'], y['bounds']))
        other = [n for n in x if n not in ('bounds', 'tris') and x[n] != y[n]]
        bad = off > 0.3 or other
        faults += bool(bad)
        if bad or '-q' not in sys.argv:
            print('%-34s %-8s %-6s %-6s %s -> %s %s' % (k.rsplit('/', 1)[1], 'same' if off <= 0.3 else '%.1f' % off, y['hulls'], len(y['slots']), x['tris'], y['tris'],
                                                        ' CHANGED ' + ', '.join('%s %s -> %s' % (n, x[n], y[n]) for n in other) if other else ''))
    print('faults', faults)


if len(sys.argv) > 2 and not os.environ.get('TABLE_TAG'):
    compare(sys.argv[1], sys.argv[2])
else:
    write(os.environ.get('TABLE_TAG', 'before'))
