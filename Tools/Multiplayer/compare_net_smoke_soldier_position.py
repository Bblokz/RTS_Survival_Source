# Copyright (C) Bas Blokzijl - All rights reserved.
"""Soldier position and view checks shared by the squad smoke report."""
import bisect
import math
from collections import defaultdict

# Nothing is judged this long after a squad's "spawned" line: the puppets are built and get their first keyframes.
SOLDIER_SETTLE_SECONDS = 4.0
# "Moving": the host's soldier is faster than this at both track points around the compared moment.
SOLDIER_MOVING_SPEED = 50.0
# A soldier out of the host's view moves in steps: its movement ticks every 0.2 or 0.5 s and it stands in between
# (URTSSquadUnitOptimizer). The client is not to copy the steps: it shows the soldier walking evenly from step to
# step. So the reference is the straight line between the host's steps: the places the soldier really was, at
# the host times it got there (step_t of the host's TRACK lines), not where it waited in between. A soldier in
# view steps every frame, and its 5 logged points a second are steps like any other.
# Steps further apart than this are not interpolated between: 1.5 tick intervals of the slowest movement.
SOLDIER_MAX_STEP_GAP_SECONDS = 0.8
# The send rule lets a moving soldier's drawing drift 30 cm before it corrects (FRTSNetHostSquadSetup). On top:
# the wire grid (1 cm), the clock estimate (a few ms at 5 m/s is 1-2 cm), the speed a soldier reports against the
# way it really makes per step (first run: 500 reported, 487 made: 3 to 7 cm a step), and the straight line
# between two steps while a soldier speeds up or turns (about 10 cm). 60 cm at p95 is twice the tolerance.
# The worst case is one correction that arrives late: a soldier that turns sharply runs on along its old line for
# the render delay and a send interval, about 0.3 s at 4 m/s = 120 cm, before the blend pulls it back.
SOLDIER_POSITION_P95_CM = 60.0
# A soldier out of the host's view only moves when its movement ticks. An order that reaches it between two ticks
# shows at the next tick, which then moves the soldier the whole interval along the new course: the host itself
# learns where the soldier went during a step only at its end, up to 0.5 s late, and the client 0.1 s behind it
# has walked the old course meanwhile. No client can draw such a step right. A step that ended further than the
# send tolerance from where the soldier's reported velocity pointed when it began is such a step. Its rows are
# not judged against the 60 / 200 cm bounds; they must stay within the worst a full turn-about gives (the way of
# the step along the old course plus the same way along the new one). Their share is told and not judged: a
# soldier that steps 0.5 s at a time overruns its goal and walks back and forth over it until it is ordered on
# (third run: 35% of the far squad's steps turned about, all within 400 cm of a lane end).
SOLDIER_COURSE_TOLERANCE_CM = 30.0
# The host does not throttle a soldier any player looks at (decision A3): the client reports its camera and the
# host's optimizer counts it like its own. So the allowance above is only for soldiers outside every view, which
# nobody sees. A soldier in any player's view is judged against 60 / 200 cm in all its rows, course change or not.
# The host's TRACK lines tell per soldier whether it is in the client's view (cv) and in the host's own (hv), by
# the optimizer's rule. A row between a line in view and a line out of view is not judged.
# Nothing is judged before this long after the client put its camera in place (SQUADCAMERA placed): the report
# takes 0.25 s, the optimizer looks every 0.25 to 0.5 s, and a step that was under way ends up to 0.5 s later.
VIEW_SETTLE_SECONDS = 2.0
# Rows whose host lines had no views to tell by: more than this share fails, the view then was not held.
VIEW_MAX_UNKNOWN_SHARE = 0.02
VIEW_MIN_LINES = 10
# A host VIEW line is compared with the client's VIEW lines of this long around it; both write one a second.
VIEW_MATCH_SECONDS = 1.6
VIEW_MAX_AGE_SECONDS = 1.0
# One frame that hangs on a loaded machine makes a held view look old; more lines than this share fail.
VIEW_MAX_OLD_SHARE = 0.05
VIEW_POSITION_CM = 50.0
VIEW_ANGLE_DEGREES = 1.0
# Movement ticks slower than this are throttled ones (0.2 s close out of view, 0.5 s far out of view).
THROTTLED_TICK_SECONDS = 0.15
# Soldiers that walk into or out of a view are seen by the optimizer up to half a second late.
VIEW_MAX_THROTTLED_SHARE = 0.02
VIEW_MIN_UNTHROTTLED_SHARE_OUTSIDE = 0.9
VIEW_MIN_ROWS_IN_VIEW = 200
VIEW_MIN_ROWS_OUTSIDE = 50
# Decision A4: a client's view only makes the host move a soldier every frame. What the host shows of it (its
# optimization level: animation, shadows, sound, effects) follows the host's own camera. The optimizer's levels
# as the host's TRACK lines write them (ERTSOptimizationDistance).
LEVEL_IN_VIEW = 1
# Out of view close and out of view far. 0 (not set) and -1 (no optimizer) are neither: such a row proves nothing.
LEVELS_OUT_OF_VIEW = (2, 3)
PRESENTATION_MAX_WRONG_SHARE = 0.02
# The drive lets one squad stand in the host's own view (lane host_view): its rows must be at the in-view level.
PRESENTATION_MIN_HOST_ROWS = 50
HOST_VIEW_LANE = 'host_view'
# The client moves its camera once (SQUADCAMERA moved) above a squad that marched in nobody's view. The rows of
# this long after the move, and every row between a host line in a view and one out of it, are the soldiers
# that enter or leave a view: their host steps change length under way.
ENTER_VIEW_SECONDS = 3.0
# Rows of soldiers that were in nobody's view at the host's last line before the move and are in the client's
# view at a host line of the seconds after it. Only those entered a view; they are judged alone, each row against
# the bounds of a soldier in view, whatever the course of its step.
ENTER_MIN_SAMPLES = 15
SOLDIER_POSITION_MAX_CM = 200.0
# A correction that was lost on the line. The host sends the end of a course change step once, and again when no
# answer came after max(0.25 s, 1.5 round trips) (FRTSKeyframeSendSettings::ResendAfterSeconds). Until that second
# entry is in, the client walks on along the old course: for a soldier in no view, whose step was 0.5 s long, that
# is the step, the wait for the resend and a frame and the line, less the render delay that hides the first 0.1 s
# (run s4_s3_loss, 2% loss: one such row at 498 cm, the resend 0.27 s after the step's end; nothing else over
# 60 cm). Rows of a soldier in no view that are further than SOLDIER_POSITION_MAX_CM off, and drawn within
# SOLDIER_REPAIR_SECONDS of the end of a course change step, are one late repair per step. They are allowed only
# as often as the host says it sent a moving soldier's entry again (sent_resend_moving of SOLDIERWHY: 0 in three
# of the four saved runs on a clean line, 19 in the one whose client hung for 1.3 s, 10 with 2% loss), and must
# stay within the bound of late_repair_of. A run without such a row is judged exactly as before.
SOLDIER_RESEND_WAIT_SECONDS = 0.25
SOLDIER_LINE_AND_FRAME_SECONDS = 0.05
SOLDIER_RENDER_DELAY_SECONDS = 0.1
SOLDIER_BLEND_SECONDS = 0.1
SOLDIER_REPAIR_SECONDS = (SOLDIER_RESEND_WAIT_SECONDS + SOLDIER_LINE_AND_FRAME_SECONDS - SOLDIER_RENDER_DELAY_SECONDS
                          + SOLDIER_BLEND_SECONDS)
