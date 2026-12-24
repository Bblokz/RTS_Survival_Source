"""In a -game barrage run: logs the gun's montage, aim and every new projectile near it (NW_BAR lines)."""
import unreal

STATE = {'t': 0.0, 'next': 0.0, 'seen': set()}


def tick(delta):
    STATE['t'] += delta
    if STATE['t'] < STATE['next']:
        return
    STATE['next'] = STATE['t'] + 0.05
    guns = [a for a in unreal.ObjectIterator(unreal.Actor) if a.get_class().get_name() in ('BP_TW_Nebelwerfer_C', 'BP_TW_Lefh18_C', 'BP_TW_LefH18_C')
            and a.get_world() and not a.get_name().startswith('Default__')]
    for gun in guns:
        now = unreal.GameplayStatics.get_time_seconds(gun)
        if now > 11.0 and 'ordered' not in STATE and '-NWGroundFire' in unreal.SystemLibrary.get_command_line():
            STATE['ordered'] = True
            target = gun.get_actor_location() + gun.get_actor_forward_vector() * 4488.0
            gun.set_engage_ground_location(target)
            unreal.log_warning('NW_BAR game %.1f plain ground fire order at %s' % (now, target.to_tuple()))
        for mesh in gun.get_components_by_class(unreal.SkeletalMeshComponent):
            anim = mesh.get_anim_instance()
            montage = anim.get_current_active_montage() if anim else None
            key = (gun.get_name(), mesh.get_name(), montage.get_name() if montage else None)
            if STATE.get(key[:2]) != key[2]:
                STATE[key[:2]] = key[2]
                unreal.log_warning('NW_BAR game %.1f %s montage %s yaw %.1f' % (now, gun.get_name(), key[2], gun.get_actor_rotation().yaw))


STATE['handle'] = unreal.register_slate_post_tick_callback(tick)
unreal.log_warning('NW_BAR probe armed')
