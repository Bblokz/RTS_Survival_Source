"""Pictures of BP_DOM_WindBreach in SK_Domruine, in a running game (throwaway GPU editor; never saves the map).

Niagara only simulates in PIE in a throwaway editor (BerlinMap/atmosphere/atm_shots.py), so: place the breach and a
test camera in the editor world (unsaved), start PIE, shoot from the game world, end PIE, quit.

    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject <EditorStartupMap=SK_Domruine> -RenderOffscreen
        "-ExecCmds=py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended

WIND_TAG names the output folder; WIND_PARAMS (JSON) overrides BP variables on the placed actor for look tests.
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

BP = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Wind/BP_DOM_WindBreach"
TAG = os.environ.get("WIND_TAG", "w1")
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/shots/wind_%s/" % TAG
TEST_CAMERA = "WINDX_TestCamera"
TEST_ACTOR = "WINDX_Breach"
# south tower east window: glass centre x, inner wall face y (wall y -26200, half thickness 103 cm)
SPOT = (-5283.0, -26097.0)
YAW = 90.0
GAME_ARM, GAME_PITCH, GAME_FOV = 5000.0, 65.0, 60.0
# (name, target dx, dy from the spot, arm cm, pitch, camera yaw, fov, hide the breach, seconds to wait before)
SHOTS = [
    ("game_out", 0.0, 1800.0, GAME_ARM, -GAME_PITCH, 0.0, GAME_FOV, False, 3.0),
    ("game_out_off", 0.0, 1800.0, GAME_ARM, -GAME_PITCH, 0.0, GAME_FOV, True, 2.0),
    ("game_in", 0.0, 1400.0, 2200.0, -GAME_PITCH, 0.0, GAME_FOV, False, 4.0),
    ("game_in_t2", 0.0, 1400.0, 2200.0, -GAME_PITCH, 0.0, GAME_FOV, False, 3.0),
    ("game_in_t3", 0.0, 1400.0, 2200.0, -GAME_PITCH, 0.0, GAME_FOV, False, 3.0),
    ("close", 0.0, 900.0, 3200.0, -28.0, 300.0, 55.0, False, 2.0),
    ("close_off", 0.0, 900.0, 3200.0, -28.0, 300.0, 55.0, True, 2.0),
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


class Shots:
    def __init__(self):
        self.t0 = time.time()
        self.phase = "settle"
        self.wait_until = 0.0
        self.busy = False
        self.loaded = False
        self.i = 0
        self.pending = None
        self.z = 0.0
        self.cam = None
        self.actor = None
        self.done = []
        os.makedirs(OUT, exist_ok=True)

    def place(self):
        import dom_map_build as D
        D.L()
        self.z = D.gz(*SPOT)
        cls = unreal.load_object(None, BP + ".BP_DOM_WindBreach_C")
        actor = _sub().spawn_actor_from_class(cls, unreal.Vector(SPOT[0], SPOT[1], self.z), unreal.Rotator(0.0, 0.0, YAW))
        actor.set_actor_label(TEST_ACTOR)
        params = json.loads(os.environ.get("WIND_PARAMS", "{}"))
        for k, v in params.items():
            actor.set_editor_property(k, unreal.LinearColor(*v) if isinstance(v, list) else v)
        cam = _sub().spawn_actor_from_class(unreal.CameraActor, unreal.Vector(SPOT[0], SPOT[1], 3000.0))
        cam.set_actor_label(TEST_CAMERA)
        unreal.log("WIND_SHOTS placed at z %.1f with %s" % (self.z, params))

    def find_game(self):
        world = _game_world()
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
            label = a.get_actor_label()
            if label == TEST_CAMERA:
                self.cam = a
            elif label == TEST_ACTOR:
                self.actor = a
        cc = self.cam.camera_component
        cc.set_editor_property("constrain_aspect_ratio", False)
        self.cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        # HighResShot's camera argument is ignored in PIE (w2 pictures all showed the player start): take the view
        pc = unreal.GameplayStatics.get_player_controller(_game_world(), 0)
        pc.set_view_target_with_blend(self.cam, 0.0)
        self.pc = pc
        audio = self.actor.get_component_by_class(unreal.AudioComponent)
        for nc in self.actor.get_components_by_class(unreal.NiagaraComponent):
            unreal.log("WIND_SHOTS niagara %s active %s visible %s asset %s loc %s" % (
                nc.get_name(), nc.is_active(), nc.is_visible(), nc.get_asset(), nc.get_world_location()))
        unreal.log("WIND_SHOTS game actor %s offset %.1f audio playing %s" % (
            self.actor.get_name(), self.actor.get_editor_property("PlayOffset"), audio.is_playing()))

    def step(self):
        now = time.time()
        if now < self.wait_until:
            return
        if self.phase == "settle":
            if not self.loaded and now - self.t0 > 20.0:
                unreal.load_object(None, BP + ".BP_DOM_WindBreach_C")       # load everything it needs up front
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
            self.phase, self.wait_until = "shots", now + 12.0             # streams fill up
            return
        if self.phase == "shots":
            if self.pending:
                _console("ShowFlag.PostProcessMaterial 0")
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + self.pending + ".png", self.cam)
                self.done.append(self.pending)
                self.pending = None
                self.wait_until = now + 1.5
                return
            if self.i >= len(SHOTS):
                _les().editor_request_end_play()
                unreal.log("WIND_SHOTS done %s -> %s" % (self.done, OUT))
                self.phase, self.wait_until = "quit", now + 8.0
                return
            name, dx, dy, arm, pitch, yaw, fov, hide, wait = SHOTS[self.i]
            self.i += 1
            self.actor.set_actor_hidden_in_game(hide)
            eye, rot = _pose(SPOT[0] + dx, SPOT[1] + dy, self.z + 100.0, yaw, pitch, arm)
            self.cam.set_actor_location_and_rotation(eye, rot, False, True)
            self.cam.camera_component.set_field_of_view(fov)
            self.pending = name
            self.wait_until = now + wait
            return
        if self.phase == "quit":
            unreal.unregister_slate_post_tick_callback(HANDLE[0])
            unreal.SystemLibrary.quit_editor()

    def tick(self, _dt):
        # Slate ticks again from inside loads and shader-compile progress bars: never run nested (crash seen
        # 2026-12-09 when a nested tick spawned while NS_SplineDust was half loaded)
        if self.busy:
            return
        self.busy = True
        try:
            self.step()
        except Exception:
            import traceback
            unreal.log_error("WIND_SHOTS failed " + traceback.format_exc())
            try:
                _les().editor_request_end_play()
            except Exception:
                pass
            self.phase, self.wait_until = "quit", time.time() + 8.0
        finally:
            self.busy = False


RUN = Shots()
HANDLE = [unreal.register_slate_post_tick_callback(RUN.tick)]