SOLDIER_MIN_SAMPLES = 200
SOLDIER_MIN_SAMPLES_PER_SQUAD = 30


def parse_fields(text):
    fields = {}
    for token in text.split(' '):
        if '=' in token:
            name, value = token.split('=', 1)
            fields[name] = value
    return fields


def number(fields, name, default=0.0):
    try:
        return float(fields.get(name, default))
    except ValueError:
        return default


def percentile(values, share):
    if not values:
        return 0.0
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(math.ceil(share * len(ordered))) - 1)]


def steps_of(rows):
    """The host's TRACK lines of one soldier as its steps: one line per host time the soldier's place was new.
    A line without step_t (a soldier not read yet) counts as a step at its own time. Each step gets the velocity
    the soldier reported after it ('velocity', None when the log does not tell)."""
    step_of_time, velocity_of_time = {}, {}
    for row in rows:
        step_time = number(row, 'step_t', -1.0) if row.get('read') == '1' else number(row, 't')
        step_of_time.setdefault(step_time, row)
        waited = number(row, 't') - step_time
        if 'vx' in row:
            velocity_of_time.setdefault(step_time, (number(row, 'vx'), number(row, 'vy')))
        elif 'fx' in row and waited > 0.05:
            # A log without vx: where the sender was told the soldier is, over the time it waited.
            velocity_of_time.setdefault(step_time, ((number(row, 'fx') - number(row, 'x')) / waited,
                                                    (number(row, 'fy') - number(row, 'y')) / waited))
    times = sorted(step_of_time)
    return [dict(step_of_time[time], velocity=velocity_of_time.get(time)) for time in times], times


def get_is_course_known(before, after, span):
    """Whether the step from one host line to the next ended where the soldier's reported velocity pointed when
    it began. A soldier in the host's view steps every frame: its course is always known."""
    velocity = before.get('velocity')
    if number(before, 'tick') <= 0.0 or velocity is None:
        return True
    expected = (number(before, 'x') + velocity[0] * span, number(before, 'y') + velocity[1] * span)
    return math.dist(expected, (number(after, 'x'), number(after, 'y'))) <= SOLDIER_COURSE_TOLERANCE_CM


def host_track_at(track, times, time):
    """The host's soldier at a host time, on the straight line between the two steps around it; None when the
    soldier has no two steps close around that time. Also: the slower speed of the two steps, whether the
    step's course was known to the host when it began, the bound of a step whose course was not, the view class,
    and, when the step before this one was a course change that ended at most SOLDIER_REPAIR_SECONDS ago, that
    step's end time and the bound of a correction of it that was lost once (else None)."""
    index = bisect.bisect_right(times, time)
    if index <= 0 or index >= len(track):
        return None
    before, after = track[index - 1], track[index]
    span = times[index] - times[index - 1]
    if span <= 0.0 or span > SOLDIER_MAX_STEP_GAP_SECONDS:
        return None
    share = (time - times[index - 1]) / span
    position = [number(before, axis) + (number(after, axis) - number(before, axis)) * share for axis in 'xyz']
    turn = (number(after, 'yaw') - number(before, 'yaw') + 180.0) % 360.0 - 180.0
    bound = 2.0 * max(number(before, 'spd'), number(after, 'spd')) * span + SOLDIER_COURSE_TOLERANCE_CM
    return (position, number(before, 'yaw') + turn * share, min(number(before, 'spd'), number(after, 'spd')),
            get_is_course_known(before, after, span), bound, view_class_of(before, after),
            late_repair_of(track, times, index, time))


