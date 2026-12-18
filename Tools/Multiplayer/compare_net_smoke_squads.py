# Copyright (C) Bas Blokzijl - All rights reserved.
"""The squad checks of the net smoke test: squads spawned during the match by the host's squad drive
(-NetSmokeDriveSquads, RTSNetSmokeSquadDrive.h), whose soldiers the client shows as puppets it builds from the
host's roster and moves by keyframes. compare_net_smoke.py calls write_squad_checks with the lines of results.txt;
one RTS_NET_SMOKE STATE_CHECK PASS|FAIL line is written per check."""
import bisect
import math
from collections import defaultdict

MARKER = 'RTS_NET_SMOKE '
SQUAD_CHECK_NAMES = ('state_squads_arrive', 'state_soldiers_match_roster', 'state_soldier_position_cm',
                     'state_soldiers_not_engine_replicated', 'state_soldier_bytes', 'state_client_view_reaches_host',
                     'state_soldiers_in_client_view_not_throttled', 'state_host_presentation_follows_host_view',
                     'state_soldier_enters_view_cm')

# From the host's "spawned" line (the squad's actor channel to the client is open, so the roster can name it) to
# a client SQUAD line that has the squad's actor and a puppet for every slot: one roster message, the soldier
# class loading on the client, the first keyframe of every soldier, and up to a second until the next SQUAD line.
SQUAD_ARRIVE_SECONDS = 6.0
SQUAD_MIN_SPAWNED = 2
# A client SQUAD line is compared with the host's SQUAD lines of this long before it to this long after it: both
# sides write one a second, and a roster change takes a reliable message and a puppet build to show.
ROSTER_HOST_BEFORE_SECONDS = 3.0
ROSTER_HOST_AFTER_SECONDS = 1.5
# A client line is not judged this long after the client's own slot mask of that squad changed.
ROSTER_SETTLE_SECONDS = 3.0
ROSTER_MIN_LINES = 10
# The killed soldier's slot must be gone on the client this long after the host's kill line: its puppet draws no
# TRACK line any more and the bit is out of the client's mask.
KILL_REACHES_CLIENT_SECONDS = 4.0
KILL_MIN_ROWS_AFTER = 3
# A driven squad whose host SQUAD lines stop this long before the host's last one has ended: all its soldiers
# died (the drive wipes one squad late; the map's enemies may kill another). The client must then be rid of it:
# from SQUAD_GONE_SECONDS after the host's last line of it no client SQUAD line and no puppet TRACK row of that
# id, for as long as the id cannot be given to another squad (FRTSNetRosterSlots::ReuseWaitSeconds is 10 s;
# after that the id may name a new squad, a tank crew for one, which is not this check's business).
SQUAD_ENDED_SECONDS = 3.0
SQUAD_GONE_SECONDS = 3.0
SQUAD_ID_REUSE_SECONDS = 9.0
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
# Engine replication: lines are judged from this long after the first one of each side.
ENGINE_SETTLE_SECONDS = 2.0
ENGINE_MIN_LINES = 10
# What a moving soldier costs (move_entry_model.py with a squad-slot id): 24 bytes for the two keyframes of a
# march behind a one-byte id (squads 1 to 3), 25 behind a two-byte id, 14 or 15 for the one keyframe of a stop. A
# vehicle sends 2.3 to 2.6 entries a second it moves; a soldier is allowed more drift, but walks a less even line.
# The 10 header bytes of a soldier batch (9 of every batch and the byte of its roster generation) are shared by
# the soldiers of a squad that march together. About 74 bytes a second is what the plan counted with; twice that
# fails.
SOLDIER_BYTES_EXPECTED = 74.0
SOLDIER_BYTES_LIMIT = 150.0
SOLDIER_ENTRY_BYTES_LIMIT = 27.0
SOLDIER_MIN_MOVING_SECONDS = 60.0
BATCH_HEADER_BYTES = 10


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


def lines_of_side(lines, side):
    return [fields for fields in map(parse_fields, lines) if fields.get('side') == side]


def drive_lines(lines, kind):
    """The SQUADDRIVE lines of one kind (the first word of the line), as fields."""
    return [parse_fields(body) for body in lines if body.split(' ', 1)[0] == kind]


