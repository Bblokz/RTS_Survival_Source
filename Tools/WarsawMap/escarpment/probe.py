"""Read-only facts about the existing assets the package reuses."""
import unreal
def log(*a): unreal.log_warning('ESCB ' + ' '.join(str(x) for x in a))
MEL = unreal.MaterialEditingLibrary
E = '/Game/RTS_Survival/Blueprints/Environment/'
for p in ['/Game/QuarryEnv/Meshes/SM_Warehouse_%d' % i for i in (1, 2, 3, 4)] + ['/Game/MillitaryBase/Meshes/SM_Shed', E + 'Berlin/RailYardTarget/SM_Berlin_RailRamp', E + 'Berlin/RailYardTarget/SM_Berlin_SwitchTower',
          E + 'DestructableEnvActor/Farm/Meshes/SM_HayShed', '/Game/Hangar/Meshes/SM_TrainBoxCarRad', '/Game/Hangar/Meshes/SM_TrainBoxCarGreen', '/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Meshes/SM_ShieldRail_BufferStop',
          E + 'Greenhouse/Kit/SM_GH_Wall_Mid_A', E + 'Greenhouse/Kit/SM_GH_Wall_Low_A', E + 'Greenhouse/Kit/SM_GH_Post', '/Game/MillitaryBase/Meshes/SM_Container', '/Game/MillitaryBase/Meshes/SM_Crates3pt1-2']:
    m = unreal.load_asset(p)
    if not m:
        log('missing', p); continue
    b = m.get_bounding_box(); body = m.get_editor_property('body_setup')
    log(m.get_name(), 'min', [round(v) for v in (b.min.x, b.min.y, b.min.z)], 'max', [round(v) for v in (b.max.x, b.max.y, b.max.z)], 'tris', m.get_num_triangles(0), 'lods', m.get_num_lods(),
        'hulls', len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else None, 'profile', body.get_editor_property('default_instance').get_editor_property('collision_profile_name') if body else None,
        [s.get_editor_property('material_interface').get_name() for s in m.get_editor_property('static_materials') if s.get_editor_property('material_interface')])
for p in (E + 'IntroMission/LandingField/MI_LandingField_Lamp_White', E + 'Greenhouse/Kit/Materials/M_GH_GlassPane', E + 'Greenhouse/Kit/Materials/M_GH_Glass', E + 'Paris/Terrain/MI_Paris_OldSetts', E + 'Berlin/RuinKit/Materials/MI_BerlinRuin_Wall_Holes'):
    m = unreal.load_asset(p)
    base = m.get_base_material()
    log(m.get_name(), m.get_class().get_name(), 'base', base.get_name(), 'blend', base.get_editor_property('blend_mode'), 'twosided', base.get_editor_property('two_sided'), 'vec', [(str(n), str(MEL.get_material_instance_vector_parameter_value(m, n)) if isinstance(m, unreal.MaterialInstanceConstant) else '') for n in MEL.get_vector_parameter_names(m)][:8],
        'sca', [(str(n), MEL.get_material_instance_scalar_parameter_value(m, n) if isinstance(m, unreal.MaterialInstanceConstant) else '') for n in MEL.get_scalar_parameter_names(m)][:16])
for c in ('NavArea_RTSVehicleBlocked', 'WarsawPalmHouse', 'WarsawStateful'):
    log(c, unreal.load_class(None, '/Script/RTS_Survival.' + c))