def late_repair_of(track, times, index, time):
    """(end time, bound) of the course change step that ended just before the step the time lies in; else None."""
    if index < 2 or time - times[index - 1] > SOLDIER_REPAIR_SECONDS:
        return None
    step_start, step_end = track[index - 2], track[index - 1]
    span = times[index - 1] - times[index - 2]
    if span <= 0.0 or span > SOLDIER_MAX_STEP_GAP_SECONDS or get_is_course_known(step_start, step_end, span):
        return None
    walked_on = span + SOLDIER_RESEND_WAIT_SECONDS + SOLDIER_LINE_AND_FRAME_SECONDS - SOLDIER_RENDER_DELAY_SECONDS
    speed = max(number(step_start, 'spd'), number(step_end, 'spd'))
    return times[index - 1], 2.0 * speed * walked_on + SOLDIER_COURSE_TOLERANCE_CM


def get_is_seen(row):
    return row.get('cv') == '1' or row.get('hv') == '1'


def view_class_of(before, after):
    """'seen': a player looks at the soldier at both host lines; 'unseen': nobody does at either; 'edge': one of
    each; 'unknown': a line that could not tell (the host held no view of the client)."""
    if before.get('views') != '1' or after.get('views') != '1':
        return 'unknown'
    if get_is_seen(before) != get_is_seen(after):
        return 'edge'
    return 'seen' if get_is_seen(before) else 'unseen'


def camera_time(camera_lines, verb):
    lines = [parse_fields(body) for body in camera_lines if body.split(' ', 1)[0] == verb]
    return number(lines[0], 'lt') if lines else None


def camera_placed_time(camera_lines):
    """The client's local time it put its camera above a squad; None when it did not."""
    return camera_time(camera_lines, 'placed')


def camera_moved_time(camera_lines):
    """The client's local time it moved its camera above another squad; None when it did not."""
    return camera_time(camera_lines, 'moved')


def get_is_settling(time, moved):
    """Whether a local time is in the seconds after the camera's move, which the enter-view check judges."""
    return moved is not None and moved <= time < moved + ENTER_VIEW_SECONDS


class SoldierErrors:
    """The position errors of the puppets' rows, per driven squad: of soldiers a player looks at (all rows), of
    soldiers nobody looks at apart for steps whose course the host knew and steps whose course changed (those
    as error and bound), and counts of the rows that were not judged."""

    def __init__(self):
        self.seen, self.seen_stepping = defaultdict(list), 0
        self.unseen_known, self.unseen_changed = defaultdict(list), defaultdict(list)
        self.yaw_errors, self.not_drawn, self.edge, self.unknown = [], 0, 0, 0
        # Rows of soldiers that enter or leave a view: on a step whose course was known, and (error, bound) of the others.
        self.entering_known, self.entering_changed = defaultdict(list), []
        # Per soldier and course change step: (error, bound) of the rows in no view a lost correction left far off.
        self.unseen_late = defaultdict(list)

    def add_entering(self, squad_id, host, row):
        error = math.dist(host[0], [number(row, axis) for axis in 'xyz'])
        if host[5] == 'unknown':
            return
        if host[3]:
            self.entering_known[squad_id].append(error)
        else:
            self.entering_changed.append((error, host[4]))

    def add(self, squad_id, host, row, key=None):
        error = math.dist(host[0], [number(row, axis) for axis in 'xyz'])
        if host[5] == 'unseen' and host[3] and host[6] is not None and error > SOLDIER_POSITION_MAX_CM:
            self.unseen_late[(key, host[6][0])].append((error, host[6][1]))
            return
        if host[5] == 'edge':
            self.edge += 1
            self.add_entering(squad_id, host, row)
        elif host[5] == 'unknown':
            self.unknown += 1
        elif host[5] == 'seen':
            self.seen[squad_id].append(error)
            self.seen_stepping += 0 if host[3] else 1
        elif host[3]:
            self.unseen_known[squad_id].append(error)
        else:
            self.unseen_changed[squad_id].append((error, host[4]))
        if host[3] and host[5] in ('seen', 'unseen'):
            self.yaw_errors.append(abs((host[1] - number(row, 'yaw') + 180.0) % 360.0 - 180.0))


def restart_repair_of(track, times, rows, row_index, why_lines, used_resends):
    """A lost first move after a long stop. Repeated stationary TRACK lines share one old step_t,
    so their gap to the restart cannot measure movement time. Require a moving resend in the
    counter interval covering its due time and a puppet that actually catches up on the next sample."""
    row = rows[row_index]
    time = number(row, 't')
    index = bisect.bisect_right(times, time) - 1
    if index < 1 or row_index + 1 >= len(rows) or time - times[index] > SOLDIER_REPAIR_SECONDS:
        return None
    stopped, restart = track[index - 1], track[index]
    if (times[index] - times[index - 1] <= SOLDIER_MAX_STEP_GAP_SECONDS
            or view_class_of(stopped, restart) != 'unseen' or number(stopped, 'spd', -1) != 0
            or number(row, 'spd', -1) != 0 or row.get('keyframes') != '1'):
        return None
    old_place = [number(stopped, axis) for axis in 'xyz']
    if math.dist(old_place, [number(row, axis) for axis in 'xyz']) > SOLDIER_COURSE_TOLERANCE_CM:
        return None
    speed, tick = number(restart, 'spd'), number(restart, 'tick')
    first_move = math.dist(old_place, [number(restart, axis) for axis in 'xyz'])
    if tick <= THROTTLED_TICK_SECONDS or first_move > speed * tick + SOLDIER_COURSE_TOLERANCE_CM:
        return None

    following = rows[row_index + 1]
    next_time = number(following, 't')
    sample_seconds = 0.2  # TRACK logs five times a second.
    if (following.get('driven') != '1' or following.get('has_t') != '1' or number(following, 'keyframes') <= 1
            or not time < next_time <= times[index] + SOLDIER_REPAIR_SECONDS + sample_seconds):
        return None
    recovered = host_track_at(track, times, next_time)
    if recovered is None or math.dist(recovered[0], [number(following, axis) for axis in 'xyz']) > SOLDIER_POSITION_P95_CM:
        return None

    due = number(restart, 'lt') - number(restart, 't') + times[index] + SOLDIER_RESEND_WAIT_SECONDS
    for before, after in zip(why_lines, why_lines[1:]):
        if not number(before, 'lt') < due <= number(after, 'lt'):
            continue
        interval = number(after, 'lt')
        resends = number(after, 'sent_resend_moving') - number(before, 'sent_resend_moving')
        if used_resends[interval] >= resends:
            return None
        used_resends[interval] += 1
        # Only the host moved. Charge at most one measured first step and the unhidden resend wait.
        wait = SOLDIER_REPAIR_SECONDS - SOLDIER_BLEND_SECONDS
        return times[index], first_move + speed * wait + SOLDIER_COURSE_TOLERANCE_CM
    return None