def squad_lines_by_id(lines, side):
    by_id = defaultdict(list)
    for fields in lines_of_side(lines, side):
        by_id[fields.get('squad')].append(fields)
    return by_id


def soldier_tracks(lines, side):
    """TRACK lines of soldiers (key=Q:<squad>:<slot>) per key."""
    by_key = defaultdict(list)
    for fields in lines_of_side(lines, side):
        if fields.get('key', '').startswith('Q:'):
            by_key[fields['key']].append(fields)
    return by_key


def vehicle_tracks(lines):
    """The host's TRACK lines of the driven vehicles (key=N:<net id>) per key."""
    by_key = defaultdict(list)
    for fields in lines_of_side(lines, 'host'):
        if fields.get('key', '').startswith('N:'):
            by_key[fields['key']].append(fields)
    return by_key


def shown_puppets_fit(line):
    """Whether a client SQUAD line has a puppet for every slot. A soldier that is hidden (inside a vehicle or
    building) keeps its slot; its puppet is there when it was built before it went out of sight."""
    mask, hidden = mask_of(line), int(number(line, 'hidden', 0))
    return slots_of(mask & ~hidden) <= int(number(line, 'puppets', -1)) <= slots_of(mask)


def mask_of(fields):
    return int(number(fields, 'mask'))


def slots_of(mask):
    return bin(mask).count('1')


def judge_squads_arrive(started, spawned, client_squads):
    """Every squad the host spawned during the match stands on the client soon after, with a puppet per slot."""
    if not spawned:
        return False, 'the host logged no spawned squad'
    # A squad the host asked for but never got an id for has no "spawned" line: it must not drop out unseen.
    requested = int(number(started[0], 'requested', -1)) if started else -1
    late, parts, owners_arrived = [], [], set()
    for squad in spawned:
        squad_id, spawn_time = squad.get('squad'), number(squad, 'lt')
        complete = [line for line in client_squads.get(squad_id, [])
                    if line.get('has_actor') == '1' and mask_of(line) != 0 and shown_puppets_fit(line)]
        delay = number(complete[0], 'lt') - spawn_time if complete else -1.0
        arrived = bool(complete) and delay <= SQUAD_ARRIVE_SECONDS
        if arrived:
            owners_arrived.add(squad.get('owner'))
        else:
            late.append(squad_id)
        parts.append(f'{squad_id}:{squad.get("class")}:p{squad.get("owner")}:{squad.get("lane")}:'
                     f'replicates={squad.get("replicates")}:'
                     + (f'after={delay:.1f}s:puppets={complete[0].get("puppets")}' if complete else 'never'))
    details = (f'requested={requested} spawned={len(spawned)} arrived={len(spawned) - len(late)} owners_arrived={",".join(sorted(owners_arrived)) or "none"} '
               f'[{" ".join(parts)}] (pass = every squad the host asked for got its "spawned" line, '
               f'{SQUAD_MIN_SPAWNED} squads or more were spawned during the match, among them '
               f'one of player 1 and one of player 2, and each has a client SQUAD line with its actor and a puppet for '
               f'every slot of its mask within {SQUAD_ARRIVE_SECONDS:.0f} s of the host\'s "spawned" line)')
    passed = (len(spawned) >= SQUAD_MIN_SPAWNED and len(spawned) == requested and not late
              and {'1', '2'} <= owners_arrived)
    return passed, details


def squad_end_times(spawned, host_squads):
    """Per driven squad that ended before the run did: the time of the host's last SQUAD line of it."""
    last_of = {squad.get('squad'): max((number(line, 'lt') for line in host_squads.get(squad.get('squad'), [])), default=None)
               for squad in spawned}
    run_end = max((time for time in last_of.values() if time is not None), default=0.0)
    return {squad_id: time for squad_id, time in last_of.items()
            if time is not None and time < run_end - SQUAD_ENDED_SECONDS}, run_end


