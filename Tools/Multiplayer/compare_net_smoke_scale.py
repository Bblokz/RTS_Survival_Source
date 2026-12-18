"""The checks of the scale drive of the net smoke test (-NetSmokeDriveScale, run_net_smoke.ps1 -DriveScale), and
what a run's packet emulation (-PktLoss= and its kin) lets the other checks tolerate.
Called by compare_net_smoke.py; reads the SCALEDRIVE, SCALECAMERA, SCALE, SCHED, COST and STRACK lines both
sides logged (RTSNetSmokeScaleLines.h) and writes STATE_CHECK lines:
  state_scale_bytes             what the host sends a client with ~360 units on the move, against the D21 caps
  state_scale_position_cm       where the client draws those units against where the host has them
  state_scale_send_age_ms       how long an entry that was due waited for room in a packet
  state_host_net_cost_ms        what the state channel costs the host's frame
  state_scale_idle_cost         standing, acknowledged units send nothing
  state_scale_even_degradation  only in a run with a lowered budget (-RTSNetMovementBudget=): the shortage is
                                shared out evenly, units on the client's screen first
Every bound is made here from the run's own numbers (units, budget, speeds, emulation) and written into the line.
"""
import bisect
import math
import os
import re
MARKER = 'RTS_NET_SMOKE '
SCALE_CHECK_NAMES = ('state_scale_bytes', 'state_scale_position_cm', 'state_scale_send_age_ms',
                     'state_host_net_cost_ms', 'state_scale_idle_cost')
DEGRADATION_CHECK_NAME = 'state_scale_even_degradation'
# Decision D21: what one client may be sent, all of it and the movement stream alone.
TOTAL_CAP_BYTES_PER_SECOND = 90000.0
MOVEMENT_CAP_BYTES_PER_SECOND = 60000.0
# What the budget counts per send on top of the payload (RTSNetStateChannelPrivate::AssumedRpcOverheadBytes).
RPC_OVERHEAD_BYTES = 16.0
BATCH_HEADER_BYTES = 9.0
# The two keyframes of a unit on the move behind a two-byte id, in full (move_entry_model.py: 21 to 23 bytes in
# protocol 6, 26 at most). The send age bound is made with the larger number: it is a bound.
ENTRY_BYTES = 25.0
# The budget's bucket holds this long of its rate (FRTSNetSendBudget).
BUDGET_BURST_SECONDS = 0.1
# Nothing is judged this long after the march began: the first order of every unit falls into these seconds.
MARCH_SETTLE_SECONDS = 3.0
# The run must have reached this share of the units asked for, or it was not a run at scale.
MIN_UNIT_SHARE = 0.9
MIN_MARCH_SECONDS = 15.0
# Position. The bounds of the small drives hold at scale too: a unit's entry does not get worse because 359
# others are sent beside it, as long as it is sent in time. Vehicles 50 cm (compare_net_smoke.py
# DRIVE_POSITION_P95_CM), soldiers 60 cm (compare_net_smoke_squads.py). Both are for 95% of the rows of units
# on the client's screen.
VEHICLE_P95_CM = 50.0
SOLDIER_P95_CM = 60.0
# Host track points further apart than this are not interpolated between (10 a second are logged).
MAX_TRACK_GAP_SECONDS = 0.35
# "Moving": the host's unit is faster than this at both track points around the row, as in the small drives.
# The bounds are for moving rows; standing rows are told apart and judged against the same bound (a unit that
# stands where the host has it is the least to ask).
MOVING_SPEED = 50.0
MIN_ROWS_WATCHED = 500
MIN_KEYS_WATCHED = 10
# A unit nobody looks at: the host moves an unseen soldier in steps of up to 0.5 s and lets its entry wait a grace
# longer than a watched unit's: 0.5 s, and in a shortage twice what the watched units wait themselves, up to 2 s
# (FRTSNetMoveScheduleRule::GetUnseenGraceSeconds). The host logs the grace in use (SCHED unseen_grace_ms); a log
# without it is of the build with the fixed 0.5 s. At the fastest speed a host track showed, step + grace is the
# way on top of the watched bound.
UNSEEN_STEP_SECONDS = 0.5
UNSEEN_GRACE_SECONDS = 0.5
MAX_UNSEEN_GRACE_SECONDS = 2.0
# A soldier the host moves in steps: two steps further apart than this are no walk from one to the other.
MAX_STEP_GAP_SECONDS = 0.8
def unseen_grace_seconds(sched):
    """The longest grace the host used in the judged seconds."""
    logged = [number(row, 'unseen_grace_ms') / 1000.0 for row in sched if 'unseen_grace_ms' in row]
    return min(max(logged, default=UNSEEN_GRACE_SECONDS), MAX_UNSEEN_GRACE_SECONDS)
# Lost entries. An entry the line lost is sent again after max(0.25 s, 1.5 round trips); until then the client
# draws the old course. A unit sends an entry about every 0.45 s it moves, so a share of about
# loss * 0.35 / 0.45 of its rows are drawn with a missing entry: under 5% up to 5% loss, about 8% at 10%.
# So 95% of the rows are judged up to 5% loss and 90% above it.
RESEND_WAIT_SECONDS = 0.25
LOSS_FOR_P90 = 5
# Send age: how long the budget needs to carry one entry of every unit that moves, half as much again, and
# two frames. At the D21 budget and 360 units: 1.5 * 360 * 25 / 60000 + 0.1 = 0.325 s. Only the volley, where
# every unit is ordered in one frame, comes near it; an entry normally leaves in the frame it became due.
SEND_AGE_FRAMES_SECONDS = 0.1
SEND_AGE_SHARE = 1.5
# Seconds after the volley in which the budget may run dry. A second dry spell later would be the echo of the
# first: every unit's prediction running out at the same moment again.
VOLLEY_SATURATION_SECONDS = 2.0
# What the channel's tick may cost the host per frame with the units of this run: a budget, not a derivation.
# 1 ms is 6% of a frame at 60 frames a second.
COST_AVG_LIMIT_MS = 1.0
COST_P95_LIMIT_MS = 2.0
# Idle: judged over the last seconds of the run, which must lie this long after the halt (vehicles brake,
# squads close up, the last entries are acknowledged).
IDLE_SETTLE_SECONDS = 6.0
IDLE_MIN_SECONDS = 4.0
# 360 standing units may send this: a few that still shuffle. One moving unit costs about 60 B/s.
IDLE_MOVEMENT_BYTES_PER_SECOND = 300.0
# A unit that stands: the host's unit stays within this of where it was when the judging began.
IDLE_STAND_CM = 5.0
IDLE_STAND_DEGREES = 2.0
IDLE_MIN_STANDING_SHARE = 0.8
# Even degradation.
DEGRADATION_MIN_SECONDS = 10
DEGRADATION_MIN_SENDS = 20
EMULATION_NAMES = ('PktLoss', 'PktOrder', 'PktLag', 'PktDup', 'PktLagVariance', 'PktLagMin', 'PktLagMax',
                   'PktIncomingLagMin', 'PktIncomingLagMax', 'PktIncomingLoss', 'PktJitter')
