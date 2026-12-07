"""GPU editor (roof emerge agent): contact sheets of the AN_CrewEscape_Emerge_* roof clips WITH their root motion
(each tile's actor sits at the clip's root position, so the climb shows) and grey reference geometry behind the body:
roof plate with a 60 cm hatch gap (TurretTop / HullTop), wall + compartment floor (OpenTop), door sill + turret wall
above a 43 cm door (TurretRear). Origin = the hatch socket. Camera: orthographic, level; side = looking along +X.
Run: ROOF_RENDER_TAG=r1 bash run_full_editor.sh roof_render.py   (env ROOF_RENDER_CLIPS=TurretTop,... optional,
ROOF_RENDER_FRAMES=12). Tiles + tiles.json go to Saved/CrewEscape/Anims/roof_tiles/<tag>/; compose with
python roof_sheets.py <tag>. Nothing is saved to content.
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402
import ce_clip_tools as T  # noqa: E402

TAG = os.environ.get('ROOF_RENDER_TAG', 'r1')
KINDS = [k for k in os.environ.get('ROOF_RENDER_CLIPS', 'TurretTop,HullTop,OpenTop,TurretRear').split(',') if k]
FRAMES = int(os.environ.get('ROOF_RENDER_FRAMES', '12'))
TILE = 360
OUT = C.ROOT_DIR + 'roof_tiles/' + TAG + '/'
BASE_Z = 3000.0
SPACING = 1200.0
BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'spine_03',
         'calf_l', 'calf_r']
# Reference boxes per kind: (x0, x1, y0, y1, z0, z1) in cm, origin = socket. Behind the body (x 40..55).
GEOMETRY = {
    'TurretTop': [(40, 55, 30, 160, -8, 0), (40, 55, -160, -30, -8, 0)],
    'HullTop': [(40, 55, 30, 160, -8, 0), (40, 55, -160, -30, -8, 0)],
    'OpenTop': [(40, 55, -3, 3, -125, 0), (40, 55, -170, -3, -129, -121)],
    'TurretRear': [(40, 55, 0, 160, -8, 0), (40, 55, -170, -8, -8, 0), (40, 55, -8, 0, 43, 150)],
}
ROWS = [('scavenger', C.CREW_MESHES['scavenger'])]
if os.environ.get('ROOF_RENDER_SOVIET', '1') == '1':
    ROWS.append(('soviet', C.CREW_MESHES['soviet']))


class Job:
    def __init__(self):
        self.t = 0.0
        self.mark = 0.0
        self.phase = 'wait'
        self.log = []
        self.tiles = []
        self.queue = []
        self.extra = []
        self.busy = False

    def say(self, msg):
        self.log.append(str(msg))
        unreal.log('ROOFRENDER ' + str(msg))

    def finish(self):
        if self.phase == 'done':
            return
        self.phase = 'done'
        os.makedirs(OUT, exist_ok=True)
        json.dump({'log': self.log, 'tiles': self.tiles}, open(OUT + 'tiles.json', 'w'), indent=1)
        unreal.SystemLibrary.quit_editor()

    def world(self):
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    def box(self, eas, cube, grid, base, spec, label):
        x0, x1, y0, y1, z0, z1 = spec
        centre = base + unreal.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
        act = eas.spawn_actor_from_class(unreal.StaticMeshActor, centre)
        act.set_actor_label(label)
        smc = act.static_mesh_component
        smc.set_static_mesh(cube)
        smc.set_material(0, grid)
        act.set_actor_scale3d(unreal.Vector((x1 - x0) / 100.0, (y1 - y0) / 100.0, (z1 - z0) / 100.0))
        return act

    def pose_all(self):
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        cube = unreal.load_asset('/Engine/BasicShapes/Cube')
        grid = unreal.load_asset('/Engine/EngineMaterials/WorldGridMaterial')
        for ci, kind in enumerate(KINDS):
            anim = T.load('AN_CrewEscape_Emerge_' + kind)
            length = anim.get_play_length()
            times = [length * i / (FRAMES - 1) for i in range(FRAMES)]
            for ri, (row, mesh_path) in enumerate(ROWS):
                mesh = unreal.load_asset(mesh_path)
                for fi, tm in enumerate(times):
                    base = unreal.Vector(ci * SPACING * 3, (ri * FRAMES + fi) * SPACING, BASE_Z)
                    root = unreal.AnimPoseExtensions.get_bone_pose(T.pose_at(anim, tm), 'root', T.LOCAL).translation
                    act = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, base + root,
                                                     unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
                    act.set_actor_label(f'RoofTile_{ci}_{row}_{fi}')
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
                    boxes = [self.box(eas, cube, grid, base, spec, f'RoofBox_{ci}_{row}_{fi}_{bi}')
                             for bi, spec in enumerate(GEOMETRY[kind])]
                    self.queue.append({'kind': kind, 'ci': ci, 'row': row, 'fi': fi, 'time': tm, 'actor': act,
                                       'boxes': boxes, 'base': base, 'root': [root.x, root.y, root.z]})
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
        extents = {}
        for q in self.queue:
            comp = q['actor'].skeletal_mesh_component
            q['pts'] = {}
            for b in BONES:
                p = comp.get_socket_location(b) - q['base']
                q['pts'][b] = [round(p.x, 1), round(p.y, 1), round(p.z, 1)]
            e = extents.setdefault(q['kind'], {'x': [], 'y': [], 'z': [0.0]})
            for p in q['pts'].values():
                e['x'].append(p[0])
                e['y'].append(p[1])
                e['z'].append(p[2])
        for q in self.queue:
            e = extents[q['kind']]
            zmin, zmax = min(e['z']) - 25, max(e['z']) + 25
            for view in ['side', 'front']:
                if view == 'side':
                    ymin, ymax = min(e['y']) - 40, max(e['y']) + 40
                    width = max(ymax - ymin, zmax - zmin)
                    centre = unreal.Vector(0, (ymin + ymax) / 2, (zmin + zmax) / 2)
                    eye = centre + unreal.Vector(-3000, 0, 0)
                    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0)
                else:
                    xmin, xmax = min(e['x']) - 40, max(e['x']) + 40
                    width = max(xmax - xmin, zmax - zmin)
                    centre = unreal.Vector((xmin + xmax) / 2, 0, (zmin + zmax) / 2)
                    eye = centre + unreal.Vector(0, 3000, 0)
                    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0)
                cap.set_editor_property('ortho_width', width)
                cam.set_actor_location_and_rotation(q['base'] + eye, rot, False, False)
                cap.clear_show_only_components()
                cap.show_only_actor_components(q['actor'], False)
                for b in q['boxes']:
                    cap.show_only_actor_components(b, False)
                cap.capture_scene()
                name = f'{q["ci"]:02d}_{q["kind"]}_{q["row"]}_{view}_{q["fi"]:02d}.png'
                unreal.RenderingLibrary.export_render_target(world, rt, OUT, name)
                self.tiles.append({'kind': q['kind'], 'row': q['row'], 'view': view, 'frame': q['fi'],
                                   'time': round(q['time'], 3), 'file': OUT + name, 'pts': q['pts'],
                                   'root': q['root'], 'ortho_width': round(width, 1)})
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
        except Exception:  # noqa: BLE001 - report and quit, never hang the throwaway editor
            import traceback
            self.say('ERROR ' + traceback.format_exc())
            self.busy = False
            self.finish()


JOB = Job()
JOB.handle = unreal.register_slate_post_tick_callback(JOB.tick)
JOB.say(f'roof_render loaded: {KINDS}, tag {TAG}')