def read_soldier_errors(spawned, host_tracks, client_tracks, judged_from, moved=None, why_lines=()):
    start_of_squad = {squad.get('squad'): max(number(squad, 'lt') + SOLDIER_SETTLE_SECONDS, judged_from)
                      for squad in spawned}
    errors = SoldierErrors()
    used_resends = defaultdict(int)
    for key, rows in client_tracks.items():
        squad_id = key.split(':')[1]
        if squad_id not in start_of_squad:
            continue
        track, times = steps_of(host_tracks.get(key, []))
        for row_index, row in enumerate(rows):
            if number(row, 'lt') < start_of_squad[squad_id]:
                continue
            if row.get('driven') != '1' or row.get('has_t') != '1':
                errors.not_drawn += 1
                continue
            host = host_track_at(track, times, number(row, 't'))
            if host is None or host[2] <= SOLDIER_MOVING_SPEED:
                continue
            if get_is_settling(number(row, 'lt'), moved):
                errors.add_entering(squad_id, host, row)
                continue
            if (why_lines and host[5] == 'unseen' and host[3] and host[6] is None
                    and math.dist(host[0], [number(row, axis) for axis in 'xyz']) > SOLDIER_POSITION_MAX_CM):
                repair = restart_repair_of(track, times, rows, row_index, why_lines, used_resends)
                host = (*host[:6], repair)
            errors.add(squad_id, host, row, key)
    return errors


def flat(lists_by_squad):
    return [value for values in lists_by_squad.values() for value in values]