def judge_ended_squads(spawned, wipes, host_squads, client_squads, client_tracks):
    """A squad that died to the last soldier leaves the client: its roster entry and its puppets."""
    ended, run_end = squad_end_times(spawned, host_squads)
    bad, parts = [], []
    for squad_id, end in sorted(ended.items()):
        first, last = end + SQUAD_GONE_SECONDS, min(end + SQUAD_ID_REUSE_SECONDS, run_end)
        lines = [line for line in client_squads.get(squad_id, []) if first <= number(line, 'lt') <= last]
        rows = sum(1 for key, track in client_tracks.items() if key.split(':')[1] == squad_id
                   for row in track if first <= number(row, 'lt') <= last)
        before = [number(line, 'lt') for line in client_squads.get(squad_id, []) if number(line, 'lt') < first]
        parts.append(f'{squad_id}:host_last={end:.1f}:client_last={max(before, default=0.0):.1f}:'
                     f'client_lines_after={len(lines)}:puppet_rows_after={rows}')
        # A squad the client never had proves nothing by being absent.
        if lines or rows or not before or last - first < 1.0:
            bad.append(squad_id)
    wiped = [wipe.get('squad') for wipe in wipes]
    not_ended = [squad_id for squad_id in wiped if squad_id not in ended]
    passed = bool(ended) and not bad and not not_ended
    return passed, ended, (f'squads_ended={len(ended)} [{" ".join(parts) or "none"}] wiped_by_the_drive={",".join(wiped) or "none"} '
                           f'wiped_but_not_ended={",".join(not_ended) or "none"} still_on_the_client={",".join(bad) or "none"}')


def judge_roster_lines(spawned, host_squads, client_squads):
    """Per driven squad: the client's settled SQUAD lines against the host's of about the same time, for as long
    as the host's squad lives."""
    judged, bad, parts = 0, [], []
    ended, _ = squad_end_times(spawned, host_squads)
    for squad in spawned:
        squad_id = squad.get('squad')
        host = sorted(host_squads.get(squad_id, []), key=lambda line: number(line, 'lt'))
        host_times = [number(line, 'lt') for line in host]
        changed_at, last_mask, judged_of_squad = None, None, 0
        for line in sorted(client_squads.get(squad_id, []), key=lambda fields: number(fields, 'lt')):
            time, mask = number(line, 'lt'), mask_of(line)
            if squad_id in ended and time > ended[squad_id]:
                # The host's squad is gone; what the client holds under this id afterwards is judged apart.
                break
            if mask != last_mask:
                changed_at, last_mask = time, mask
            if time - changed_at < ROSTER_SETTLE_SECONDS:
                continue
            first = bisect.bisect_left(host_times, time - ROSTER_HOST_BEFORE_SECONDS)
            last = bisect.bisect_right(host_times, time + ROSTER_HOST_AFTER_SECONDS)
            host_masks = {mask_of(host_line) for host_line in host[first:last]}
            puppets, held = int(number(line, 'puppets', -1)), int(number(line, 'held', -1))
            judged += 1
            judged_of_squad += 1
            if mask not in host_masks or not shown_puppets_fit(line) or held != puppets or line.get('has_actor') != '1':
                bad.append(f'{squad_id}@{time:.1f}:mask={mask}:host={sorted(host_masks)}:puppets={puppets}:held={held}')
        ends_equal = squad_id in ended or (bool(host) and last_mask == mask_of(host[-1]))
        if not ends_equal:
            bad.append(f'{squad_id}:last_mask={last_mask}:host_last={mask_of(host[-1]) if host else "none"}')
        parts.append(f'{squad_id}:lines={judged_of_squad}:last_mask={last_mask}')
    return judged, bad, parts


