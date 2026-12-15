import unreal
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary
bp = unreal.load_asset('/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE2/Rus_PE2_Aircraft_Recon')
for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
    d = SDS.k2_find_subobject_data_from_handle(h)
    o = SLIB.get_object_for_blueprint(d, bp)
    if not o: continue
    print('O', SLIB.get_variable_name(d), o.get_class().get_name(), 'inh', SLIB.is_inherited_component(d), o.get_path_name())
    if o.get_class().get_name() in ('RTSComponent', 'HealthComponent', 'AircraftMovement', 'SelectionComponent'):
        for p in sorted(dir(o)):
            if p.startswith('_') or callable(getattr(o, p, None)): continue
            try: print('   ', p, '=', str(o.get_editor_property(p))[:160])
            except Exception: pass
fr = unreal.load_asset('/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE2/Mesh/SM_PE2_Frame')
bs = fr.get_editor_property('body_setup')
ag = bs.get_editor_property('agg_geom')
print('PE2 frame coll', bs.get_editor_property('collision_trace_flag'), [len(ag.get_editor_property(k)) for k in ('convex_elems', 'box_elems', 'sphyl_elems', 'sphere_elems')])
print('IL2 phys', unreal.load_asset('/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Mesh/SK_Sturmovic_Rotor').get_editor_property('physics_asset'))
