"""Ground pieces of the start camp in Unreal, without graphics. Through run_locked.py ue with cmd.sh:
    STEPS=build   materials MI_VEL_CampGround_* and Blueprints BP_VEL_CampGround_* (new names only)
    STEPS=test    in a new process: collision and navigation of every new part, then the game's own placement grid (BP_BuildingGridOverlay) over the whole build radius of 45 m, before and after the
                  pieces are put down at their places, and once more with the stores of the camp as a counter-proof that the grid does see things. The map is never saved.
Result: V:/RR_Velbert/village/test/ground.json"""
import json
import math
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village', 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit', 'D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks', 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain']
import camp_ground as G  # noqa: E402
import cover_build as cb  # noqa: E402

EAL, MEL, SDL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.SubobjectDataBlueprintFunctionLibrary
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/'
GRID = '/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/BuildGrid/BP_BuildingGridOverlay'
ERR = []


def log(m):
    unreal.log_warning('VEL_VIL_GROUND ' + str(m))


def need(p):
    a = unreal.load_asset(p)
    if a is None:
        raise RuntimeError('missing ' + p)
    return a


def make(name, folder, cls, factory):
    p = folder + '/' + name
    return unreal.load_asset(p) if EAL.does_asset_exist(p) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)


def blueprint(name, cls, part, setup):
    f = unreal.BlueprintFactory()
    f.set_editor_property('parent_class', unreal.Actor)
    bp = make(name, ROOT + 'Blueprints', unreal.Blueprint, f)
    named = cb._named(bp)
    if part not in named:
        cb._add_component(bp, named.get('__root__', named['__actor__'])[0], cls, part)
    setup(SDL.get_object(cb._named(bp)[part][1]))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not EAL.save_loaded_asset(bp, False):
        ERR.append('not saved: ' + name)


