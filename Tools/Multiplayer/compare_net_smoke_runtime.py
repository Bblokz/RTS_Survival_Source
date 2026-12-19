# Copyright (C) Bas Blokzijl - All rights reserved.
"""The checks of the net smoke test on what appears and disappears while the match runs
(Docs/Multiplayer/RuntimeSpawnsRemovals_Step4Slice4_Multiplayer.md): how long the client's longest frame was,
whether every actor the host spawned and replicates reached the client, and whether what the host removed is gone
on the client and nothing else. compare_net_smoke.py calls write_runtime_checks with the lines of results.txt; one
RTS_NET_SMOKE STATE_CHECK PASS|FAIL line is written per check."""
import os
from collections import defaultdict

MARKER = 'RTS_NET_SMOKE '
FRAME_CHECK_NAME = 'state_client_longest_frame_ms'
ARRIVE_CHECK_NAME = 'state_runtime_actors_arrive'
REMOVED_CHECK_NAME = 'state_removed_actors_gone'

# state_client_longest_frame_ms. The client writes one FRAME line a second with the longest time between two of
# its ticks. Measured before the classes of arriving actors were loaded in the background (run s4_slice3f,
# client.log): one frame of 1.33 s in which seven vehicles and their squads arrived, each first actor of a class
# stopping the frame for 100 to 400 ms while its class was loaded; the second vehicle of a class in that same
# frame took 5 ms. A frame with arrivals whose classes are in memory is therefore tens of milliseconds, and a
# quarter second is the length the clock check already calls a long frame (STATE_CLOCK_LONG_FRAME_SECONDS).
# The five saved runs before the change have one frame of 0.7 to 1.4 s each and fail this limit.
FRAME_LIMIT_MS = 250.0
# The first seconds of the client's run are reported apart and not judged: it has just opened the host's map
# and begins play in it, which is the join, not an arrival during the match.
FRAME_SETTLE_SECONDS = 3.0
FRAME_MIN_LINES = 20
# A run from before the FRAME line: the client wrote TRACK lines ten times a second, so the time between two of
# them is at most this much more than its longest frame in between.
TRACK_INTERVAL_MS = 100.0
# Lines of the client's own log that say the engine stopped a frame to load something. Counted when the run's
# directory has the log; reported, not judged (the frame time is what the player sees).
BLOCKING_LOAD_TEXTS = ('FlushAsyncLoading(', 'Blocking load of')
# Lines the engine writes (LogNetPackageMap at Log, which the runner switches on) when it loads the class of an
# arriving actor in the background: a new load, and an actor that waits for a load already running. Reported,
# not judged: they tell whether the engine's background loading was used at all in a run.
ENGINE_ASYNC_LOAD_TEXTS = ('GetObjectFromNetGUID: Async loading package', 'GetObjectFromNetGUID: Listening to existing async load')

# state_runtime_actors_arrive. Both sides write a UNIT line per unit every second. An actor the host spawned
# during the match and replicates (origin=local repl=1, key N:<net id>) must be in the client's UNIT lines, with
# the same class, this long after the host's first line of it at most: one net update, the class loading in the
# background on the client (nothing waits for it any more, so it takes as long as it takes: a vehicle class took
# 0.1 to 0.4 s when it was loaded on the spot) and up to a second until each side's next line.
ARRIVE_SECONDS = 5.0
# An actor whose host lines end sooner than that after its first one may be gone before it arrived: left out
# and counted.
ARRIVE_MIN_ACTORS = 1

# state_removed_actors_gone. The host's REMOVAL lines name what its removal drive destroyed. The client had a
# UNIT line of that key before, and has none from this long after the removal: for an actor of the map one
# reliable world message and the next UNIT line, for a replicated actor the engine's close of its channel.
REMOVED_GONE_SECONDS = 4.0
# The last seconds of both sides are compared for units of the map the client lost although the host has them.
END_WINDOW_SECONDS = 5.0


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


def removal_fields(body):
    """Fields of a REMOVAL line; its first word (removed, told, client_removed, failed, none, note) becomes a field."""
    fields = parse_fields(body)
    fields[body.split(' ', 1)[0]] = '1'
    return fields


