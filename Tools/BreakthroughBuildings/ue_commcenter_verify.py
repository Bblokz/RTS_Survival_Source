"""Read-only: the Communication Center's saved assets as a fresh process loads them, and the Strike building's expansion sockets beside them."""
import unreal

HOME = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughCommCenter'
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for path in unreal.EditorAssetLibrary.list_assets(HOME, True, False):
    print('RESULT asset', path.split('.')[0], unreal.load_asset(path).get_class().get_name())
for path in ('Mesh/SM_BF_CommCenter', 'Mesh/SM_BF_CommCenter_Preview', 'Moving/SM_BF_CommCenter_Array'):
    m = unreal.load_asset(f'{HOME}/{path}')
    hulls = m.get_editor_property('body_setup').get_editor_property('agg_geom').get_editor_property('convex_elems')
    print('RESULT', m.get_name(), 'tris', m.get_num_triangles(0), 'hulls', len(hulls), 'lightmap uv', m.get_editor_property('light_map_coordinate_index'),
          'materials', [m.get_material(i).get_path_name().split('.')[0] for i in range(len(m.get_editor_property('static_materials')))])
    b = m.get_bounding_box()
    print('RESULT', m.get_name(), 'bounds', [round(v, 1) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)], 'slots',
          [str(x.get_editor_property('material_slot_name')) for x in m.get_editor_property('static_materials')], 'sockets',
          [(n, [round(v, 1) for v in m.find_socket(n).get_editor_property('relative_location').to_tuple()], round(m.find_socket(n).get_editor_property('relative_rotation').yaw, 1))
           for n in ('Nav', 'Nav1', 'Nav2', 'BXP1', 'BXP2', 'BXP3', 'BeamArray', 'Entrance', 'Exhaust1', 'Exhaust2') if m.find_socket(n)])
mi = unreal.load_asset(HOME + '/Mesh/MI_BF_CommCenter_Concrete')
E = unreal.MaterialEditingLibrary
print('RESULT concrete parent', mi.get_editor_property('parent').get_name(), 'curvature', E.get_material_instance_static_switch_parameter_value(mi, 'BF_UseCurvatureMap'),
      E.get_material_instance_texture_parameter_value(mi, 'BF_CurvatureMap').get_name())
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
for data in registry.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'StaticMesh')):
    name = str(data.asset_name)
    if 'comm' in name.lower() and 'center' in name.lower() and 'BreakthroughCommCenter' not in str(data.package_name) and '_ObservationPost' not in name:
        mesh = unreal.load_asset(str(data.package_name))
        rows = []
        for s in mesh.get_sockets_by_tag(''):
            p, r = s.get_editor_property('relative_location'), s.get_editor_property('relative_rotation')
            rows.append((str(s.get_editor_property('socket_name')), [round(v) for v in (p.x, p.y, p.z)], round(r.yaw)))
        if rows:
            print('RESULT strike', data.package_name, rows)
print('RESULT verify done')
