"""Independent model of a movement entry (FRTSNetMoveEntry, protocol 6) for the known values of
RTSNetMoveEntryTests.cpp. The first keyframe's time is the batch stamp (not in the entry); it is written as
X, Y, Z in the grid's bits and yaw 16. Every later keyframe is written against the one before: 12 bits of
milliseconds since it, 1 bit "near" and the position (near: signed steps of 13, 13 and 10 bits; else the grid's
bits), 2 bits yaw form and the yaw (0: the same, no bits; 1: signed change of 10 bits; 2: 16 bits).
plain=True gives the layout of protocols 2 to 5 (every keyframe in full), to compare sizes.
Builds the bit run as one big integer (value << bit offset), not bit by bit as the C++ does."""
import math

BOX_MIN = (-1048576.0, -1048576.0, -32768.0)
BOX_MAX = (1048574.0, 1048574.0, 229372.0)
STEP = (2.0, 2.0, 4.0)

def grid_bits():
    bits = []
    for a in range(3):
        max_steps = math.ceil((BOX_MAX[a] - BOX_MIN[a]) / STEP[a])
        bits.append((max_steps).bit_length())  # ceil(log2(max_steps + 1))
    return bits

def varint(value):
    out = []
    while True:
        low = value & 0x7F
        value >>= 7
        out.append(low | 0x80 if value else low)
        if not value:
            return out

def pack_axis(v, a):
    max_steps = math.ceil((BOX_MAX[a] - BOX_MIN[a]) / STEP[a])
    steps = math.floor((v - BOX_MIN[a]) / STEP[a] + 0.5)
    return max(0, min(steps, max_steps))

def pack_yaw(deg):
    return int(math.floor((deg % 360.0) * 65536.0 / 360.0 + 0.5)) & 0xFFFF

NEAR_BITS = (13, 13, 10)
YAW_CHANGE_BITS = 10

def fits(value, width):
    return -(1 << (width - 1)) <= value < (1 << (width - 1))

def entry(unit_id, seq, epoch, teleport, keyframes, plain=False):
    bits = grid_bits()
    run = 0
    n = 0
    def put(value, width):
        nonlocal run, n
        assert 0 <= value < (1 << width), (value, width)
        run |= value << n
        n += width
    put(seq, 16); put(epoch, 8); put(1 if teleport else 0, 1); put(len(keyframes) - 1, 2)
    before = None
    for (t, x, y, z, yaw) in keyframes:
        ms = int(math.floor(t * 1000.0 + 0.5))
        place = [pack_axis(x, 0), pack_axis(y, 1), pack_axis(z, 2)]
        packed_yaw = pack_yaw(yaw)
        if before is None or plain:
            if before is not None:
                put(ms - before[0], 12)
            for a in range(3):
                put(place[a], bits[a])
            put(packed_yaw, 16)
        else:
            put(ms - before[0], 12)
            change = [place[a] - before[1][a] for a in range(3)]
            near = sum(NEAR_BITS) < sum(bits) and all(fits(change[a], NEAR_BITS[a]) for a in range(3))
            put(1 if near else 0, 1)
            for a in range(3):
                if near:
                    put(change[a] & ((1 << NEAR_BITS[a]) - 1), NEAR_BITS[a])
                else:
                    put(place[a], bits[a])
            turn = ((packed_yaw - before[2] + 32768) & 0xFFFF) - 32768
            if turn == 0:
                put(0, 2)
            elif fits(turn, YAW_CHANGE_BITS):
                put(1, 2); put(turn & ((1 << YAW_CHANGE_BITS) - 1), YAW_CHANGE_BITS)
            else:
                put(2, 2); put(packed_yaw, 16)
        before = (ms, place, packed_yaw)
    if plain:
        assert n == 27 + len(keyframes) * (sum(bits) + 16) + (len(keyframes) - 1) * 12
    assert n <= 27 + sum(bits) + 16 + (len(keyframes) - 1) * (12 + 1 + 2 + sum(bits) + 16)
    nbytes = (n + 7) // 8
    return varint(unit_id) + list(run.to_bytes(nbytes, 'little')), n

def show(name, data):
    print(name, len(data), ', '.join('0x%02X' % b for b in data))

print('grid bits', grid_bits())
for v in (1, 127, 128, 300, 16383, 16384, 2**32, 2**64 - 1):
    show('id %d' % v, varint(v))
def hexs(d): return ''.join('%02X' % b for b in d)
e1, n1 = entry(300, 0x1234, 5, True, [(12.345, 100.0, -200.0, 40.0, 90.0)])
show('one keyframe (%d bits)' % n1, e1)
e2, n2 = entry(70000, 0xFFFE, 255, False, [(3600.0, -1048576.0, 1048574.0, 229372.0, 359.0),
                                             (3604.0, 0.0, 2.0, -32768.0, 180.0)])
