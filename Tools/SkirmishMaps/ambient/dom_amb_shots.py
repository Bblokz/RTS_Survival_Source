"""PIE pictures of the Domruine ambient setups (searchlight, pew fire, roof drip) in a throwaway GPU editor; never saves.

Same rig as wind/dom_wind_shots.py: place test actors in the editor world (unsaved), start PIE, take the player's view
with a test camera (HighResShot's camera argument is ignored in PIE), shoot on/off pairs, end PIE, quit.
AMB_TAG names the output folder; AMB_PARAMS (JSON {"search": {...}, "fire": {...}, "drip": {...}}) overrides BP vars.
"""
import json
import math
import os
import sys
import time

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps"
if TOOLS not in sys.path:
    sys.path.append(TOOLS)

HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Ambient/"
TAG = os.environ.get("AMB_TAG", "a1")
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/shots/amb_%s/" % TAG
PARAMS = json.loads(os.environ.get("AMB_PARAMS", "{}"))
TEST_CAMERA = "AMBX_TestCamera"
# test spots (south half): a pew fire beside the south-transept pews; drips at the foot of three tall broken walls
FIRE = (-21400.0, 14700.0, 15.0)                  # x, y, yaw
DRIPS = {"drip": (-16150.0, -17200.0, 0.0), "drip2": (-17600.0, 7800.0, 0.0), "drip3": (-14650.0, 17800.0, 0.0)}
DRIP = DRIPS["drip"]
SEARCH_RANGE, SEARCH_HEIGHT = 30000.0, 6000.0     # the lamp: 300 m west of the drip spot, 60 m up (flak tower)
GAME_ARM, GAME_PITCH, GAME_FOV = 5200.0, -70.0, 90.0   # the real gameplay camera at its farthest
# (name, target key, dx, dy, arm, pitch, camera yaw, fov, shown keys, seconds to wait before)
SHOTS = [
    ("search_game", "drip", 0.0, -1500.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, ("search",), 3.0),
    ("search_off", "drip", 0.0, -1500.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, (), 2.0),
    ("search_mid", "drip", 0.0, -1500.0, 3000.0, GAME_PITCH, 0.0, GAME_FOV, ("search",), 2.0),
    ("search_side", "drip", -2500.0, -6000.0, 6000.0, -30.0, 30.0, 70.0, ("search",), 2.0),
    ("fire_game", "fire", 0.0, 0.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, ("fire",), 2.0),
    ("fire_off", "fire", 0.0, 0.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, (), 2.0),
    ("fire_close", "fire", 0.0, 0.0, 2000.0, -50.0, 20.0, 60.0, ("fire",), 2.0),
    ("drip_game", "drip", 0.0, 0.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, ("drip", "drip2", "drip3"), 2.0),
    ("drip_off", "drip", 0.0, 0.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, (), 2.0),
    ("drip_mid", "drip", 0.0, 0.0, 2200.0, GAME_PITCH, 0.0, GAME_FOV, ("drip", "drip2", "drip3"), 2.0),
    ("drip_close", "drip", 0.0, 0.0, 800.0, -55.0, 0.0, 60.0, ("drip",), 1.3),
    ("drip2_mid", "drip2", 0.0, 0.0, 2200.0, GAME_PITCH, 0.0, GAME_FOV, ("drip", "drip2", "drip3"), 2.0),
    ("drip3_close", "drip3", 0.0, 0.0, 800.0, -55.0, 0.0, 60.0, ("drip3",), 0.9),
    ("search_game2", "drip", 0.0, -1500.0, GAME_ARM, GAME_PITCH, 0.0, GAME_FOV, ("search",), 3.0),
    ("drip3_mid", "drip3", 0.0, 0.0, 2200.0, GAME_PITCH, 0.0, GAME_FOV, ("drip", "drip2", "drip3"), 2.0),
]


def _sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _les():
    return unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def _game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def _console(cmd):
    unreal.SystemLibrary.execute_console_command(_game_world(), cmd)


def _pose(tx, ty, tz, yaw, pitch, dist):
    horiz = dist * math.cos(math.radians(-pitch))
    eye = unreal.Vector(tx - horiz * math.cos(math.radians(yaw)), ty - horiz * math.sin(math.radians(yaw)),
                        tz + dist * math.sin(math.radians(-pitch)))
    return eye, unreal.Rotator(0.0, pitch, yaw)


def _set(actor, values):
    for k, v in values.items():
        actor.set_editor_property(k, unreal.LinearColor(*v) if isinstance(v, list) else v)


