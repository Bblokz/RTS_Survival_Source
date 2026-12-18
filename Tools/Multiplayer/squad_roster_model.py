"""Independent model of the squad-slot unit id (FRTSNetSquadSlotId) and of a roster message (FRTSNetRosterWire,
format 3) for the known values of RTSNetSquadRosterTests.cpp. Written from the format description in
RTSNetSquadRoster.h, not from the C++ writer: numbers are little-endian base-128, built here by string
formatting of the binary digits instead of shifting.

    python squad_roster_model.py           prints the known bytes
    python squad_roster_model.py --check   compares them with the bytes written into the C++ test
    python squad_roster_model.py --cycles  slot numbers of a squad that enters and leaves a vehicle again and again"""
import re
import sys
from pathlib import Path

SLOT_BITS = 5


# FRTSNetRosterWire::FormatVersion: the first byte of every roster message.
FORMAT_VERSION = 0x03


def number(value):
    """Seven bits per byte, lowest group first, top bit set on every byte but the last."""
    digits = format(value, 'b')
    digits = digits.zfill(-(-len(digits) // 7) * 7)
    groups = [digits[i:i + 7] for i in range(0, len(digits), 7)][::-1]
    return [int(('1' if i < len(groups) - 1 else '0') + g, 2) for i, g in enumerate(groups)]


def text(value):
    raw = list(value.encode('utf-8'))
    return number(len(raw)) + raw


def slot_unit_id(squad_id, slot):
    assert squad_id >= 1 and 0 <= slot < 2 ** SLOT_BITS
    return number(squad_id * 2 ** SLOT_BITS + slot)


def class_record(index, path):
    return [0x01] + number(index) + text(path)


def squad_record(squad_id, slots, owner=None, map_name=None, net_id=None, hidden=()):
    """slots: {slot number: class index}. Identity is sent when an owner is given. hidden: slot numbers whose
    soldier is not to be seen now; each must be a slot of slots."""
    assert all(slot in slots for slot in hidden)
    out = [0x02] + number(squad_id)
    has_identity = owner is not None
    out.append((1 if has_identity else 0) + (2 if has_identity and map_name is not None else 0))
    if has_identity:
        out.append(owner)
        out += text(map_name) if map_name is not None else number(net_id)
    out += number(sum(2 ** slot for slot in slots))
    out += number(sum(2 ** slot for slot in hidden))
    for slot in sorted(slots):
        out += number(slots[slot])
    return out


def removed_record(squad_id):
    return [0x03] + number(squad_id)


def map_squad_removed_record(map_name):
    return [0x04] + text(map_name)


def reset_record(generation):
    return [0x05] + number(generation)


class SlotModel:
    """The slot numbers of one squad as FRTSNetRosterSlots hands them out: never-used numbers first, then the
    number that has been free longest, and only one that has been free for REUSE_WAIT seconds."""
    MAX_SLOTS = 2 ** SLOT_BITS
    REUSE_WAIT = 10.0

    def __init__(self):
        self.live, self.freed_at, self.ever = set(), {}, 0

    def take(self, now):
        if self.ever < self.MAX_SLOTS:
            self.ever += 1
            self.live.add(self.ever - 1)
            return self.ever - 1
        free = [slot for slot in range(self.MAX_SLOTS)
                if slot not in self.live and now - self.freed_at[slot] >= self.REUSE_WAIT]
        if not free:
            return None
        slot = min(free, key=lambda each: self.freed_at[each])
        self.live.add(slot)
        return slot

    def free(self, slot, now):
        self.live.discard(slot)
        self.freed_at[slot] = now


def run_cargo_cycles(keeps_slot_while_hidden, cycles=8, soldiers=6, seconds_inside=3.0, seconds_outside=3.0):
    """A squad of six that enters a vehicle and leaves it again, over and over. Returns (slots ever used, most
    soldiers without a slot at one time). A soldier that gives its slot up while it is hidden takes a new number
    when it comes back, and the old one is not free again for 10 s."""
    slots, now, most_refused = SlotModel(), 0.0, 0
    held = [slots.take(now) for _ in range(soldiers)]
    for _ in range(cycles):
        now += seconds_outside
        if not keeps_slot_while_hidden:
            for slot in held:
                slots.free(slot, now)
        now += seconds_inside
        if not keeps_slot_while_hidden:
            held = [slots.take(now) for _ in range(soldiers)]
            most_refused = max(most_refused, sum(1 for slot in held if slot is None))
            held = [slot for slot in held if slot is not None]
            # The refused soldiers get a slot once one is free again; counted above, taken here.
            while len(held) < soldiers:
                now += 0.5
                slot = slots.take(now)
                if slot is not None:
                    held.append(slot)
    return slots.ever, most_refused


def known():
    cases = {}
    cases['SlotId_1_0'] = slot_unit_id(1, 0)
    cases['SlotId_1_31'] = slot_unit_id(1, 31)
    cases['SlotId_3_5'] = slot_unit_id(3, 5)
    cases['SlotId_4_0'] = slot_unit_id(4, 0)
    cases['SlotId_511_31'] = slot_unit_id(511, 31)
    cases['SlotId_512_0'] = slot_unit_id(512, 0)
    cases['SlotId_70000_17'] = slot_unit_id(70000, 17)
    message = [FORMAT_VERSION]
    message += class_record(0, '/Game/Units/Rifleman.Rifleman_C')
    message += class_record(1, '/Game/Units/Gunner.Gunner_C')
    message += squad_record(1, {0: 0, 1: 0, 2: 1}, owner=2, map_name='Squad_Wache_7')
    message += squad_record(300, {0: 1, 31: 200}, owner=1, net_id=123456)
    message += squad_record(1, {0: 0, 2: 1}, hidden=(2,))
    message += removed_record(300)
    message += map_squad_removed_record('Squad_Wache_9')
    cases['RosterMessage'] = message
    # A batch of soldier entries (protocol 4): header (clock epoch 7, stamp 12345 ms, batch number 0x0102, one
    # entry, entry kind 2), the byte of roster generation 298 (0x12A), then the known soldier entry of squad 3
    # slot 5 (move_entry_model.py).
    entry = [int('65341205910140CEFF5300010002'[index:index + 2], 16) for index in range(0, 28, 2)]
    cases['SoldierBatch'] = [0x07, 0x39, 0x30, 0x00, 0x00, 0x02, 0x01, 0x01, 0x02, 298 & 0xFF] + entry
    # The reset record of the message that is roster generation 300.
    cases['ResetMessage'] = [FORMAT_VERSION] + reset_record(300) + class_record(0, '/Game/Units/Rifleman.Rifleman_C')
    # A squad of six soldiers of one class that the client knows already: the common roster change.
    cases['SixSoldierSquad'] = squad_record(9, {s: 3 for s in range(6)})
    return cases


def as_cpp(data):
    return ', '.join('0x%02X' % b for b in data)


def check(test_path):
    source = Path(test_path).read_text(encoding='utf-8')
    failures = 0
    for name, data in known().items():
        match = re.search(r'const uint8 Known%s\[\] = \{([^}]*)\};' % re.escape(name), source)
        found = [int(token, 16) for token in re.findall(r'0x[0-9A-Fa-f]{2}', match.group(1))] if match else None
        ok = found == data
        failures += 0 if ok else 1
        print('%-18s %s' % (name, 'same' if ok else 'DIFFERENT (test has %s)' % ('nothing' if found is None else len(found))))
    return failures


def check_cycles():
    """Slots under cargo cycles: what the roster did before a hidden soldier kept its slot, and what it does."""
    # In and out within a second each: mounting up and jumping off again under fire.
    used_before, refused_before = run_cargo_cycles(False, seconds_inside=0.5, seconds_outside=0.5)
    used_now, refused_now = run_cargo_cycles(True, seconds_inside=0.5, seconds_outside=0.5)
    print('cargo cycles, slot given up while hidden: slots_used=%d most_soldiers_without_slot=%d' % (used_before, refused_before))
    print('cargo cycles, slot kept while hidden:     slots_used=%d most_soldiers_without_slot=%d' % (used_now, refused_now))
    ok = used_before == SlotModel.MAX_SLOTS and refused_before > 0 and used_now == 6 and refused_now == 0
    print('cycles %s' % ('as expected' if ok else 'NOT AS EXPECTED'))
    return 0 if ok else 1


if __name__ == '__main__':
    if '--cycles' in sys.argv:
        sys.exit(check_cycles())
    if '--check' in sys.argv:
        default = Path(__file__).resolve().parents[2] / 'RTS_Survival/Game/Net/State/Tests/RTSNetSquadRosterTests.cpp'
        sys.exit(1 if check(default) else 0)
    for case_name, case_bytes in known().items():
        print('%s (%d bytes)\n\t%s' % (case_name, len(case_bytes), as_cpp(case_bytes)))
