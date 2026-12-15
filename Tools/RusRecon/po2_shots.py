"""Pictures of the Po-2 recon Blueprint next to the Pe-2 recon and the Il-2, in the Pe-2 showcase map (never saved).
Run through gh_cmd.py in an offscreen GPU editor; writes Saved/RusRecon/shots/*.png."""
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/RusRecon/shots/'
MAP = '/Game/RTS_Survival/Maps/Showcase/Units/Showcase_Rus_PE2_Airborne'
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
CLASSES = [
    ('/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PO2/Rus_PO2_Aircraft_Recon', unreal.Vector(0, 0, 0)),
    ('/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE2/Rus_PE2_Aircraft_Recon', unreal.Vector(0, 1600, 0)),
    ('/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Rus_Aircraft_Sturmovic', unreal.Vector(0, -1700, 0)),
]
_state = {}


def _cam(name, loc, rot, fov=40.0):
    c = SUB.spawn_actor_from_class(unreal.CameraActor, loc, rot)
    c.camera_component.set_editor_property('field_of_view', fov)
    c.set_actor_label(name)
    return c


def setup():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = unreal.EditorLevelLibrary.get_editor_world()
    base = unreal.Vector(0, 0, 0)
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if 'PE2' in a.get_class().get_name() and 'Aircraft' in a.get_class().get_name():
            base = a.get_actor_location()
            break
    base = base + unreal.Vector(0, 0, 600)
    actors = []
    for path, off in CLASSES:
        cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
        actors.append(SUB.spawn_actor_from_class(cls, base + off, unreal.Rotator(0, 0, 0)))
    SUB.clear_actor_selection_set()
    shots = [
        ('po2_three_quarter', base + unreal.Vector(-1300, -1150, 700), unreal.Rotator(-24, 40, 0), 40),
        ('po2_side', base + unreal.Vector(150, -1700, 80), unreal.Rotator(-2, 90, 0), 40),
        ('po2_top', base + unreal.Vector(0, 0, 2200), unreal.Rotator(-90, 0, 0), 40),
        ('lineup_rts', base + unreal.Vector(-3600, -1200, 3600), unreal.Rotator(-45, 15, 0), 45),
        ('po2_nose', base + unreal.Vector(950, -450, 150), unreal.Rotator(-6, 155, 0), 40),
    ]
    _state['shots'] = shots
    _state['i'] = 0
    _state['wait'] = 30
    _state['actors'] = actors


def tick(_dt):
    if _state['wait'] > 0:
        _state['wait'] -= 1
        return
    shots = _state['shots']
    if _state['i'] >= len(shots):
        unreal.unregister_slate_post_tick_callback(_state['h'])
        print('PO2_SHOTS done')
        _state['done'] = True
        return
    name, loc, rot, fov = shots[_state['i']]
    cam = _cam(name, loc, rot, fov)
    unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + '.png', cam)
    _state['i'] += 1
    _state['wait'] = 25


setup()
_state['h'] = unreal.register_slate_post_tick_callback(tick)
