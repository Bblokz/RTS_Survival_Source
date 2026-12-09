"""Division outcome check (2026-12-08): kills 2 Reichstag division units (expect Survived with those 2 listed as
lost), later the rest (expect Destroyed), and reads the director's outcomes; the rail division walks its full route
(info takeovers that pause the game are dismissed). Built from the PIE smoke test of the division entry system on Ger_Berlin. NEVER saves: the short delays are set on
the editor world's mission manager in memory only, and the throwaway editor quits without saving.

    run_berlin_py.ps1 -Script <this file> -Tag DIVCHECK   (headless throwaway editor on Ger_Berlin)

Logs DIVCHECK lines: per 10 s the enemy units within 40 m / 120 m of each entry point and whether the division timer
panel is visible; C++ logs RTS_DIVISION_ENTRY scheduled / clock started / entering / arrived.
"""
import math

import unreal

FIRST_DELAY = 5.0
GAP = 10.0
RUN_SECONDS_AFTER_START = 200.0
PARTIAL_KILL_AT_WORLD_SECONDS = 25.0
PARTIAL_KILL_COUNT = 2
FULL_KILL_AT_WORLD_SECONDS = 45.0
SAMPLE_SECONDS = 5.0


class DivisionEntryCheck:
    def __init__(self):
        self.phase = 'setup'
        self.t = 0.0
        self.mark = 0.0
        self.next_sample = 0.0
        self.handle = None
        self.entries = {}
        self.finals = {}
        self.baseline = None
        self.tracked = {}
        self.kill_stage = 0
        self.dismissed_paths = set()

    def log(self, message):
        unreal.log_warning('DIVCHECK %.1f %s' % (self.t, message))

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
        for entry in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionDivisionEntryPoint):
            self.entries[entry.get_actor_label()] = entry.get_actor_location()
            waypoints = entry.get_editor_property('waypoints')
            self.finals[entry.get_actor_label()] = entry.get_actor_transform().transform_location(waypoints[-1])
        for manager in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionManager):
            settings = manager.get_editor_property('division_entry_settings')
            settings.set_editor_property('first_division_delay_seconds', FIRST_DELAY)
            settings.set_editor_property('seconds_between_divisions', GAP)
            manager.set_editor_property('division_entry_settings', settings)
        self.log('entries %s; delays set to %.0f/%.0f (unsaved)' % (list(self.entries), FIRST_DELAY, GAP))

    def enemy_units(self, world):
        units = []
        for cls in (unreal.TankMaster, unreal.SquadController):
            for unit in unreal.GameplayStatics.get_all_actors_of_class(world, cls):
                comps = [c for c in unit.get_components_by_class(unreal.ActorComponent)
                         if c.get_class().get_name() == 'RTSComponent']
                if comps and comps[0].get_owning_player() != 1:
                    units.append(unit)
        return units

    def track(self):
        """Division units = enemy units absent at Start that first appear within 60 m of an entry."""
        world = self.game_world()
        units = self.enemy_units(world)
        if self.baseline is None:
            self.baseline = set(u.get_name() for u in units)
            return 'baseline %d enemy units' % len(self.baseline)
        alive = {}
        for unit in units:
            name = unit.get_name()
            loc = unit.get_actor_location()
            if name not in self.baseline and name not in self.tracked:
                for label, entry in self.entries.items():
                    if math.hypot(loc.x - entry.x, loc.y - entry.y) < 6000.0:
                        self.tracked[name] = label
            if name in self.tracked:
                final = self.finals[self.tracked[name]]
                alive[name] = (self.tracked[name], math.hypot(loc.x - final.x, loc.y - final.y) / 100.0)
        parts = []
        for label in self.entries:
            dists = sorted(round(d) for n, (l, d) in alive.items() if l == label)
            dead = sum(1 for n, l in self.tracked.items() if l == label and n not in alive)
            parts.append('%s to_final_m=%s dead=%d' % (label, dists, dead))
        return 'world_t=%.0f ' % unreal.GameplayStatics.get_time_seconds(world) + ' | '.join(parts)

    def outcomes(self):
        world = self.game_world()
        for manager in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionManager):
            for director in manager.get_components_by_class(unreal.MissionDivisionEntryDirector):
                return ' ; '.join('fate=%s spawned=%d surviving=%d lost_vehicles=%s lost_squads=%s' % (
                    o.get_editor_property('fate'), o.get_editor_property('spawned_unit_count'),
                    o.get_editor_property('surviving_unit_count'),
                    [str(v).split('.')[-1].split(':')[0] for v in o.get_editor_property('lost_vehicles')],
                    [str(q).split('.')[-1].split(':')[0] for q in o.get_editor_property('lost_squads')])
                    for o in director.build_division_outcomes())
        return 'no director'

    def kill_reichstag_division(self, max_count):
        world = self.game_world()
        count = 0
        for unit in self.enemy_units(world):
            if count < max_count and self.tracked.get(unit.get_name()) == 'DIV_Entry_Reichstag':
                self.log('killing %s' % unit.get_class().get_name())
                unit.destroy_actor()
                count += 1
        return 'killed %d Reichstag division units' % count

    def dismiss_takeovers(self, world):
        """Field-manual takeovers pause the game until Continue; nobody clicks headless."""
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if widget.get_world() != world or not widget.is_in_viewport():
                continue
            if 'Takeover' not in widget.get_class().get_name() or not hasattr(widget, 'on_clicked_continue'):
                continue
            if widget.get_path_name() in self.dismissed_paths:
                continue
            self.dismissed_paths.add(widget.get_path_name())
            widget.on_clicked_continue()
            self.log('dismissed %s' % widget.get_class().get_name())

    def census(self):
        world = self.game_world()
        counts = {label: [0, 0] for label in self.entries}
        for cls in (unreal.TankMaster, unreal.SquadController):
            for unit in unreal.GameplayStatics.get_all_actors_of_class(world, cls):
                comps = [c for c in unit.get_components_by_class(unreal.ActorComponent)
                         if c.get_class().get_name() == 'RTSComponent']
                if not comps or comps[0].get_owning_player() == 1:
                    continue
                loc = unit.get_actor_location()
                for label, entry in self.entries.items():
                    d = math.hypot(loc.x - entry.x, loc.y - entry.y) / 100.0
                    if d < 40.0:
                        counts[label][0] += 1
                    if d < 120.0:
                        counts[label][1] += 1
        panel = 'none'
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if widget.get_class().get_name() == 'W_DivisionEntryTimerPanel' and widget.get_world() == world:
                panel = 'visible' if widget.is_visible() else 'hidden'
        time_s = unreal.GameplayStatics.get_time_seconds(world)
        return 'world_t=%.0f near(<40m,<120m)=%s panel=%s' % (time_s, counts, panel)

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
                    self.log(self.track())
                    self.log('outcomes ' + self.outcomes())
                    world_t = unreal.GameplayStatics.get_time_seconds(self.game_world())
                    if self.kill_stage == 0 and world_t >= PARTIAL_KILL_AT_WORLD_SECONDS:
                        self.log(self.kill_reichstag_division(PARTIAL_KILL_COUNT))
                        self.kill_stage = 1
                    elif self.kill_stage == 1 and world_t >= FULL_KILL_AT_WORLD_SECONDS:
                        self.log(self.kill_reichstag_division(99))
                        self.kill_stage = 2
                if unreal.GameplayStatics.is_game_paused(self.game_world()):
                    self.dismiss_takeovers(self.game_world())
                if self.t - self.mark > RUN_SECONDS_AFTER_START:
                    self.log('end ' + self.track() + ' ' + self.census())
                    self.finish()
            elif self.t > 600.0:
                self.log('TIMEOUT in phase ' + self.phase)
                self.finish()
        except Exception as error:  # noqa: BLE001
            self.log('ERROR %s: %r' % (self.phase, error))
            self.finish()


_division_check = DivisionEntryCheck()
_division_check.handle = unreal.register_slate_post_tick_callback(_division_check.tick)