def judge_soldier_position(spawned, host_tracks, client_tracks, camera_lines, why_lines=(), state_lines=()):
    """Where the client draws a marching soldier against where the host had it at the host time the client drew."""
    if not spawned:
        return False, 'the host logged no spawned squad'
    placed = camera_placed_time(camera_lines)
    if placed is None:
        return False, 'the client did not put its camera above a squad (no SQUADCAMERA placed line): no soldier is in its view'
    lost = (int(number(state_lines[-1], 'settled_sent') - number(state_lines[-1], 'settled_acked'))
            if state_lines else 0)
    found = read_soldier_errors(spawned, host_tracks, client_tracks, placed + VIEW_SETTLE_SECONDS,
                                camera_moved_time(camera_lines), why_lines if lost > 0 else ())
    marching = [squad.get('squad') for squad in spawned if squad.get('marches') == '1']
    starved = [squad_id for squad_id in marching
               if len(found.seen[squad_id]) + len(found.unseen_known[squad_id]) < SOLDIER_MIN_SAMPLES_PER_SQUAD]
    seen, known, turns = flat(found.seen), flat(found.unseen_known), flat(found.unseen_changed)
    turn_errors = [error for error, _ in turns]
    over_bound = sum(1 for error, bound in turns if error > bound)
    turn_share = len(turns) / (len(turns) + len(known)) if turns or known else 0.0
    judged_rows = len(seen) + len(known) + len(turns)
    unknown_share = found.unknown / (judged_rows + found.unknown) if judged_rows or found.unknown else 0.0
    parts = [f'{squad_id}:seen_n={len(found.seen[squad_id])}:seen_p95={percentile(found.seen[squad_id], 0.95):.1f}cm:'
             f'seen_max={max(found.seen[squad_id], default=0.0):.1f}cm:unseen_n={len(found.unseen_known[squad_id])}:'
             f'unseen_p95={percentile(found.unseen_known[squad_id], 0.95):.1f}cm:'
             f'unseen_max={max(found.unseen_known[squad_id], default=0.0):.1f}cm:'
             f'unseen_course_changed={len(found.unseen_changed[squad_id])}:'
             f'their_max={max((error for error, _ in found.unseen_changed[squad_id]), default=0.0):.1f}cm'
             for squad_id in sorted(set(found.seen) | set(found.unseen_known) | set(found.unseen_changed))]
    seen_p95, seen_worst = percentile(seen, 0.95), max(seen, default=0.0)
    p95, worst = percentile(known, 0.95), max(known, default=0.0)
    late_rows = [pair for pairs in found.unseen_late.values() for pair in pairs]
    late_over = sum(1 for error, bound in late_rows if error > bound)
    resends = int(number(why_lines[-1], 'sent_resend_moving')) if why_lines else 0
    # Entries are also sent again on a clean line (a slow answer), so the resends alone would let a clean run
    # hide such rows: a late repair needs a batch the host knows was lost as well.
    allowed_late = min(resends, max(lost, 0))
    details = (f'in_a_view: samples={len(seen)} p50={percentile(seen, 0.5):.1f}cm p95={seen_p95:.1f}cm max={seen_worst:.1f}cm '
               f'of_them_on_a_course_changed_step={found.seen_stepping} | in_no_view: samples={len(known)} '
               f'p50={percentile(known, 0.5):.1f}cm p95={p95:.1f}cm max={worst:.1f}cm '
               f'course_changed_rows={len(turns)} share={100.0 * turn_share:.1f}% (not judged, nobody sees them) '
               f'their_p50={percentile(turn_errors, 0.5):.1f}cm their_max={max(turn_errors, default=0.0):.1f}cm '
               f'over_their_bound={over_bound} | late_repairs={len(found.unseen_late)} their_rows={len(late_rows)} '
               f'their_max={max((error for error, _ in late_rows), default=0.0):.1f}cm '
               f'their_bound={max((bound for _, bound in late_rows), default=0.0):.0f}cm over_it={late_over} '
               f'host_resends_of_moving_soldiers={resends} host_batches_lost={lost} allowed={allowed_late} | rows_between_in_and_out_of_view={found.edge} (judged by state_soldier_enters_view_cm) '
               f'rows_without_views={found.unknown} ({100.0 * unknown_share:.1f}%) '
               f'yaw_p95={percentile(found.yaw_errors, 0.95):.1f}deg yaw_max={max(found.yaw_errors, default=0.0):.1f}deg (yaw not judged) '
               f'rows_not_drawn_from_keyframes={found.not_drawn} too_few_samples={",".join(starved) or "none"} '
               f'[{" ".join(parts)}] (the straight line between the host soldier\'s steps, the places it really was at '
               f'the host times it got there, at the host time the client drew for; judged while the host\'s soldier '
               f'is faster than {SOLDIER_MOVING_SPEED:.0f} cm/s, from {SOLDIER_SETTLE_SECONDS:.0f} s after its squad\'s '
               f'"spawned" line and {VIEW_SETTLE_SECONDS:.0f} s after the client put its camera in place. A soldier in '
               f'the client\'s view or the host\'s (cv, hv of the host\'s TRACK lines) is judged in all its rows: the '
               f'host does not throttle it. A soldier in no view steps every 0.2 or 0.5 s; a step of it that ended more '
               f'than {SOLDIER_COURSE_TOLERANCE_CM:.0f} cm from where its reported velocity pointed when it began is a '
               f'course change the host itself only saw at the end of the step, its rows are counted apart. '
               f'pass = p95 <= {SOLDIER_POSITION_P95_CM:.0f} cm and max <= {SOLDIER_POSITION_MAX_CM:.0f} cm for the '
               f'rows in a view ({SOLDIER_MIN_SAMPLES} or more), same error limits for known courses in no view; '
               f'{SOLDIER_MIN_SAMPLES_PER_SQUAD} in-view or known-course rows or more of every marching squad; no row of a puppet that was not '
               f'put in place from keyframes; course change rows in no view each within twice the way of their step '
               f'plus {SOLDIER_COURSE_TOLERANCE_CM:.0f} cm; a late repair is the rows of a soldier in no view '
               f'further off than {SOLDIER_POSITION_MAX_CM:.0f} cm within {SOLDIER_REPAIR_SECONDS:.2f} s of the end of '
               f'a course change step or a restart after a long stop with a nearby moving resend and recovery by '
               f'the next sample. No more repairs than the host lost batches and sent entries of '
               f'moving soldiers again, each row within its bound; rows without views at most '
               f'{100.0 * VIEW_MAX_UNKNOWN_SHARE:.0f}%)')
    failures = [f'squad={squad_id} qualifying_rows={len(found.seen[squad_id]) + len(found.unseen_known[squad_id])}'
                f'<{SOLDIER_MIN_SAMPLES_PER_SQUAD}' for squad_id in starved]
    limits = (
        (len(seen) >= SOLDIER_MIN_SAMPLES, f'in_a_view_samples={len(seen)}<{SOLDIER_MIN_SAMPLES}'),
        (found.not_drawn == 0, f'rows_not_drawn_from_keyframes={found.not_drawn}>0'),
        (seen_p95 <= SOLDIER_POSITION_P95_CM, f'in_a_view_p95_cm>{SOLDIER_POSITION_P95_CM:g}'),
        (seen_worst <= SOLDIER_POSITION_MAX_CM, f'in_a_view_max_cm>{SOLDIER_POSITION_MAX_CM:g}'),
        (p95 <= SOLDIER_POSITION_P95_CM, f'in_no_view_p95_cm>{SOLDIER_POSITION_P95_CM:g}'),
        (worst <= SOLDIER_POSITION_MAX_CM, f'in_no_view_max_cm>{SOLDIER_POSITION_MAX_CM:g}'),
        (over_bound == 0, f'course_changes_over_bound={over_bound}>0'),
        (unknown_share <= VIEW_MAX_UNKNOWN_SHARE, f'rows_without_views_share>{VIEW_MAX_UNKNOWN_SHARE:.0%}'),
        (late_over == 0, f'late_rows_over_bound={late_over}>0'),
        (len(found.unseen_late) <= allowed_late, f'late_repairs={len(found.unseen_late)}>{allowed_late}'),
    )
    failures.extend(reason for passed, reason in limits if not passed)
    if failures:
        return False, 'failed=[' + ', '.join(failures) + '] ' + details
    return True, details


