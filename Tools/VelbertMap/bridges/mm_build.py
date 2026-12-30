"""The map layer of Ger_Velbert as a plate that only scene captures see (headless, rerunnable; saves only below HOME).
The minimap and the tactical map share one top-down scene capture; this plate lies above everything in that picture and is not drawn in the game's own view.
    BRG_HOME=<folder>   MM_GAIN=<brightness of the layer in the capture's own units>   MM_COPY=1: also puts it on the own map copy Bridges_MiniMapPlate"""
import os
import unreal
LIVE = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Bridges'
HOME = os.environ.get('BRG_HOME') or LIVE
assert HOME in (LIVE, LIVE + 'Trial'), HOME
GAIN = float(os.environ.get('MM_GAIN', '1'))             # 1: the layer's colours come out of the widget as painted
EAL, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
HALF, HEIGHT = 37500.0, 20000.0
log = lambda *a: unreal.log_warning('VELMM ' + ' '.join(map(str, a)))


def save(a):
    assert a.get_path_name().startswith(HOME + '/') and EAL.save_loaded_asset(a, False), a.get_path_name()


def texture():
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = 'V:/RR_Velbert/bridges/minimap/layer.png', HOME + '/Textures', 'T_VEL_MapLayer'
    t.automated, t.replace_existing, t.save = True, True, False
    TOOLS.import_asset_tasks([t])
    a = unreal.load_asset(HOME + '/Textures/T_VEL_MapLayer')
    for k, v in dict(srgb=True, never_stream=True, compression_settings=unreal.TextureCompressionSettings.TC_BC7, address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP).items():
        a.set_editor_property(k, v)
    save(a)
    return a


def material(tex):
    path = HOME + '/Materials/M_VEL_MapLayer'
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset('M_VEL_MapLayer', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('disable_depth_test', True)
    node = lambda c, x, y: MEL.create_material_expression(m, getattr(unreal, 'MaterialExpression' + c), x, y)
    wp, uv, s, g, mul = node('WorldPosition', -1100, 0), node('Custom', -850, 0), node('TextureSampleParameter2D', -600, 0), node('ScalarParameter', -600, 300), node('Custom', -250, 0)
    pin = unreal.CustomInput(); pin.set_editor_property('input_name', 'P')
    for k, v in dict(code='return float2(P.y + %.1f, %.1f - P.x) / %.1f;' % (HALF, HALF, 2 * HALF), output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2, inputs=[pin], description='Map place, north up').items():
        uv.set_editor_property(k, v)
    pins = [unreal.CustomInput(), unreal.CustomInput()]
    pins[0].set_editor_property('input_name', 'C'); pins[1].set_editor_property('input_name', 'Gain')
    for k, v in dict(code='// M_UI_MiniMap shows x / (1 + x) of 2.2 times the capture: this is the way back\nreturn Gain * C / max(1.0 - C, 0.05) / 2.2;', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs=pins, description='Undo the map widget tone').items():
        mul.set_editor_property(k, v)
    s.set_editor_property('parameter_name', 'Layer'); s.set_editor_property('texture', tex)
    g.set_editor_property('parameter_name', 'Gain'); g.set_editor_property('default_value', GAIN)
    P = unreal.MaterialProperty
    ok = [MEL.connect_material_expressions(wp, '', uv, 'P'), MEL.connect_material_expressions(uv, '', s, 'UVs'), MEL.connect_material_expressions(s, 'RGB', mul, 'C'), MEL.connect_material_expressions(g, '', mul, 'Gain'),
          MEL.connect_material_property(mul, '', P.MP_EMISSIVE_COLOR), MEL.connect_material_property(s, 'A', P.MP_OPACITY)]
    assert all(ok), ok
    MEL.recompile_material(m)
    save(m)
    return m


def blueprint(mat):
    import sys
    sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit']
    import landmarks_build as lb
    lb.HOME = HOME
    bp = lb.new_blueprint('BP_VEL_MapLayer', unreal.Actor)
    c = lb.sync_components(bp, {'Plate': (unreal.StaticMeshComponent, True)})['Plate'][1]
    c.set_editor_property('static_mesh', unreal.load_asset('/Engine/BasicShapes/Plane'))
    c.set_collision_profile_name('NoCollision')
    want = dict(override_materials=[mat], relative_scale3d=unreal.Vector(HALF / 50, HALF / 50, 1), mobility=unreal.ComponentMobility.STATIC, visible_in_scene_capture_only=True, cast_shadow=False, can_ever_affect_navigation=False,
                generate_overlap_events=False, receives_decals=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False, visible_in_ray_tracing=False, translucency_sort_priority=1000)
    for k, v in want.items():
        c.set_editor_property(k, v)
    lb.finish(bp, 'BP_VEL_MapLayer')
    return want


def check(want):
    cls = EAL.load_blueprint_class(HOME + '/BP_VEL_MapLayer')
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, unreal.Vector(0, 0, HEIGHT))
    c = a.get_components_by_class(unreal.StaticMeshComponent)[0]
    wrong = [k for k, v in want.items() if k not in ('override_materials', 'relative_scale3d') and c.get_editor_property(k) != v]
    o, e = a.get_actor_bounds(False)
    log('actor', c.static_mesh.get_name(), c.get_material(0).get_name(), 'half size', e, 'wrong', wrong)
    return not wrong and c.get_material(0).get_name() == 'M_VEL_MapLayer' and abs(e.x - HALF) < 2


if os.environ.get('MM_COPY') == 'place':                                 # second process, after the Blueprint was saved
    copy = '/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Bridges_MiniMapPlate'
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.load_level(copy)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert 'Bridges_MiniMapPlate' in w.get_path_name(), w.get_path_name()
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(EAL.load_blueprint_class(HOME + '/BP_VEL_MapLayer'), unreal.Vector(0, 0, HEIGHT))
    a.set_actor_label('VEL_BRG_MapLayer')
    n = [x.get_actor_label() for x in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()]
    log('timber on the saved map', n.count('VEL_BRG_TrestleTimber'), 'plates', n.count('VEL_BRG_MapLayer'))      # terrain places the timber: 1 and 1
    log('DONE placed', les.save_current_level())
elif os.environ.get('MM_CHECK'):                                          # second process: everything as it is on the disk
    t, m = unreal.load_asset(HOME + '/Textures/T_VEL_MapLayer'), unreal.load_asset(HOME + '/Materials/M_VEL_MapLayer')
    cls = EAL.load_blueprint_class(HOME + '/BP_VEL_MapLayer')
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, unreal.Vector(0, 0, HEIGHT))
    c = a.get_components_by_class(unreal.StaticMeshComponent)[0]
    # get_used_textures() is empty without a renderer: read the saved references instead
    reg = unreal.AssetRegistryHelpers.get_asset_registry(); reg.scan_paths_synchronous([HOME], True)
    used = [str(x) for x in reg.get_dependencies(m.get_outermost().get_name(), unreal.AssetRegistryDependencyOptions()) or [] if 'T_VEL_' in str(x)]
    ok = c.get_editor_property('visible_in_scene_capture_only') and not c.get_editor_property('cast_shadow') and c.get_material(0) == m and used == [t.get_outermost().get_name()] and str(c.get_collision_profile_name()) == 'NoCollision'
    log('DONE check', bool(ok), used)
else:
    ok = check(blueprint(material(texture())))
    log('DONE built', ok)
