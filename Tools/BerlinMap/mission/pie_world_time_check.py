"""PIE check (2026-12-08) that world time keeps running on Ger_Berlin in a headless editor. NEVER saves: the short
division-entry delays are set on the editor world's mission manager in memory only, and the throwaway editor quits
without saving.

    run_berlin_py.ps1 -Script <this file> -Tag WORLDTIME   (headless throwaway editor on Ger_Berlin)

Unit-intel and field-manual info takeovers pause the game until the player clicks Continue; nobody clicks in a headless
run, so world time stops at the first one. Each 10 s sample logs world time, the pause flag and the takeovers in the
viewport; once world time has not moved for two samples while paused, the takeovers are dismissed (and from then on
whenever the game is paused). The last line reports the max world time reached.
"""
import unreal

FIRST_DELAY = 15.0
GAP = 20.0
RUN_SECONDS_AFTER_START = 200.0
SAMPLE_SECONDS = 10.0
STALLED_SAMPLES_BEFORE_DISMISS = 2


class WorldTimeCheck:
    def __init__(self):
        self.phase = 'setup'
        self.t = 0.0
        self.mark = 0.0
        self.next_sample = 0.0
        self.handle = None
        self.max_world_t = 0.0
        self.last_world_t = -1.0
        self.stalled_samples = 0
        self.dismiss_on_pause = False
        self.dismissed = []
        self.dismissed_paths = set()

    def log(self, message):
        unreal.log_warning('WORLDTIME %.1f %s' % (self.t, message))

    def game_world(self):
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()

    def finish(self):
        self.phase = 'done'
        unreal.unregister_slate_post_tick_callback(self.handle)
        try:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        except Exception:  # noqa: BLE001
            pass
        self.log('DONE')
        unreal.SystemLibrary.quit_editor()

    def setup(self):
        world = unreal.EditorLevelLibrary.get_editor_world()
        for manager in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionManager):
            settings = manager.get_editor_property('division_entry_settings')
            settings.set_editor_property('first_division_delay_seconds', FIRST_DELAY)
            settings.set_editor_property('seconds_between_divisions', GAP)
            manager.set_editor_property('division_entry_settings', settings)
        self.log('division delays set to %.0f/%.0f (unsaved)' % (FIRST_DELAY, GAP))

    def takeovers_in_viewport(self, world):
        found = []
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if widget.get_world() != world or not widget.is_in_viewport():
                continue
            if 'Takeover' in widget.get_class().get_name():
                found.append(widget)
        return found

    def dismiss_takeovers(self, world):
        for widget in self.takeovers_in_viewport(world):
            if not hasattr(widget, 'on_clicked_continue') or widget.get_path_name() in self.dismissed_paths:
                continue
            self.dismissed_paths.add(widget.get_path_name())
            name = widget.get_class().get_name()
            widget.on_clicked_continue()
            self.dismissed.append(name)
            self.log('dismissed %s at world_t=%.1f' % (name, self.max_world_t))

    def sample(self):
        world = self.game_world()
        world_t = unreal.GameplayStatics.get_time_seconds(world)
        paused = unreal.GameplayStatics.is_game_paused(world)
        takeovers = [w.get_class().get_name() for w in self.takeovers_in_viewport(world)]
        self.max_world_t = max(self.max_world_t, world_t)
        self.stalled_samples = self.stalled_samples + 1 if abs(world_t - self.last_world_t) < 0.01 else 0
        self.last_world_t = world_t
        self.log('world_t=%.1f paused=%s takeovers=%s stalled=%d' % (world_t, paused, takeovers,
                                                                    self.stalled_samples))
        if paused and self.stalled_samples >= STALLED_SAMPLES_BEFORE_DISMISS:
            self.dismiss_on_pause = True

    def tick(self, delta):
        if self.phase == 'done':
            return
        self.t += delta
        try:
            if self.phase == 'setup':
                if self.t > 5.0:
                    self.setup()
                    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
                    self.phase, self.mark = 'wait_pie', self.t
            elif self.phase == 'wait_pie':
                world = self.game_world()
                if world is not None and self.t - self.mark > 15.0:
                    unreal.GameplayStatics.get_player_controller(world, 0).call_method('ClickedStartGameButton')
                    self.log('pressed start')
                    self.phase, self.mark, self.next_sample = 'run', self.t, self.t
            elif self.phase == 'run':
                if self.t >= self.next_sample:
                    self.next_sample = self.t + SAMPLE_SECONDS
                    self.sample()
                world = self.game_world()
                if self.dismiss_on_pause and unreal.GameplayStatics.is_game_paused(world):
                    self.dismiss_takeovers(world)
                if self.t - self.mark > RUN_SECONDS_AFTER_START:
                    self.sample()
                    self.log('RESULT max_world_t=%.1f dismissed=%s' % (self.max_world_t, self.dismissed))
                    self.finish()
            elif self.t > 600.0:
                self.log('TIMEOUT in phase ' + self.phase)
                self.finish()
        except Exception as error:  # noqa: BLE001
            self.log('ERROR %s: %r' % (self.phase, error))
            self.finish()


_world_time_check = WorldTimeCheck()
_world_time_check.handle = unreal.register_slate_post_tick_callback(_world_time_check.tick)