def judge_view_reaches_host(camera_lines, host_views, client_views):
    """The host holds the camera the client reported: the same place and direction, and not an old one."""
    placed = camera_placed_time(camera_lines)
    if placed is None:
        return False, 'the client did not put its camera above a squad (no SQUADCAMERA placed line)'
    sent = [line for line in client_views if line.get('sent') == '1']
    # Not after the client's last line: the client leaves first, and the host has nothing to compare with.
    client_end = max((number(line, 'lt') for line in sent), default=0.0)
    host = [line for line in host_views if placed + VIEW_SETTLE_SECONDS <= number(line, 'lt') <= client_end]
    # Refusals and cuts before the camera was placed are the spectator's start (level with the horizon, beside
    # the map): not this check's.
    refused = int(number(host[-1], 'refused') - number(host[0], 'refused')) if host else 0
    clamped = int(number(host[-1], 'clamped') - number(host[0], 'clamped')) if host else 0
    not_held, old, apart, worst_cm, worst_age = 0, 0, [], 0.0, 0.0
    for line in host:
        if line.get('held') != '1':
            not_held += 1
            continue
        age = number(line, 'age')
        worst_age = max(worst_age, age)
        old += 1 if age > VIEW_MAX_AGE_SECONDS else 0
        near = [other for other in sent if abs(number(other, 'lt') - number(line, 'lt')) <= VIEW_MATCH_SECONDS]
        distances = [math.dist([number(line, axis) for axis in 'xyz'], [number(other, axis) for axis in 'xyz'])
                     for other in near
                     if all(abs((number(line, name) - number(other, name) + 180.0) % 360.0 - 180.0) <= VIEW_ANGLE_DEGREES
                            for name in ('yaw', 'pitch')) and abs(number(line, 'fov') - number(other, 'fov')) <= 1.0]
        closest = min(distances, default=-1.0)
        worst_cm = max(worst_cm, closest)
        if closest < 0.0 or closest > VIEW_POSITION_CM:
            apart.append(f'{number(line, "lt"):.1f}:{closest:.0f}cm')
    last = host[-1] if host else {}
    applied = sum(1 for line in host if line.get('applied') == '1')
    details = (f'host_lines={len(host)} not_held={not_held} older_than_{VIEW_MAX_AGE_SECONDS:.0f}s={old} worst_age={worst_age:.2f}s '
               f'not_matching_the_client={len(apart)} worst_distance={worst_cm:.1f}cm [{" ".join(apart[:8]) or "none"}] '
               f'given_to_the_optimizer_in={applied} lines (0 with -RTSNetNoClientView) client_lines={len(sent)} '
               f'client_reports={client_views[-1].get("reports") if client_views else "none"} host_accepted={last.get("accepted")} '
               f'refused_while_judged={refused} refused_in_all={last.get("refused")} dropped={last.get("dropped")} cut_to_the_game_camera_while_judged={clamped} cut_in_all={last.get("clamped")} last_host_view=({last.get("x")},{last.get("y")},'
               f'{last.get("z")}) yaw={last.get("yaw")} pitch={last.get("pitch")} fov={last.get("fov")} (host VIEW lines '
               f'from {VIEW_SETTLE_SECONDS:.0f} s after the client put its camera in place to the last VIEW line of the client; pass = {VIEW_MIN_LINES} or more, '
               f'each holds a view that lies within {VIEW_POSITION_CM:.0f} cm and '
               f'{VIEW_ANGLE_DEGREES:.0f} degree of a view the client logged within {VIEW_MATCH_SECONDS:.1f} s, at most '
               f'{100.0 * VIEW_MAX_OLD_SHARE:.0f}% of them older than {VIEW_MAX_AGE_SECONDS:.0f} s, and no report was '
               f'refused or cut in that time: the test\'s camera is inside the limits)')
    passed = (len(host) >= VIEW_MIN_LINES and not_held == 0 and old <= VIEW_MAX_OLD_SHARE * len(host) and not apart
              and refused == 0 and clamped == 0)
    return passed, details


def judge_not_throttled_in_view(spawned, camera_lines, host_tracks):
    """Host: a soldier only the client looks at moves every frame; a soldier nobody looks at stays throttled."""
    placed = camera_placed_time(camera_lines)
    if placed is None:
        return False, 'the client did not put its camera above a squad (no SQUADCAMERA placed line)'
    driven = {squad.get('squad') for squad in spawned}
    moved = camera_moved_time(camera_lines)
    in_view, outside, in_host_view = [], [], 0
    for key, rows in host_tracks.items():
        if key.split(':')[1] not in driven:
            continue
        for row in rows:
            if number(row, 'lt') < placed + VIEW_SETTLE_SECONDS or row.get('views') != '1':
                continue
            if get_is_settling(number(row, 'lt'), moved):
                continue
            if row.get('hv') == '1':
                in_host_view += 1
            elif row.get('cv') == '1':
                in_view.append(number(row, 'tick'))
            else:
                outside.append(number(row, 'tick'))
    throttled = sum(1 for tick in in_view if tick > THROTTLED_TICK_SECONDS)
    throttled_outside = sum(1 for tick in outside if tick > THROTTLED_TICK_SECONDS)
    share = throttled / len(in_view) if in_view else 1.0
    share_outside = throttled_outside / len(outside) if outside else 0.0
    details = (f'rows_only_in_the_client_view={len(in_view)} of_them_throttled={throttled} ({100.0 * share:.1f}%) '
               f'slowest_tick_there={max(in_view, default=0.0):.2f}s rows_in_no_view={len(outside)} '
               f'of_them_throttled={throttled_outside} ({100.0 * share_outside:.1f}%) rows_in_the_host_view={in_host_view} '
               f'(the host\'s TRACK lines of the driven squads\' soldiers from {VIEW_SETTLE_SECONDS:.0f} s after the '
               f'client put its camera in place, without the {ENTER_VIEW_SECONDS:.0f} s after it moved the camera; '
               f'throttled = a movement tick interval above '
               f'{THROTTLED_TICK_SECONDS:.2f} s; pass = {VIEW_MIN_ROWS_IN_VIEW} rows or more of soldiers in the '
               f'client\'s view and not the host\'s, at most {100.0 * VIEW_MAX_THROTTLED_SHARE:.0f}% of them throttled, and '
               f'{VIEW_MIN_ROWS_OUTSIDE} rows or more of soldiers in no view, '
               f'{100.0 * VIEW_MIN_UNTHROTTLED_SHARE_OUTSIDE:.0f}% of them or more still throttled: that saving is kept)')
    passed = (len(in_view) >= VIEW_MIN_ROWS_IN_VIEW and share <= VIEW_MAX_THROTTLED_SHARE
              and len(outside) >= VIEW_MIN_ROWS_OUTSIDE and share_outside >= VIEW_MIN_UNTHROTTLED_SHARE_OUTSIDE)
    return passed, details