def unit_rows(lines):
    """Per key the UNIT lines of one side, in the order they were written."""
    by_key = defaultdict(list)
    for fields in map(parse_fields, lines):
        if 'key' in fields:
            by_key[fields['key']].append(fields)
    return by_key


def count_client_log_lines(directory, texts):
    """How many lines of client.log hold one of the texts; None without the log."""
    path = os.path.join(directory, 'client.log') if directory else ''
    if not path or not os.path.exists(path):
        return None
    with open(path, encoding='utf-8', errors='replace') as handle:
        return sum(1 for line in handle if any(text in line for text in texts))


def loads_text_of(directory, client_world_lines):
    """What the client's log and its last WORLD line say about how classes were loaded."""
    blocking = count_client_log_lines(directory, BLOCKING_LOAD_TEXTS)
    if blocking is None:
        return 'client.log not read'
    engine = count_client_log_lines(directory, ENGINE_ASYNC_LOAD_TEXTS)
    world = parse_fields(client_world_lines[-1]) if client_world_lines else {}
    return (f'{blocking} lines of client.log name a blocking load, engine_async_load_lines={engine}, '
            f'class_records_loaded={world.get("classes_loaded", "?")} of requested={world.get("loads_requested", "?")} '
            f'switched_off={world.get("loads_switched_off", "?")}')


def judge_longest_frame(client_frame_lines, client_track_lines, directory=None, client_world_lines=()):
    """The longest frame of the client after its first seconds."""
    loads_text = loads_text_of(directory, list(client_world_lines))
    frames = list(map(parse_fields, client_frame_lines))
    if frames:
        judged = [row for row in frames if number(row, 'run_s') >= FRAME_SETTLE_SECONDS]
        early = [number(row, 'longest_ms') for row in frames if number(row, 'run_s') < FRAME_SETTLE_SECONDS]
        if len(judged) < FRAME_MIN_LINES:
            return False, f'frame_lines={len(judged)} (fewer than {FRAME_MIN_LINES} after the first {FRAME_SETTLE_SECONDS:.0f} s)'
        worst = max(judged, key=lambda row: number(row, 'longest_ms'))
        longest = sorted((number(row, 'longest_ms') for row in judged), reverse=True)
        over = sum(1 for value in longest if value > FRAME_LIMIT_MS)
        details = (f'longest={longest[0]:.1f}ms at run_s={worst.get("run_s")} lt={worst.get("lt")} '
                   f'next={" ".join(f"{value:.0f}" for value in longest[1:4])} seconds_over_limit={over} '
                   f'frame_lines={len(judged)} first_{FRAME_SETTLE_SECONDS:.0f}s_longest={max(early, default=0.0):.1f}ms '
                   f'({loads_text}; the longest time between two ticks of the client per second, from '
                   f'{FRAME_SETTLE_SECONDS:.0f} s into its run; pass = none over {FRAME_LIMIT_MS:.0f} ms)')
        return over == 0, details
    times = sorted({number(row, 'lt') for row in map(parse_fields, client_track_lines)
                    if row.get('side') == 'client' and 'lt' in row})
    gaps = sorted(((after - before) * 1000.0 for before, after in zip(times, times[1:])), reverse=True)
    if len(gaps) < FRAME_MIN_LINES:
        return False, 'no client FRAME line and too few client TRACK lines to tell a frame time from'
    longest = max(gaps[0] - TRACK_INTERVAL_MS, 0.0)
    details = (f'longest>={longest:.1f}ms next_gaps={" ".join(f"{gap:.0f}" for gap in gaps[1:4])} '
               f'track_times={len(times)} ({loads_text}; a run from before the FRAME line: the longest time between '
               f'two of the client\'s TRACK lines, which it writes every {TRACK_INTERVAL_MS:.0f} ms, less that '
               f'interval; pass = not over {FRAME_LIMIT_MS:.0f} ms)')
    return longest <= FRAME_LIMIT_MS, details


