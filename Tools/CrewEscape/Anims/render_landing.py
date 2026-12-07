"""Landing/jump agent: contact-sheet tiles of AN_CrewEscape_* clips on the crew meshes, WITH root travel (each tile's
actor is moved by the clip's root translation and the camera is fixed per clip, so travel, height and foot sliding show).
Run in a throwaway GPU editor: bash run_landing_editor.sh render_landing.py
Config: Saved/CrewEscape/Anims/landing/render_cfg.json {"clips": [<asset path>...], "frames": 10, "tile": 320,
        "tag": "v1", "rows": ["scavenger", "soviet"], "views": ["side", "front"]}
Tiles: Saved/CrewEscape/Anims/landing/tiles/<tag>/, then python make_landing_sheets.py <tag>.
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402

ROOT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/'
CFG = json.load(open(ROOT_DIR + 'render_cfg.json'))
CLIPS = CFG['clips']
FRAMES = CFG.get('frames', 10)
TILE = CFG.get('tile', 320)
TAG = CFG.get('tag', 'v1')
ROWS = CFG.get('rows', ['scavenger', 'soviet'])
VIEWS = CFG.get('views', ['side', 'front'])
MESHES = {'scavenger': '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier',
          'soviet': '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier'}
OUT = ROOT_DIR + 'tiles/' + TAG + '/'
BASE_Z = 3000.0
SPACING = 2000.0
BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'lowerarm_l',
         'lowerarm_r', 'calf_l', 'calf_r', 'spine_03', 'upperarm_l', 'upperarm_r', 'thigh_l', 'thigh_r']


def find_mesh(name):
    return unreal.load_asset(MESHES[name])


def root_at(anim, t):
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property('evaluation_type', unreal.AnimDataEvalType.RAW)
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, t, opts)
    return unreal.AnimPoseExtensions.get_bone_pose(pose, 'root', unreal.AnimPoseSpaces.LOCAL).translation


class Job:
    def __init__(self):
        self.t = 0.0
        self.mark = 0.0
        self.phase = 'wait'
        self.log = []
        self.tiles = []
        self.queue = []
        self.busy = False

    def say(self, msg):
        self.log.append(str(msg))
        unreal.log('CELANDRENDER ' + str(msg))

    def finish(self):
        if self.phase == 'done':
            return
        self.phase = 'done'
        os.makedirs(OUT, exist_ok=True)
        json.dump({'log': self.log, 'tiles': self.tiles}, open(OUT + 'tiles.json', 'w'), indent=1)
        unreal.SystemLibrary.quit_editor()

    def world(self):
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    def pose_all(self):
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        slab_mesh = unreal.load_asset('/Engine/BasicShapes/Cube')
        grid = unreal.load_asset('/Engine/EngineMaterials/WorldGridMaterial')
        for ci, clip in enumerate(CLIPS):
            anim = unreal.load_asset(clip)
            if anim is None:
                self.say('missing ' + clip)
                continue
            length = anim.get_play_length()
            times = [length * i / (FRAMES - 1) for i in range(FRAMES)]
            for ri, row in enumerate(ROWS):
                mesh = find_mesh(row)
                for fi, tm in enumerate(times):
                    base = unreal.Vector(ci * SPACING * 3, (ri * FRAMES + fi) * SPACING, BASE_Z)
                    r = root_at(anim, tm)
                    act = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, base + r,
                                                     unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
                    comp = act.skeletal_mesh_component
                    comp.set_skinned_asset_and_update(mesh)
                    comp.set_update_animation_in_editor(True)
                    comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
                    play = unreal.SingleAnimationPlayData()
                    play.set_editor_property('anim_to_play', anim)
                    play.set_editor_property('saved_position', tm)
                    play.set_editor_property('saved_play_rate', 0.0)
                    play.set_editor_property('saved_playing', False)
                    comp.set_editor_property('animation_data', play)
                    comp.set_animation(anim)
                    comp.set_position(tm, False)
                    comp.set_editor_property('bounds_scale', 4.0)
                    slab = eas.spawn_actor_from_class(unreal.StaticMeshActor, base + unreal.Vector(0, 0, -10.0))
                    smc = slab.static_mesh_component
                    smc.set_static_mesh(slab_mesh)
                    smc.set_material(0, grid)
                    slab.set_actor_scale3d(unreal.Vector(16.0, 16.0, 0.2))
                    self.queue.append({'clip': clip, 'ci': ci, 'row': row, 'ri': ri, 'fi': fi, 'time': tm,
                                       'actor': act, 'slab': slab, 'base': base})
        self.say(f'posed {len(self.queue)} tiles')

    def shoot(self):
        world = self.world()
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        cam = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, BASE_Z))
        cap = cam.capture_component2d
        rt = unreal.RenderingLibrary.create_render_target2d(world, TILE, TILE, unreal.TextureRenderTargetFormat.RTF_RGBA8)
        cap.set_editor_property('texture_target', rt)
        cap.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_BASE_COLOR)
        cap.set_editor_property('projection_type', unreal.CameraProjectionMode.ORTHOGRAPHIC)
        cap.set_editor_property('capture_every_frame', False)
        cap.set_editor_property('capture_on_movement', False)
        cap.set_editor_property('primitive_render_mode', unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
        os.makedirs(OUT, exist_ok=True)
        for q in self.queue:
            comp = q['actor'].skeletal_mesh_component
            q['pts'] = {}
            for b in BONES:
                p = comp.get_socket_location(b) - q['base']
                q['pts'][b] = [round(p.x, 1), round(p.y, 1), round(p.z, 1)]
        # One fixed framing per clip and view (union over rows and frames): travel shows as movement across tiles.
        frames = {}
        for q in self.queue:
            f = frames.setdefault(q['ci'], {'x': [], 'y': [], 'z': [], 'wy': 0.0})
            ys = [p[1] for p in q['pts'].values()]
            f['wy'] = max(f['wy'], max(ys) - min(ys))
            for p in q['pts'].values():
                f['x'].append(p[0])
                f['y'].append(p[1])
                f['z'].append(p[2])
        for q in self.queue:
            f = frames[q['ci']]
            zmin, zmax = min(min(f['z']), 0.0) - 20, max(f['z']) + 25
            for view in VIEWS:
                ys = [p[1] for p in q['pts'].values()]
                if view == 'side' and CFG.get('track', True):
                    # Tracking camera: fixed width (largest single-frame body extent), centred on this frame's body.
                    width = max(f['wy'] + 60, zmax - zmin) * 1.04
                    centre = unreal.Vector(0, (min(ys) + max(ys)) / 2, (zmin + zmax) / 2)
                    eye = centre + unreal.Vector(-3000, 0, 0)
                    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0)
                elif view == 'side':
                    width = max(max(f['y']) - min(f['y']) + 60, zmax - zmin) * 1.04
                    centre = unreal.Vector(0, (min(f['y']) + max(f['y'])) / 2, (zmin + zmax) / 2)
                    eye = centre + unreal.Vector(-3000, 0, 0)
                    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0)
                else:
                    width = max(max(f['x']) - min(f['x']) + 60, zmax - zmin) * 1.04
                    centre = unreal.Vector((min(f['x']) + max(f['x'])) / 2, 0, (zmin + zmax) / 2)
                    eye = centre + unreal.Vector(0, 3000 + max(f['y']), 0)
                    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0)
                cap.set_editor_property('ortho_width', width)
                cam.set_actor_location_and_rotation(q['base'] + eye, rot, False, False)
                cap.clear_show_only_components()
                cap.show_only_actor_components(q['actor'], False)
                cap.show_only_actor_components(q['slab'], False)
                cap.capture_scene()
                name = f'{q["ci"]:02d}_{q["row"]}_{view}_{q["fi"]:02d}.png'
                unreal.RenderingLibrary.export_render_target(world, rt, OUT, name)
                self.tiles.append({'clip': q['clip'], 'row': q['row'], 'view': view, 'frame': q['fi'],
                                   'time': round(q['time'], 3), 'file': OUT + name, 'pts': q['pts'],
                                   'ortho_width': round(width, 1)})
        self.say(f'shot {len(self.tiles)} tiles')

    def tick(self, delta):
        self.t += delta
        if self.phase == 'done' or self.busy:
            return
        try:
            if self.t > 900.0:
                self.say('watchdog timeout')
                self.finish()
            elif self.phase == 'wait' and self.t > 12.0:
                self.busy = True
                self.pose_all()
                self.busy = False
                self.phase, self.mark = 'settle', self.t
            elif self.phase == 'settle' and self.t - self.mark > 4.0:
                self.busy = True
                self.shoot()
                self.busy = False
                self.finish()
        except Exception:  # noqa: BLE001
            import traceback
            self.say('ERROR ' + traceback.format_exc())
            self.busy = False
            self.finish()


JOB = Job()
JOB.handle = unreal.register_slate_post_tick_callback(JOB.tick)
JOB.say(f'render_landing loaded: {len(CLIPS)} clips, tag {TAG}')