def describe_vehicle_rows(placed, moved, vehicle_tracks):
    """The host's TRACK lines of the driven vehicles: whether the optimizer's hook for a client's view reaches a
    vehicle too. Told, not judged: the drive's lanes lie in the host's view or in nobody's, a vehicle that
    crosses the edge of a view does so on every leg, and the optimizer follows up to half a second late."""
    client_only, in_host_view, in_no_view, without_optimizer = [], 0, 0, 0
    for rows in vehicle_tracks.values():
        for row in rows:
            time = number(row, 'lt')
            if 'optimizer' not in row or row.get('views') != '1':
                continue
            if time < placed + VIEW_SETTLE_SECONDS or get_is_settling(time, moved):
                continue
            without_optimizer += 0 if row.get('optimizer') == '1' else 1
            if row.get('hv') == '1':
                in_host_view += 1
            elif row.get('cv') == '1':
                client_only.append((int(number(row, 'level', -1)), row.get('rv') == '1', number(row, 'mvt_tick', -1.0)))
            else:
                in_no_view += 1
    raised = sum(1 for level, flag, _ in client_only if flag and level in LEVELS_OUT_OF_VIEW)
    return (f'vehicles (NOT JUDGED, told only): rows_only_in_the_client_view={len(client_only)} '
            f'of_them_flag_set_at_an_out_of_view_level={raised} '
            f'slowest_movement_tick_there={max((tick for _, _, tick in client_only), default=-1.0):.2f}s '
            f'rows_in_the_host_view={in_host_view} rows_in_no_view={in_no_view} rows_without_an_optimizer={without_optimizer}')


def judge_presentation_follows_host_view(spawned, camera_lines, host_tracks, vehicle_tracks=None):
    """Host: what it shows of a soldier follows its own camera; a client's view changes the movement tick alone."""
    placed = camera_placed_time(camera_lines)
    if placed is None:
        return False, 'the client did not put its camera above a squad (no SQUADCAMERA placed line)'
    driven = {squad.get('squad') for squad in spawned}
    has_host_view_squad = any(squad.get('lane') == HOST_VIEW_LANE for squad in spawned)
    moved = camera_moved_time(camera_lines)
    client_only, host_view, without_level = [], [], 0
    for key, rows in host_tracks.items():
        if key.split(':')[1] not in driven:
            continue
        for row in rows:
            time = number(row, 'lt')
            if time < placed + VIEW_SETTLE_SECONDS or row.get('views') != '1' or get_is_settling(time, moved):
                continue
            if 'level' not in row:
                without_level += 1
            elif row.get('hv') == '1':
                host_view.append(int(number(row, 'level')))
            elif row.get('cv') == '1':
                client_only.append((int(number(row, 'level')), number(row, 'tick'), row.get('rv') == '1'))
    shown_as_in_view = sum(1 for level, _, _ in client_only if level == LEVEL_IN_VIEW)
    no_level = sum(1 for level, _, _ in client_only if level != LEVEL_IN_VIEW and level not in LEVELS_OUT_OF_VIEW)
    flag_not_set = sum(1 for _, _, flag in client_only if not flag)
    both = sum(1 for level, tick, flag in client_only
               if level in LEVELS_OUT_OF_VIEW and tick <= THROTTLED_TICK_SECONDS and flag)
    not_in_view = sum(1 for level in host_view if level != LEVEL_IN_VIEW)
    share = shown_as_in_view / len(client_only) if client_only else 1.0
    share_both = both / len(client_only) if client_only else 0.0
    share_host = not_in_view / len(host_view) if host_view else 0.0
    if has_host_view_squad:
        host_rows_ok = len(host_view) >= PRESENTATION_MIN_HOST_ROWS and share_host <= PRESENTATION_MAX_WRONG_SHARE
        host_text = f'judged: the drive put a squad in the host\'s view, {PRESENTATION_MIN_HOST_ROWS} rows or more are asked'
    else:
        host_rows_ok = share_host <= PRESENTATION_MAX_WRONG_SHARE
        host_text = ('rows in the host\'s view NOT JUDGED for their number: the drive found no ground for a squad in '
                     'the host\'s view (no spawned squad of lane host_view, see SQUADDRIVE no_host_view_spot)')
    vehicle_text = describe_vehicle_rows(placed, moved, vehicle_tracks or {})
    details = (f'rows_only_in_the_client_view={len(client_only)} of_them_at_the_in_view_level={shown_as_in_view} '
               f'({100.0 * share:.1f}%) of_them_without_a_level={no_level} of_them_optimizer_flag_not_set={flag_not_set} '
               f'of_them_out_of_view_level_flag_set_and_moving_every_frame={both} ({100.0 * share_both:.1f}%) '
               f'rows_in_the_host_view={len(host_view)} of_them_not_at_the_in_view_level={not_in_view} '
               f'({100.0 * share_host:.1f}%) [{host_text}] rows_without_level={without_level} | {vehicle_text} '
               f'(the host\'s TRACK lines of the driven squads\' soldiers, as for state_soldiers_in_client_view_not_throttled; '
               f'level = the optimizer\'s level of the soldier, {LEVEL_IN_VIEW} in view, 2 and 3 out of view: animation, '
               f'shadows, sound and effects follow it; rv = the optimizer\'s flag for a client\'s view; pass = '
               f'{VIEW_MIN_ROWS_IN_VIEW} rows or more of soldiers only the client looks at, at most '
               f'{100.0 * PRESENTATION_MAX_WRONG_SHARE:.0f}% of them at the in-view level, '
               f'{100.0 * (1.0 - PRESENTATION_MAX_WRONG_SHARE):.0f}% or more of them at level 2 or 3 with the flag set '
               f'while their movement ticks every frame, at most {100.0 * PRESENTATION_MAX_WRONG_SHARE:.0f}% of the rows '
               f'in the host\'s own view not at the in-view level, and no row without a level; the rows of the driven '
               f'vehicles are told and not judged)')
    passed = (len(client_only) >= VIEW_MIN_ROWS_IN_VIEW and share <= PRESENTATION_MAX_WRONG_SHARE
              and share_both >= 1.0 - PRESENTATION_MAX_WRONG_SHARE and host_rows_ok and without_level == 0)
    return passed, details