def runtime_actors_of_host(host_units):
    """Per key of an actor the host spawned during the match and replicates: (first time, last time, class, kind)."""
    actors = {}
    for key, rows in host_units.items():
        rows = [row for row in rows if row.get('origin') == 'local' and row.get('repl') == '1']
        if not rows or not key.startswith('N:') or key == 'N:0':
            continue
        actors[key] = (number(rows[0], 't'), number(rows[-1], 't'), rows[0].get('class'), rows[0].get('kind'))
    return actors


def host_only_summary(host_units):
    """What the host spawned during the match and does not replicate, per kind and class: the open list."""
    counts = defaultdict(set)
    for key, rows in host_units.items():
        if rows[0].get('origin') == 'local' and rows[-1].get('repl') != '1':
            counts[(rows[0].get('kind'), rows[0].get('class'))].add(key)
    return ' '.join(f'{kind}:{name}x{len(keys)}' for (kind, name), keys in sorted(counts.items())) or 'none'


def judge_runtime_actors_arrive(host_units, client_units):
    """Every actor the host spawned during the match and replicates is on the client soon after, as that class."""
    actors = runtime_actors_of_host(host_units)
    late, wrong_class, short_lived, delays = [], [], 0, []
    per_kind = defaultdict(lambda: [0, 0])
    for key, (first, last, class_name, kind) in sorted(actors.items()):
        rows = client_units.get(key, [])
        if not rows and last - first < ARRIVE_SECONDS:
            short_lived += 1
            continue
        per_kind[kind][0] += 1
        delay = number(rows[0], 't') - first if rows else -1.0
        if not rows or delay > ARRIVE_SECONDS:
            late.append(f'{key}:{class_name}:' + (f'after={delay:.1f}s' if rows else 'never'))
            continue
        if rows[0].get('class') != class_name:
            wrong_class.append(f'{key}:{class_name}!={rows[0].get("class")}')
            continue
        per_kind[kind][1] += 1
        delays.append(delay)
    judged = sum(counts[0] for counts in per_kind.values())
    kinds_text = ' '.join(f'{kind}={counts[1]}/{counts[0]}' for kind, counts in sorted(per_kind.items()))
    details = (f'actors={judged} arrived={len(delays)} [{kinds_text}] slowest={max(delays, default=0.0):.1f}s fastest={min(delays, default=0.0):.1f}s '
               f'late_or_never=[{" ".join(late[:12]) or "none"}] other_class=[{" ".join(wrong_class[:12]) or "none"}] '
               f'gone_again_before_judged={short_lived} host_only_not_replicated=[{host_only_summary(host_units)}] '
               f'(actors the host spawned during the match and replicates, by net id, from the UNIT lines both '
               f'sides write every second; pass = {ARRIVE_MIN_ACTORS} or more, each in the client\'s lines as the '
               f'same class within {ARRIVE_SECONDS:.0f} s of the host\'s first line of it; what the host spawned '
               f'and does not replicate is listed, not judged; each side writes its lines once a second at its own '
               f'moment, so a delay is only known to within 1 s and one below zero means the client\'s line of that '
               f'second came before the host\'s, not that the actor was there before it was spawned)')
    return judged >= ARRIVE_MIN_ACTORS and not late and not wrong_class, details


def last_time(units):
    return max((number(rows[-1], 't') for rows in units.values()), default=0.0)


def lost_map_units(host_units, client_units, removed_keys):
    """Units of the map the client had, has no more at the end, and the host still has: lost without a removal."""
    host_end, client_end = last_time(host_units), last_time(client_units)
    lost = []
    for key, rows in client_units.items():
        if not key.startswith('M:') or key in removed_keys:
            continue
        on_client_at_end = number(rows[-1], 't') >= client_end - END_WINDOW_SECONDS
        host_rows = host_units.get(key, [])
        on_host_at_end = bool(host_rows) and number(host_rows[-1], 't') >= host_end - END_WINDOW_SECONDS
        if on_host_at_end and not on_client_at_end:
            lost.append(key)
    return sorted(lost)


