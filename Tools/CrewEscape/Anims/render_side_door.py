"""GPU editor (run through run_side_door_render.sh): mesh contact-sheet tiles of the Side/Door clips on the crew meshes,
WITH root motion (each tile's actor is moved by the clip's root offset at that time), a grey block for the vehicle
below the sill (Y < 0, from the ground up to the origin) and a grid slab at the clip's ground (last key's root Z).
Config: Saved/CrewEscape/Anims/side_door/render_cfg.json
  {"clips": ["AN_CrewEscape_Emerge_Side", ...], "frames": 10, "tile": 300, "tag": "sd1", "rows": ["scavenger"]}
Tiles: Saved/CrewEscape/Anims/side_door/tiles/<tag>/, data tiles.json. Compose with sd_mesh_sheets.py.
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door/'
CFG = json.load(open(ROOT + 'render_cfg.json'))
CLIP_DIR = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/'
CLIPS = CFG['clips']
FRAMES = CFG.get('frames', 10)
TILE = CFG.get('tile', 300)
TAG = CFG.get('tag', 'sd1')
ROWS = CFG.get('rows', ['scavenger'])
OUT = ROOT + 'tiles/' + TAG + '/'
BASE_Z = 3000.0
SPACING = 1500.0
BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'calf_l', 'calf_r']


def root_offset(anim, t):
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property('evaluation_type', unreal.AnimDataEvalType.RAW)
    opts.set_editor_property('should_retarget', False)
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
        unreal.log('CERENDER_SD ' + str(msg))

    def finish(self):
        if self.phase == 'done':
            return
        self.phase = 'done'
        os.makedirs(OUT, exist_ok=True)
        json.dump({'log': self.log, 'tiles': self.tiles}, open(OUT + 'tiles.json', 'w'), indent=1)
        unreal.SystemLibrary.quit_editor()

    def world(self):
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    def box(self, eas, cube, mat, centre, size, label):
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, centre)
        a.set_actor_label(label)
        a.static_mesh_component.set_static_mesh(cube)
        a.static_mesh_component.set_material(0, mat)
        a.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
        return a

    def pose_all(self):
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        cube = unreal.load_asset('/Engine/BasicShapes/Cube')
        grid = unreal.load_asset('/Engine/EngineMaterials/WorldGridMaterial')
        for ci, name in enumerate(CLIPS):
            anim = unreal.load_asset(CLIP_DIR + name)
            length = anim.get_play_length()
            ground = root_offset(anim, length).z
            times = [length * i / (FRAMES - 1) for i in range(FRAMES)]
            for ri, row in enumerate(ROWS):
                mesh = unreal.load_asset(C.CREW_MESHES[row])
                for fi, tm in enumerate(times):
                    base = unreal.Vector(ci * SPACING * 3, (ri * FRAMES + fi) * SPACING, BASE_Z)
                    act = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, base,
                                                     unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
                    act.set_actor_label(f'CESD_{ci}_{row}_{fi}')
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
                    off = root_offset(anim, tm)
                    # vehicle block under the sill (Y<0) and the ground slab, both in clip space around base
                    hull = self.box(eas, cube, grid, base + unreal.Vector(0, -120.0, ground / 2.0),
                                    (160.0, 240.0, max(4.0, -ground)), f'CESD_hull_{ci}_{row}_{fi}')
                    slab = self.box(eas, cube, grid, base + unreal.Vector(0, 150.0, ground - 10.0),
                                    (240.0, 1200.0, 20.0), f'CESD_slab_{ci}_{row}_{fi}')
                    self.queue.append({'clip': name, 'ci': ci, 'row': row, 'ri': ri, 'fi': fi, 'time': tm,
                                       'actor': act, 'extra': [hull, slab], 'base': base,
                                       'off': unreal.Vector(off.x, off.y, off.z), 'ground': ground})
        self.say(f'posed {len(self.queue)} tiles')

    def place(self):
        """Root motion: if the preview locks the root at the actor (expected), move the actor by the root offset."""
        locked = 0
        for q in self.queue:
            comp = q['actor'].skeletal_mesh_component
            r = comp.get_socket_location('root') - q['base']
            if r.length() < 1.0:
                locked += 1
                q['actor'].set_actor_location(q['base'] + q['off'], False, False)
        self.say(f'root locked on {locked}/{len(self.queue)} tiles (moved by the root offset)')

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
            q['pts'] = {b: [round(v, 1) for v in (lambda p: (p.x, p.y, p.z))(comp.get_socket_location(b) - q['base'])]
                        for b in BONES}
        for q in self.queue:
            ys = [p[1] for p in q['pts'].values()]
            zs = [p[2] for p in q['pts'].values()] + [q['ground'], 0.0]
            for view in ['side', 'front']:
                width = 280.0
                cz = (min(zs) + max(zs)) / 2.0
                width = max(width, max(zs) - min(zs) + 60.0)
                if view == 'side':
                    centre = unreal.Vector(0, (min(ys) + max(ys)) / 2.0, cz)
                    eye, rot = centre + unreal.Vector(-3000, 0, 0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0)
                else:
                    centre = unreal.Vector(q['pts']['pelvis'][0], 0, cz)
                    eye, rot = centre + unreal.Vector(0, 3000, 0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0)
                cap.set_editor_property('ortho_width', width)
                cam.set_actor_location_and_rotation(q['base'] + eye, rot, False, False)
                cap.clear_show_only_components()
                cap.show_only_actor_components(q['actor'], False)
                for extra in q['extra']:
                    if view == 'side' or extra is q['extra'][1]:
                        cap.show_only_actor_components(extra, False)
                cap.capture_scene()
                name = f'{q["ci"]:02d}_{q["row"]}_{view}_{q["fi"]}.png'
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
            elif self.phase == 'settle' and self.t - self.mark > 3.0:
                self.busy = True
                self.place()
                self.busy = False
                self.phase, self.mark = 'settle2', self.t
            elif self.phase == 'settle2' and self.t - self.mark > 3.0:
                self.busy = True
                self.shoot()
                self.busy = False
                self.finish()
        except Exception:  # noqa: BLE001 - report and quit, never hang the throwaway editor
            import traceback
            self.say('ERROR ' + traceback.format_exc())
            self.busy = False
            self.finish()


JOB = Job()
JOB.handle = unreal.register_slate_post_tick_callback(JOB.tick)
JOB.say(f'render_side_door loaded: {len(CLIPS)} clips, tag {TAG}')
