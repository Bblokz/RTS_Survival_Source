"""wall_collision.py: how the wall pieces of the west bastion stop shots: profile, answers to the weapon channels, shapes. Reads only."""
import unreal
sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib = unreal.SubobjectDataBlueprintFunctionLibrary
paths = [p for p in unreal.EditorAssetLibrary.list_assets('/Game/RTS_Survival', True, False)
         if any(p.split('/')[-1].split('.')[0] == 'BP_WAR_CIT_' + n for n in ('ReentrantL', 'ReentrantR', 'ShoulderL', 'Salient_Broken', 'Curtain_Half'))]
for p in paths:
    bp = unreal.load_asset(p.split('.')[0])
    seen = set()
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        c = lib.get_object(lib.get_data(h))
        if not isinstance(c, unreal.StaticMeshComponent) or c.get_name() in seen: continue
        seen.add(c.get_name()); m = c.get_editor_property('static_mesh')
        if not m: continue
        b = m.get_editor_property('body_setup'); box = m.get_bounding_box()
        answers = {}
        for ch in dir(unreal.CollisionChannel):
            if ch.startswith('ECC_') or ch.isupper():
                try: answers[ch] = str(c.get_collision_response_to_channel(getattr(unreal.CollisionChannel, ch))).split('.')[-1].split(':')[0]
                except Exception: pass
        g = b.get_editor_property('agg_geom')
        n = {k: len(g.get_editor_property(k)) for k in ('box_elems', 'convex_elems', 'sphyl_elems', 'sphere_elems')}
        unreal.log('WALLCOL %s %s mesh=%s profile=%s enabled=%s trace=%s shapes=%s box=%s..%s blocks=%s' % (
            bp.get_name(), c.get_name(), m.get_name(), c.get_collision_profile_name(), c.get_collision_enabled(),
            b.get_editor_property('collision_trace_flag'), n, box.min.to_tuple(), box.max.to_tuple(), [k for k, v in answers.items() if 'BLOCK' in v]))