def judge_kill(kills, ended, host_squads, client_squads, client_tracks):
    """The soldier the host killed leaves the client's roster and its puppet stops being drawn. Judged for as
    long as the squad lives: after its end its id may name another squad."""
    if not kills:
        return False, 'kill=none'
    kill = kills[0]
    squad_id, slot, kill_time = kill.get('squad'), int(number(kill, 'slot', -1)), number(kill, 'lt')
    bit, key, deadline = 1 << max(slot, 0), f'Q:{squad_id}:{slot}', kill_time + KILL_REACHES_CLIENT_SECONDS
    squad_end = ended.get(squad_id, math.inf)
    rows = [row for row in client_tracks.get(key, []) if number(row, 'lt') <= squad_end]
    drawn_before = sum(1 for row in rows if number(row, 'lt') < kill_time)
    drawn_late = sum(1 for row in rows if number(row, 'lt') > deadline)
    client_after = [line for line in client_squads.get(squad_id, []) if deadline < number(line, 'lt') <= squad_end]
    client_has_bit = sum(1 for line in client_after if mask_of(line) & bit)
    host_after = [line for line in host_squads.get(squad_id, []) if number(line, 'lt') > deadline]
    host_has_bit = sum(1 for line in host_after if mask_of(line) & bit)
    passed = (slot >= 0 and drawn_before > 0 and drawn_late == 0 and len(client_after) >= KILL_MIN_ROWS_AFTER
              and client_has_bit == 0 and len(host_after) >= KILL_MIN_ROWS_AFTER and host_has_bit == 0)
    return passed, (f'kill={key}@{kill_time:.1f} puppet_rows_before={drawn_before} puppet_rows_after_deadline={drawn_late} '
                    f'client_lines_after={len(client_after)} of_them_with_the_slot={client_has_bit} '
                    f'host_lines_after={len(host_after)} of_them_with_the_slot={host_has_bit}')


# Counters of the roster and soldier stream repairs (F1-F4), from the last client SOLDIERS and host SQUADS line.
# Printed with state_soldiers_match_roster; only the two that say a batch was malformed are judged.
REPAIR_CLIENT_FIELDS = ('held_batches_read', 'held_now', 'held_total', 'held_expired', 'held_pushed_out',
                        'held_refused', 'batches_ahead_of_roster', 'roster_requests', 'batches_unknown_slot',
                        'unknown_squads_of_last_batch', 'batches_too_short', 'batches_trailing_bytes')
REPAIR_HOST_FIELDS = ('carried_epoch_adds', 'soldiers_hidden', 'soldiers_shown_again', 'roster_requests_answered')
REPAIR_MUST_BE_ZERO = ('batches_too_short', 'batches_trailing_bytes')


def judge_repair_counters(client_soldier_lines, host_squads_lines):
    """@return (ok, text): the repair counters as text; not ok when a malformed batch was counted."""
    client = client_soldier_lines[-1] if client_soldier_lines else {}
    host = host_squads_lines[-1] if host_squads_lines else {}
    parts = [f'{name}={client.get(name, "?")}' for name in REPAIR_CLIENT_FIELDS]
    parts += [f'host_{name}={host.get(name, "?")}' for name in REPAIR_HOST_FIELDS]
    malformed = [name for name in REPAIR_MUST_BE_ZERO if number(client, name, 0.0) > 0.0]
    return not malformed, 'repair_counters=[' + ' '.join(parts) + ']'


def judge_soldiers_match_roster(spawned, kills, wipes, host_squads, client_squads, client_tracks,
                                client_soldier_lines=(), host_squads_lines=()):
    if not spawned:
        return False, 'the host logged no spawned squad'
    counters_passed, counters_text = judge_repair_counters(list(client_soldier_lines), list(host_squads_lines))
    judged, bad, parts = judge_roster_lines(spawned, host_squads, client_squads)
    ended_passed, ended, ended_details = judge_ended_squads(spawned, wipes, host_squads, client_squads, client_tracks)
    kill_passed, kill_details = judge_kill(kills, ended, host_squads, client_squads, client_tracks)
    details = (f'judged_lines={judged} bad={len(bad)} [{" ".join(parts)}] bad_lines=[{" ".join(bad[:12]) or "none"}] '
               f'{kill_details} {ended_details} {counters_text} (a client SQUAD line of a driven squad, from {ROSTER_SETTLE_SECONDS:.0f} s after its '
               f'mask last changed, must have the mask of a host SQUAD line written {ROSTER_HOST_BEFORE_SECONDS:.0f} s '
               f'before to {ROSTER_HOST_AFTER_SECONDS:.1f} s after it, one puppet per slot, and as many soldiers in the '
               f'squad actor\'s list; the last masks of both sides must be equal; the killed soldier was drawn before '
               f'the kill and is out of the client\'s mask and TRACK lines {KILL_REACHES_CLIENT_SECONDS:.0f} s after '
               f'it; a squad whose host lines stop {SQUAD_ENDED_SECONDS:.0f} s or more before the host\'s last has ended: '
               f'the client has no SQUAD line and no puppet row of its id from {SQUAD_GONE_SECONDS:.0f} to '
               f'{SQUAD_ID_REUSE_SECONDS:.0f} s after the host\'s last line of it, later the id may name another squad; '
               f'pass = {ROSTER_MIN_LINES} judged lines or more, none bad, the kill, and one squad or more that ended, '
               f'the one the drive wiped among them, all gone from the client; repair_counters are the last '
               f'client SOLDIERS and host SQUADS line and are not judged, except that {" and ".join(REPAIR_MUST_BE_ZERO)} '
               f'must be 0; roster_requests counts every request, also those sent for another reason than a batch '
               f'ahead of the roster, and "?" is a run from before the counter)')
    return judged >= ROSTER_MIN_LINES and not bad and kill_passed and ended_passed and counters_passed, details


