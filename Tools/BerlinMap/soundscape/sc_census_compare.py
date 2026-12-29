"""Compares two folders of sc_census.py: python sc_census_compare.py <before> <after> <map name>
Lists every actor that is new, gone or different, first by label, place, tags and parts, then by the full property text."""
import json
import re
import sys

BEFORE, AFTER, NAME = sys.argv[1:4]


def actors(folder):
    with open("%s/%s.json" % (folder, NAME), encoding="utf-8") as f:
        return json.load(f)


def blocks(folder):
    """Actor name -> its property text."""
    out, name, lines = {}, None, []
    with open("%s/%s.t3d" % (folder, NAME), "rb") as f:
        text = f.read()
    text = text.decode("utf-16" if text[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8", "replace")
    for line in text.splitlines():
        start = re.match(r"\s*Begin Actor Class=\S+ Name=(\S+)", line)
        if start:
            name, lines = start.group(1), []
        elif line.strip() == "End Actor" and name:
            out[name], name = lines, None
        elif name:
            lines.append(line.strip())
    return out


def differences(old, new, show):
    print("%d before, %d after, new %s, gone %s" % (len(old), len(new), sorted(set(new) - set(old)), sorted(set(old) - set(new))))
    changed = [key for key in sorted(set(old) & set(new)) if old[key] != new[key]]
    print("different: %d" % len(changed))
    for key in changed[:60]:
        show(key, old[key], new[key])


def show_fields(key, old, new):
    print("  %s %s" % (old["label"], {f: (old[f], new[f]) if f != "parts" else [p for p in new[f] if p not in old[f]][:3] for f in old if old[f] != new[f]}))


def show_lines(key, old, new):
    gone, come = [l for l in old if l not in set(new)], [l for l in new if l not in set(old)]
    print("  %s: %d lines gone %s | %d new %s" % (key, len(gone), [l[:160] for l in gone[:3]], len(come), [l[:160] for l in come[:3]]))


differences(actors(BEFORE), actors(AFTER), show_fields)
differences(blocks(BEFORE), blocks(AFTER), show_lines)