def build():
    for key, srgb, comp in (('BCO', True, unreal.TextureCompressionSettings.TC_BC7), ('NRS', False, unreal.TextureCompressionSettings.TC_MASKS)):
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = 'V:/RR_Velbert/village/tex/T_VEL_CampGround_%s.png' % key, G.OWN.rsplit('/', 1)[0], 'T_VEL_CampGround_' + key
        t.automated, t.replace_existing, t.save = True, True, False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        x = need(G.OWN + key)
        for p, v in dict(compression_settings=comp, srgb=srgb, address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP).items():
            x.set_editor_property(p, v)
        if not EAL.save_loaded_asset(x, False):
            ERR.append('not saved: ' + x.get_name())
    for k, (atlas, cell, along, across, tint, opacity, rough) in G.DECALS.items():
        i = make('MI_VEL_CampGround_' + k, ROOT + 'Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(i, need(G.MASTER))
        for p, t in (('RubbleBCO', 'BCO'), ('RubbleNRS', 'NRS')):
            MEL.set_material_instance_texture_parameter_value(i, p, need(atlas + t))
        for p, v in dict(Cell=cell, Opacity=opacity, RoughnessMul=rough).items():
            MEL.set_material_instance_scalar_parameter_value(i, p, float(v))
        for p in ('BedTint', 'PieceTint'):
            MEL.set_material_instance_vector_parameter_value(i, p, unreal.LinearColor(*tint, 1))
        MEL.update_material_instance(i)
        if not EAL.save_loaded_asset(i, False):
            ERR.append('not saved: ' + i.get_name())

        def decal(c, i=i, along=along, across=across):
            c.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=-90, yaw=90))
            c.set_editor_property('decal_material', i)
            c.set_editor_property('decal_size', unreal.Vector(G.DEPTH, along, across))                                 # the long side of the picture lies along Y of the decal; the quarter turn above makes it run north
        blueprint('BP_VEL_CampGround_' + k, unreal.DecalComponent, 'Decal', decal)

    wood = make('MI_VEL_CampGround_Board', ROOT + 'Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(wood, need(G.DUCKBOARD).get_material(0))
    if not MEL.set_material_instance_vector_parameter_value(wood, 'Tint', unreal.LinearColor(*G.BOARD_TINT, 1)):
        log('Tint of the duckboard: %s' % MEL.get_material_instance_vector_parameter_value(wood, 'Tint'))
    MEL.update_material_instance(wood)
    if not EAL.save_loaded_asset(wood, False):
        ERR.append('not saved: ' + wood.get_name())

    def board(c):
        c.set_editor_property('static_mesh', need(G.DUCKBOARD))
        c.set_material(0, wood)
        c.set_editor_property('receives_decals', False)                          # or the path would be painted over the boards
        c.set_editor_property('relative_location', unreal.Vector(0, 0, -G.SINK))
        c.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
        c.set_collision_profile_name('NoCollision')
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
        c.set_editor_property('generate_overlap_events', False)
        c.set_editor_property('can_ever_affect_navigation', False)
    blueprint('BP_VEL_CampGround_Duckboard', unreal.StaticMeshComponent, 'Board', board)

    for k in ('Path', 'TentPatch', 'Tyres'):                                                    # first tries of 29 December, never on the map
        for p in (ROOT + 'Blueprints/BP_VEL_CampGround_' + k, ROOT + 'Materials/MI_VEL_CampGround_' + k):
            if EAL.does_asset_exist(p) and not EAL.find_package_referencers_for_asset(p, False):
                EAL.delete_asset(p)


def blocked(grid, world_step, at):
    """The tiles that the game's grid marks as blocked, over the whole build radius: the grid is moved over it like a stamp."""
    ism = grid.get_component_by_class(unreal.InstancedStaticMeshComponent)
    n = ism.get_instance_count()
    out, seen = set(), set()
    reach = math.ceil(4600 / world_step)
    for i in range(-reach, reach + 1):
        for j in range(-reach, reach + 1):
            grid.set_actor_location(unreal.Vector(at[0] + i * world_step, at[1] + j * world_step, at[2]), False, True)
            grid.update_overlaps_for_all_tiles()
            data = list(ism.get_editor_property('per_instance_sm_custom_data'))
            step = len(data) // n
            for k in range(n):
                t = ism.get_instance_transform(k, True)
                q = (round(t.translation.x), round(t.translation.y))
                if math.hypot(q[0] - at[0], q[1] - at[1]) <= 4500:
                    seen.add(q)
                    if data[k * step] > 1.5:
                        out.add(q)
    return out, seen


def test():
    import warsaw_common
    warsaw_common.without_graphics()
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall')
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    spawn = lambda p, at, yaw=0: sub.spawn_actor_from_class(EAL.load_blueprint_class(p), at, unreal.Rotator(roll=0, pitch=0, yaw=yaw))  # noqa: E731
    base = (0.0, 0.0, 0.0)
    grid = spawn(GRID, unreal.Vector(*base))
    n = grid.get_component_by_class(unreal.InstancedStaticMeshComponent).get_instance_count()
    step = math.sqrt(n) * grid.get_cell_size() - grid.get_cell_size()
    before, tiles = blocked(grid, step, base)
    parts = {}
    for k, north, east, yaw, s in G.PLACES:
        a = spawn(ROOT + 'Blueprints/BP_VEL_CampGround_' + k, unreal.Vector(north * 100, east * 100, 0), yaw)
        a.set_actor_scale3d(unreal.Vector(s, s, s))
        for c in a.get_components_by_class(unreal.ActorComponent):
            if isinstance(c, (unreal.BillboardComponent, unreal.ArrowComponent)):                                             # sprites of the editor, not in the game
                continue
            if isinstance(c, unreal.PrimitiveComponent):
                b = c.get_editor_property('static_mesh').get_bounding_box()
                parts[k] = dict(collision=str(c.get_collision_enabled()), navigation=c.get_editor_property('can_ever_affect_navigation'), top=round(c.get_world_location().z + b.max.z * s, 1))
                if c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION or parts[k]['navigation'] or parts[k]['top'] >= 6:
                    ERR.append('%s: %s' % (k, parts[k]))
            elif isinstance(c, unreal.DecalComponent):
                parts[k] = dict(decal=c.get_editor_property('decal_material').get_name(), size=str(c.get_editor_property('decal_size')))
    after, _ = blocked(grid, step, base)
    # counter-proof: things that must be seen. The editor runs no BeginPlay, so the stores get by hand what FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision gives them in the game
    def solid(a):
        for c in a.get_components_by_class(unreal.MeshComponent):
            c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
            c.set_collision_profile_name('BlockAll')
            c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
            log('counter-proof %s %s: %s, hulls %s' % (a.get_name(), c.get_name(), c.get_collision_enabled(), unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_simple_collision_count(c.static_mesh) if isinstance(c, unreal.StaticMeshComponent) and c.static_mesh else '-'))
    cube = sub.spawn_actor_from_object(need('/Engine/BasicShapes/Cube'), unreal.Vector(-1500, 1500, 50))
    cube.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    solid(cube)
    proof_cube, _ = blocked(grid, step, base)
    solid(spawn(ROOT + 'Blueprints/BP_VEL_CampStores', unreal.Vector(1500, 1500, 0)))
    proof, _ = blocked(grid, step, base)
    raw = list(grid.get_component_by_class(unreal.InstancedStaticMeshComponent).get_editor_property('per_instance_sm_custom_data'))
    log('tiles per stamp %d, step %s, values %d of kinds %s; cube %s, stores %s' % (n, step, len(raw), sorted(set(raw[::max(1, len(raw) // n)])), sorted(proof_cube - after), sorted(proof - proof_cube)))
    if not proof_cube - after:
        ERR.append('counter-proof failed: the grid does not see a cube')
    if after - before:
        ERR.append('%d tiles blocked by the new pieces: %s' % (len(after - before), sorted(after - before)[:10]))
    if not proof - proof_cube:
        ERR.append('counter-proof failed: the grid does not see the stores')
    want = math.pi * 45 ** 2 * (100 / grid.get_cell_size()) ** 2
    if len(tiles) < .97 * want:
        ERR.append('only %d of about %d tiles looked at' % (len(tiles), want))
    r = dict(tiles=len(tiles), cell=grid.get_cell_size(), pieces=len(G.PLACES), blocked_before=len(before), blocked_after=len(after), new_blocked=len(after - before), counter_proof_cube=len(proof_cube - after), counter_proof_stores=len(proof - proof_cube), parts=parts, errors=ERR)
    json.dump(r, open('V:/RR_Velbert/village/test/ground.json', 'w'), indent=1)
    log('RESULT %s' % {k: v for k, v in r.items() if k != 'parts'})



def start():
    """Round 7: tiles of the placement grid within 45 m that the camp and the stove cart block, before (saved lists of round 6) and after (draft lists). Everything gets the profile BlockAll, because the editor runs no BeginPlay."""
    import warsaw_common
    warsaw_common.without_graphics()
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall')
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    grid = sub.spawn_actor_from_class(EAL.load_blueprint_class(GRID), unreal.Vector(0, 0, 0))
    n = grid.get_component_by_class(unreal.InstancedStaticMeshComponent).get_instance_count()
    step = math.sqrt(n) * grid.get_cell_size() - grid.get_cell_size()
    tool = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    empty, tiles = blocked(grid, step, (0.0, 0.0, 0.0))
    out = dict(tiles=len(tiles), empty=len(empty))
    V = 'V:/RR_Velbert/'
    for name, files in (('round 6', (V + 'village/before_r7/placement.json', V + 'camps/before_r7/placement.json')), ('round 7', (V + 'village/draft_placement.json', V + 'camps/draft_placement.json'))):
        got, solid = [], []
        for a in [a for f in files for a in json.load(open(f))['actors']]:
            x, y = a['at'][0] + 21000, a['at'][1] + 29600
            if math.hypot(x, y) > 6000:
                continue
            path = a['class'].split('.')[0]
            if path.endswith('Signpost_Camp') and not EAL.does_asset_exist(path):
                path = path.replace('/Village/', '/Village/TrialR7/')
            act = sub.spawn_actor_from_class(EAL.load_blueprint_class(path), unreal.Vector(x, y, 0), unreal.Rotator(roll=0, pitch=0, yaw=a['yaw']))
            if 'Ground' not in a['label']:                                              # decals and duckboards keep what the game gives them: nothing
                for c in act.get_components_by_class(unreal.StaticMeshComponent):
                    if c.get_editor_property('static_mesh') and c.get_name() != 'LampGlass':
                        tool.get_simple_collision_count(c.get_editor_property('static_mesh'))      # waits until the editor has built the mesh; before that the grid sees nothing
                        c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
                        c.set_collision_profile_name('BlockAll')
                        c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
            got.append(act)
            if 'Ground' not in a['label'] and math.hypot(x, y) < 4000:
                solid.append((a['label'], x, y))
        now, _ = blocked(grid, step, (0.0, 0.0, 0.0))
        hit = now - empty
        dist = [math.hypot(q[0], q[1]) for q in hit]
        out[name] = dict(actors=len(got), blocked=len(hit), free=len(tiles - now), nearest=round(min(dist or [0])), inside_30m=sum(d < 3000 for d in dist), solid=len(solid))
        unseen = [k for k, x, y in solid if not any(math.hypot(q[0] - x, q[1] - y) < 450 for q in hit)]
        if unseen or not solid:
            ERR.append('%s: the grid does not see %s' % (name, unseen))
        for act in got:
            sub.destroy_actor(act)
    json.dump(dict(out, errors=ERR), open(V + 'village/test/start_r7.json', 'w'), indent=1)
    log('RESULT %s' % out)


try:
    ERR += G.rules()
    for s in os.environ.get('STEPS', 'build').split(','):
        if s == 'build':
            import held
            if not held.window():
                raise RuntimeError('live folder, and install_window.txt does not name vel-village: nothing done')
        dict(build=build, test=test, start=start)[s]()
except Exception:  # noqa: BLE001
    ERR.append(traceback.format_exc())
log('done, %d errors %s' % (len(ERR), ERR))
