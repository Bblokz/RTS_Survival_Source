"""Which differences between two censuses come from the save, and which from Blueprints that roll random numbers at every load?
    python sc_census_noise.py <before> <after> <saved map> <unsaved map>
The unsaved map was not touched between the two censuses, so whatever differs there is random. Prints for the saved map
every actor whose class (and field) is steady on the unsaved one. Also compares the saved labels, places, folders and tags of all actors."""
import json
import re
import sys

BEFORE, AFTER, SAVED, UNSAVED = sys.argv[1:5]
STEADY = ("label", "class", "at", "folder", "parent", "tags")


def load(folder, name):
    with open("%s/%s.json" % (folder, name), encoding="utf-8") as f:
        return json.load(f)


def blocks(folder, name):
    with open("%s/%s.t3d" % (folder, name), "rb") as f:
        text = f.read()
    text = text.decode("utf-16" if text[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8", "replace")
    return {m.group(2): (m.group(1).split(".")[-1], m.group(3).splitlines()) for m in
            re.finditer(r"Begin Actor Class=(\S+) Name=(\S+)[^\n]*\n(.*?)\n\s*End Actor", text, re.S)}


def field(line):
    return re.sub(r"\d+", "N", line.strip().split("=")[0])


def changes(name):
    """(class, field) -> actors, from the full property text"""
    old, new = blocks(BEFORE, name), blocks(AFTER, name)
    out = {}
    for actor in old.keys() & new.keys():
        kind, a, b = old[actor][0], old[actor][1], new[actor][1]
        if a == b:
            continue
        lines = set(a) ^ set(b)
        for f in {field(l) for l in lines} or {"(order of lines)"}:
            out.setdefault((kind, f), []).append(actor)
    return out


old, new = load(BEFORE, SAVED), load(AFTER, SAVED)
print("actors", len(old), len(new), "same names", old.keys() == new.keys())
for key in sorted(old.keys() & new.keys()):
    diff = {f: (old[key][f], new[key][f]) for f in STEADY if old[key][f] != new[key][f]}
    if diff:
        print("  %s %s" % (old[key]["label"], diff))
noise, real = changes(UNSAVED), changes(SAVED)
print("random on the unsaved map: %d class fields of %s" % (len(noise), sorted({k for k, _ in noise})))
print("only on the saved map:")
for key in sorted(real.keys() - noise.keys()):
    print("  %s.%s: %d actors %s" % (key[0], key[1], len(real[key]), real[key][:6]))