class Shots:
    def __init__(self):
        self.t0 = time.time()
        self.phase = "settle"
        self.wait_until = 0.0
        self.busy = False
        self.loaded = False
        self.i = 0
        self.pending = None
        self.spots = {}
        self.labels = {}
        self.game = {}
        self.cam = None
        self.pc = None
        self.done = []
        os.makedirs(OUT, exist_ok=True)

    def spawn(self, key, bp, x, y, z, yaw, values):
        cls = unreal.load_object(None, HOME + bp + "." + bp + "_C")
        a = _sub().spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
        a.set_actor_label("AMBX_" + key)
        _set(a, values)
        self.labels[key] = "AMBX_" + key
        unreal.log("AMB_SHOTS placed %s at (%.0f, %.0f, %.1f) yaw %.0f %s" % (key, x, y, z, yaw, values))
        return a

    def place(self):
        import dom_map_build as D
        D.L()
        fz = D.gz(FIRE[0], FIRE[1])
        self.spots = {"fire": (FIRE[0], FIRE[1], fz)}
        self.spawn("fire", "BP_DOM_PewFire", FIRE[0], FIRE[1], fz, FIRE[2], PARAMS.get("fire", {}))
        for key, (x, y, yaw) in DRIPS.items():
            z = D.gz(x, y)
            self.spots[key] = (x, y, z)
            self.spawn(key, "BP_DOM_RoofDrip", x, y, z, yaw, PARAMS.get("drip", {}))
        dz = self.spots["drip"][2]
        sx, sy = DRIP[0], DRIP[1] - SEARCH_RANGE
        dip = -math.degrees(math.atan2(SEARCH_HEIGHT, SEARCH_RANGE))
        self.spawn("search", "BP_DOM_Searchlight", sx, sy, SEARCH_HEIGHT + dz, 90.0,
                   dict({"PreviewDip": True, "PreviewYaw": 0.0, "DipPitch": dip}, **PARAMS.get("search", {})))
        cam = _sub().spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, 3000.0))
        cam.set_actor_label(TEST_CAMERA)

    def find_game(self):
        world = _game_world()
        names = {v: k for k, v in self.labels.items()}
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
            label = a.get_actor_label()
            if label == TEST_CAMERA:
                self.cam = a
            elif label in names:
                self.game[names[label]] = a
        self.cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        self.cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        self.pc = unreal.GameplayStatics.get_player_controller(world, 0)
        self.pc.set_view_target_with_blend(self.cam, 0.0)
        for k, a in self.game.items():
            comps = [c.get_name() for c in a.get_components_by_class(unreal.ActorComponent)]
            unreal.log("AMB_SHOTS game %s %s comps %s" % (k, a.get_name(), comps))
            for c in a.get_components_by_class(unreal.SceneComponent):
                unreal.log("AMB_SHOTS   %s.%s at %s rot %s scale %s visible %s" % (
                    k, c.get_name(), c.get_world_location(), c.get_world_rotation(), c.get_world_scale(), c.is_visible()))

    def step(self):
        now = time.time()
        if now < self.wait_until:
            return
        if self.phase == "settle":
            if not self.loaded and now - self.t0 > 20.0:
                for bp in ("BP_DOM_PewFire", "BP_DOM_RoofDrip", "BP_DOM_Searchlight"):
                    unreal.load_object(None, HOME + bp + "." + bp + "_C")
                self.loaded = True
            busy = False
            try:
                busy = unreal.ShaderCompilationScreenBPLibrary.are_shaders_compiling()
            except Exception:
                pass
            if busy or now - self.t0 < 60.0:
                self.wait_until = now + 2.0
                return
            _sub().select_nothing()
            self.place()
            _les().editor_request_begin_play()
            self.phase, self.wait_until = "pie", now + 20.0
            return
        if self.phase == "pie":
            if _game_world() is None:
                if now - self.t0 > 600.0:
                    raise RuntimeError("PIE never started")
                self.wait_until = now + 2.0
                return
            unreal.GameplayStatics.set_game_paused(_game_world(), False)
            for cmd in ("t.MaxFPS 0", "r.VSync 0", "ShowFlag.PostProcessMaterial 0"):
                _console(cmd)
            self.find_game()
            self.phase, self.wait_until = "shots", now + 10.0
            return
        if self.phase == "shots":
            if self.pending:
                _console("ShowFlag.PostProcessMaterial 0")
                self.pc.set_view_target_with_blend(self.cam, 0.0)
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + self.pending + ".png", self.cam)
                self.done.append(self.pending)
                self.pending = None
                self.wait_until = now + 1.5
                return
            if self.i >= len(SHOTS):
                _les().editor_request_end_play()
                unreal.log("AMB_SHOTS done %s -> %s" % (self.done, OUT))
                self.phase, self.wait_until = "quit", now + 8.0
                return
            name, key, dx, dy, arm, pitch, yaw, fov, shown, wait = SHOTS[self.i]
            self.i += 1
            for k, a in self.game.items():
                a.set_actor_hidden_in_game(k not in shown)
            x, y, z = self.spots[key]
            eye, rot = _pose(x + dx, y + dy, z + 100.0, yaw, pitch, arm)
            self.cam.set_actor_location_and_rotation(eye, rot, False, True)
            self.cam.camera_component.set_field_of_view(fov)
            self.pending = name
            self.wait_until = now + wait
            return
        if self.phase == "quit":
            unreal.unregister_slate_post_tick_callback(HANDLE[0])
            unreal.SystemLibrary.quit_editor()

    def tick(self, _dt):
        if self.busy:                    # nested Slate ticks from loads / shader progress: never re-enter
            return
        self.busy = True
        try:
            self.step()
        except Exception:
            import traceback
            unreal.log_error("AMB_SHOTS failed " + traceback.format_exc())
            try:
                _les().editor_request_end_play()
            except Exception:
                pass
            self.phase, self.wait_until = "quit", time.time() + 8.0
        finally:
            self.busy = False


RUN = Shots()
HANDLE = [unreal.register_slate_post_tick_callback(RUN.tick)]