# state_soldier_shown_again, only with -NetSmokeDriveHideShow. The host hides one standing soldier for 2 s and
# shows it again. From this long after the show the client's puppet of that slot must be drawn again, and not
# from before this long into the hiding (one roster message and the render delay).
SHOWN_SETTLE_SECONDS = 3.0
SHOWN_MIN_ROWS = 5
SHOWN_POSITION_CM = 60.0
SHOWN_CHECK_NAME = 'state_soldier_shown_again'


def judge_soldier_shown_again(hides, shows, host_tracks, client_tracks, host_squads_lines):
    """The soldier the host hid and showed again is drawn on the client from the keyframes of its new stay."""
    if not shows:
        return False, f'the host hid a soldier and logged no show line (hide lines={len(hides)})'
    hide, show = hides[0], shows[0]
    key = f'Q:{hide.get("squad")}:{hide.get("slot")}'
    hidden_at, shown_at = number(hide, 'lt'), number(show, 'lt')
    rows, host_rows = client_tracks.get(key, []), host_tracks.get(key, [])
    before = [row for row in rows if number(row, 'lt') < hidden_at]
    after = [row for row in rows if number(row, 'lt') > shown_at + SHOWN_SETTLE_SECONDS]
    during = [row for row in rows if hidden_at + 1.0 < number(row, 'lt') < shown_at]
    hidden_seen = sum(1 for row in during if row.get('hidden') == '1')
    shown_while_hidden = len(during) - hidden_seen
    drawn = [row for row in after if row.get('driven') == '1' and row.get('hidden') == '0' and number(row, 'keyframes') >= 1]
    epochs_before = sorted({row.get('epoch') for row in before[-3:]})
    epochs_after = sorted({row.get('epoch') for row in after})
    last_host = host_rows[-1] if host_rows else None
    far = [row for row in drawn if last_host is not None
           and math.dist((number(row, 'x'), number(row, 'y')), (number(last_host, 'x'), number(last_host, 'y'))) > SHOWN_POSITION_CM]
    carried = number(host_squads_lines[-1], 'carried_epoch_adds', -1.0) if host_squads_lines else -1.0
    new_epoch = bool(epochs_before) and bool(epochs_after) and not set(epochs_before) & set(epochs_after)
    details = (f'soldier={key} hidden_for={shown_at - hidden_at:.2f}s host_still_hidden_at_show={show.get("was_still_hidden")} '
               f'client_rows_before={len(before)} rows_while_hidden={len(during)} of_those_not_hidden={shown_while_hidden} '
               f'rows_after={len(after)} drawn_after={len(drawn)} further_than_{SHOWN_POSITION_CM:.0f}cm={len(far)} '
               f'epoch_before={",".join(map(str, epochs_before)) or "-"} epoch_after={",".join(map(str, epochs_after)) or "-"} '
               f'host_carried_epoch_adds={carried:.0f} (the host hid one soldier of its standing squad and showed '
               f'it again; pass = the host still had it hidden when it showed it, the client had rows of it '
               f'before, drew no puppet of it that was not hidden from 1 s into the hiding, and from {SHOWN_SETTLE_SECONDS:.0f} s after the show has '
               f'{SHOWN_MIN_ROWS} rows or more, all drawn from keyframes, not hidden, within {SHOWN_POSITION_CM:.0f} cm of '
               f'the host\'s soldier, with an epoch the timeline did not have before the hiding, and the host gave '
               f'one soldier or more back to its sender with a carried epoch. In a run without loss the roster '
               f'tells the client of the hiding, so this is the told path with the carried epoch; the case of a '
               f'soldier back before any roster message went out needs a held roster and is not forced here)')
    passed = (show.get('was_still_hidden') == '1' and bool(before) and shown_while_hidden == 0 and len(after) >= SHOWN_MIN_ROWS
              and len(drawn) == len(after) and not far and new_epoch and carried >= 1.0)
    return passed, details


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