ORDER_HOLD_MS = 100
EMULATION_LINE = re.compile(r'LogNet: (Pkt\w+) set to (-?\d+)')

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

class Emulation:
    """What the engine was told to do to the packets each process SENDS (and, for the Incoming ones, receives).
    Read from the engine's own "PktLoss set to 2" lines in host.log and client.log, so a flag the engine did not
    take (a Shipping build, a typo) counts as not set."""

    def __init__(self, host=None, client=None):
        self.host = host or {}
        self.client = client or {}

    def __bool__(self):
        return bool(self.host or self.client)

    @staticmethod
    def of_side(settings):
        """(loss %, least lag ms, most lag ms) of the packets this side sends."""
        # The engine takes the first of these that is set (UNetConnection::CheckOutgoingPacketEmulation).
        spread = settings.get('PktLagVariance', 0)
        if settings.get('PktOrder', 0):
            # A packet is held until a later one lets it go, with an even chance at each: no lag is named.
            # Three in four are out within two later packets; ORDER_HOLD_MS is room for a few frames of them.
            least, most = 0, ORDER_HOLD_MS
        elif settings.get('PktJitter', 0):
            low = settings.get('PktLagMin', 0)
            least, most = max(low - spread, 0), low + settings['PktJitter'] + spread
        elif settings.get('PktLag', 0):
            least, most = max(settings['PktLag'] - spread, 0), settings['PktLag'] + spread
        else:
            least, most = settings.get('PktLagMin', 0), settings.get('PktLagMax', 0)
        return settings.get('PktLoss', 0), least, most

    def host_to_client(self):
        loss, least, most = self.of_side(self.host)
        return (loss + self.client.get('PktIncomingLoss', 0), least + self.client.get('PktIncomingLagMin', 0),
                most + self.client.get('PktIncomingLagMax', 0))

    def client_to_host(self):
        loss, least, most = self.of_side(self.client)
        return (loss + self.host.get('PktIncomingLoss', 0), least + self.host.get('PktIncomingLagMin', 0),
                most + self.host.get('PktIncomingLagMax', 0))

    def describe(self):
        def one(settings):
            return ','.join(f'{name}={value}' for name, value in sorted(settings.items())) or 'none'
        return f'emulation host[{one(self.host)}] client[{one(self.client)}]'

def read_emulation(directory):
    sides = {}
    for side in ('host', 'client'):
        settings = {}
        try:
            with open(os.path.join(directory, side + '.log'), encoding='utf-8-sig', errors='replace') as handle:
                for line in handle:
                    if 'set to' not in line:
                        continue
                    match = EMULATION_LINE.search(line)
                    if match and match.group(1) in EMULATION_NAMES and int(match.group(2)) != 0:
                        settings[match.group(1)] = int(match.group(2))
        except OSError:
            pass
        sides[side] = settings
    return Emulation(sides['host'], sides['client'])

def lines_of(bodies, side=None):
    rows = [parse_fields(body) for body in bodies]
    return [row for row in rows if side is None or row.get('side') == side]

def drive_events(bodies):
    events = {}
    for body in bodies:
        word, _, rest = body.partition(' ')
        events.setdefault(word, []).append(parse_fields(rest))
    return events

def within(rows, start, end):
    return [row for row in rows if start <= number(row, 'lt') <= end]

def rate(rows, name):
    """Per second, between the first and the last line of the stretch."""
    if len(rows) < 2:
        return 0.0
    seconds = number(rows[-1], 'lt') - number(rows[0], 'lt')
    return (number(rows[-1], name) - number(rows[0], name)) / seconds if seconds > 0.0 else 0.0

def peak_rate(rows, name):
    """The most in one stretch between two lines, per second."""
    peak = 0.0
    for before, after in zip(rows, rows[1:]):
        seconds = number(after, 'lt') - number(before, 'lt')
        if seconds > 0.0:
            peak = max(peak, (number(after, name) - number(before, name)) / seconds)
    return peak

def mean(rows, name):
    return sum(number(row, name) for row in rows) / len(rows) if rows else 0.0

def with_sums(rows):
    """Adds what the checks need as one number: movement payload of both senders and what the budget counts."""
    for row in rows:
        payload = number(row, 'move_bytes') + number(row, 'soldier_move_bytes')
        batches = number(row, 'batches') + number(row, 'soldier_batches')
        row['movement_payload'] = payload
        row['movement_batches'] = batches
        row['movement_counted'] = payload + batches * RPC_OVERHEAD_BYTES
    return rows

