"""In a -game run with the crew test: shoots the deployed launcher to pieces and reports the wreck that appears (NW_WRECK lines)."""
import unreal

STATE = {'t': 0.0, 'hit': None, 'done': False}


def actors(name):
    return [a for a in unreal.ObjectIterator(unreal.Actor) if a.get_class().get_name() == name and a.get_world() and not a.get_name().startswith('Default__')]


def tick(delta):
    if STATE['done']:
        return
    STATE['t'] += delta
    guns = actors('BP_TW_Nebelwerfer_C')
    if STATE['hit'] is None:
        if guns and unreal.GameplayStatics.get_time_seconds(guns[0]) > 14.0:
            gun = guns[0]
            unreal.log_warning('NW_WRECK shooting gun at %s wrecks before %d' % (gun.get_actor_location().to_tuple(), len(actors('DestroyedTW_Nebelwerfer_C'))))
            STATE['where'] = gun.get_actor_location()
            health = gun.get_component_by_class(unreal.HealthComponent)
            # The crew test keeps topping its units up; back to the gun's own hit points.
            health.set_max_health(550.0)
            health.set_current_health(550.0)
            for _ in range(5):
                before = health.get_current_health()
                dealt = unreal.GameplayStatics.apply_damage(gun, 5000.0, None, None, unreal.KineticDamageType)
                unreal.log_warning('NW_WRECK health %.0f of %.0f, reply %.1f' % (before, health.get_max_health(), dealt))
                if dealt == 0.0:
                    break
            STATE['hit'] = STATE['t']
        return
    if STATE['t'] - STATE['hit'] < 0.25:
        return
    wrecks = actors('DestroyedTW_Nebelwerfer_C')
    if not wrecks and STATE['t'] - STATE['hit'] < 4.0:
        return
    for wreck in wrecks:
        for part in wreck.get_components_by_class(unreal.StaticMeshComponent):
            mesh = part.get_editor_property('static_mesh')
            unreal.log_warning('NW_WRECK found %s mesh %s distance %.0f visible %s' % (wreck.get_name(), mesh.get_name() if mesh else None,
                               wreck.get_actor_location().distance(STATE['where']), part.is_visible()))
    unreal.log_warning('NW_WRECK RESULT %s guns_left=%d wrecks=%d' % ('PASS' if wrecks else 'FAIL', len(guns), len(wrecks)))
    STATE['done'] = True


STATE['handle'] = unreal.register_slate_post_tick_callback(tick)
unreal.log_warning('NW_WRECK probe armed')
