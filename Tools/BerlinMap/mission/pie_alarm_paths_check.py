"""PIE path test for the 2026-11-30 Berlin alarm rework (BerlinMissionScripting.md section 17). Send to my editor's
command loop with Ger_Berlin open: python ../berlin_cmd.py pie_alarm_paths_check.py
It registers its own tick and returns at once; results go to the log (ALARMTEST lines) and
Saved/BerlinAlarm/pie_samples.json.

What it does (game seconds, time dilation SLOMO):
  * skips the opening tours, waits for Mission_Berlin_StayUndetected ("Prevent alarm") to start;
  * restarts the Reichstag wave spawner with a 5 s first delay (units and pace stay the data asset's);
  * the air patrol base lands its first patrol on its own (first flight 90 s);
  * at RUNNER_AT sends the living Soviet squad nearest the player HQ running to the Reichstag
    (UEnemyFallbackSubsystem.ForceUnitToFallBack) and follows it: it must reach the alarm and raise it;
  * after the alarm: the alarm cinematic must play (skipped after 4 s), every patrol must attack the HQ;
  * every 5 s it samples every Soviet unit: position, command, metres moved; a unit that moved < 2 m in 45 s while
    farther than 90 m from the HQ and not fighting is reported as STUCK with its position.
"""
import json
import math

import unreal

import time as _time
OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAlarm/pie_history_%d.json' % int(_time.time())
HQ_FALLBACK = (13542.0, 44444.0)
RALLY = (2600.0, -15994.0)


