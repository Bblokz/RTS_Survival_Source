"""Model of the host's movement pass under a send budget (FRTSNetMoveSender + FRTSNetSendBudget, step 4 slice 5).
Not the C++: an independent, small simulation of the same rules, to show what the rules do at match scale and to
give the numbers the note and the unit tests quote. Run: python move_schedule_model.py

Units ask for an entry when their rule says so (a turning unit some time after its last entry, a marching one
when its prediction runs out). A pass serves what the budget carries.
  old rule  : rows in ring order from where the last pass was cut; vehicles and soldiers take turns to go first.
  new rule  : every unit that wants an entry and is not served waits since the pass it first asked in; a pass that
              cannot carry all serves the longest waiting first, a unit nobody sees UNSEEN_GRACE later than a
              watched one, in full batches only.
"""
import random

FRAME = 1.0 / 60.0
BATCH_BYTES = 900
BATCH_HEADER = 10
RPC_OVERHEAD = 16
BURST_SECONDS = 0.1
UNSEEN_GRACE = 0.5
# The grace follows the shortage: this many times the longest wait of a watched unit in the pass before,
# at least UNSEEN_GRACE and at most MAX_UNSEEN_GRACE (FRTSNetMoveScheduleRule::GetUnseenGraceSeconds).
UNSEEN_GRACE_WATCHED_WAITS = 2.0
MAX_UNSEEN_GRACE = 2.0
# False: the grace is UNSEEN_GRACE whatever the shortage (the rule as first built), to compare.
STRETCH_GRACE = True


def unseen_grace(watched_wait):
    if not STRETCH_GRACE:
        return UNSEEN_GRACE
    return min(max(UNSEEN_GRACE_WATCHED_WAITS * watched_wait, UNSEEN_GRACE), MAX_UNSEEN_GRACE)
LEAD = 0.3
PREDICTION = 4.0


class Unit:
    def __init__(self, index, watched, turn_every, entry_bytes, straight_after=None, turning_until=None):
        self.index = index
        self.watched = watched
        self.turn_every = turn_every      # seconds after an entry at which a turning unit is off its prediction
        self.entry_bytes = entry_bytes
        self.last_sent = -1e9
        self.waiting_since = None
        self.waits = []                   # (time served, wait)
        self.turning_until = turning_until
        self.sent_times = []

    def wants(self, now):
        # A unit that asked and was not served still asks: the client still draws it wrong.
        if self.last_sent < -1e8 or self.waiting_since is not None:
            return True
        turning = self.turning_until is None or now < self.turning_until
        if turning:
            return now - self.last_sent >= self.turn_every
        return now - self.last_sent >= PREDICTION - LEAD


class Budget:
    def __init__(self, rate):
        self.rate = rate
        self.capacity = max(rate * BURST_SECONDS, BATCH_BYTES + RPC_OVERHEAD)
        self.available = self.capacity

    def refill(self, seconds):
        self.available = min(self.capacity, self.available + seconds * self.rate)

    def take(self, n):
        if n > self.available:
            return False
        self.available -= n
        return True


def run(units, rate, seconds, new_rule, record_bytes=None):
    budget = Budget(rate)
    cursor = 0
    now = 0.0
    frames = int(seconds / FRAME)
    oldest_unsent = 0.0
    watched_wait = 0.0
    for frame in range(frames):
        now = frame * FRAME
        budget.refill(FRAME)
        wanting = [u for u in units if u.wants(now)]
        for u in wanting:
            if u.waiting_since is None:
                u.waiting_since = now
        sent_bytes = 0
        if new_rule:
            wanted = sum(u.entry_bytes for u in wanting)
            batches = -(-wanted // (BATCH_BYTES - BATCH_HEADER)) if wanted else 0
            saturated = wanted + batches * (BATCH_HEADER + RPC_OVERHEAD) > budget.available
            order = wanting
            grace = unseen_grace(watched_wait)
            watched_wait = max([now - u.waiting_since for u in wanting if u.watched], default=0.0)
            if saturated:
                order = sorted(wanting, key=lambda u: (u.waiting_since + (0.0 if u.watched else grace), u.index))
            position = 0
            while position < len(order):
                batch = []
                size = BATCH_HEADER
                while position + len(batch) < len(order) and size + order[position + len(batch)].entry_bytes <= BATCH_BYTES:
                    size += order[position + len(batch)].entry_bytes
                    batch.append(order[position + len(batch)])
                if saturated and budget.available < BATCH_BYTES + RPC_OVERHEAD:
                    break
                if not budget.take(size + RPC_OVERHEAD):
                    break
                sent_bytes += size + RPC_OVERHEAD
                for u in batch:
                    u.waits.append((now, now - u.waiting_since))
                    u.waiting_since = None
                    u.last_sent = now
                    u.sent_times.append(now)
                position += len(batch)
        else:
            n = len(units)
            step = 0
            cut = False
            batch = []
            size = BATCH_HEADER
            def flush():
                nonlocal batch, size, sent_bytes
                if not batch:
                    return True
                if not budget.take(size + RPC_OVERHEAD):
                    return False
                sent_bytes += size + RPC_OVERHEAD
                for u in batch:
                    u.waits.append((now, now - u.waiting_since))
                    u.waiting_since = None
                    u.last_sent = now
                    u.sent_times.append(now)
                batch = []
                size = BATCH_HEADER
                return True
            first_of_batch = cursor
            while step < n:
                u = units[(cursor + step) % n]
                step += 1
                if not u.wants(now):
                    continue
                if size + u.entry_bytes > BATCH_BYTES:
                    if not flush():
                        cut = True
                        break
                if not batch:
                    first_of_batch = u.index
                size += u.entry_bytes
                batch.append(u)
            if not cut and not flush():
                cut = True
            if cut:
                cursor = first_of_batch
        if record_bytes is not None:
            record_bytes.append((now, sent_bytes))
        for u in units:
            if u.waiting_since is not None:
                oldest_unsent = max(oldest_unsent, now - u.waiting_since)
    return oldest_unsent


def percentile(values, share):
    if not values:
        return 0.0
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(share * len(ordered)))]