def find_entering_soldiers(driven, host_tracks, moved):
    """The soldiers of the driven squads that entered the client's view with the camera's move: in nobody's view
    at their last host line before it, in the client's view at a host line of the seconds after it."""
    entering = set()
    for key, rows in host_tracks.items():
        if key.split(':')[1] not in driven:
            continue
        before = [row for row in rows if number(row, 'lt') < moved and row.get('views') == '1']
        after = [row for row in rows if moved <= number(row, 'lt') < moved + ENTER_VIEW_SECONDS]
        was_unseen = bool(before) and not get_is_seen(before[-1])
        if was_unseen and any(row.get('cv') == '1' for row in after):
            entering.add(key)
    return entering


def judge_soldier_enters_view(spawned, host_tracks, client_tracks, camera_lines):
    """Where the client draws a soldier while it enters a view: the host's steps change length then."""
    placed, moved = camera_placed_time(camera_lines), camera_moved_time(camera_lines)
    if placed is None or moved is None:
        return False, ('the client did not move its camera above a second squad (no SQUADCAMERA placed and moved '
                       'lines): no marching soldier entered its view')
    driven = {squad.get('squad') for squad in spawned}
    entering = find_entering_soldiers(driven, host_tracks, moved)
    errors, standing = defaultdict(list), 0
    for key in sorted(entering):
        track, times = steps_of(host_tracks[key])
        for row in client_tracks.get(key, []):
            if not get_is_settling(number(row, 'lt'), moved) or row.get('driven') != '1' or row.get('has_t') != '1':
                continue
            host = host_track_at(track, times, number(row, 't'))
            if host is None or host[2] <= SOLDIER_MOVING_SPEED:
                standing += 1
                continue
            errors[key.split(':')[1]].append(math.dist(host[0], [number(row, axis) for axis in 'xyz']))
    judged = flat(errors)
    p95, worst = percentile(judged, 0.95), max(judged, default=0.0)
    parts = [f'{squad_id}:n={len(values)}:p95={percentile(values, 0.95):.1f}cm:max={max(values):.1f}cm'
             for squad_id, values in sorted(errors.items())]
    found = read_soldier_errors(spawned, host_tracks, client_tracks, placed + VIEW_SETTLE_SECONDS, moved)
    details = (f'soldiers_that_entered_the_view={len(entering)} samples={len(judged)} p50={percentile(judged, 0.5):.1f}cm '
               f'p95={p95:.1f}cm max={worst:.1f}cm [{" ".join(parts)}] rows_while_standing={standing} | not judged: '
               f'rows_between_in_and_out_of_view_all_run={len(flat(found.entering_known)) + len(found.entering_changed)} '
               f'(the puppets\' rows of the {ENTER_VIEW_SECONDS:.0f} s after the client moved its camera, of the '
               f'soldiers that were in nobody\'s view at the host\'s last TRACK line before the move (cv=0 hv=0) and in '
               f'the client\'s view at a host line of those seconds (cv=1), while the host\'s soldier is faster than '
               f'{SOLDIER_MOVING_SPEED:.0f} cm/s. A soldier that enters a view moves every frame from then on, but the '
               f'step it was in ends first. Every row is judged as a row of a soldier in view, a step whose course '
               f'changed too. pass = {ENTER_MIN_SAMPLES} rows or more, p95 <= {SOLDIER_POSITION_P95_CM:.0f} cm and '
               f'max <= {SOLDIER_POSITION_MAX_CM:.0f} cm)')
    passed = len(judged) >= ENTER_MIN_SAMPLES and p95 <= SOLDIER_POSITION_P95_CM and worst <= SOLDIER_POSITION_MAX_CM
    return passed, details