def read_soldier_errors(spawned, host_tracks, client_tracks, judged_from, moved=None):
    start_of_squad = {squad.get('squad'): max(number(squad, 'lt') + SOLDIER_SETTLE_SECONDS, judged_from)
                      for squad in spawned}
    errors = SoldierErrors()
    for key, rows in client_tracks.items():
        squad_id = key.split(':')[1]
        if squad_id not in start_of_squad:
            continue
        track, times = steps_of(host_tracks.get(key, []))
        for row in rows:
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
            else:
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
    found = read_soldier_errors(spawned, host_tracks, client_tracks, placed + VIEW_SETTLE_SECONDS,
                                camera_moved_time(camera_lines))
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
    lost = (int(number(state_lines[-1], 'settled_sent') - number(state_lines[-1], 'settled_acked'))
            if state_lines else 0)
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
               f'rows in a view, {SOLDIER_MIN_SAMPLES} or more, and the same for the other rows in no view; '
               f'{SOLDIER_MIN_SAMPLES_PER_SQUAD} rows or more of every marching squad; no row of a puppet that was not '
               f'put in place from keyframes; course change rows in no view each within twice the way of their step '
               f'plus {SOLDIER_COURSE_TOLERANCE_CM:.0f} cm; a late repair is the rows of a soldier in no view '
               f'further off than {SOLDIER_POSITION_MAX_CM:.0f} cm within {SOLDIER_REPAIR_SECONDS:.2f} s of the end of '
               f'a course change step, a correction lost on the line: no more of them than the host lost batches and sent entries of '
               f'moving soldiers again, each row within its bound; rows without views at most '
               f'{100.0 * VIEW_MAX_UNKNOWN_SHARE:.0f}%)')
    passed = (len(seen) >= SOLDIER_MIN_SAMPLES and not starved and found.not_drawn == 0
              and seen_p95 <= SOLDIER_POSITION_P95_CM and seen_worst <= SOLDIER_POSITION_MAX_CM
              and p95 <= SOLDIER_POSITION_P95_CM and worst <= SOLDIER_POSITION_MAX_CM
              and over_bound == 0 and unknown_share <= VIEW_MAX_UNKNOWN_SHARE
              and late_over == 0 and len(found.unseen_late) <= allowed_late)
    return passed, details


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


