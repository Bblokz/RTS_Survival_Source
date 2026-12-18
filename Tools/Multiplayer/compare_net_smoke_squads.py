# Copyright (C) Bas Blokzijl - All rights reserved.
"""The squad checks of the net smoke test: squads spawned during the match by the host's squad drive
(-NetSmokeDriveSquads, RTSNetSmokeSquadDrive.h), whose soldiers the client shows as puppets it builds from the
host's roster and moves by keyframes. compare_net_smoke.py calls write_squad_checks with the lines of results.txt;
one RTS_NET_SMOKE STATE_CHECK PASS|FAIL line is written per check."""
import bisect
import math
from collections import defaultdict

from compare_net_smoke_soldier_position import (
    judge_not_throttled_in_view, judge_presentation_follows_host_view, judge_soldier_enters_view,
    judge_soldier_position, judge_view_reaches_host, number, parse_fields,
)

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
    # Against the host's soldier at the host time the row was drawn for, while the host's soldier stands. The
    # squad is given no order, but it may walk all the same (it takes cover when something near it dies): rows
    # drawn for a time it walked are judged by state_soldier_position_cm, not here.
    host_times = [number(row, 't') for row in host_rows]
    standing = [(row, place) for row, place in ((row, host_place_standing(host_rows, host_times, number(row, 't')))
                                                for row in drawn)
                if place is not None]
    far = [row for row, place in standing if math.dist((number(row, 'x'), number(row, 'y')), place) > SHOWN_POSITION_CM]
    carried = number(host_squads_lines[-1], 'carried_epoch_adds', -1.0) if host_squads_lines else -1.0
    new_epoch = bool(epochs_before) and bool(epochs_after) and not set(epochs_before) & set(epochs_after)
    details = (f'soldier={key} hidden_for={shown_at - hidden_at:.2f}s host_still_hidden_at_show={show.get("was_still_hidden")} '
               f'client_rows_before={len(before)} rows_while_hidden={len(during)} of_those_not_hidden={shown_while_hidden} '
               f'rows_after={len(after)} drawn_after={len(drawn)} of_those_host_standing={len(standing)} '
               f'further_than_{SHOWN_POSITION_CM:.0f}cm={len(far)} '
               f'epoch_before={",".join(map(str, epochs_before)) or "-"} epoch_after={",".join(map(str, epochs_after)) or "-"} '
               f'host_carried_epoch_adds={carried:.0f} (the host hid one soldier of its standing squad and showed '
               f'it again; pass = the host still had it hidden when it showed it, the client had rows of it '
               f'before, drew no puppet of it that was not hidden from 1 s into the hiding, and from {SHOWN_SETTLE_SECONDS:.0f} s after the show has '
               f'{SHOWN_MIN_ROWS} rows or more, all drawn from keyframes, not hidden, {SHOWN_MIN_ROWS} or more of them for '
               f'a host time at which the host\'s soldier stood and every one of those within {SHOWN_POSITION_CM:.0f} cm of '
               f'where it stood then, with an epoch the timeline did not have before the hiding, and the host gave '
               f'one soldier or more back to its sender with a carried epoch. In a run without loss the roster '
               f'tells the client of the hiding, so this is the told path with the carried epoch; the case of a '
               f'soldier back before any roster message went out needs a held roster and is not forced here)')
    passed = (show.get('was_still_hidden') == '1' and bool(before) and shown_while_hidden == 0 and len(after) >= SHOWN_MIN_ROWS
              and len(drawn) == len(after) and len(standing) >= SHOWN_MIN_ROWS and not far and new_epoch
              and carried >= 1.0)
    return passed, details


def host_place_standing(host_rows, host_times, time):
    """(x, y) of the host's soldier at a host time at which it stood: the host's TRACK lines before and after
    that time have it at one place. None while it walked, and outside the lines."""
    index = bisect.bisect_right(host_times, time)
    if index <= 0 or index >= len(host_rows):
        return None
    before, after = host_rows[index - 1], host_rows[index]
    place = (number(before, 'x'), number(before, 'y'))
    if math.dist(place, (number(after, 'x'), number(after, 'y'))) > 1.0:
        return None
    return place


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


# These judge what the host shows or sends by where the host's own camera looks. When the host's camera was
# not on the drive's site (state_drive_site failed) their numbers measure the wrong view: they then fail on
# that reason, with their own numbers behind it for whoever wants to look.
HOST_VIEW_CHECK_NAMES = ('state_host_presentation_follows_host_view', 'state_soldier_enters_view_cm', SHOWN_CHECK_NAME)


def with_host_view_reason(name, passed, details, host_view_fail_reason):
    if host_view_fail_reason is None or name not in HOST_VIEW_CHECK_NAMES:
        return passed, details
    return False, f'{host_view_fail_reason} (see state_drive_site); not judged, its own numbers were: {details}'


def write_squad_checks(sides, out, host_view_fail_reason=None):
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
        passed, details = with_host_view_reason(name, passed, details, host_view_fail_reason)
        out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {name} {details}')
    hides = drive_lines(drive, 'hide')
    if not hides:
        out.append(f'   {SHOWN_CHECK_NAME}: not judged (the host ran without -NetSmokeDriveHideShow)')
        return
    passed, details = judge_soldier_shown_again(hides, drive_lines(drive, 'show'), host_tracks, client_tracks,
                                                lines_of_side(sides['host']['SQUADS'], 'host'))
    passed, details = with_host_view_reason(SHOWN_CHECK_NAME, passed, details, host_view_fail_reason)
    out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {SHOWN_CHECK_NAME} {details}')