show('two keyframes (%d bits)' % n2, e2)
e4, n4 = entry(1, 0, 0, False, [(0.0, 0, 0, 0, 0)] * 4)
print('four keyframes bytes', len(e4), 'bits', n4)
# Batch filling: 9 header bytes, 900 byte cap.
for idbytes in (1, 2, 3):
    per = idbytes + (27 + 72 + 7) // 8
    print('id bytes', idbytes, 'entry bytes', per, 'entries per batch', (900 - 9) // per, 'but count field caps at 255')
print('yaw 359 packed', pack_yaw(359.0), 'unpacked', pack_yaw(359.0) * 360.0 / 65536.0)

print('one hex', hexs(e1)); print('two hex', hexs(e2))
for k in (1, 2, 3, 4):
    bits_ = 27 + 72 + (k - 1) * (12 + 1 + 2 + 72)
    plain_ = 27 + k * 72 + (k - 1) * 12
    print(k, 'keyframes: at most', bits_, 'bits,', (bits_ + 7) // 8, 'bytes + id; protocol 5:', (plain_ + 7) // 8)

# Protocol 6, the cases of the tests: a march straight on (near, same yaw), a gentle curve (near, yaw change),
# a turn (near, full yaw), the largest near steps either way, one step past them (not near).
march = [(100.0, 5000.0, -3000.0, 120.0, 45.0), (103.7, 5000.0 + 1480.0, -3000.0 + 1480.0, 124.0, 45.0)]
curve = [(100.0, 5000.0, -3000.0, 120.0, 45.0), (102.0, 5600.0, -2500.0, 116.0, 47.5)]
turn = [(100.0, 5000.0, -3000.0, 120.0, 350.0), (100.5, 5010.0, -3004.0, 120.0, 10.0),
        (101.5, 5010.0, -3004.0, 120.0, 100.0)]
edge = [(7.0, 0.0, 0.0, 0.0, 0.0), (8.0, 8190.0, -8192.0, 2044.0, 0.0), (9.0, 0.0, 0.0, -4.0, 0.0)]
past = [(7.0, 0.0, 0.0, 0.0, 0.0), (8.0, 8192.0, 0.0, 0.0, 0.0), (9.0, 8192.0, -8194.0, 0.0, 0.0),
        (10.0, 8192.0, -8194.0, 2048.0, 0.0)]
for name, uid, kfs in (('march', 300, march), ('curve', 300, curve), ('turn', 5, turn), ('edge', 300, edge),
                       ('past', 300, past)):
    data, nbits = entry(uid, 7, 1, False, kfs)
    old, _ = entry(uid, 7, 1, False, kfs, plain=True)
    print('%s: %d bits, %d bytes (protocol 5: %d) hex %s' % (name, nbits, len(data), len(old), hexs(data)))

# What it saves a soldier on the march: 1.23 entries a second it moves, a two-byte id, and its share of a batch
# (9 header bytes + 16 the budget counts per send) at 5 entries a batch.
for name, new_bytes in (('same yaw', 21), ('yaw change', 22), ('full yaw', 23)):
    share = 25.0 / 5.0
    print('soldier, %s: %d B instead of 25 (%.0f%%), with batch share %.1f instead of %.1f (%.0f%%), %.1f B/s less'
          % (name, new_bytes, 100.0 * (new_bytes - 25) / 25, new_bytes + share, 25 + share,
             100.0 * (new_bytes - 25) / (25 + share), 1.23 * (25 - new_bytes)))

# What a moving vehicle costs per second: entries per second it moves x (bytes per entry + its share of the
# 9-byte batch header). The first two-process run (protocol 1, 8 vehicles): 2386 entries of 30.9 bytes in 2195
# batches over 673.5 vehicle seconds = 138.8 bytes a second.
def bytes_per_moving_second(entries_per_second, entry_bytes, entries_per_batch):
    return entries_per_second * (entry_bytes + 9.0 / entries_per_batch)

print('first run, protocol 1: %.1f' % bytes_per_moving_second(2386 / 673.493, 73732 / 2386, 2386 / 2195))
print('same sends, protocol 2 (24-byte entries): %.1f' % bytes_per_moving_second(2386 / 673.493, 24.0, 2386 / 2195))
for rate in (2.3, 2.6):
    print('replay rate %.1f entries/s, protocol 2: alone in its batch %.1f, in batches of 1.09 %.1f, of 8 %.1f'
          % (rate, bytes_per_moving_second(rate, 24.0, 1.0), bytes_per_moving_second(rate, 24.0, 1.09),
             bytes_per_moving_second(rate, 24.0, 8.0)))