def first_times_by_key(rows, verb):
    """First time of each key in the REMOVAL lines of that verb (told, client_removed)."""
    times = {}
    for row in rows:
        if verb in row and 'key' in row:
            times.setdefault(row['key'], number(row, 'lt'))
    return times


def judge_one_removal(row, told, client_removed, host_units, client_units):
    """@return (ok, text) for one actor the host's removal drive took out."""
    key, start = row['key'], number(row, 'lt')
    is_map = key.startswith('M:')
    # A map actor is gone on the host when its list of removed ones got it: after its death sequence when it
    # was killed. Until then the client's copy stands, which is the known limit, not this check's matter.
    gone = told.get(key) if is_map else start
    if gone is None:
        return False, f'{row.get("what")}:{key}:{row.get("class")}:how={row.get("how")}:never_destroyed_on_host'
    rows = client_units.get(key, [])
    if not rows and key not in host_units:
        # A kind neither side writes UNIT lines of (a pickup has no owner and no health): judged on the pair of
        # lines alone, the host's told and the client's removed.
        delay = client_removed[key] - gone if key in client_removed else None
        ok = delay is not None and delay <= REMOVED_GONE_SECONDS
        return ok, (f'{row.get("what")}:{key}:{row.get("class")}:how={row.get("how")}:no_unit_lines_of_this_kind:'
                    + (f'client_removed_after={delay:.2f}s' if delay is not None else 'client_never_removed'))
    before = sum(1 for unit in rows if number(unit, 't') <= gone)
    after = sum(1 for unit in rows if number(unit, 't') > gone + REMOVED_GONE_SECONDS)
    last_seen = max((number(unit, 't') - gone for unit in rows), default=0.0)
    still_on_host = sum(1 for unit in host_units.get(key, []) if number(unit, 't') > gone + REMOVED_GONE_SECONDS)
    text = (f'{row.get("what")}:{key}:{row.get("class")}:how={row.get("how")}:host_death_sequence={gone - start:.2f}s:'
            f'client_lines_before={before}:last_client_line={last_seen:+.1f}s:client_lines_too_late={after}:'
            f'host_lines_too_late={still_on_host}')
    return before > 0 and after == 0 and still_on_host == 0, text


def judge_told_against_removed(told, client_removed, host_end):
    """@return (ok, text): by name, what the host told is what the client's channel took out."""
    due = {key for key, time in told.items() if time <= host_end - REMOVED_GONE_SECONDS}
    missing = sorted(due - set(client_removed))
    extra = sorted(set(client_removed) - set(told))
    delays = [client_removed[key] - told[key] for key in told if key in client_removed]
    text = (f'told={len(told)} client_removed={len(client_removed)} told_not_removed=[{" ".join(missing[:12]) or "none"}] '
            f'removed_not_told=[{" ".join(extra[:12]) or "none"}] '
            f'slowest_told_to_removed={max(delays, default=0.0):.2f}s')
    return not missing and not extra, text


