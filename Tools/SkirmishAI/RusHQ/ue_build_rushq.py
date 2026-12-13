"""Builds Rus_HQ_Truck: the Soviet skirmish AI's HQ, a Light Forge (Ger_Forge_Truck) child in Soviet dress.

Run headless (DebugGame-Cmd -run=pythonscript -nullrhi). Safe to rerun: components are found by name and updated.

Added under BuildingMeshComp (mesh space of SM_Ger_Forge_BuildingMeshNew; front = +X, the hangar door and Banner
socket; barrel-roof ribs run along X with the ridge at y 0, z 473 on the front rib x 350..750):
  HQ_RoofDeck + HQ_RoofDeckLeg*   concrete deck on the front rib's ridge, legs down to the curved roof
  HQ_BoforsBase                   SM_Bofors_Base on the deck, long axis along Y
  RoofBofors                      ChildActor RTS_BP_EmbTurret_Bofors (as Rus_BXP_Bofors: turret = base + (19.17, 72.62, 58.23))
  HQ_CamoNetHall                  SM_Rus_CamoNetLong_Net squeezed over the open middle of the hall
  HQ_CamoNetYard                  SM_Rus_CamoNetDark over the back yard strip
  HQ_Guard*                       Soviet riflemen with Mosins: two at the door, one on the deck, one in the back yard
Components:
  NomadicBuildingTurret           turret = RoofBofors, range x3 (UNomadicBuildingTurretComponent::M_RangeMultiplier)
  NomadicBuildingDecor            shows the tagged decoration only while the HQ stands expanded
The subtype (Nomadic_RusHq) is set by ASkirmishEnemyController::SpawnHeadquarters, as the parent's graph sets it.
"""
import json

import unreal

FORGE_DIR = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT1/Opel_LightForge/'
FORGE_CLASS = FORGE_DIR + 'Ger_Forge_Truck.Ger_Forge_Truck_C'
HQ_DIR = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ'
HQ_NAME = 'Rus_HQ_Truck'
HQ = HQ_DIR + '/' + HQ_NAME
OUT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/RusHQ/'

CUBE = '/Engine/BasicShapes/Cube'
CONCRETE_MI_CANDIDATES = [
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_SovietConcrete',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Materials/MI_SovietConcrete',
]
BOFORS_BASE = '/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/Meshes/SM_Bofors_Base'
BOFORS_TURRET = '/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/RTS_BP_EmbTurret_Bofors.RTS_BP_EmbTurret_Bofors_C'
NETS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/'
SOLDIER = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier'
SOVIET_LOOK = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/Atlas/M_RusSoldier_Soviet'
RIFLE = '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/Russian/Mosin/SM_InfWeapon_Mosin'
ANIMS = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/'
IDLE_HIP = ANIMS + 'Anims/Idle/Idle_Rifle_Hip'
IDLE_HIP_B1 = ANIMS + 'Anims/Idle/Idle_Rifle_Hip_Break1'
IDLE_HIP_B2 = ANIMS + 'Anims/Idle/Idle_Rifle_Hip_Break2'
IRONSIGHTS = ANIMS + 'AnimLibrary/StarterAimingAnimations/Idle_Rifle_Ironsights'
DECOR_TAG = 'NomadicBuildingDecor'
MESH_PARENT = 'BuildingMeshComp'

# Front rib of the hall roof: x 350..750, ridge z 473 at y 0, 433 at y -200, 390 at y 250, 349 at y 300.
DECK_CENTRE = (555.0, 25.0)
DECK_SIZE = (400.0, 660.0, 25.0)
DECK_TOP = 495.0
# Rus_BXP_Bofors: base at (0, -36.31, -0.54), turret at (19.17, 36.31, 57.69) -> turret = base + (19.17, 72.62, 58.23).
# SM_Bofors_Base bounds x -227..289, y -154..217 (centre 31, 32); turned 90 degrees the centre moves to (-32, 31).
BASE_YAW = 90.0
BASE_LOCATION = (DECK_CENTRE[0] + 32.0, DECK_CENTRE[1] - 31.0, DECK_TOP)
TURRET_OFFSET_TURNED = (-72.62, 19.17, 58.23)
# Infantry master meshes face +Y: mesh yaw = facing yaw - 90.
WEAPON_LOCATION = unreal.Vector(-16.25, 4.16, 2.2)
WEAPON_ROTATION = unreal.Rotator(roll=2.0, pitch=-1.81, yaw=-179.92)
GUARDS = [  # name, location (mesh space), facing yaw, anim
    ('HQ_GuardDoorLeft', (870.0, -330.0, 0.0), 0.0, IDLE_HIP),
    ('HQ_GuardDoorRight', (870.0, 330.0, 0.0), 10.0, IDLE_HIP_B1),
    ('HQ_GuardRoof', (DECK_CENTRE[0] + 60.0, DECK_CENTRE[1] - 295.0, DECK_TOP), -20.0, IRONSIGHTS),
    ('HQ_GuardYard', (-120.0, 700.0, 10.0), 90.0, IDLE_HIP_B2),
]

