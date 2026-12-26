"""Writes every triangle (all LODs, all sections) of the Paris ruin meshes to Saved/Paris/ruins2/look/uv/<tag>/ for uv_measure.py.
  run_locked.py ue ruins-look --debuggame -- sh ruinlook_cmd.sh uv_dump.py dump -nullrhi UV_TAG=before [UV_ONLY=text]"""
import array
import json
import os
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/uv/%s/' % os.environ.get('UV_TAG', 'before')
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Paris/'
SKIP = ('/Living', '/Atmosphere', '/Tower/', '/Catacombs/')
only = os.environ.get('UV_ONLY', '')
os.makedirs(OUT, exist_ok=True)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous([ROOT], True)
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
index = {}
for a in reg.get_assets_by_path(ROOT, recursive=True):
    path = str(a.package_name)
    if str(a.asset_class_path.asset_name) != 'StaticMesh' or any(s in path for s in SKIP) or only not in path:
        continue
    mesh = a.get_asset()
    name, lods = path.rsplit('/', 1)[1], []
    mats = [m.get_editor_property('material_interface') for m in mesh.get_editor_property('static_materials')]
    if mesh.get_num_triangles(0) > 90000:
        index[name] = dict(path=path, skipped=mesh.get_num_triangles(0))
        continue
    for lod in range(sms.get_lod_count(mesh)):
        secs = []
        for s in range(mesh.get_num_sections(lod)):
            v, t, n, uv, tan = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, lod, s)
            f = '%s_%d_%d.bin' % (name, lod, s)
            with open(OUT + f, 'wb') as h:
                h.write(array.array('i', [len(v), len(t)]).tobytes())
                h.write(array.array('f', [c for p in v for c in (p.x, p.y, p.z)]).tobytes())
                h.write(array.array('f', [c for p in uv for c in (p.x, p.y)]).tobytes())
                h.write(array.array('f', [c for p in n for c in (p.x, p.y, p.z)]).tobytes())
                h.write(array.array('i', list(t)).tobytes())
            secs.append(f)
        lods.append(dict(sections=secs, tris=mesh.get_num_triangles(lod)))
    index[name] = dict(path=path, materials=[m.get_path_name() if m else None for m in mats], lods=lods,
                       screen=[round(x, 3) for x in sms.get_lod_screen_sizes(mesh)], nanite=mesh.get_editor_property('nanite_settings').enabled)
json.dump(index, open(OUT + 'index.json', 'w'), indent=1)
unreal.log_warning('RUINLOOK dump %d meshes' % len(index))