def judge_removed_actors_gone(removals, host_units, client_units, client_world_lines, client_removals=(),
                              host_world_lines=()):
    """What the host's removal drive took out is gone on the client, and nothing else of the map is."""
    removed = [row for row in removals if 'removed' in row and row.get('key')]
    failed = [row for row in removals if 'failed' in row]
    if failed:
        reasons = ' '.join(f'{row.get("what")}:{row.get("reason")}' for row in failed)
        return False, f'removed={len(removed)} failed={reasons}'
    if not removed:
        return False, 'the host logged no REMOVAL removed line with a key'
    told = first_times_by_key(removals, 'told')
    client_removed = first_times_by_key(client_removals, 'client_removed')
    judged = [judge_one_removal(row, told, client_removed, host_units, client_units) for row in removed]
    names_ok, names_text = judge_told_against_removed(told, client_removed, last_time(host_units))
    whats = {row.get('what') for row in removed}
    absent = sorted(row.get('what') for row in removals if 'none' in row)
    lost = lost_map_units(host_units, client_units, set(told) | {row['key'] for row in removed})
    world = parse_fields(client_world_lines[-1]) if client_world_lines else {}
    host_world = parse_fields(host_world_lines[-1]) if host_world_lines else {}
    world_ok = (int(number(world, 'map_actors_refused')) == 0 and int(number(world, 'refused')) == 0
                and int(number(world, 'map_actors_not_destroyed')) == 0 and int(number(world, 'map_actors_waiting')) == 0
                and int(number(host_world, 'unsent')) == 0)
    details = (f'removed={len(removed)} [{" ".join(text for _, text in judged)}] {names_text} '
               f'client_refused={world.get("map_actors_refused")} not_destroyed={world.get("map_actors_not_destroyed")} '
               f'not_found_at_first={world.get("map_actors_not_found")} found_later={world.get("map_actors_found_later")} '
               f'waiting={world.get("map_actors_waiting")} host_sends_held={host_world.get("sends_held")} '
               f'host_moves_held_for_world={host_world.get("moves_held_for_world")} host_unsent={host_world.get("unsent")} '
               f'map_has_none_of=[{" ".join(absent) or "-"}] '
               f'lost_without_removal=[{" ".join(lost[:12]) or "none"}] (pass = the host removed one vehicle it had '
               f'spawned during the match and killed one building expansion of the map with a fatal hit; the client '
               f'had UNIT lines of each before (a kind without UNIT lines is judged on its told and client_removed '
               f'lines) and has none from {REMOVED_GONE_SECONDS:.0f} s after the host destroyed '
               f'it, which for the killed one is the end of its death sequence on the host (host_death_sequence; the '
               f'client\'s copy stands intact that long); by level and name the client\'s channel took out exactly '
               f'the actors of the map the host told, refused none, has none waiting for a level, and the host has '
               f'no world record unsent; no other unit of the map that the host has in its last '
               f'{END_WINDOW_SECONDS:.0f} s is missing from the client\'s. host_sends_held counts frames a world '
               f'message waited for send budget; reported, not judged)')
    passed = all(ok for ok, _ in judged) and whats >= {'runtime_vehicle', 'map_actor'} and names_ok and world_ok and not lost
    return passed, details


def write_runtime_checks(sides, out, directory=None):
    out.append('')
    out.append('== Runtime spawn and removal checks (what appears and disappears during the match)')
    for side in ('host', 'client'):
        for kind in ('FRAME', 'WORLD'):
            for body in sides[side][kind][-1:]:
                out.append(f'   last {side} {kind} {body}')
    for side in ('host', 'client'):
        for body in sides[side]['REMOVAL']:
            out.append(f'   {side}: REMOVAL {body}')
    host_units, client_units = unit_rows(sides['host']['UNIT']), unit_rows(sides['client']['UNIT'])
    passed, details = judge_longest_frame(sides['client']['FRAME'], sides['client']['TRACK'], directory,
                                          sides['client']['WORLD'])
    out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {FRAME_CHECK_NAME} {details}')
    # A driven run must still fail on zero actors. Check incidental replicated spawns too.
    driven = any(sides['host'].get(kind) for kind in ('DRIVE', 'SQUADDRIVE', 'SCALEDRIVE', 'FIGHT_TOTAL'))
    if driven or runtime_actors_of_host(host_units):
        passed, details = judge_runtime_actors_arrive(host_units, client_units)
        out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {ARRIVE_CHECK_NAME} {details}')
    else:
        out.append(f'{MARKER}STATE_CHECK SKIP {ARRIVE_CHECK_NAME} not judged (no drive or host runtime actors)')
    removals = list(map(removal_fields, sides['host']['REMOVAL']))
    if not any('removed' in row or 'failed' in row for row in removals):
        out.append(f'   {REMOVED_CHECK_NAME}: not judged (the host ran without -NetSmokeDriveRemovals)')
        lost = lost_map_units(host_units, client_units, set())
        out.append(f'   units of the map the client lost although the host has them: {" ".join(lost[:12]) or "none"}')
        return
    passed, details = judge_removed_actors_gone(removals, host_units, client_units, sides['client']['WORLD'],
                                                list(map(removal_fields, sides['client']['REMOVAL'])),
                                                sides['host']['WORLD'])
    out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {REMOVED_CHECK_NAME} {details}')
