"""GPU editor: render contact-sheet tiles of source clips (on Manny) next to their RT_ retargets (on the crew meshes).
Run through run_full_editor.sh (it holds the render lock):  bash run_full_editor.sh render_tiles.py
Config: Saved/CrewEscape/Anims/render_cfg.json  {"clips": [<source clip path>, ...], "frames": 8, "tile": 320,
         "tag": "v1"}. Tiles go to Saved/CrewEscape/Anims/tiles/<tag>/, bone data to tiles/<tag>/tiles.json.
Compose the sheets afterwards with make_sheets.py (system python + PIL).

Every tile is its own SkeletalMeshActor (posed through animation_data at a saved position) with its own grid slab,
captured orthographically with a show-only list, a slate tick after posing. Nothing is saved.
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

CFG_FILE = C.ROOT_DIR + 'render_cfg.json'
CFG = json.load(open(CFG_FILE)) if os.path.exists(CFG_FILE) else {}
CLIPS = CFG.get('clips', [C.FAL + 'LedgeClimb/anim_LedgeClimb_ClimbUp', C.FAL + 'LandingRoll/anim_LandRoll_R',
                          C.AR + 'AS_CrawlForward', C.FAL + 'UnarmedProne/anim_Prone_Fwd_Loop_R'])
FRAMES = CFG.get('frames', 8)
TILE = CFG.get('tile', 320)
TAG = CFG.get('tag', 'v1')
OUT = C.ROOT_DIR + 'tiles/' + TAG + '/'
BASE_Z = 3000.0
SPACING = 1500.0
PITCH = 0.0
BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'lowerarm_l',
         'lowerarm_r', 'calf_l', 'calf_r', 'spine_03', 'upperarm_l', 'upperarm_r', 'thigh_l', 'thigh_r']


def pack_mesh(clip):
    for info in C.PACKS.values():
        if clip in info['clips']:
            return info['mesh']
    return C.PACKS['FAL']['mesh']


ROWS = [('manny', None), ('scavenger', C.CREW_MESHES['scavenger']), ('soviet', C.CREW_MESHES['soviet'])]


class Job:
    def __init__(self):
        self.t = 0.0
        self.mark = 0.0
        self.phase = 'wait'
        self.log = []
        self.tiles = []
        self.queue = []
        self.handle = None

    def say(self, msg):
        self.log.append(str(msg))
        unreal.log('CERENDER ' + str(msg))

    def finish(self):
        import json as _json
        import unreal as _u
        if self.phase == 'done':
            return
        self.phase = 'done'
        os.makedirs(OUT, exist_ok=True)
        _json.dump({'log': self.log, 'tiles': self.tiles}, open(OUT + 'tiles.json', 'w'), indent=1)
        _u.SystemLibrary.quit_editor()

    def world(self):
        import unreal as _u
        return _u.get_editor_subsystem(_u.UnrealEditorSubsystem).get_editor_world()

    def pose_all(self):
        import unreal as _u
        eas = _u.get_editor_subsystem(_u.EditorActorSubsystem)
        slab_mesh = _u.load_asset('/Engine/BasicShapes/Cube')
        grid = _u.load_asset('/Engine/EngineMaterials/WorldGridMaterial')
        for ci, clip in enumerate(CLIPS):
            src = _u.load_asset(clip)
            # A clip that is already on InfantryMaster (a control, e.g. an existing game clip) plays on the crew rows only.
            control = not any(clip in info['clips'] for info in C.PACKS.values())
            rt = src if control else _u.load_asset(C.rt_path(clip))
            if src is None or rt is None:
                self.say(f'missing clip {clip} src={src} rt={rt}')
                continue
            length = src.get_play_length()
            times = [length * i / (FRAMES - 1) for i in range(FRAMES)]
            times[-1] = max(0.0, length - 1.0 / 60.0)
            for ri, (row, mesh_path) in enumerate(ROWS):
                if control and row == 'manny':
                    continue
                anim = src if row == 'manny' else rt
                mesh = _u.load_asset(pack_mesh(clip) if row == 'manny' else mesh_path)
                for fi, tm in enumerate(times):
                    base = _u.Vector(ci * SPACING * 3, (ri * FRAMES + fi) * SPACING, BASE_Z)
                    act = eas.spawn_actor_from_class(_u.SkeletalMeshActor, base,
                                                     _u.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
                    act.set_actor_label(f'CETile_{ci}_{row}_{fi}')
                    comp = act.skeletal_mesh_component
                    comp.set_skinned_asset_and_update(mesh)
                    comp.set_update_animation_in_editor(True)
                    comp.set_animation_mode(_u.AnimationMode.ANIMATION_SINGLE_NODE)
                    play = _u.SingleAnimationPlayData()
                    play.set_editor_property('anim_to_play', anim)
                    play.set_editor_property('saved_position', tm)
                    play.set_editor_property('saved_play_rate', 0.0)
                    play.set_editor_property('saved_playing', False)
                    comp.set_editor_property('animation_data', play)
                    comp.set_animation(anim)
                    comp.set_position(tm, False)
                    comp.set_editor_property('bounds_scale', 4.0)
                    slab = eas.spawn_actor_from_class(_u.StaticMeshActor, base + _u.Vector(0, 0, -10.0))
                    slab.set_actor_label(f'CETileSlab_{ci}_{row}_{fi}')
                    smc = slab.static_mesh_component
                    smc.set_static_mesh(slab_mesh)
                    smc.set_material(0, grid)
                    slab.set_actor_scale3d(_u.Vector(12.0, 12.0, 0.2))
                    self.queue.append({'clip': clip, 'ci': ci, 'row': row, 'ri': ri, 'fi': fi, 'time': tm,
                                       'actor': act, 'slab': slab, 'base': base})
        self.say(f'posed {len(self.queue)} tiles')

    def measure_tile(self, q):
        comp = q['actor'].skeletal_mesh_component
        base = q['base']
        pts = {}
        for b in BONES:
            p = comp.get_socket_location(b) - base
            pts[b] = [round(p.x, 1), round(p.y, 1), round(p.z, 1)]
        return pts

    def shoot(self):
        import unreal as _u
        world = self.world()
        eas = _u.get_editor_subsystem(_u.EditorActorSubsystem)
        cam = eas.spawn_actor_from_class(_u.SceneCapture2D, _u.Vector(0, 0, BASE_Z))
        cap = cam.capture_component2d
        rt = _u.RenderingLibrary.create_render_target2d(world, TILE, TILE, _u.TextureRenderTargetFormat.RTF_RGBA8)
        cap.set_editor_property('texture_target', rt)
        cap.set_editor_property('capture_source', _u.SceneCaptureSource.SCS_BASE_COLOR)
        cap.set_editor_property('projection_type', _u.CameraProjectionMode.ORTHOGRAPHIC)
        cap.set_editor_property('capture_every_frame', False)
        cap.set_editor_property('capture_on_movement', False)
        cap.set_editor_property('primitive_render_mode', _u.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
        os.makedirs(OUT, exist_ok=True)
        for q in self.queue:
            q['pts'] = self.measure_tile(q)
        # Framing per clip and view: one ortho width per clip and view (largest body extent over all rows and
        # frames, and the union of heights); each tile is centred horizontally on its own body, so sizes compare.
        frames = {}
        for q in self.queue:
            f = frames.setdefault(q['ci'], {'z': [], 'wx': 0.0, 'wy': 0.0})
            xs = [p[0] for p in q['pts'].values()]
            ys = [p[1] for p in q['pts'].values()]
            f['z'] += [p[2] for p in q['pts'].values()]
            f['wx'] = max(f['wx'], max(xs) - min(xs))
            f['wy'] = max(f['wy'], max(ys) - min(ys))
        for q in self.queue:
            f = frames[q['ci']]
            zmin, zmax = min(min(f['z']), 0.0) - 25, max(f['z']) + 30
            xs = [p[0] for p in q['pts'].values()]
            ys = [p[1] for p in q['pts'].values()]
            for view in ['side', 'front']:
                if view == 'side':
                    width = max(f['wy'] + 70, zmax - zmin, 200.0) * 1.05
                    centre = _u.Vector(0, (min(ys) + max(ys)) / 2, (zmin + zmax) / 2)
                    eye = centre + _u.Vector(-3000, 0, 0)
                    rot = _u.Rotator(roll=0.0, pitch=PITCH, yaw=0.0)
                else:
                    width = max(f['wx'] + 70, zmax - zmin, 200.0) * 1.05
                    centre = _u.Vector((min(xs) + max(xs)) / 2, 0, (zmin + zmax) / 2)
                    eye = centre + _u.Vector(0, 3000, 0)
                    rot = _u.Rotator(roll=0.0, pitch=PITCH, yaw=-90.0)
                cap.set_editor_property('ortho_width', width)
                cam.set_actor_location_and_rotation(q['base'] + eye, rot, False, False)
                cap.clear_show_only_components()
                cap.show_only_actor_components(q['actor'], False)
                cap.show_only_actor_components(q['slab'], False)
                cap.capture_scene()
                name = f'{q["ci"]:02d}_{q["row"]}_{view}_{q["fi"]}.png'
                _u.RenderingLibrary.export_render_target(world, rt, OUT, name)
                self.tiles.append({'clip': q['clip'], 'row': q['row'], 'view': view, 'frame': q['fi'],
                                   'time': round(q['time'], 3), 'file': OUT + name, 'pts': q['pts'],
                                   'ortho_width': round(width, 1)})
        self.say(f'shot {len(self.tiles)} tiles')

    def tick(self, delta):
        self.t += delta
        if self.phase == 'done' or getattr(self, 'busy', False):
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
        except Exception:  # noqa: BLE001 - report and quit, never hang the throwaway editor
            import traceback
            self.say('ERROR ' + traceback.format_exc())
            self.busy = False
            self.finish()


JOB = Job()
JOB.handle = unreal.register_slate_post_tick_callback(JOB.tick)
JOB.say(f'render_tiles loaded: {len(CLIPS)} clips, tag {TAG}')
