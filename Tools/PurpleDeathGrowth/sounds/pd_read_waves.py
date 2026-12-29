"""Takes the recorded waves straight out of the project's sound assets (read only, no editor), into Saved/Paris/death2/sound/raw.

    python pd_read_waves.py ["regular expression of names"]

Works for assets that hold the imported wave plain, packed with zlib (UE4) or with Oodle (UE5, with the engine's own library).
"""
import ctypes
import glob
import os
import re
import struct
import sys
import zlib

import numpy as np

ROOT = "D:/UE5Projects/RTS_Survival/"
OUT = ROOT + "Saved/Paris/death2/sound/raw/"
HERE = os.path.dirname(os.path.abspath(__file__))

OODLE = ctypes.CDLL("D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/DotNET/AutomationTool/AutomationScripts/BuildGraph/oo2core_9_win64.dll")
OODLE.OodleLZ_Decompress.restype = ctypes.c_int64
MAGIC = bytes.fromhex("C1832A9E")          # a packed block of the engine, little endian


def plain(data):
    at = data.find(b"RIFF")
    while at >= 0:
        size = struct.unpack("<I", data[at + 4: at + 8])[0] + 8
        if data[at + 8: at + 12] == b"WAVE" and at + size <= len(data) + 16:
            return data[at: at + size]
        at = data.find(b"RIFF", at + 4)
    return None


def packed(data):
    at = data.find(MAGIC)
    while at >= 0:
        out = b""
        for start in re.finditer(b"\x78[\x01\x5e\x9c\xda]", data[at: at + 4000]):
            place = at + start.start()
            try:
                while place < len(data) and data[place] == 0x78:
                    unpacker = zlib.decompressobj()
                    out += unpacker.decompress(data[place:])
                    place = len(data) - len(unpacker.unused_data)
            except zlib.error:
                pass
            if out[:4] == b"RIFF":
                return plain(out) or out
            out = b""
        at = data.find(MAGIC, at + 4)
    return None


def undelta(wave):
    """The engine keeps 16 bit waves as steps between samples, low bytes first and then the high ones (format tag 0xFFFF)."""
    tag = wave.find(b"fmt ") + 8
    if wave[tag: tag + 2] != bytes.fromhex("FFFF"):
        return wave
    channels = struct.unpack("<H", wave[tag + 2: tag + 4])[0]
    start = wave.find(b"data", tag) + 8
    count = struct.unpack("<I", wave[start - 4: start])[0] // 2 // channels * channels
    low = np.frombuffer(wave, np.uint8, count, start).astype(np.int64)
    high = np.frombuffer(wave, np.uint8, count, start + count).astype(np.int64)
    steps = (low | (high << 8)).reshape(-1, channels)
    steps[1:] -= 0x80
    samples = (np.cumsum(steps, axis=0) & 0xFFFF).astype(np.uint16)
    return wave[:tag] + struct.pack("<H", 1) + wave[tag + 2: start] + samples.tobytes() + wave[start + 2 * count:]


def oodle(data):
    """The engine's FCompressedBuffer: a big endian header of 64 bytes, the size of every block, the blocks."""
    at = data.find(bytes.fromhex("B7756362"))
    while at >= 0:
        method, _kind, _level, power, blocks = struct.unpack(">BBBBI", data[at + 8: at + 16])
        size = struct.unpack(">Q", data[at + 16: at + 24])[0]
        out = b""
        if method == 0:
            out = data[at + 64: at + 64 + size]
        elif method == 3 and blocks < 100000:
            sizes = struct.unpack(">%dI" % blocks, data[at + 64: at + 64 + 4 * blocks])
            place = at + 64 + 4 * blocks
            for packed_size in sizes:
                raw = min(1 << power, size - len(out))
                block = data[place: place + packed_size]
                place += packed_size
                if packed_size != raw:
                    room = ctypes.create_string_buffer(raw + 64)
                    got = OODLE.OodleLZ_Decompress(block, ctypes.c_int64(packed_size), room, ctypes.c_int64(raw), 1, 0, 0, None, ctypes.c_int64(0), None, None, None, ctypes.c_int64(0), 3)
                    block = room.raw[:raw] if got == raw else b""
                out += block
        if out[:4] == b"RIFF":
            return undelta(out)
        at = data.find(bytes.fromhex("B7756362"), at + 4)
    return None


def main():
    text = sys.argv[1] if len(sys.argv) > 1 else re.search(r'r"""(.*?)"""', open(HERE + "/pd_export_raw.py").read(), re.S).group(1).replace("\n", "")
    wanted = re.compile(text)
    got, missed = 0, []
    for path in glob.glob(ROOT + "Content/**/*.uasset", recursive=True):
        name = os.path.basename(path)[:-7]
        if not wanted.match(name) or os.path.exists(OUT + name + ".wav") or os.path.getsize(path) > 40e6:
            continue
        data = open(path, "rb").read()
        wave = plain(data) or packed(data) or oodle(data)
        if wave:
            open(OUT + name + ".wav", "wb").write(wave)
            got += 1
        elif b"SoundWave" in data and not name.endswith("_Cue"):
            missed.append(name)
    print("read", got, "; not readable:", len(missed), " ".join(missed))


main()
