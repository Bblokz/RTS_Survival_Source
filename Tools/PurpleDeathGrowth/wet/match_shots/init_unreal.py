"""Photographs a real match from outside the game's code. The engine's Python plugin runs this file at the start when UE_PYTHONPATH names this folder.
It does nothing unless the command line has -PDMatchShots=<list>. Lines of the list: <seconds since the match began> view x y z distance pitch yaw | shot <path> | exec <console command>.
Never use -PurpleDeathScript in a match: it unpauses the world on every tick, and the start check then refuses the match (world_changed)."""
import re
import unreal as E

FILE = re.search(r"-PDMatchShots=(\S+)", E.SystemLibrary.get_command_line())


class Shots:
    def __init__(self, path):
        self.lines = sorted(((float(a.split(" ", 1)[0]), a.split(" ", 1)[1].strip()) for a in open(path) if a.strip()), key=lambda a: a[0])
        self.place, self.player, self.look, self.began = None, None, 0, False
        self.handle = E.register_slate_post_tick_callback(self.tick)
        E.log("PD_MATCH %d lines from %s" % (len(self.lines), path))

    def find(self):
        for c in E.ObjectIterator(E.PlayerController):
            try:
                if c.get_world() and c.is_local_player_controller() and c.get_editor_property("player_camera_manager") and "Coop_Paris" in c.get_world().get_name():
                    return c
            except Exception:
                pass

    def tick(self, _):
        try:
            self.step()
        except Exception as e:
            E.log_error("PD_MATCH stopped: %r" % e)
            E.unregister_slate_post_tick_callback(self.handle)

    def step(self):
        if not self.lines and not self.place:
            return
        if not self.began:
            self.look += 1
            if self.look % 30:
                return
            self.player = self.find()
            if not self.player or E.GameplayStatics.get_time_seconds(self.player) <= 1:      # the frozen map stands at 0
                return
            self.began = True
            E.log("PD_MATCH the match has begun")
        now = E.GameplayStatics.get_time_seconds(self.player)
        eye = self.player.get_editor_property("player_camera_manager")
        while self.lines and self.lines[0][0] <= now:
            line = self.lines.pop(0)[1]
            what, rest = line.split(" ", 1)
            if what == "view":
                x, y, z, far, pitch, yaw = [float(a) for a in rest.split()[:6]]
                turn = E.Rotator(roll=0, pitch=pitch, yaw=yaw)
                f = E.MathLibrary.get_forward_vector(turn)
                self.place = (E.Vector(x - f.x * far, y - f.y * far, z - f.z * far), turn)
            elif what == "shot":
                at = eye.get_camera_location()
                E.log("PD_MATCH %.1f shot %s camera %.0f %.0f %.0f wanted %.0f %.0f %.0f" % (now, rest, at.x, at.y, at.z, self.place[0].x, self.place[0].y, self.place[0].z))
                E.SystemLibrary.execute_console_command(self.player, "SHOT FILENAME=%s -nosuffix" % rest, self.player)
            else:
                E.log("PD_MATCH %.1f %s" % (now, line))
                E.SystemLibrary.execute_console_command(self.player, rest, self.player)
        if self.place:
            # the camera manager looks from where it stands when it is its own target
            if self.player.get_view_target() != eye:
                self.player.set_view_target_with_blend(eye)
            eye.set_actor_location_and_rotation(self.place[0], self.place[1], False, True)


if FILE:
    PD_MATCH_SHOTS = Shots(FILE.group(1))