def judge_not_engine_replicated(spawned, host_soldiers, client_soldiers):
    """No soldier spawned during play goes through the engine's replication, and the client spawns none itself."""
    if not spawned:
        return False, 'the host logged no spawned squad'
    host = [line for line in host_soldiers if line.get('channel') == '1']
    host = [line for line in host if number(line, 'lt') >= number(host[0], 'lt') + ENGINE_SETTLE_SECONDS]
    client = [line for line in client_soldiers
              if number(line, 'lt') >= number(client_soldiers[0], 'lt') + ENGINE_SETTLE_SECONDS]

    def worst(lines, name):
        return int(max((number(line, name) for line in lines), default=0.0))

    host_runtime = worst(host, 'total') - (int(number(host[-1], 'of_the_map')) if host else 0)
    replicating, with_channel = worst(host, 'replicating'), worst(host, 'with_channel')
    from_engine, by_itself, puppets = worst(client, 'from_engine'), worst(client, 'spawned_by_itself'), worst(client, 'puppets')
    details = (f'host_lines={len(host)} host_soldiers_not_of_the_map={host_runtime} worst_replicating={replicating} '
               f'worst_with_actor_channel={with_channel} client_lines={len(client)} worst_from_engine={from_engine} '
               f'worst_spawned_by_itself={by_itself} most_puppets={puppets} (SOLDIERS lines from '
               f'{ENGINE_SETTLE_SECONDS:.0f} s after the first of each side; soldiers placed in the map keep the '
               f'engine\'s replication and are counted apart; pass = {ENGINE_MIN_LINES} lines or more a side, the host '
               f'has soldiers that are not of the map and none of them ever replicates or has an actor channel to the '
               f'client, the client has puppets, and no soldier there came from the engine or was spawned by the '
               f'client outside the roster)')
    passed = (len(host) >= ENGINE_MIN_LINES and len(client) >= ENGINE_MIN_LINES and host_runtime > 0 and puppets > 0
              and replicating == 0 and with_channel == 0 and from_engine == 0 and by_itself == 0)
    return passed, details


def send_reasons(why_lines):
    """Why the soldiers' entries went out, as counts grown between the first and the last SOLDIERWHY line."""
    if len(why_lines) < 2:
        return 'reasons=not_logged'
    names = [name for name in why_lines[-1] if name.startswith('sent_')]
    return 'reasons=[' + ' '.join(f'{name[5:]}={int(number(why_lines[-1], name) - number(why_lines[0], name))}'
                                  for name in names) + ']'


def judge_soldier_bytes(host_totals, why_lines):
    """What the soldiers' movement batches cost per second a soldier moved."""
    if len(host_totals) < 2:
        return False, 'fewer than two host SQUADS lines'
    base, last = host_totals[0], host_totals[-1]

    def grown(name):
        return number(last, name) - number(base, name)

    sent, moving = grown('soldier_move_bytes'), grown('moving_soldier_seconds')
    entries, batches = grown('soldier_entries'), grown('soldier_batches')
    rate = sent / moving if moving > 0.0 else -1.0
    entry_bytes = grown('soldier_entry_bytes') / entries if entries > 0.0 else -1.0
    entries_per_second = entries / moving if moving > 0.0 else -1.0
    entries_per_batch = entries / batches if batches > 0.0 else -1.0
    header_share = BATCH_HEADER_BYTES * batches / sent if sent > 0.0 else 0.0
    details = (f'bytes_per_moving_soldier_second={rate:.1f} expected_about={SOLDIER_BYTES_EXPECTED:.0f} '
               f'bytes_per_entry={entry_bytes:.1f} entries_per_moving_soldier_second={entries_per_second:.2f} '
               f'entries_per_batch={entries_per_batch:.2f} header_share={100.0 * header_share:.0f}% '
               f'soldier_move_bytes={sent:.0f} moving_soldier_seconds={moving:.1f} entries={entries:.0f} batches={batches:.0f} '
               f'{send_reasons(why_lines)} resends={last.get("soldier_resends")} teleports={last.get("soldier_teleports")} '
               f'roster_messages={last.get("roster_messages")} roster_bytes={last.get("roster_bytes")} '
               f'roster_held={last.get("roster_held")} soldiers_refused={last.get("soldiers_refused")} '
               f'(payload bytes of the soldiers\' movement batches with their {BATCH_HEADER_BYTES}-byte headers, standing '
               f'soldiers included, the roster\'s reliable bytes and the engine\'s own bytes around each batch not; '
               f'pass = {SOLDIER_MIN_MOVING_SECONDS:.0f} soldier seconds of movement or more, at '
               f'{SOLDIER_BYTES_LIMIT:.0f} bytes each or fewer and {SOLDIER_ENTRY_BYTES_LIMIT:.0f} bytes or fewer per entry)')
    passed = (moving >= SOLDIER_MIN_MOVING_SECONDS and 0.0 <= rate <= SOLDIER_BYTES_LIMIT
              and 0.0 <= entry_bytes <= SOLDIER_ENTRY_BYTES_LIMIT)
    return passed, details


