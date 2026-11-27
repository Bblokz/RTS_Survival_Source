"""PIE check (2026-11-26): does skipping the Zoo tower tour break Mission_Berlin_Arrival's chain, and does the skip stop
the tour's voice line? Send to my own UECP editor with Ger_Berlin open: python ep.py <port> pie_zoo_skip_chain.py
(never `py` it from inside execute_python).

Starts PIE, presses start, lets the real opening run (location intro -> crater line -> Zoo tour). When the hold-to-skip
prompt is on screen it holds Space through W_HoldToSkip.StartHold (a player's 1 s hold), then logs for 25 s:
Arrival's PlayerHQ variable (set by TryWatchPlayerHQ, i.e. after BP_OnCameraTourFinished), the subtitle strip, the
portrait and the trigger areas. Results: ZOOSKIP lines in the editor log.
"""
import unreal


class ZooSkipCheck:
    STAGE = 'Mission_Berlin_Arrival'
    AFTER_SKIP = 70.0
    DEPLOY_AFTER = 6.0
    TIMEOUT = 220.0

    def __init__(self):
        self.phase = 'begin'
        self.t = 0.0
        self.mark = 0.0
        self.next_sample = 0.0
        self.handle = None
        self.skip_widget = None

    def log(self, message):
        import unreal
        unreal.log_warning(f'ZOOSKIP {self.t:.1f} {message}')

    def game_world(self):
        import unreal
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()

    def finish(self):
        import unreal
        self.phase = 'done'
        unreal.unregister_slate_post_tick_callback(self.handle)
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()

    def find_stage(self, name):
        import unreal
        world = self.game_world()
        for mission in unreal.ObjectIterator(unreal.MissionBase):
            if mission.get_class().get_name().startswith(name) and mission.get_world() == world:
                return mission
        return None

    def skip_prompt(self):
        import unreal
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if 'HoldToSkip' in widget.get_class().get_name() and widget.is_in_viewport():
                return widget
        return None

    def state(self):
        import unreal
        world = self.game_world()
        arrival = self.find_stage(self.STAGE)
        hq = None
        try:
            hq = arrival.get_editor_property('PlayerHQ') if arrival else None
        except Exception as error:  # noqa
            hq = f'n/a {error!r}'
        overlays = [w.get_class().get_name() for w in unreal.ObjectIterator(unreal.UserWidget)
                    if 'CinematicOverlay' in w.get_class().get_name() and w.is_in_viewport()]
        triggers = len(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.load_class(
            None, '/Script/RTS_Survival.TriggerArea'))) if world else -1
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        portrait = None
        try:
            pm = pc.get_player_portrait_manager()
            portrait = pm.get_is_portrait_playing() if pm else None
        except Exception as error:  # noqa
            portrait = f'n/a {error!r}'
        done = arrival.get_is_mission_complete() if arrival else None
        return (f'PlayerHQ={hq.get_name() if hasattr(hq, "get_name") else hq} overlays={overlays} triggers={triggers} '
                f'portrait={portrait} arrivalComplete={done}')

    def tick(self, delta):
        import unreal
        if self.phase == 'done':
            return
        self.t += delta
        try:
            if self.phase == 'begin':
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
                self.phase, self.mark = 'wait_pie', self.t
            elif self.phase == 'wait_pie':
                world = self.game_world()
                if world is not None and self.t - self.mark > 15.0:
                    unreal.GameplayStatics.get_player_controller(world, 0).call_method('ClickedStartGameButton')
                    self.log('pressed start')
                    self.phase, self.mark = 'wait_tour', self.t
            elif self.phase == 'wait_tour':
                if self.t >= self.next_sample:
                    self.next_sample = self.t + 5.0
                    self.log('waiting: ' + self.state())
                widget = self.skip_prompt()
                if widget is not None and self.t - self.mark > 2.0:
                    self.mark = self.t
                    self.phase = 'tour_seen'
                    self.log('skip prompt on screen: ' + self.state())
            elif self.phase == 'tour_seen' and self.t - self.mark > 4.0:
                widget = self.skip_prompt()
                if widget is None:
                    self.log('prompt gone before the hold')
                else:
                    widget.call_method('StartHold')
                    self.log('holding space')
                self.phase, self.mark, self.next_sample = 'after_skip', self.t, self.t
            elif self.phase == 'after_skip':
                if not getattr(self, 'deployed', False) and self.t - self.mark > self.DEPLOY_AFTER:
                    self.deployed = True
                    arrival = self.find_stage(self.STAGE)
                    hq = arrival.get_editor_property('PlayerHQ') if arrival else None
                    if hq is None:
                        self.log('no PlayerHQ to deploy')
                    else:
                        error = hq.create_building_at_location(hq.get_actor_location(), hq.get_actor_rotation(), True)
                        self.log(f'deploy order on {hq.get_name()}: {error}')
                if self.t >= self.next_sample:
                    self.next_sample = self.t + 2.0
                    self.log('after: ' + self.state())
                if self.t - self.mark > self.AFTER_SKIP:
                    self.log('end')
                    self.finish()
            if self.t > self.TIMEOUT:
                self.log('timeout: ' + self.state())
                self.finish()
        except Exception as error:  # noqa
            self.log(f'ERROR {self.phase}: {error!r}')
            self.finish()


_zoo_check = ZooSkipCheck()
_zoo_check.handle = unreal.register_slate_post_tick_callback(_zoo_check.tick)