SUBOBJECTS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
EAL = unreal.EditorAssetLibrary
FAILURES = []
REPORT = {}


def log(*args):
    print('[RusHQ]', *args)


def fail(message):
    FAILURES.append(message)
    log('FAIL', message)


def vec(xyz):
    return unreal.Vector(float(xyz[0]), float(xyz[1]), float(xyz[2]))


def make_blueprint():
    if EAL.does_asset_exist(HQ):
        return unreal.load_asset(HQ)
    parent = unreal.load_object(None, FORGE_CLASS)
    if parent is None:
        raise RuntimeError('no parent class ' + FORGE_CLASS)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property('parent_class', parent)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(HQ_NAME, HQ_DIR, unreal.Blueprint, factory)
    log('created', HQ)
    return bp


def handles_by_name(bp):
    out = {}
    handles = SUBOBJECTS.k2_gather_subobject_data_for_blueprint(bp)
    for handle in handles:
        out[str(LIB.get_variable_name(LIB.get_data(handle)))] = handle
    return handles, out


def component(bp, cls, name, parent=MESH_PARENT):
    handles, named = handles_by_name(bp)
    if name in named:
        obj = LIB.get_object_for_blueprint(LIB.get_data(named[name]), bp)
        if obj.get_class() != cls.static_class():
            fail(f'{name} exists as {obj.get_class().get_name()}, wanted {cls.static_class().get_name()}')
        return obj
    parent_handle = named[parent] if parent else handles[0]
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp)
    handle, reason = SUBOBJECTS.add_new_subobject(params)
    if not reason.is_empty():
        raise RuntimeError(f'add {name}: {reason}')
    SUBOBJECTS.rename_subobject(handle, unreal.Text(name))
    log('added', name, 'under', parent or 'root')
    return LIB.get_object_for_blueprint(LIB.get_data(handle), bp)


def place(comp, location, yaw=0.0, scale=(1.0, 1.0, 1.0)):
    comp.set_editor_property('relative_location', vec(location))
    comp.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    comp.set_editor_property('relative_scale3d', vec(scale))


def looks_only(comp, shadow=True):
    comp.set_collision_profile_name('NoCollision')
    comp.set_editor_property('generate_overlap_events', False)
    comp.set_editor_property('can_ever_affect_navigation', False)
    comp.set_editor_property('cast_shadow', shadow)
    comp.set_editor_property('component_tags', [unreal.Name(DECOR_TAG)])


def concrete():
    for path in CONCRETE_MI_CANDIDATES:
        if EAL.does_asset_exist(path):
            return unreal.load_asset(path)
    found = [a for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(
        '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers', True)
        if str(a.asset_name).startswith('MI_SovietConcrete')]
    if found:
        return found[0].get_asset()
    fail('no MI_SovietConcrete')
    return None


def static_part(bp, name, mesh, location, yaw=0.0, scale=(1.0, 1.0, 1.0), material=None):
    comp = component(bp, unreal.StaticMeshComponent, name)
    comp.set_editor_property('static_mesh', unreal.load_asset(mesh))
    comp.set_editor_property('override_materials', [material] if material else [])
    place(comp, location, yaw, scale)
    looks_only(comp)
    return comp


def build_roof(bp):
    deck_material = concrete()
    sx, sy, sz = DECK_SIZE
    static_part(bp, 'HQ_RoofDeck', CUBE, (DECK_CENTRE[0], DECK_CENTRE[1], DECK_TOP - sz / 2.0), 0.0,
                (sx / 100.0, sy / 100.0, sz / 100.0), deck_material)
    # Legs under both deck ends, down into the curved roof (ridge 473 drops to ~330 at the deck's ends).
    for name, y in (('HQ_RoofDeckLegNegY', DECK_CENTRE[1] - sy / 2.0 + 30.0), ('HQ_RoofDeckLegPosY', DECK_CENTRE[1] + sy / 2.0 - 30.0)):
        bottom, top = 300.0, DECK_TOP - sz
        static_part(bp, name, CUBE, (DECK_CENTRE[0], y, bottom), 0.0, (sx / 100.0 - 0.4, 0.3, (top - bottom) / 100.0),
                    deck_material)
    static_part(bp, 'HQ_BoforsBase', BOFORS_BASE, BASE_LOCATION, BASE_YAW)
    turret = component(bp, unreal.ChildActorComponent, 'RoofBofors')
    turret.set_editor_property('child_actor_class', unreal.load_object(None, BOFORS_TURRET))
    location = (BASE_LOCATION[0] + TURRET_OFFSET_TURNED[0], BASE_LOCATION[1] + TURRET_OFFSET_TURNED[1],
                BASE_LOCATION[2] + TURRET_OFFSET_TURNED[2])
    place(turret, location, BASE_YAW)
    REPORT['turret'] = location


