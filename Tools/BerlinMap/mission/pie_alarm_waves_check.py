"""PIE check (2026-11-26): start-up error boxes gone, and after the alarm the response force's train units use unit
attack-move orders and stop at the staging point before the HQ. Send to my own UECP editor with Ger_Berlin open:
python ep.py <port> pie_alarm_waves_check.py      Results: ALARMWAVES lines (and RTS_MISSION / Message dialog) in the log.
Raises the alarm by failing Mission_Berlin_StayUndetected once it runs (as a detection would).
"""
import unreal


class AlarmWavesCheck:
    END_AT = 300.0

    def __init__(self):
        self.phase = 'begin'
        self.t = 0.0
        self.mark = 0.0
        self.next_sample = 0.0
        self.handle = None
        self.skipped = False
        self.alarm_at = None

    def log(self, message):
        import unreal
        unreal.log_warning(f'ALARMWAVES {self.t:.1f} {message}')

    def world(self):
        import unreal
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()

    def finish(self):
        import unreal
        self.phase = 'done'
        unreal.unregister_slate_post_tick_callback(self.handle)
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()

    def stage(self, name):
        import unreal
        for mission in unreal.ObjectIterator(unreal.MissionBase):
            if mission.get_class().get_name().startswith(name) and mission.get_world() == self.world():
                return mission
        return None

    def soviet_sample(self):
        import math
        import unreal
        hq = (13542.0, 44444.0)
        rows = []
        for tank in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.TankMaster):
            comps = [c for c in tank.get_components_by_class(unreal.ActorComponent) if c.get_class().get_name() == 'RTSComponent']
            if not comps or comps[0].get_owning_player() != 2:
                continue
            p = tank.get_actor_location()
            d = math.hypot(p.x - hq[0], p.y - hq[1]) / 100
            if d > 260:
                continue
            try:
                cmd = str(tank.call_method('GetActiveCommandID')).split('.')[-1]
            except Exception as error:  # noqa
                cmd = '?'
            rows.append(f'{tank.get_name()[:22]}:{d:.0f}m:{cmd}')
        return rows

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
                if self.world() is not None and self.t - self.mark > 15.0:
                    unreal.GameplayStatics.get_player_controller(self.world(), 0).call_method('ClickedStartGameButton')
                    self.log('pressed start')
                    self.phase = 'run'
            elif self.phase == 'run':
                if not self.skipped:
                    for widget in unreal.ObjectIterator(unreal.UserWidget):
                        if 'HoldToSkip' in widget.get_class().get_name() and widget.is_in_viewport():
                            widget.call_method('StartHold')
                            self.skipped = True
                            self.log('skipping the Zoo tour')
                            break
                if self.alarm_at is None:
                    stay = self.stage('Mission_Berlin_StayUndetected')
                    if stay is not None and self.skipped:
                        stay.call_method('OnMissionFailed')
                        self.alarm_at = self.t
                        self.log('alarm raised (StayUndetected failed)')
                if self.alarm_at is not None and self.t >= self.next_sample:
                    self.next_sample = self.t + 10.0
                    self.log('soviet near HQ: ' + ' '.join(self.soviet_sample()))
                if self.t > self.END_AT:
                    self.log('end')
                    self.finish()
        except Exception as error:  # noqa
            self.log(f'ERROR {self.phase}: {error!r}')
            self.finish()


_alarm_check = AlarmWavesCheck()
_alarm_check.handle = unreal.register_slate_post_tick_callback(_alarm_check.tick)