def judge_bytes(started, march, sched):
    if len(march) < MIN_MARCH_SECONDS:
        return False, f'only {len(march)} host SCALE lines of the march (from {MARCH_SETTLE_SECONDS:.0f} s after its start)'
    wanted_soldiers, wanted_vehicles = number(started, 'soldiers_wanted'), number(started, 'vehicles_wanted')
    soldiers, vehicles = mean(march, 'soldiers'), mean(march, 'vehicles')
    total, total_peak = rate(march, 'out_total'), peak_rate(march, 'out_total')
    movement, movement_peak = rate(march, 'movement_counted'), peak_rate(march, 'movement_counted')
    vehicle_bytes, soldier_bytes = rate(march, 'move_bytes'), rate(march, 'soldier_move_bytes')
    batches = rate(march, 'movement_batches')
    moving_vehicles, moving_soldiers = mean(march, 'vehicles_moving'), mean(march, 'soldiers_moving')
    vehicle_entries, soldier_entries = rate(sched, 'v_entries'), rate(sched, 's_entries')
    other = rate(march, 'bytes_sent') - rate(march, 'movement_payload')

    def per(amount, units):
        return amount / units if units > 0.0 else 0.0
    header_share = per(batches * (BATCH_HEADER_BYTES + RPC_OVERHEAD_BYTES), movement)
    details = (
        f'seconds={len(march)} soldiers={soldiers:.0f}/{wanted_soldiers:.0f} vehicles={vehicles:.0f}/{wanted_vehicles:.0f} '
        f'moving: soldiers={moving_soldiers:.0f} vehicles={moving_vehicles:.0f} watched_moving: '
        f'soldiers={mean(march, "soldiers_watched_moving"):.0f} vehicles={mean(march, "vehicles_watched_moving"):.0f} | '
        f'wire_total_B/s avg={total:.0f} peak_1s={total_peak:.0f} cap={TOTAL_CAP_BYTES_PER_SECOND:.0f} | '
        f'movement_B/s (payload + {RPC_OVERHEAD_BYTES:.0f} a batch, as the budget counts) avg={movement:.0f} '
        f'peak_1s={movement_peak:.0f} cap={MOVEMENT_CAP_BYTES_PER_SECOND:.0f} | by sender B/s: '
        f'vehicles={vehicle_bytes:.0f} soldiers={soldier_bytes:.0f} roster={rate(march, "roster_bytes"):.0f} '
        f'world={rate(march, "world_bytes"):.0f} heartbeats_and_rest={other:.0f} '
        f'client_to_host_wire(acks,view,engine)={rate(march, "in_total"):.0f} | entries/s: '
        f'vehicles={vehicle_entries:.0f} soldiers={soldier_entries:.0f} batches/s={batches:.0f} '
        f'header_share={100.0 * header_share:.1f}% | per moving vehicle: {per(vehicle_bytes, moving_vehicles):.1f} B/s '
        f'{per(vehicle_entries, moving_vehicles):.2f} entries/s {per(vehicle_bytes, vehicle_entries):.1f} B/entry | '
        f'per moving soldier: {per(soldier_bytes, moving_soldiers):.1f} B/s '
        f'{per(soldier_entries, moving_soldiers):.2f} entries/s {per(soldier_bytes, soldier_entries):.1f} B/entry | '
        f'per unit of the force: {per(total, soldiers + vehicles):.1f} wire B/s '
        f'(wire total = the engine\'s byte count of the connection, everything on it; pass = the peak second of the '
        f'wire total and of the movement under their caps, {100.0 * MIN_UNIT_SHARE:.0f}% of the units asked for '
        f'alive, half of them or more moving on average)')
    # A lowered budget is a cap too: the bucket may add one filling of it to a stretch, no more.
    budget = number(sched[-1], 'budget_move') if sched else MOVEMENT_CAP_BYTES_PER_SECOND
    seconds = number(march[-1], 'lt') - number(march[0], 'lt')
    budget_room = budget + max(BUDGET_BURST_SECONDS * budget, 1000.0) / max(seconds, 1.0)
    details += f' [movement budget of this run: {budget:.0f} B/s; the average must stay under {budget_room:.0f}]'
    reached = (soldiers >= MIN_UNIT_SHARE * wanted_soldiers and vehicles >= MIN_UNIT_SHARE * wanted_vehicles)
    if not reached:
        # Said first: every other number of the line is then of a smaller force than was asked for.
        safe = started.get('safe_cm', '?')
        details = (
            f'TOO FEW UNITS: soldiers {soldiers:.0f} of {wanted_soldiers:.0f}, vehicles {vehicles:.0f} of '
            f'{wanted_vehicles:.0f} alive on average (need {100.0 * MIN_UNIT_SHARE:.0f}%); the plan placed '
            f'vehicles={started.get("vehicles_planned")} on near_vehicle_spots={started.get("near_vehicle_spots")} '
            f'far_vehicle_spots={started.get("far_vehicle_spots")}, squads on near_squad_spots='
            f'{started.get("near_squad_spots")} far_squad_spots={started.get("far_squad_spots")}; nearest unit of '
            f'another player that can fight: near block {started.get("near_hostile_cm", "?")} cm, far block '
            f'{started.get("far_hostile_cm", "?")} cm (out of reach from {safe} cm; closer than that the force is '
            f'shot at and loses units) | ' + details)
    moving = moving_soldiers + moving_vehicles >= 0.5 * (soldiers + vehicles)
    passed = (reached and moving and movement <= budget_room and total_peak <= TOTAL_CAP_BYTES_PER_SECOND
              and movement_peak <= MOVEMENT_CAP_BYTES_PER_SECOND)
    return passed, details

def tracks_by_key(rows):
    by_key = {}
    for row in rows:
        by_key.setdefault(row.get('key'), []).append(row)
    for track in by_key.values():
        track.sort(key=lambda fields: number(fields, 't'))
    return by_key