def describe(name, units, after=2.0):
    for label, watched in (('watched', True), ('unseen', False)):
        waits = [w for u in units if u.watched == watched for (t, w) in u.waits if t >= after]
        rates = [len([t for t in u.sent_times if t >= after]) for u in units if u.watched == watched]
        if not waits:
            continue
        print('  %-26s %-7s units=%3d wait_ms p50=%6.0f p95=%6.0f max=%6.0f  entries/unit min=%d max=%d mean=%.1f'
              % (name, label, len(rates), 1000 * percentile(waits, 0.5), 1000 * percentile(waits, 0.95),
                 1000 * max(waits), min(rates), max(rates), sum(rates) / len(rates)))


def make_force(soldiers, vehicles, unseen_share, turn_every, turning_until=None, seed=1):
    random.seed(seed)
    units = []
    for i in range(soldiers + vehicles):
        is_vehicle = i >= soldiers
        watched = random.random() >= unseen_share
        # A soldier entry of two keyframes is 21 bytes in protocol 6, a vehicle's 22.
        units.append(Unit(i, watched, turn_every * random.uniform(0.8, 1.2), 22 if is_vehicle else 21,
                          turning_until=turning_until))
    return units


def demand(units):
    return sum(u.entry_bytes / u.turn_every for u in units)


if __name__ == '__main__':
    print('1. Match scale at the D21 movement budget: 300 soldiers + 60 vehicles, all turning (an entry wanted every '
          '0.3 s each), 60 000 B/s')
    for new_rule in (False, True):
        units = make_force(300, 60, 0.25, 0.3)
        oldest = run(units, 60000.0, 20.0, new_rule)
        print(' %s rule: demand %.0f B/s, oldest unsent %.0f ms' % ('new' if new_rule else 'old', demand(units), 1000 * oldest))
        describe('new' if new_rule else 'old', units)
    for rate in (20000.0, 8000.0, 4000.0):
        print('2. The same force under a budget of %.0f B/s (demand is above it: saturated)' % rate)
        for name, new_rule, stretch in (('old', False, True), ('new, grace 0.5 s', True, False), ('new', True, True)):
            STRETCH_GRACE = stretch
            units = make_force(300, 60, 0.25, 0.3)
            oldest = run(units, rate, 30.0, new_rule)
            print(' %s rule: oldest unsent %.0f ms' % (name, 1000 * oldest))
            describe(name, units, after=5.0)
        STRETCH_GRACE = True
    print('3. After the saturation: everyone turns for 10 s under 8000 B/s, then marches straight (a renewal every '
          '%.1f s). Bytes per 0.5 s around the end and the echo of the backlog:' % (PREDICTION - LEAD))
    for new_rule in (False, True):
        units = make_force(300, 60, 0.25, 0.3, turning_until=10.0)
        record = []
        run(units, 8000.0, 30.0, new_rule, record)
        windows = {}
        for (t, b) in record:
            windows[int(t * 2)] = windows.get(int(t * 2), 0) + b
        line = ' '.join('%d' % windows.get(k, 0) for k in range(16, 60))
        late = [w for u in units for (t, w) in u.waits if t >= 10.5]
        print(' %s rule: bytes per half second from 8 s: %s' % ('new' if new_rule else 'old', line))
        print('   waits after the turn ended: p95=%.0f ms max=%.0f ms (a renewal has %.0f ms of lead)'
              % (1000 * percentile(late, 0.95), 1000 * max(late) if late else 0.0, 1000 * LEAD))
