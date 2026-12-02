"""Ger_Berlin cemetery wall: every tank class drives through it, infantry are kept out (owner, 2026-12-02).

The wall used to be plain StaticMeshActors (church kit SM_Church_GraveWall_A/_B, SM_Church_GatePost) carved into the
navmesh: nothing crossed it. Now each piece is a breach wall on the fence system (Docs/Environment/WallChunkDamage.md):
- UWallTankBreachComponent in AnyVehicle mode: light, medium and heavy vehicles of every side cut a jagged gap where the
  hull passes (dust cloud, collapse sound, brick rubble, rubble decal); the piece loses health for the face removed and
  crumbles in place when it dies (Crumble=1: no sink, no vanish). Infantry: UNavArea_BreachableAnyVehicle at play (the
  filter excludes characters) and RTS_NavArea_BlockChar in the baked navmesh; the mesh stays out of the navmesh.
- Field holes for shells on MI_BerlinRuin_Wall_HolesField (the wall's own MI_BerlinRuin_Wall), ruin-kit brick debris.

Blueprints are copies of BP_Dest_PostApo_ConcreteFence (DestructableEnvActor, StaticMesh + WallHoleDamage +
WallTankBreach + RTSNavCollisionEnvObstacle; death graph already rewired for crumble: no VerticalDestruction):
    BP_CMT_11_GraveWall_A, BP_CMT_12_GraveWall_B (broken, rubble slot 1 keeps its material), BP_CMT_13_GatePost.

Run in an editor with no map holding instances of these Blueprints (stale per-instance override trap), i.e. BEFORE
cmt_wall_swap.swap(). build(save=False) compiles in memory only.
"""
import unreal

EAL = unreal.EditorAssetLibrary
HOME = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery'
CHURCH = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Church'
SOURCE_BP = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/BP_Dest_PostApo_ConcreteFence'
FIELD_MI = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Wall_HolesField'
DEBRIS = '|'.join('/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Debris/SM_BerlinRuin_Debris_%d' % i
                  for i in range(6))
DUST = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/FX/NS_Deploy_HeavyDust'
SOUND = '/Game/RTS_Survival/StarterContent/Audio/Collapse_Cue'
ATTENUATION = '/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse'
CONCURRENCY = '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse'
NAV_AREA = '/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/RTS_NavArea_BlockChar'

# Brick wall, 88 cm: every class breaks it but loses some speed; the gap tears a bit wider than the hull and the
# brick over it holds steeper than the Rus concrete V. Crumble on death, real-size brick rubble.
ARGS = {
    'AnyVehicle': 1, 'Crumble': 1, 'MeshNoNav': 'StaticMesh', 'NavHalfDepth': 110, 'SideMargin': 40, 'VSlope': 0.3,
    'EdgeBand': 70, 'StubHeight': 20, 'RubblePieces': 30, 'RubbleMaxScale': 1.6,
    'LightShare': 0.6, 'MediumShare': 0.7, 'HeavyShare': 0.8,
}
# name: (mesh, wall line in mesh space (runs along X), thickness, health)
PIECES = {
    'BP_CMT_11_GraveWall_A': ('SM_Church_GraveWall_A', '-200,0;241,0', 88, 700.0),
    'BP_CMT_12_GraveWall_B': ('SM_Church_GraveWall_B', '-200,0;241,0', 88, 600.0),
    'BP_CMT_13_GatePost': ('SM_Church_GatePost', '-48,0;48,0', 96, 500.0),
}


def log(message):
    unreal.log_warning('CMT_WALL ' + message)


def _mesh_template(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = lib.get_data(handle)
        if str(lib.get_variable_name(data)) == 'StaticMesh':
            return lib.get_object(data)
    raise RuntimeError(bp.get_name() + ': no StaticMesh component')


def ensure_blueprint(name, mesh_name, health):
    path = HOME + '/' + name
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(SOURCE_BP, path)
    if bp is None:
        raise RuntimeError('could not create ' + path)
    comp = _mesh_template(bp)
    comp.set_editor_property('static_mesh', unreal.load_asset(CHURCH + '/' + mesh_name))
    comp.set_editor_property('override_materials', [])
    comp.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    comp.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    comp.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('health', float(health))
    return bp


def build(save=True):
    extra = ' '.join('%s=%s' % kv for kv in ARGS.items())
    for name, (mesh_name, line, thickness, health) in PIECES.items():
        bp = ensure_blueprint(name, mesh_name, health)
        command = ('RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=%s Thickness=%d %s SetDebris=%s '
                   'NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s'
                   % (HOME, name, FIELD_MI, line, thickness, extra, DEBRIS, NAV_AREA, DUST, SOUND, ATTENUATION,
                      CONCURRENCY, '' if save else ' NoSave=1'))
        log(command)
        unreal.SystemLibrary.execute_console_command(None, command)
        unreal.get_default_object(bp.generated_class()).set_editor_property('health', float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
    return list(PIECES)
