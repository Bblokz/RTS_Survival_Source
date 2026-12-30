"""Rehearse the next protocol in scratch. Never writes the live protocol or models."""
import difflib
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[4]
NET = ROOT / "Source/RTS_Survival/Game/Net"
TOOLS = ROOT / "Source/Tools/Multiplayer"
OUT = ROOT / "Saved/PurpleFaction/merge/lead"
VERSION = NET / "State/RTSNetMoveEntry.h"
ASSERTION = NET / "Events/Tests/RTSNetEventWireTests.cpp"
MODELS = ("start_model.py", "lobby_model.py", "resume_model.py")
VECTORS = ("start_known_bytes.txt", "lobby_known_bytes.txt", "resume_vectors.txt")


def read(path):
    return path.read_text(encoding="utf-8-sig")


def run(folder, *args):
    subprocess.run([sys.executable, "-B", *args], cwd=folder, check=True)


def validate(folder):
    for model in MODELS:
        run(folder, model)


def main():
    header = read(VERSION)
    matches = re.findall(r"CurrentProtocolVersion\s*=\s*(\d+)\s*;", header)
    if len(matches) != 1 or not 0 < int(matches[0]) < 255:
        raise ValueError("Check the live protocol declaration")
    current = int(matches[0])
    following = current + 1
    edits = {}

    def replace(path, old, new):
        body = read(path)
        if body.count(old) != 1:
            raise ValueError(f"{path} differs from the live protocol {current}")
        edits[path] = body.replace(old, new)

    replace(VERSION, f"static constexpr uint8 CurrentProtocolVersion = {current};",
            f"// {following}: Crawler Merge and Gift orders and viewer-specific host and squad state.\n"
            f"\tstatic constexpr uint8 CurrentProtocolVersion = {following};")
    replace(ASSERTION, f"int32(FRTSNetWireSetup::CurrentProtocolVersion), {current});",
            f"int32(FRTSNetWireSetup::CurrentProtocolVersion), {following});")
    replace(TOOLS / MODELS[0], f"PROTOCOL, FORMAT = {current},", f"PROTOCOL, FORMAT = {following},")
    validate(TOOLS)
    with TemporaryDirectory(dir=OUT) as work:
        scratch = Path(work)
        for name in MODELS:
            (scratch / name).write_text(edits.get(TOOLS / name, read(TOOLS / name)), encoding="utf-8")
        run(scratch, "-c", """
from pathlib import Path
import start_model, lobby_model, resume_model
for name, data in [('start_known_bytes.txt', start_model.vectors()),
                   ('lobby_known_bytes.txt', lobby_model.vectors()),
                   ('resume_vectors.txt', [f'{k}={v.hex().upper()}' for k,v in resume_model.vectors().items()])]:
    Path(name).write_text(''.join(line + '\\n' for line in data), encoding='ascii')
""")
        validate(scratch)
        for name in VECTORS:
            edits[TOOLS / name] = read(scratch / name)
    if read(VERSION) != header:
        raise ValueError("Protocol changed during the rehearsal")
    patch = []
    for path, body in edits.items():
        label = path.relative_to(ROOT).as_posix()
        patch.extend(difflib.unified_diff(read(path).splitlines(True), body.splitlines(True),
                                          "a/" + label, "b/" + label))
    out = OUT / f"net_protocol_{current}_to_{following}.patch"
    out.write_text("".join(patch), encoding="utf-8", newline="\n")
    print(f"Draft only, live protocol is {current}. Review {out}")


if __name__ == "__main__":
    main()