def build_nets(bp):
    # SM_Rus_CamoNetLong_Net: x -882..552, y -771..754, z -118..491. Squeezed to 5.6 m along X over the open hall middle.
    hall_scale = (0.39, 1.0, 1.0)
    static_part(bp, 'HQ_CamoNetHall', NETS + 'SM_Rus_CamoNetLong_Net', (52.0 + 165.0 * hall_scale[0], 22.0, -6.0), 0.0,
                hall_scale)
    # SM_Rus_CamoNetDark: x -364..378, y -671..406, z 0..407; turned so its long side runs along the back yard (X).
    static_part(bp, 'HQ_CamoNetYard', NETS + 'SM_Rus_CamoNetDark', (40.0, 660.0, 0.0), 90.0, (0.62, 0.62, 0.62))


def socket_transform(skeletal_mesh, anim, time):
    socket = skeletal_mesh.find_socket('GunSocket')
    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property('optional_skeletal_mesh', skeletal_mesh)
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, time, options)
    bone = unreal.AnimPoseExtensions.get_bone_pose(pose, socket.get_editor_property('bone_name'),
                                                   unreal.AnimPoseSpaces.WORLD)
    relative = unreal.Transform(socket.get_editor_property('relative_location'),
                                socket.get_editor_property('relative_rotation'),
                                socket.get_editor_property('relative_scale'))
    return relative * bone


def build_guards(bp):
    skeletal = unreal.load_asset(SOLDIER)
    look = unreal.load_asset(SOVIET_LOOK) if EAL.does_asset_exist(SOVIET_LOOK) else None
    slots = len(skeletal.get_editor_property('materials'))
    for name, location, facing, anim_path in GUARDS:
        anim = unreal.load_asset(anim_path)
        if anim is None:
            fail('no anim ' + anim_path)
            continue
        comp = component(bp, unreal.SkeletalMeshComponent, name)
        comp.set_editor_property('skeletal_mesh_asset', skeletal)
        comp.set_editor_property('override_materials', [look] * slots if look else [])
        comp.set_editor_property('animation_mode', unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        data = unreal.SingleAnimationPlayData()
        data.set_editor_property('anim_to_play', anim)
        data.set_editor_property('saved_looping', True)
        data.set_editor_property('saved_playing', True)
        data.set_editor_property('saved_position', 0.0)
        data.set_editor_property('saved_play_rate', 1.0)
        comp.set_editor_property('animation_data', data)
        comp.set_editor_property('visibility_based_anim_tick_option',
                                 unreal.VisibilityBasedAnimTickOption.ONLY_TICK_POSE_WHEN_RENDERED)
        comp.set_editor_property('enable_update_rate_optimizations', True)
        place(comp, location, facing - 90.0)
        looks_only(comp)
        weapon = unreal.Transform(WEAPON_LOCATION, WEAPON_ROTATION, unreal.Vector(1.0, 1.0, 1.0))
        rifle_pose = weapon * socket_transform(skeletal, anim, 0.0)
        rifle = component(bp, unreal.StaticMeshComponent, name + 'Rifle', name)
        rifle.set_editor_property('static_mesh', unreal.load_asset(RIFLE))
        rifle.set_editor_property('relative_location', rifle_pose.translation)
        rifle.set_editor_property('relative_rotation', rifle_pose.rotation.rotator())
        rifle.set_editor_property('relative_scale3d', unreal.Vector(1.0, 1.0, 1.0))
        looks_only(rifle)
    REPORT['soviet_look'] = bool(look)


def build_logic(bp):
    turret = component(bp, unreal.NomadicBuildingTurretComponent, 'NomadicBuildingTurret', None)
    turret.set_editor_property('M_ChildActorComponentName', 'RoofBofors')
    turret.set_editor_property('M_RangeMultiplier', 3.0)
    component(bp, unreal.NomadicBuildingDecorComponent, 'NomadicBuildingDecor', None)


def main():
    bp = make_blueprint()
    _, named = handles_by_name(bp)
    if MESH_PARENT not in named:
        raise RuntimeError('no ' + MESH_PARENT + ' in ' + HQ)
    build_roof(bp)
    build_nets(bp)
    build_guards(bp)
    build_logic(bp)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False):
        fail('save failed ' + HQ)
    REPORT['components'] = sorted(handles_by_name(bp)[1].keys())
    REPORT['failures'] = FAILURES
    with open(OUT + 'build.json', 'w') as handle:
        json.dump(REPORT, handle, indent=1)
    log('done failures=%d' % len(FAILURES))


main()
