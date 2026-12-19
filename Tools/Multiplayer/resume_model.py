"""S7 payload vectors, independent of shared envelope numbers."""
import hashlib
from start_model import PROTOCOL, FORMAT
import hmac
import struct
from pathlib import Path

LIMIT = 8 * 1024 * 1024
CHUNK = 754
SECTIONS = 6


def digest(data):
    return hashlib.sha256(data).hexdigest().upper()


def string(value):
    data = value.encode("utf8")
    return struct.pack("<H", len(data)) + data


def hello(key, challenge, context):
    return context + hmac.digest(key, string("ResumeHello") + string(challenge) + context, "sha256")


def vectors():
    setup = digest(b"setup")
    context = struct.pack("<13I", *range(1, 13), PROTOCOL) + string(setup)
    key = bytes(range(32))
    proof = hello(key, "challenge", context)
    rotated = hmac.digest(key, string("Rotate") + string("challenge") + proof, "sha256")
    cut = struct.pack("<IIQI", 99, 0xfffffff0, 12345678901, 11)
    pause = struct.pack("<I", 3) + cut + struct.pack("<IBIB", 179000, 4, 7, 2)
    mission = struct.pack("<BBBHIH", FORMAT, 7, 8, 0, 0, 0)
    blocks = [struct.pack("<BQH", 1, 1, 3) + b"abc", b"", b"", b"",
              struct.pack("<BQH", 3, 0, len(mission)) + mission, b""]
    manifest = struct.pack("<III", 2, 3, 2) + cut + string(setup)
    manifest += b"".join(struct.pack("<II", int(bool(b)), len(b)) + string(digest(b)) for b in blocks)
    prefix = struct.pack("<IBB", 2, 0, 0)
    complete = struct.pack("<III", 2, 99, 2) + string(digest(manifest))
    inventory = (struct.pack("<II", PROTOCOL, FORMAT) + string("/Game/Fixture")
                 + string(digest(b"package")) + string(setup) + struct.pack("<III", 3, 42, 0)
                 + string(digest(b"")) + struct.pack("<I", 0) + string("")
                 + struct.pack("<6I", 1, 2, 12, 1000, 600, 15))
    pose = struct.pack("<6i3HQ", 1, -2, 3, -4, 5, 6, 0, 16384, 49152, 8)
    return dict(Hello=proof, Rotate=rotated, Life=struct.pack("<II", 5, 3), Pause=pause,
                Rights=struct.pack("<BII", 2, 7, 99), Mission=mission, Begin=manifest,
                Part=prefix + struct.pack("<II", 0, 1) + blocks[0], Replace=prefix,
                Receipt=prefix + struct.pack("<I", 1),
                Applied=prefix + struct.pack("<I", 1) + string(digest(blocks[0])),
                End=complete, Complete=complete, PlannedDrop=b"\x01", Inventory=inventory,
                Ready=complete + inventory, Pose=pose)


def validate_manifest(body):
    def read(offset, size):
        if len(body) < offset + size:
            raise ValueError("short")
        return body[offset:offset+size]

    def read_hash(offset):
        if read(offset, 2) != b"\x40\0" or any(c not in b"0123456789ABCDEF" for c in read(offset+2, 64)):
            raise ValueError("digest")
        return offset + 66

    snapshot, round_id, epoch = struct.unpack("<III", read(0, 12))
    if not snapshot or not round_id or not 1 <= epoch <= 255:
        raise ValueError("scope")
    cursor, left = read_hash(32), LIMIT
    for index in range(SECTIONS):
        count, size = struct.unpack("<II", read(cursor, 8))
        if (not count and index in (0, 4)) or (bool(count) != bool(size)) or count > size // 11 or size > left:
            raise ValueError("size")
        left -= size
        cursor = read_hash(cursor + 8)
    if cursor != len(body):
        raise ValueError("trailing")


def check():
    values = vectors()
    lines = Path(__file__).with_name("resume_vectors.txt").read_text().splitlines()
    if [f"{name}={value.hex().upper()}" for name, value in values.items()] != lines:
        raise ValueError("golden bytes")
    manifest = values["Begin"]
    validate_manifest(manifest)
    for malformed in [manifest[:i] for i in range(len(manifest))] + [
            manifest + b"x", manifest[:102] + struct.pack("<I", LIMIT+1) + manifest[106:]]:
        try:
            validate_manifest(malformed)
        except ValueError:
            continue
        raise AssertionError("malformed manifest")
    proof = values["Hello"]
    for index in range(len(proof)):
        altered = bytearray(proof)
        altered[index] ^= 1
        if hmac.compare_digest(altered, hello(bytes(range(32)), "challenge", altered[:-32])):
            raise AssertionError("proof")
    if len(values["Part"]) - 14 > CHUNK or max(map(len, values.values())) > 768:
        raise AssertionError("payload")
    print("S7 wire vectors and malformed input passed")


if __name__ == "__main__":
    check()