def steps_of_track(track):
    """A soldier's host track as its steps. The host moves a soldier nobody on the host looks at in steps of up to
    half a second: between two steps its lines all name the place of the last step (step_t says when that was),
    while the client draws it walking from one step to the next. Measured against the lines as they are, a
    soldier drawn exactly right is off by half a step on average (118 cm at 500 cm/s, smoke run s5_scale). So
    the track is cut down to one point per step, at the step's own time; the last line of a step keeps the
    view flag and the speed the soldier had when the next step came. A track without step times is left as it
    is. Returns (points, their times, the longest gap two points may have)."""
    if not track or any(row.get('read') == '1' and 'step_t' in row for row in track) is False:
        return track, [number(row, 't') for row in track], MAX_TRACK_GAP_SECONDS
    step_of_time = {}
    for row in track:
        step_time = number(row, 'step_t') if row.get('read') == '1' and 'step_t' in row else number(row, 't')
        step_of_time.setdefault(step_time, row)
    times = sorted(step_of_time)
    return [step_of_time[time] for time in times], times, MAX_STEP_GAP_SECONDS

def host_at(track, times, time, max_gap=MAX_TRACK_GAP_SECONDS):
    """The host's unit at a host time, straight between the two track points around it. Two points further apart
    in time than max_gap: the unit stood at the first until a step before the second."""
    index = bisect.bisect_right(times, time)
    if index <= 0 or index >= len(track):
        return None
    before, after = track[index - 1], track[index]
    span = times[index] - times[index - 1]
    same_place = math.dist([number(before, axis) for axis in 'xy'], [number(after, axis) for axis in 'xy']) <= 1.0
    # Further apart in time than a step: it stood at the first place, until at most one step before the second.
    if span > max_gap and (same_place or time < times[index] - max_gap):
        return [number(before, axis) for axis in 'xyz'], dict(before, spd='0'), dict(after, spd='0', w=before.get('w'))
    if span <= 0.0 or span > max_gap:
        return None
    share = (time - times[index - 1]) / span
    position = [number(before, axis) + (number(after, axis) - number(before, axis)) * share for axis in 'xyz']
    return position, before, after

def position_errors(host_tracks, client_rows, start, end):
    """Error per client row, sorted into (class, watched or unseen); rows between a watched and an unseen host
    line are left out."""
    errors = {('v', 'watched'): [], ('v', 'unseen'): [], ('s', 'watched'): [], ('s', 'unseen'): []}
    standing = {name: [] for name in errors}
    keys = {name: set() for name in errors}
    speeds, not_drawn, no_host = [], 0, 0
    steps_by_key = {key: steps_of_track(track) for key, track in host_tracks.items()}
    for row in client_rows:
        if not start <= number(row, 'lt') <= end:
            continue
        key = row.get('key')
        if row.get('driven') != '1':
            not_drawn += 1
            continue
        track, times, max_gap = steps_by_key.get(key, ([], [], MAX_TRACK_GAP_SECONDS))
        host = host_at(track, times, number(row, 't'), max_gap)
        if host is None:
            no_host += 1
            continue
        position, before, after = host
        if before.get('w') != after.get('w'):
            continue
        group = (row.get('cls'), 'watched' if before.get('w') == '1' else 'unseen')
        if group not in errors:
            continue
        error = math.dist(position, [number(row, axis) for axis in 'xyz'])
        if min(number(before, 'spd'), number(after, 'spd')) <= MOVING_SPEED:
            standing[group].append(error)
            continue
        errors[group].append(error)
        keys[group].add(key)
        speeds.append(max(number(before, 'spd'), number(after, 'spd')))
    return errors, standing, keys, speeds, not_drawn, no_host

def watched_wait_seconds(sched):
    """How long entries of watched units waited for room, in the worse of 95% of the seconds."""
    waits = [max(number(row, 'vw_max_ms'), number(row, 'sw_max_ms')) for row in sched]
    return percentile(waits, 0.95) / 1000.0

