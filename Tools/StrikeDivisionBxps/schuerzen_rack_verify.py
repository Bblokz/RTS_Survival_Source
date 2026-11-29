"""Headless checks of the Schuerzen rack assets (DebugGame -run=pythonscript -nullrhi): the loop mesh's VAT UVs read back
per piece (expected: one (u, pivot) per piece = Model/Validation/Validation_Report.json pivots), full precision UVs, and
DT_Items' old rows against the HEAD copy (git show HEAD:...DT_Items.uasset > Content/__SchuerzenTmp/DT_Items.uasset).
Writes Saved/SchuerzenRack/verify.txt."""
import json

import unreal

OUT = []
MESH = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/MedFactory/SchuerzenRack/Meshes/SM_GerMedFactory_SchuerzenRack_Loop'
REPORT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/StrikeDivisionBXPs/MedFactory_SchuerzenRack/Model/Validation/Validation_Report.json'
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mesh = unreal.load_asset(MESH)
build = SMS.get_lod_build_settings(mesh, 0)
OUT.append('full_precision_uvs=%s generate_lightmap=%s uv_channels=%d' % (build.use_full_precision_u_vs,
           build.generate_lightmap_u_vs, SMS.get_num_uv_channels(mesh, 0)))
desc = mesh.get_static_mesh_description(0)
pivots = json.load(open(REPORT))['vat']['pivots_ue_cm']
pieces = json.load(open(REPORT))['vat']['pieces']
combos = {}
for vi in range(desc.get_vertex_instance_count()):
    inst = unreal.VertexInstanceID(vi)
    u4 = desc.get_vertex_instance_uv(inst, 4)
    u5 = desc.get_vertex_instance_uv(inst, 5)
    # stored after the FBX import's V flip: (u, pivot.x), (pivot.y, pivot.z)
    key = (round(u4.x, 4), round(u4.y, 1), round(u5.x, 1), round(u5.y, 1))
    combos[key] = combos.get(key, 0) + 1
OUT.append('distinct (u, pivot) combos: %d' % len(combos))
width = len(pieces)
ok = len(combos) == width
for key, count in sorted(combos.items()):
    i = int(round(key[0] * width - 0.5))
    name = pieces[i] if 0 <= i < width else '?'
    expect = pivots.get(name)
    match = expect is not None and all(abs(a - b) < 1.0 for a, b in zip(key[1:], expect))
    ok &= match
    OUT.append('  u=%.4f piece=%s pivot=%s expect=%s verts=%d match=%s' % (key[0], name, key[1:], expect, count, match))
OUT.append('VAT_UVS_OK=%s' % ok)

now = unreal.load_asset('/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionItems/DT_Items')
head = unreal.load_asset('/Game/__SchuerzenTmp/DT_Items')
if head is None:
    OUT.append('DT_Items HEAD copy missing')
else:
    rows_now = {r['Name']: r for r in json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(now))}
    rows_head = {r['Name']: r for r in json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(head))}
    changed = [n for n, r in rows_head.items() if rows_now.get(n) != r]
    OUT.append('DT_Items head=%d now=%d changed_old_rows=%s new=%s' % (len(rows_head), len(rows_now), changed,
               sorted(set(rows_now) - set(rows_head))))
    for name in changed[:3]:
        OUT.append('  head %s' % json.dumps(rows_head[name])[:400])
        OUT.append('  now  %s' % json.dumps(rows_now.get(name))[:400])
open('D:/UE5Projects/RTS_Survival/Saved/SchuerzenRack/verify.txt', 'w', encoding='utf-8').write('\n'.join(OUT))
