"""Independent model of a movement entry (FRTSNetMoveEntry, protocol 2) for the known values of
RTSNetMoveEntryTests.cpp. The first keyframe's time is the batch stamp (not in the entry); later keyframes
carry 12 bits: milliseconds since the keyframe before.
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

def entry(unit_id, seq, epoch, teleport, keyframes):
    bits = grid_bits()
    run = 0
    n = 0
    def put(value, width):
        nonlocal run, n
        assert 0 <= value < (1 << width), (value, width)
        run |= value << n
        n += width
    put(seq, 16); put(epoch, 8); put(1 if teleport else 0, 1); put(len(keyframes) - 1, 2)
    last_ms = None
    for (t, x, y, z, yaw) in keyframes:
        ms = int(math.floor(t * 1000.0 + 0.5))
        if last_ms is not None:
            put(ms - last_ms, 12)
        last_ms = ms
        put(pack_axis(x, 0), bits[0]); put(pack_axis(y, 1), bits[1]); put(pack_axis(z, 2), bits[2])
        put(pack_yaw(yaw), 16)
    assert n == 27 + len(keyframes) * (sum(bits) + 16) + (len(keyframes) - 1) * 12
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
    bits_ = 27 + k * 72 + (k - 1) * 12
    print(k, 'keyframes:', bits_, 'bits,', (bits_ + 7) // 8, 'bytes + id')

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