def judge_position(host_tracks, client_rows, start, end, sched, emulation, started, march_scale):
    errors, standing, keys, speeds, not_drawn, no_host = position_errors(host_tracks, client_rows, start, end)
    speed = percentile(speeds, 0.95)
    fastest = max(speeds, default=0.0)
    loss = emulation.host_to_client()[0]
    share = 0.95 if loss <= LOSS_FOR_P90 else 0.90
    # An entry that waited for room reaches the client that much later; it has walked the old course meanwhile.
    # Two frames of waiting are in the base bounds already (an entry normally leaves the frame after its cause).
    wait = max(watched_wait_seconds(sched) - SEND_AGE_FRAMES_SECONDS, 0.0)
    allowance = speed * wait
    bounds = {'v': VEHICLE_P95_CM + allowance, 's': SOLDIER_P95_CM + allowance}
    grace = unseen_grace_seconds(sched)
    unseen_extra = fastest * (UNSEEN_STEP_SECONDS + grace)
    # The furthest a row can be off with nothing lost: an entry for a unit that turned about waits the longest
    # its class waited in this run (sent or still unsent), and the client walks the old course meanwhile, away
    # from the host's unit at up to twice the speed (s5_low3, the volley at 8000 B/s: an unseen soldier turned
    # about, its entry waited 1.3 s, 1617 cm off; watched 0.64 s, 429 cm). An unseen unit's step comes on top.
    def longest_wait(prefixes):
        return max((number(row, f'{prefix}_{name}') for row in sched for prefix in prefixes
                    for name in ('max_ms', 'unsent_ms')), default=0.0) / 1000.0
    longest = {'watched': longest_wait(('vw', 'sw')), 'unseen': longest_wait(('vu', 'su')) + UNSEEN_STEP_SECONDS}
    lost = RESEND_WAIT_SECONDS if loss > 0 else 0.0
    parts, passed = [], True
    for cls, name in (('v', 'vehicles'), ('s', 'soldiers')):
        for view in ('watched', 'unseen'):
            values = errors[(cls, view)]
            bound = bounds[cls] + (unseen_extra if view == 'unseen' else 0.0)
            judged = percentile(values, share)
            # Against the bound of the row's own class: a course change inside a host step is no lost entry.
            worst = bounds[cls] + 2.0 * fastest * (longest[view] + lost)
            over_worst = sum(1 for value in values if value > worst)
            still = standing[(cls, view)]
            still_judged = percentile(still, share)
            parts.append(f'{name}_{view}: moving n={len(values)} keys={len(keys[(cls, view)])} '
                         f'p50={percentile(values, 0.5):.1f} p{100 * share:.0f}={judged:.1f} '
                         f'p99={percentile(values, 0.99):.1f} max={max(values, default=0.0):.1f} bound={bound:.1f} '
                         f'over_longest_wait_bound={over_worst} (of {worst:.0f}); standing n={len(still)} '
                         f'p{100 * share:.0f}={still_judged:.1f} max={max(still, default=0.0):.1f}')
            if view == 'watched':
                passed = passed and len(values) >= MIN_ROWS_WATCHED and len(keys[(cls, view)]) >= MIN_KEYS_WATCHED
            passed = passed and (judged <= bound or not values) and (still_judged <= bound or not still)
            # On a line that loses nothing a row beyond what the longest wait explains is a unit that was
            # starved or an entry that was dropped.
            passed = passed and (over_worst == 0 or loss > 0)
    # Without the client's view every unit counts as watched and nothing below tells the two apart: the run
    # must have had the view in every second of the march, and unseen rows when the far block was found.
    seconds_without_view = sum(1 for row in march_scale if row.get('has_view') != '1')
    has_far_block = started.get('has_far_block') == '1'
    unseen_rows = len(errors[('v', 'unseen')]) + len(errors[('s', 'unseen')])
    passed = passed and seconds_without_view == 0 and (unseen_rows > 0 or not has_far_block)
    # A class without one row is not a class within its bound: the lines were not written or did not pair.
    vehicles_alive = mean(march_scale, 'vehicles')
    vehicle_rows = sum(len(group[('v', view)]) for group in (errors, standing) for view in ('watched', 'unseen'))
    if vehicles_alive > 0.0 and vehicle_rows == 0:
        passed = False
        parts.insert(0, f'NO VEHICLE ROWS although {vehicles_alive:.0f} vehicles were alive: the host or the client '
                        f'wrote no STRACK line for a sampled vehicle, or their keys did not pair (host vehicle keys: '
                        f'{sum(1 for key in host_tracks if key.startswith("N:"))})')
    details = (
        ' | '.join(parts) + f' | cm; host speed p95={speed:.0f} max={fastest:.0f} cm/s; watched send wait '
        f'(95% of seconds)={1000.0 * watched_wait_seconds(sched):.0f} ms -> allowance {allowance:.1f} cm; '
        f'host_to_client_loss={loss}%; rows_not_drawn={not_drawn} rows_without_host_point={no_host} '
        f'seconds_without_the_client_view={seconds_without_view} far_block={int(has_far_block)} '
        f'unseen_moving_rows={unseen_rows} '
        f'(the host track, straight between its 10 points a second, a soldier\'s between its steps, at the host time '
        f'the client drew for; a sample '
        f'of the units: every second vehicle, every fourth soldier; moving = the host faster than '
        f'{MOVING_SPEED:.0f} cm/s at both points around the row; watched = on '
        f'the client\'s screen by the sender\'s rule at the host lines around the row; bound watched = '
        f'{VEHICLE_P95_CM:.0f} cm vehicles / {SOLDIER_P95_CM:.0f} cm soldiers, the bounds of the small drives, + speed '
        f'p95 x send wait beyond {1000.0 * SEND_AGE_FRAMES_SECONDS:.0f} ms; bound unseen = that + fastest speed x '
        f'({UNSEEN_STEP_SECONDS} s step + {grace} s grace); judged at 95% of rows up to '
        f'{LOSS_FOR_P90}% loss and 90% above; over_longest_wait_bound = rows further off than the base bound + '
        f'2 x fastest speed x the longest wait of an entry of the class in this run, sent or unsent (watched '
        f'{1000.0 * longest["watched"]:.0f} ms, unseen with its step {1000.0 * longest["unseen"]:.0f} ms; with loss '
        f'+ {RESEND_WAIT_SECONDS} s resend wait, and then told and not judged): a unit that turned about while '
        f'its entry waited; must be 0 without loss; pass = every judged '
        f'percentile within its bound, moving and standing, {MIN_ROWS_WATCHED} moving rows and {MIN_KEYS_WATCHED} '
        f'units or more of each watched class, the host held the client\'s view in every second of the march, and '
        f'unseen rows when the far block was found)')
    return passed, details

def send_age_limit_seconds(moving_units, movement_budget):
    carry = moving_units * (ENTRY_BYTES + 1.0) / movement_budget if movement_budget > 0.0 else 0.0
    return SEND_AGE_SHARE * carry + SEND_AGE_FRAMES_SECONDS