def write_squad_checks(sides, out):
    drive = sides['host']['SQUADDRIVE']
    out.append('')
    if not drive:
        out.append('== Squad drive checks: not judged (the host ran without -NetSmokeDriveSquads)')
        return
    out.append('== Squad drive checks (squads spawned during the match, soldiers shown on the client as puppets)')
    for body in drive:
        if body.split(' ', 1)[0] != 'order':
            out.append(f'   host: SQUADDRIVE {body}')
    for body in sides['client']['SQUADCAMERA']:
        out.append(f'   client: SQUADCAMERA {body}')
    for side in ('host', 'client'):
        for kind in ('SOLDIERS', 'SQUADS'):
            for body in sides[side][kind][-1:]:
                out.append(f'   last {kind} {body}')
    failed = drive_lines(drive, 'failed')
    if failed:
        # A drive that did not start proves nothing: every check fails on the host's reason.
        for name in SQUAD_CHECK_NAMES:
            out.append(f'{MARKER}STATE_CHECK FAIL {name} the squad drive did not start: reason={failed[0].get("reason")}')
        return
    spawned, kills = drive_lines(drive, 'spawned'), drive_lines(drive, 'kill')
    cut_tracks = len(sides['client']['SQUADTRACKS'])
    if cut_tracks:
        out.append(f'   the client cut its soldier TRACK lines short {cut_tracks} times: checks may lack rows')
    host_squads, client_squads = squad_lines_by_id(sides['host']['SQUAD'], 'host'), squad_lines_by_id(sides['client']['SQUAD'], 'client')
    host_tracks, client_tracks = soldier_tracks(sides['host']['TRACK'], 'host'), soldier_tracks(sides['client']['TRACK'], 'client')
    out.append(f'   orders: {len(drive_lines(drive, "order"))}, soldier TRACK keys: host {len(host_tracks)}, client {len(client_tracks)}, '
               f'squads in the client\'s roster: {len(client_squads)}')
    results = (judge_squads_arrive(drive_lines(drive, 'started'), spawned, client_squads),
               judge_soldiers_match_roster(spawned, kills, drive_lines(drive, 'wipe'), host_squads, client_squads, client_tracks,
                                           lines_of_side(sides['client']['SOLDIERS'], 'client'),
                                           lines_of_side(sides['host']['SQUADS'], 'host')),
               judge_soldier_position(spawned, host_tracks, client_tracks, sides['client']['SQUADCAMERA'],
                                      lines_of_side(sides['host']['SOLDIERWHY'], 'host'),
                                      [parse_fields(body) for body in sides['host']['STATE'] if 'settled_sent=' in body]),
               judge_not_engine_replicated(spawned, lines_of_side(sides['host']['SOLDIERS'], 'host'),
                                           lines_of_side(sides['client']['SOLDIERS'], 'client')),
               judge_soldier_bytes(lines_of_side(sides['host']['SQUADS'], 'host'),
                                   lines_of_side(sides['host']['SOLDIERWHY'], 'host')),
               judge_view_reaches_host(sides['client']['SQUADCAMERA'], lines_of_side(sides['host']['VIEW'], 'host'),
                                       lines_of_side(sides['client']['VIEW'], 'client')),
               judge_not_throttled_in_view(spawned, sides['client']['SQUADCAMERA'], host_tracks),
               judge_presentation_follows_host_view(spawned, sides['client']['SQUADCAMERA'], host_tracks,
                                                    vehicle_tracks(sides['host']['TRACK'])),
               judge_soldier_enters_view(spawned, host_tracks, client_tracks, sides['client']['SQUADCAMERA']))
    for name, (passed, details) in zip(SQUAD_CHECK_NAMES, results):
        out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {name} {details}')
    hides = drive_lines(drive, 'hide')
    if not hides:
        out.append(f'   {SHOWN_CHECK_NAME}: not judged (the host ran without -NetSmokeDriveHideShow)')
        return
    passed, details = judge_soldier_shown_again(hides, drive_lines(drive, 'show'), host_tracks, client_tracks,
                                                lines_of_side(sides['host']['SQUADS'], 'host'))
    out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {SHOWN_CHECK_NAME} {details}')
