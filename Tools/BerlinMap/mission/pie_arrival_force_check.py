"""PIE check (2026-11-26) of Berlin's opening with DA_Berlin_ArrivalForce: HQ spawned + deploying on its own, the
faction's columns driving in, the Zoo tour skipped by a held Space, and Arrival -> StayUndetected / ReachLeitturm
starting. Send to my own UECP editor with Ger_Berlin open: python ep.py <port> pie_arrival_force_check.py
Results: ARRIVALCHECK lines (plus RTS_ARRIVAL / RTS_MISSION from C++) in the editor log.
"""
import unreal


class ArrivalForceCheck:
    END_AT = 170.0

    def __init__(self):
        self.phase = 'begin'
        self.t = 0.0
        self.mark = 0.0
        self.next_sample = 0.0
        self.handle = None
        self.skipped = False

    def log(self, message):
        import unreal
        unreal.log_warning(f'ARRIVALCHECK {self.t:.1f} {message}')

    def game_world(self):
        import unreal
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()

    def finish(self):
        import unreal
        self.phase = 'done'
        unreal.unregister_slate_post_tick_callback(self.handle)
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()

    def census(self):
        import math
        import unreal
        world = self.game_world()
        hq = None
        for nomadic in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.NomadicVehicle):
            hq = nomadic
        hq_loc = hq.get_actor_location() if hq else unreal.Vector(13542, 44444, 0)
        rows = {}
        for cls in (unreal.TankMaster, unreal.SquadController):
            for unit in unreal.GameplayStatics.get_all_actors_of_class(world, cls):
                comps = [c for c in unit.get_components_by_class(unreal.ActorComponent)
                         if c.get_class().get_name() == 'RTSComponent']
                if not comps or comps[0].get_owning_player() != 1 or unit == hq:
                    continue
                d = math.hypot(unit.get_actor_location().x - hq_loc.x, unit.get_actor_location().y - hq_loc.y) / 100
                name = unit.get_class().get_name().replace('_C', '')
                rows.setdefault(name, []).append(round(d))
        triggers = len(unreal.GameplayStatics.get_all_actors_of_class(
            world, unreal.load_class(None, '/Script/RTS_Survival.TriggerArea')))
        hq_text = hq.get_name() if hq else 'no HQ'
        return f'{hq_text} triggers={triggers} units(m from HQ)={rows}'

    def skip_prompt(self):
        import unreal
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if 'HoldToSkip' in widget.get_class().get_name() and widget.is_in_viewport():
                return widget
        return None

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
                    self.phase, self.next_sample = 'run', self.t
            elif self.phase == 'run':
                if self.t >= self.next_sample:
                    self.next_sample = self.t + 10.0
                    self.log(self.census())
                if not self.skipped:
                    widget = self.skip_prompt()
                    if widget is not None:
                        if self.mark < 0:
                            widget.call_method('StartHold')
                            self.skipped = True
                            self.log('tour prompt seen: holding space')
                        elif self.mark >= 0:
                            self.mark = -1.0
                if self.t > self.END_AT:
                    self.log('end ' + self.census())
                    self.finish()
        except Exception as error:  # noqa
            self.log(f'ERROR {self.phase}: {error!r}')
            self.finish()


_arrival_check = ArrivalForceCheck()
_arrival_check.handle = unreal.register_slate_post_tick_callback(_arrival_check.tick)