def judge_send_age(march_scale, sched, volley_time, is_lowered):
    if len(sched) < MIN_MARCH_SECONDS:
        return False, f'only {len(sched)} host SCHED lines of the march'
    budget = number(sched[-1], 'budget_move')
    # Every unit of the force is ordered at the volley, moving or not: the bound is for all of them.
    units = max(number(row, 'soldiers') + number(row, 'vehicles') for row in march_scale) if march_scale else 0.0
    limit = send_age_limit_seconds(units, budget)
    grace = unseen_grace_seconds(sched)
    unseen_limit = limit + grace + SEND_AGE_FRAMES_SECONDS

    def worst(prefixes, name):
        return max((number(row, f'{prefix}_{name}') for row in sched for prefix in prefixes), default=0.0) / 1000.0
    watched = max(worst(('vw', 'sw'), 'max_ms'), worst(('vw', 'sw'), 'unsent_ms'))
    unseen = max(worst(('vu', 'su'), 'max_ms'), worst(('vu', 'su'), 'unsent_ms'))
    saturated = [(number(before, 'lt'), number(after, 'saturated_frames') - number(before, 'saturated_frames'))
                 for before, after in zip(sched, sched[1:])]
    dry_seconds = [time for time, frames in saturated if frames > 0]
    late_dry = [time for time in dry_seconds
                if volley_time is None or not volley_time - 1.5 <= time <= volley_time + VOLLEY_SATURATION_SECONDS]
    deferred = (number(sched[-1], 'v_deferred') + number(sched[-1], 's_deferred')
                - number(sched[0], 'v_deferred') - number(sched[0], 's_deferred'))
    typical = percentile([max(number(row, 'vw_mean_ms'), number(row, 'sw_mean_ms')) for row in sched], 0.5)
    details = (
        f'seconds={len(sched)} units={units:.0f} movement_budget={budget:.0f} B/s | watched: longest_wait='
        f'{1000.0 * watched:.0f} ms limit={1000.0 * limit:.0f} ms, mean wait in the median second={typical:.1f} ms | '
        f'unseen: longest_wait={1000.0 * unseen:.0f} ms limit={1000.0 * unseen_limit:.0f} ms | '
        f'entries_deferred={deferred:.0f} seconds_with_a_dry_budget={len(dry_seconds)} '
        f'of_them_away_from_the_volley={len(late_dry)} tokens_now={sched[-1].get("tokens_move")} '
        f'(wait = from the pass an entry was first due and found no room to the pass it left, or for one not yet '
        f'sent to now; limit watched = {SEND_AGE_SHARE} x units x {ENTRY_BYTES + 1.0:.0f} B / budget + '
        f'{1000.0 * SEND_AGE_FRAMES_SECONDS:.0f} ms; unseen = that + {grace} s grace + '
        f'{1000.0 * SEND_AGE_FRAMES_SECONDS:.0f} ms; pass = both within their limits'
        + ('' if is_lowered else f' and, at the full budget, no second with a dry budget outside the '
                                 f'{VOLLEY_SATURATION_SECONDS:.0f} s after the volley: no echo of it') + ')')
    passed = watched <= limit and unseen <= unseen_limit and (is_lowered or not late_dry)
    return passed, details

def judge_cost(cost_march, cost_idle):
    if len(cost_march) < MIN_MARCH_SECONDS:
        return False, f'only {len(cost_march)} host COST lines of the march'
    units = mean(cost_march, 'v_units') + mean(cost_march, 's_units')

    def part(rows, prefix):
        avg = mean(rows, f'{prefix}_avg_us') / 1000.0
        p95 = percentile([number(row, f'{prefix}_p95_us') for row in rows], 0.95) / 1000.0
        top = max((number(row, f'{prefix}_max_us') for row in rows), default=0.0) / 1000.0
        return avg, p95, top
    avg, p95, top = part(cost_march, 'tick')
    pieces = ' '.join(f'{name}: avg={part(cost_march, name)[0]:.3f} p95={part(cost_march, name)[1]:.3f} '
                      f'max={part(cost_march, name)[2]:.3f}' for name in ('units', 'squads', 'passes'))
    idle = part(cost_idle, 'tick') if cost_idle else (0.0, 0.0, 0.0)
    details = (
        f'seconds={len(cost_march)} units_in_the_senders={units:.0f} | whole tick ms per frame: avg={avg:.3f} '
        f'p95={p95:.3f} max={top:.3f} | per unit: {1000.0 * avg / units if units else 0.0:.2f} us a frame | parts ms: '
        f'{pieces} | standing (after the halt, {len(cost_idle)} s): avg={idle[0]:.3f} p95={idle[1]:.3f} max={idle[2]:.3f} '
        f'(the host channel\'s tick, timed around it with the platform clock: reading every vehicle and soldier, '
        f'the send rule, packing and the RPC calls; not the engine\'s own send of the packets; avg = mean of the '
        f'seconds\' means, p95 = the 95th percentile second of the per-second p95, max = worst frame; pass = avg <= '
        f'{COST_AVG_LIMIT_MS} ms and p95 <= {COST_P95_LIMIT_MS} ms, a budget of 6% and 12% of a 60 Hz frame; '
        f'max is told and not judged: one frame the machine was busy says nothing)')
    return avg <= COST_AVG_LIMIT_MS and p95 <= COST_P95_LIMIT_MS, details

def idle_units(host_tracks, start, end):
    """The sampled units after the halt, from the host's STRACK lines with seq: (key, entries made for it, how
    far it got from where it was, how far it turned, always stopped, resends if logged)."""
    units = []
    for key, track in host_tracks.items():
        rows = [row for row in track if start <= number(row, 'lt') <= end and number(row, 'seq', -1.0) >= 0.0]
        if len(rows) < 2:
            continue
        first = rows[0]
        reach = max(math.dist((number(first, 'x'), number(first, 'y')), (number(row, 'x'), number(row, 'y'))) for row in rows)
        turn = max(abs((number(row, 'yaw') - number(first, 'yaw') + 180.0) % 360.0 - 180.0) for row in rows)
        # The count wraps at 65536.
        entries = (int(number(rows[-1], 'seq')) - int(number(first, 'seq'))) % 65536
        resends = None
        if 'resends' in first and 'resends' in rows[-1]:
            delta = int(rows[-1]['resends']) - int(first['resends'])
            if 0 <= delta <= entries:
                resends = delta
        units.append((key, entries, reach, turn, all(row.get('stopped') == '1' for row in rows), resends))
    return units

