"""Roof emerge agent (read only): dumps CrewHatch_* sockets of given static meshes (env ROOF_MESHES, comma list of
asset paths) with location, rotation and the mesh bounds, to Saved/CrewEscape/Anims/roof_sockets.json."""
import json
import os
import unreal

MESHES = os.environ.get('ROOF_MESHES', '').split(',') if os.environ.get('ROOF_MESHES') else [
    '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Meshes/'
    'SM_PanzerIV_Destroyed_Hull',
    '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Meshes/'
    'SM_PanzerIV_Destroyed_Turret']
out = {}
for path in MESHES:
    mesh = unreal.load_asset(path)
    if mesh is None:
        out[path] = 'missing'
        continue
    rows = []
    kinds = ['TurretTop', 'TurretRear', 'HullTop', 'Belly', 'Rear', 'Side', 'Door', 'OpenTop']
    for name in [f'CrewHatch_{k}_{n}' for k in kinds for n in range(4)]:
        socket = mesh.find_socket(name)
        if socket is None:
            continue
        loc = socket.get_editor_property('relative_location')
        rot = socket.get_editor_property('relative_rotation')
        rows.append({'name': name, 'loc': [round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)],
                     'rot': [round(rot.pitch, 1), round(rot.yaw, 1), round(rot.roll, 1)]})
    box = mesh.get_bounding_box()
    out[path.split('/')[-1]] = {'sockets': rows, 'bounds_min': [round(box.min.x), round(box.min.y), round(box.min.z)],
                                'bounds_max': [round(box.max.x), round(box.max.y), round(box.max.z)]}
with open('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/roof_sockets.json', 'w') as handle:
    json.dump(out, handle, indent=1)
print('[ROOF_SOCKETS]', json.dumps(out))