class AlarmPathsCheck:
    END_AT = 760.0
    RUNNER_AT = 1.0e9
    SLOMO = 1.0
    KILL_AIR_PATROL_AT = 1.0e9
    # Difficulty-list test: one Reichstag wave per list through the real spawner and route, no alarm (the alarm gate
    # was tested on its own). (difficulty, seconds after the start)
    DIFFICULTY_WAVES = [('BRUTAL', 5.0), ('NEW_TO_RTS', 65.0), ('HARD', 125.0)]
    TEST_FLIGHT_INTERVAL = 200.0
    SAMPLE_EVERY = 5.0
    STUCK_SECONDS = 45.0

    def __init__(self):
        self.phase = 'begin'
        self.t = 0.0           # real seconds since start
        self.mark = 0.0
        self.game_t0 = None
        self.next_sample = 0.0
        self.handle = None
        self.skips = 0
        self.waves_restarted = False
        self.runner = None
        self.runner_name = ''
        self.alarm_at = None
        self.tour_seen = False
        self.history = {}      # name -> list of (game t, x, y, cmd)
        self.reported = set()
        self.samples = []

    # ----- helpers -----
    def log(self, message):
        unreal.log_warning('ALARMTEST %.1f %s' % (self.game_time(), message))

    def world(self):
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()

    def game_time(self):
        w = self.world()
        return unreal.GameplayStatics.get_time_seconds(w) if w else 0.0

    def stage(self, name):
        for mission in unreal.ObjectIterator(unreal.MissionBase):
            if mission.get_class().get_name().startswith(name) and mission.get_world() == self.world():
                return mission
        return None

    def owner(self, actor):
        for comp in actor.get_components_by_class(unreal.ActorComponent):
            if comp.get_class().get_name() == 'RTSComponent':
                return comp.get_editor_property('owning_player')
        return -1

    def hq(self):
        for actor in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.Actor):
            if 'HQ' in actor.get_class().get_name() and 'Ger' in actor.get_class().get_name() and self.owner(actor) == 1:
                p = actor.get_actor_location()
                return (p.x, p.y)
        return HQ_FALLBACK

    def soviet_units(self):
        units = []
        for cls in (unreal.TankMaster, unreal.SquadController):
            for actor in unreal.GameplayStatics.get_all_actors_of_class(self.world(), cls):
                if self.owner(actor) == 2:
                    units.append(actor)
        return units

    def command(self, actor):
        try:
            return str(actor.call_method('GetActiveCommandID')).split('.')[-1]
        except Exception:  # noqa
            return '?'

    def finish(self):
        self.phase = 'done'
        unreal.unregister_slate_post_tick_callback(self.handle)
        with open(OUT, 'w') as handle:
            json.dump({'history': self.history, 'samples': self.samples, 'stuck': sorted(self.reported)}, handle)
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()

    # ----- steps -----
    def skip_cinematics(self):
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if 'HoldToSkip' in widget.get_class().get_name() and widget.is_in_viewport():
                widget.call_method('StartHold')
                self.skips += 1
                return True
        return False

    def restart_waves(self):
        for spawner in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.EnemyWaveSpawner):
            if str(spawner.get_spawner_id()) != 'RT_AttackWaves':
                continue
            if not spawner.get_is_spawner_running():
                # Mission_Berlin_Arrival has not started it yet (its first step does).
                return False
            timing = spawner.get_editor_property('timing')
            spawner.stop_spawner()
            timing.set_editor_property('first_wave_delay', 5.0)
            spawner.set_timing(timing)
            spawner.start_spawner()
            self.log('Reichstag waves restarted, first in 5 s, interval %.0f' % timing.get_editor_property(
                'wave_interval'))
            return True
        return False

    def send_runner(self):
        hq = self.hq()
        best = None
        for unit in self.soviet_units():
            if not isinstance(unit, unreal.SquadController):
                continue
            p = unit.get_actor_location()
            d = math.hypot(p.x - hq[0], p.y - hq[1])
            if best is None or d < best[0]:
                best = (d, unit)
        if best is None:
            self.log('no Soviet squad for the runner')
            return
        fallback = unreal.EnemyFallbackSubsystem.get_enemy_fallback_subsystem(self.world())
        ok = fallback.force_unit_to_fall_back(best[1])
        self.runner = best[1]
        self.runner_name = best[1].get_name()
        self.log('runner %s sent from %.0f m off the HQ (ok %s), %.0f m from the alarm' % (
            self.runner_name, best[0] / 100, ok, math.hypot(best[1].get_actor_location().x - RALLY[0],
                                                           best[1].get_actor_location().y - RALLY[1]) / 100))

    def nav_coverage(self):
        """Projects a 40 m grid onto each navmesh of the PIE world: holes here mean runtime tile rebuilds broke it."""
        counts = []
        for nav in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.RecastNavMesh):
            ok = total = 0
            for x in range(-24000, 24001, 4000):
                for y in range(-48000, 48001, 4000):
                    total += 1
                    if unreal.NavigationSystemV1.project_point_to_navigation(
                            self.world(), unreal.Vector(x, y, 0), nav, None, unreal.Vector(600, 600, 2000)) is not None:
                        ok += 1
            counts.append('%s %d/%d' % (nav.get_name().split('-')[-1][:12], ok, total))
        exits = []
        for x, y in ((6412.0, -15995.0), (7209.0, -18595.0), (9009.0, -18595.0)):
            exits.append(unreal.NavigationSystemV1.project_point_to_navigation(
                self.world(), unreal.Vector(x, y, 50), None, None, unreal.Vector(400, 400, 400)) is not None)
        self.log('NAV coverage %s; Reichstag exits on nav %s' % (', '.join(counts), exits))

    def start_difficulty_waves(self, now):
        done = getattr(self, 'difficulty_done', 0)
        if done >= len(self.DIFFICULTY_WAVES) or now < self.DIFFICULTY_WAVES[done][1]:
            return
        name = self.DIFFICULTY_WAVES[done][0]
        self.difficulty_done = done + 1
        stay = self.stage('Mission_Berlin_StayUndetected')
        enum_type = type(stay.call_method('GetGameDifficulty').get_editor_property('difficulty_level'))
        difficulty = getattr(enum_type, name)
        data = unreal.load_asset('/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ReichstagWaves')
        data.set_editor_property('first_wave_delay_seconds', 1.0)
        data.set_editor_property('wave_interval_seconds', 900.0)
        for spawner in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.EnemyWaveSpawner):
            if str(spawner.get_spawner_id()) == 'RT_AttackWaves':
                spawner.stop_spawner()
        ok = unreal.BerlinReichstagWaveData.start_reichstag_attack_waves(self.world(), data, difficulty)
        self.log('DIFFWAVE %s wave started (ok %s)' % (name, ok))

    def check_waves_wait_for_alarm(self, now):
        """Owner 2026-11-30: the Reichstag waves may only start once the alarm is raised."""
        for spawner in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.EnemyWaveSpawner):
            if str(spawner.get_spawner_id()) != 'RT_AttackWaves':
                continue
            running = spawner.get_is_spawner_running()
            waves = spawner.get_spawned_wave_count()
            state = (running, waves, self.alarm_at is not None)
            if state != getattr(self, 'wave_state', None):
                self.wave_state = state
                verdict = 'VIOLATION' if (running or waves) and self.alarm_at is None else 'ok'
                self.log('WAVECHECK %s: spawner running %s, waves spawned %d, alarm raised %s' % (
                    verdict, running, waves, self.alarm_at is not None))

    def kill_air_patrol(self):
        """Second-flight test: the first patrol dies, the next flight (interval shortened in memory only) comes after
        the alarm and must attack the HQ straight away."""
        bases = unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.EnemyAirPatrolBase)
        if not bases:
            self.log('no air patrol base')
            return
        data = bases[0].get_editor_property('patrol_data')
        data.set_editor_property('patrol_interval_seconds', self.TEST_FLIGHT_INTERVAL)
        killed = 0
        candidates = [u for u in self.soviet_units() if isinstance(u, unreal.TankMaster)]
        candidates += [c for c in unreal.GameplayStatics.get_all_actors_of_class(self.world(), unreal.Character)
                       if self.owner(c) == 2]
        for unit in candidates:
            p = unit.get_actor_location()
            if p.x < -9000 and 0 < p.y < 30000 and unit.get_name() not in self.static_names():
                for method in ('TakeFatalDamage', 'TriggerDestroyActor', 'DestroyUnit'):
                    try:
                        unit.call_method(method)
                        killed += 1
                        break
                    except Exception:  # noqa
                        continue
        self.log('AIRTEST killed %d air patrol units, flight interval now %.0f s' % (killed, self.TEST_FLIGHT_INTERVAL))

    def static_names(self):
        return ('Rus_Vehicle_T26_Soviet_C_0', 'Rus_Vehicle_T26_Soviet_C_1')

    def sample(self):
        now = self.game_time()
        if int(now) // 100 != int(getattr(self, 'last_nav_check', -100)) // 100:
            self.last_nav_check = now
            self.nav_coverage()
        hq = self.hq()
        rows = []
        for unit in self.soviet_units():
            name = unit.get_name()
            p = unit.get_actor_location()
            cmd = self.command(unit)
            hist = self.history.setdefault(name, [])
            hist.append((now, p.x, p.y, cmd))
            rows.append((name, round(p.x), round(p.y), cmd))
            old = [h for h in hist if now - h[0] >= self.STUCK_SECONDS]
            if not old:
                continue
            ref = old[-1]
            moved = math.hypot(p.x - ref[1], p.y - ref[2])
            far = math.hypot(p.x - hq[0], p.y - hq[1]) > 9000
            busy = cmd not in ('NoCommand', 'Idle', '?')
            if moved < 200 and far and busy and name not in self.reported:
                self.reported.add(name)
                self.log('STUCK %s at (%.0f, %.0f) cmd %s for %.0f s' % (name, p.x, p.y, cmd, now - ref[0]))
        self.samples.append({'t': now, 'units': rows})
        if self.runner is not None:
            if unreal.SystemLibrary.is_valid(self.runner):
                rp = self.runner.get_actor_location()
                self.log('runner at (%.0f, %.0f) %.0f m from the alarm, cmd %s' % (
                    rp.x, rp.y, math.hypot(rp.x - RALLY[0], rp.y - RALLY[1]) / 100, self.command(self.runner)))
            else:
                self.log('runner gone (arrived and removed, or killed)')
                self.runner = None
        near = sum(1 for r in rows if math.hypot(r[1] - hq[0], r[2] - hq[1]) < 9000)
        self.log('sample: %d Soviet units, %d within 90 m of the HQ' % (len(rows), near))

    def tick(self, delta):
        if self.phase == 'done':
            return
        self.t += delta
        try:
            if self.phase == 'begin':
                # A fresh map load rebuilds all four navmeshes for minutes; PIE started before that copies an empty
                # navmesh and keeps it.
                editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
                nav = unreal.NavigationSystemV1.get_navigation_system(editor_world)
                if self.t < 20.0 or nav.is_navigation_being_built(editor_world):
                    return
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
                self.phase, self.mark = 'wait_pie', self.t
            elif self.phase == 'wait_pie':
                if self.world() is not None and self.t - self.mark > 15.0:
                    unreal.GameplayStatics.get_player_controller(self.world(), 0).call_method(
                        'ClickedStartGameButton')
                    unreal.SystemLibrary.execute_console_command(self.world(), 'slomo %.1f' % self.SLOMO)
                    self.log('pressed start')
                    self.phase = 'run'
            elif self.phase == 'run':
                self.run_tick()
        except Exception as error:  # noqa
            self.log('ERROR %s: %r' % (self.phase, error))
            self.finish()

    def dismiss_takeovers(self):
        # Unit-intel takeovers (the supply point's T-26 intel) pause the game until Continue is clicked.
        for widget in unreal.ObjectIterator(unreal.UserWidget):
            if widget.get_world() == self.world() and widget.is_in_viewport()                     and 'Takeover' in widget.get_class().get_name() and hasattr(widget, 'on_clicked_continue'):
                widget.on_clicked_continue()
                self.log('dismissed ' + widget.get_class().get_name())

    def run_tick(self):
        now = self.game_time()
        if unreal.GameplayStatics.is_game_paused(self.world()):
            self.dismiss_takeovers()
        stay = self.stage('Mission_Berlin_StayUndetected')
        response = self.stage('Mission_Berlin_ResponseForce')
        # The stage objects exist from the start; the alarm is StayUndetected having FAILED.
        if self.alarm_at is None and stay is not None and stay.call_method('GetHasMissionClassFailed',
                                                                           (stay.get_class(),)):
            self.alarm_at = now
            self.log('ALARM raised (Prevent alarm failed)')
        touring = response is not None and response.call_method('GetIsCameraTourPlaying')
        if touring and not self.tour_seen:
            self.tour_seen = True
            self.tour_at = now
            self.log('ALARM CINEMATIC playing')
        if not touring or now - getattr(self, 'tour_at', now) > 4.0:
            self.skip_cinematics()
        self.start_difficulty_waves(now)
        if False:
            self.waves_restarted = self.restart_waves()
            if self.waves_restarted and stay is not None:
                try:
                    self.log('difficulty %s' % stay.call_method('GetGameDifficulty'))
                except Exception as error:  # noqa
                    self.log('difficulty ? %r' % error)
        if self.runner_name == '' and now > self.RUNNER_AT:
            self.send_runner()
        if not getattr(self, 'air_killed', False) and now > self.KILL_AIR_PATROL_AT:
            self.air_killed = True
            self.kill_air_patrol()
        if now >= self.next_sample:
            self.next_sample = now + self.SAMPLE_EVERY
            self.sample()
        defeated = any(w.get_class().get_name() == 'W_MissionEnd' and w.is_in_viewport()
                       for w in unreal.ObjectIterator(unreal.UserWidget) if w.get_world() == self.world())
        if defeated:
            self.log('mission ended (W_MissionEnd shown); stuck units %d' % len(self.reported))
            self.log('end; stuck %s' % sorted(self.reported))
            self.finish()
            return
        if now > self.END_AT:
            self.log('end; stuck units %d: %s' % (len(self.reported), sorted(self.reported)))
            self.finish()


_paths_check = AlarmPathsCheck()
_paths_check.handle = unreal.register_slate_post_tick_callback(_paths_check.tick)
print('pie_alarm_paths_check registered')