def judge_idle(idle_scale, idle_sched, march_scale, host_tracks=None, start=0.0, end=0.0):
    if len(idle_scale) < IDLE_MIN_SECONDS:
        return False, (f'only {len(idle_scale)} host SCALE lines from {IDLE_SETTLE_SECONDS:.0f} s after the halt: run '
                       f'longer (-Seconds), the units must stand for {IDLE_SETTLE_SECONDS + IDLE_MIN_SECONDS:.0f} s')
    movement = rate(idle_scale, 'movement_counted')
    entries = rate(idle_sched, 'v_entries') + rate(idle_sched, 's_entries')
    marching = rate(march_scale, 'movement_counted')
    units = mean(idle_scale, 'soldiers') + mean(idle_scale, 'vehicles')
    still_moving = mean(idle_scale, 'soldiers_moving') + mean(idle_scale, 'vehicles_moving')
    seconds = max(end - start, 1.0)
    sampled = idle_units(host_tracks or {}, start, end)
    standing = [unit for unit in sampled if unit[2] <= IDLE_STAND_CM and unit[3] <= IDLE_STAND_DEGREES]
    creeping = [unit for unit in sampled if unit not in standing]
    # Old logs cannot attribute sender-wide repairs to individual units. Count every unclassified send.
    repairs = sum(unit[5] or 0 for unit in standing)
    standing_entries = sum(unit[1] for unit in standing) - repairs
    resend_count = repairs if all(unit[5] is not None for unit in standing) else 'unknown'
    senders = number(idle_sched[-1], 'v_units') + number(idle_sched[-1], 's_units') if idle_sched else 0.0
    worst = sorted(creeping, key=lambda unit: -unit[2])[:5]
    details = (
        f'seconds={len(idle_scale)} units={units:.0f} | sampled units the host has standing: {len(standing)}, entries '
        f'made for them: {standing_entries}, resends={resend_count} (always stopped: '
        f'{sum(1 for unit in standing if unit[4])}; total sends by unit: '
        f'{" ".join(f"{unit[0]}:{unit[1]}" for unit in standing if unit[1] > 0) or "none"}) | sampled units that '
        f'did not stand: {len(creeping)}, {sum(unit[1] for unit in creeping) / seconds:.1f} entries/s'
        + ''.join(f' {unit[0]}(reach {unit[2]:.0f} cm, turned {unit[3]:.0f} deg, {unit[1]} entries)' for unit in worst)
        + f' | all units: still_moving={still_moving:.1f} movement_B/s={movement:.0f} '
        f'entries/s={entries:.1f} (marching: {marching:.0f} B/s) units_in_the_senders_not_of_the_drive='
        f'{max(senders - units, 0.0):.0f} wire_total_B/s={rate(idle_scale, "out_total"):.0f} '
        f'heartbeats_and_rest_B/s={rate(idle_scale, "bytes_sent") - rate(idle_scale, "movement_payload"):.0f} '
        f'per_unit={movement / units if units else 0.0:.2f} B/s (from halt + {IDLE_SETTLE_SECONDS:g} s, '
        f'standing within {IDLE_STAND_CM:g} cm and {IDLE_STAND_DEGREES:g} degrees of first sample) ')
    if not sampled:
        return movement <= IDLE_MOVEMENT_BYTES_PER_SECOND, details + f'no seq, limit {IDLE_MOVEMENT_BYTES_PER_SECOND:g} B/s'
    details += (f'pass = zero standing entries excluding confirmed resends, >= {IDLE_MIN_STANDING_SHARE:.0%} standing. '
                'Unknown resends count as entries. Rates include all sends and non-drive units.')
    passed = standing_entries == 0 and len(standing) >= IDLE_MIN_STANDING_SHARE * len(sampled)
    return passed, details
# FRTSNetMoveScheduleRule::MaxJumpAheadSeconds: how far a batch of one sender may reach ahead of the other's.
ORDER_REACH_MS = 100.0

def judge_degradation(sched, march_scale):
    """A run whose budget was lowered under what the force asks for."""
    short = [row for row in sched if number(row, 'sw_short_n') + number(row, 'vw_short_n') >= DEGRADATION_MIN_SENDS]
    if len(short) < DEGRADATION_MIN_SECONDS:
        return False, (f'only {len(short)} seconds in which {DEGRADATION_MIN_SENDS} entries or more left in a pass that '
                       f'had to leave others behind: the budget was not short enough to judge (lower it)')

    def median(name):
        return percentile([number(row, name) for row in short if number(row, name.rsplit('_', 2)[0] + '_n') > 0], 0.5)
    soldiers_watched, soldiers_unseen = median('sw_mean_ms'), median('su_mean_ms')
    vehicles_watched = median('vw_mean_ms')
    watched_max = percentile([max(number(row, 'sw_max_ms'), number(row, 'vw_max_ms')) for row in short], 0.95)
    unseen_max = percentile([max(number(row, 'su_max_ms'), number(row, 'vu_max_ms'),
                                 number(row, 'su_unsent_ms'), number(row, 'vu_unsent_ms')) for row in short], 0.95)
    # Oldest first: the entries that left a short pass had all waited about as long. The least wait among them
    # against the longest, per second, in the median second.
    def least_of_longest(row):
        least = [number(row, f'{prefix}_short_min_ms') for prefix in ('sw', 'vw') if number(row, f'{prefix}_short_n') > 0]
        return min(least, default=0.0) / max(number(row, 'sw_max_ms'), number(row, 'vw_max_ms'), 1.0)
    evenness = percentile([least_of_longest(row) for row in short], 0.5)
    # That ratio is no measure of oldest first: a pass counts as short when the pass BEFORE it left entries, and
    # a pass that leaves only unseen entries behind rightly sends watched ones that never waited (s5_low3:
    # ratio 0.00 with watched waits of 40 ms). The host's own measure, per pass and class over both senders:
    # by how much an entry it left had waited longer than one it sent (FRTSNetWaitWindow::NotePassOrder).
    prefixes = ('sw', 'vw', 'su', 'vu')
    has_order = any(f'{prefix}_ahead_ms' in row for row in short for prefix in prefixes)
    order_passes = sum(number(row, f'{prefix}_order_passes') for row in sched for prefix in prefixes)
    ahead = max((number(row, f'{prefix}_ahead_ms') for row in sched for prefix in prefixes), default=0.0)
    # Watched units that never wait (only the unseen go short) have nothing to share out.
    watched_wait_free = watched_max <= 1000.0 * SEND_AGE_FRAMES_SECONDS
    between = abs(soldiers_watched - vehicles_watched)
    grace = unseen_grace_seconds(sched)
    unseen_bound = watched_max + 1000.0 * (grace + 2.0 * SEND_AGE_FRAMES_SECONDS)
    has_unseen = any(number(row, 'su_n') + number(row, 'vu_n') > 0 for row in short)
    # Without the client's view everything counts as watched: (b) would then pass without having been tried.
    seconds_without_view = sum(1 for row in march_scale if row.get('has_view') != '1')
    details = (
        f'short_seconds={len(short)} movement_budget={sched[-1].get("budget_move")} B/s | watched mean wait in the '
        f'median second: soldiers={soldiers_watched:.0f} ms vehicles={vehicles_watched:.0f} ms (apart {between:.0f} ms) | '
        f'unseen soldiers={soldiers_unseen:.0f} ms | longest wait (95% of seconds): watched={watched_max:.0f} ms '
        f'unseen={unseen_max:.0f} ms bound={unseen_bound:.0f} ms | '
        + (f'oldest first: in {order_passes:.0f} passes that sent entries of a class and left others of it, the '
           f'most an entry left had waited longer than one sent = {ahead:.1f} ms (bound '
           f'{ORDER_REACH_MS:.0f} ms: what a batch of one sender may reach ahead of the other\'s)' if has_order else
           f'least wait / longest wait of the entries of short passes, median second: {evenness:.2f} (a log from '
           f'before the host wrote ahead_ms: ratio >= 0.4, or no watched entry waited over '
           f'{1000.0 * SEND_AGE_FRAMES_SECONDS:.0f} ms)')
        + f' (pass = (a) oldest first: no entry left in a pass while one of its class that waited more than '
        f'{ORDER_REACH_MS:.0f} ms less went out, in every pass of the run, and such passes there were; '
        f'(b) the screen first: '
        f'watched soldiers wait less than unseen ones, and the unseen no longer than the watched + '
        f'{grace} s grace (the longest the host used: twice the watched wait, 0.5 to 2 s) + '
        f'{2000.0 * SEND_AGE_FRAMES_SECONDS:.0f} ms; (c) even between the senders: '
        f'watched vehicles and soldiers within max(150 ms, half the longer wait) of each other; unseen judged only '
        f'when unseen units sent: {int(has_unseen)}; the host must have held the client\'s view all through: '
        f'seconds_without_it={seconds_without_view})')
    oldest_first = (order_passes > 0 and ahead <= ORDER_REACH_MS + 1.0) if has_order else (
        evenness >= 0.4 or watched_wait_free)
    passed = (seconds_without_view == 0 and oldest_first
              and between <= max(150.0, 0.5 * max(soldiers_watched, vehicles_watched))
              and (not has_unseen or (soldiers_watched <= soldiers_unseen and unseen_max <= unseen_bound)))
    return passed, details

