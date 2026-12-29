"""unit_names.py: are the units in the Spawn words of a script real names? The game takes the names of ETankSubtype and ESquadSubtype.
  python unit_names.py                 checks every part of check_play.py and every script in the shell files of this folder
unknown(script) gives the wrong names; limit.py asks it before it starts a game."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ENUMS = os.path.join(HERE, "../../../RTS_Survival/Units/Enums/Enum_UnitType.h")


def known():
    text = open(ENUMS, encoding="utf-8", errors="replace").read()
    # The display names hold brackets and commas, so the strings go first.
    text = re.sub(r'"[^"\n]*"', "", text)
    text = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)
    names = set()
    for enum in ("ETankSubtype", "ESquadSubtype"):
        body = re.search(r"enum\s+class\s+%s\b[^{]*\{(.*?)\}\s*;" % enum, text, re.S)
        if not body:
            raise RuntimeError("no enum " + enum)
        body = re.sub(r"UMETA\s*\([^)]*\)", "", body[1])
        names |= {part.split("=")[0].strip().lower() for part in body.split(",") if part.strip()}
    return names


def used(script):
    return [word.split("*")[0] for step in script.split(";") if step.strip().startswith("Spawn ") for word in step.split()[2:]]


def unknown(script):
    names = known()
    return sorted({name for name in used(script) if name.lower() not in names})


if __name__ == "__main__":
    import check_play
    wrong, count, seen = 0, 0, set()
    scripts = {"part " + part: row[0] for part, row in check_play.PARTS.items()}
    for name in sorted(os.listdir(HERE)):
        if name.endswith(".sh"):
            text = open(os.path.join(HERE, name), encoding="utf-8", errors="replace").read()
            scripts["file " + name] = ";".join(re.findall(r"Spawn [^;\"']*", text))
    for name, script in scripts.items():
        count += 1
        seen |= set(used(script))
        bad = [unit for unit in unknown(script) if "$" not in unit]
        wrong += len(bad)
        if bad:
            print("WRONG", name, bad)
    print("%d scripts, %d known names, units used: %s" % (count, len(known()), " ".join(sorted(seen))))
    print("all names exist" if not wrong else "%d wrong names" % wrong)
    sys.exit(bool(wrong))
