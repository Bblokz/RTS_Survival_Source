"""Probe: plane mesh bounds, aircraft BP component tree, glow material parameters (headless, read-only)."""
import unreal
OUT = open('D:/UE5Projects/RTS_Survival/Saved/RadixiteVTOL/probe.txt', 'w', encoding='utf-8')
def p(*a):
    OUT.write(' '.join(str(x) for x in a) + '\n'); OUT.flush()
EAL = unreal.EditorAssetLibrary
for m in ['/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE8Bomber/Mesh/SK_PE8_Bomber',
          '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU390B/Mesh/SK_JU309B_Animated']:
    a = EAL.load_asset(m)
    b = a.get_bounds()
    p('MESH', m, 'origin', b.origin, 'extent', b.box_extent)
    try:
        ib = a.get_editor_property('imported_bounds'); p('  imported', ib.origin, ib.box_extent)
    except Exception as e: p('  noimported', e)
    try:
        ad = a.get_editor_property('asset_import_data'); p('  importdata', ad.get_editor_property('import_uniform_scale'), ad.get_editor_property('import_rotation'), ad.get_editor_property('import_translation'))
    except Exception as e: p('  noimportdata', e)
    for i, sm in enumerate(a.get_editor_property('materials')):
        p('  mat', i, sm.get_editor_property('material_slot_name'), sm.get_editor_property('material_interface').get_path_name() if sm.get_editor_property('material_interface') else None)
    sk = a.get_editor_property('skeleton')
    for bn in ['B_Frame', 'B_RMaster']:
        idx = a.get_editor_property('skeleton') and True
    for s in a.get_editor_property('skeleton').get_editor_property('sockets') if hasattr(sk,'sockets') else []:
        p('  sock', s)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary
for bp in ['/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE8Bomber/Rus_PE8_Aircraft_Transport',
           '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE8Bomber/Rus_PE8_Aircraft_Airborne',
           '/Game/RTS_Survival/Blueprints/Aircraft/DropShips/BP_DropShip_Rus_PE8',
           '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU390B/Ger_Aircraft_JU390B_AirborneUnarmed',
           '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU390B/Ger_Aircraft_JU390B_Airbrone',
           '/Game/RTS_Survival/Blueprints/Aircraft/BP_Aircraft']:
    b = EAL.load_asset(bp)
    p('BP', bp, type(b).__name__)
    if not isinstance(b, unreal.Blueprint):
        continue
    try:
        scs = b.get_editor_property('simple_construction_script')
        for n in scs.get_all_nodes():
            t = n.get_editor_property('component_template')
            p('  SCS', n.get_editor_property('internal_variable_name'), t.get_class().get_name() if t else None,
              'parent=', n.get_editor_property('parent_component_or_variable_name'), 'socket=', n.get_editor_property('attach_to_name'),
              'loc=', t.get_editor_property('relative_location') if isinstance(t, unreal.SceneComponent) else '',
              'mesh=', (t.get_editor_property('static_mesh').get_name() if isinstance(t, unreal.StaticMeshComponent) and t.get_editor_property('static_mesh') else ''))
    except Exception as e:
        p('  SCSERR', e)
    hs = SDS.k2_gather_subobject_data_for_blueprint(b)
    for h in hs:
        d = SLIB.get_data(h)
        o = SLIB.get_object(d)
        if o is None: continue
        line = '  ' + str(SLIB.get_variable_name(d)) + ' ' + o.get_class().get_name() + ' inherited=' + str(SLIB.is_inherited_component(d))
        if isinstance(o, unreal.SceneComponent):
            line += ' loc=' + str(o.get_editor_property('relative_location')) + ' rot=' + str(o.get_editor_property('relative_rotation')) + ' scale=' + str(o.get_editor_property('relative_scale3d'))
            par = o.get_attach_parent()
            line += ' parent=' + (par.get_name() if par else '-')
        if isinstance(o, unreal.SkeletalMeshComponent):
            sm = o.get_editor_property('skeletal_mesh_asset') if hasattr(o, 'skeletal_mesh_asset') else None
            line += ' mesh=' + (sm.get_name() if sm else '?')
        p(line)
    cdo = unreal.get_default_object(b.generated_class())
    try:
        md = cdo.get_editor_property('aircraft_movement_data') 
    except Exception as e:
        md = None
    for prop in ['movement_data', 'aircraft_movement_data', 'm_movement_data']:
        try:
            md = cdo.get_editor_property(prop); p('  movedata', prop, 'started_landed', md.get_editor_property('b_m_started_as_landed'), 'takeoffh', md.get_editor_property('take_off_height'), 'vtoprep', md.get_editor_property('vto_prepare_time'), 'maxspeed', md.get_editor_property('max_move_speed')); break
        except Exception as e:
            pass
g = EAL.load_asset('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixReactor/MI_SD_RadixiteGlow')
p('GLOW parent', g.get_editor_property('parent').get_path_name())
for v in g.get_editor_property('vector_parameter_values'): p('  vec', v.parameter_info.name, v.parameter_value)
for v in g.get_editor_property('scalar_parameter_values'): p('  sca', v.parameter_info.name, v.parameter_value)
base = EAL.load_asset('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Refinery/Kaskade/M_SD_RadixiteGlass')
MEL = unreal.MaterialEditingLibrary
p('BASE vec', MEL.get_vector_parameter_names(base)); p('BASE sca', MEL.get_scalar_parameter_names(base)); p('BASE tex', MEL.get_texture_parameter_names(base))
for m in ['/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE8Bomber/Material/M_PE8', '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU390B/Materials/M_JU390', '/Game/RTS_Survival/Blueprints/Resources/Crystals/Textures/MI_Crystal1']:
    a = EAL.load_asset(m); p('MAT', m, a.get_class().get_name())
    try: p('  vec', MEL.get_vector_parameter_names(a), 'sca', MEL.get_scalar_parameter_names(a), 'tex', MEL.get_texture_parameter_names(a))
    except Exception as e: p('  err', e)
    try: p('  usage skel', a.get_editor_property('used_with_skeletal_mesh'))
    except Exception as e: pass
p('DONE')