def write_scale_checks(sides, out, directory):
    if sides['host'].get('FIGHT_TOTAL') or sides['client'].get('FIGHT_VIEW'):
        out.append('== Fight drive uses ev_fight combat positions, wire, movement and net costs')
        return
    drive = sides['host']['SCALEDRIVE']
    out.append('')
    if not drive:
        out.append('== Scale drive checks: not judged (the host ran without -NetSmokeDriveScale)')
        return
    emulation = read_emulation(directory)
    out.append('== Scale drive checks (hundreds of units on the move: bytes, send age, drawn position, host cost)')
    events = drive_events(drive)
    for body in drive:
        out.append(f'   host: SCALEDRIVE {body}')
    for body in sides['client']['SCALECAMERA']:
        out.append(f'   client: SCALECAMERA {body}')
    for side in ('host', 'client'):
        for body in [line for line in sides[side]['SCALE'] if f'side={side}' in line][-1:]:
            out.append(f'   last SCALE {body}')
    if emulation:
        out.append(f'   {emulation.describe()}')
    host_scale = with_sums(lines_of(sides['host']['SCALE'], 'host'))
    sched, cost = lines_of(sides['host']['SCHED']), lines_of(sides['host']['COST'])
    is_lowered = bool(sched) and number(sched[-1], 'budget_move') < MOVEMENT_CAP_BYTES_PER_SECOND
    names = SCALE_CHECK_NAMES + ((DEGRADATION_CHECK_NAME,) if is_lowered else ())
    reason = None
    if 'failed' in events:
        reason = f'the scale drive did not start: reason={events["failed"][0].get("reason")}'
    elif 'started' not in events or 'marching' not in events:
        reason = 'the scale drive never began its march (run longer: -Seconds 110 or more)'
    elif any(body.startswith('failed') for body in sides['client']['SCALECAMERA']) or not sides['client']['SCALECAMERA']:
        reason = 'the client did not put its camera above the units: none of them was on its screen'
    if reason:
        for name in names:
            out.append(f'{MARKER}STATE_CHECK FAIL {name} {reason}')
        return
    started = events['started'][0]
    march_start = number(events['marching'][0], 'lt') + MARCH_SETTLE_SECONDS
    last_line = number(host_scale[-1], 'lt') if host_scale else march_start
    halt = number(events['halted'][0], 'lt') if 'halted' in events else last_line
    volley = number(events['volley'][0], 'lt') if 'volley' in events else None
    march_scale = within(host_scale, march_start, halt)
    march_sched, march_cost = within(sched, march_start, halt), within(cost, march_start, halt)
    idle_start = halt + IDLE_SETTLE_SECONDS
    host_tracks = tracks_by_key(lines_of(sides['host']['STRACK'], 'host'))
    client_rows = lines_of(sides['client']['STRACK'], 'client')
    out.append(f'   judged march: {halt - march_start:.0f} s, standing: {max(last_line - idle_start, 0.0):.0f} s; STRACK keys: '
               f'host {len(host_tracks)}, client rows {len(client_rows)}; lowered budget: {int(is_lowered)}')
    results = [judge_bytes(started, march_scale, march_sched),
               judge_position(host_tracks, client_rows, march_start, halt, march_sched, emulation, started,
                              march_scale),
               judge_send_age(march_scale, march_sched, volley, is_lowered),
               judge_cost(march_cost, within(cost, idle_start, last_line)),
               judge_idle(within(host_scale, idle_start, last_line), within(sched, idle_start, last_line), march_scale,
                          host_tracks, idle_start, last_line)]
    if is_lowered:
        results.append(judge_degradation(march_sched, march_scale))
    for name, (passed, details) in zip(names, results):
        out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {name} {details}')
