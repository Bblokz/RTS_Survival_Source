"""Finds which weapons have no own weapon UI icon and which assets fire them; input for build_weapon_icon_jobs.py.

Needs Saved/WeaponIcons/weapon_ui_table.json (dump of WeaponUI_Data by Saved/WeaponIcons/dump_weapon_ui_table.py,
run headless). Writes:
- Saved/WeaponIcons/weapon_names.txt  every EWeaponName, from WeaponSystems.h (also read by verify_weapon_icons.py);
- Saved/WeaponIcons/weapon_usage.json {need: [names without a row or on SB_DEFAULT],
                                       content: {name: [uasset paths naming it]}, source: {name: [file names]}}.
Blueprints set weapons by FName pin, so a weapon's name sits in the name table of every asset that fires it. The
match is exact (name table entries are length-prefixed and null-terminated). Scanning all Content takes ~10 minutes.
    python scan_weapon_usage.py
"""
import json
import re
import struct
from pathlib import Path

PROJECT = Path("D:/UE5Projects/RTS_Survival")
ROOT = PROJECT / "Saved/WeaponIcons"
HEADER = PROJECT / "Source/RTS_Survival/Weapons/WeaponData/WeaponSystems.h"
ENUM_START = re.compile(r"^\s*EWeaponName\s*:\s*uint32")
ENUM_ENTRY = re.compile(r"^\s*([A-Za-z_]\w*)\s*(=|,|UMETA|$)")


def weapon_names():
    lines = HEADER.read_text(encoding="utf-8", errors="ignore").splitlines()
    start = next(i for i, line in enumerate(lines) if ENUM_START.match(line))
    names = []
    for line in lines[start + 1:]:
        if line.strip().startswith("};"):
            break
        match = ENUM_ENTRY.match(line.split("//")[0])
        if match:
            names.append(match.group(1))
    return names


def names_needing_icons(names):
    table = json.loads((ROOT / "weapon_ui_table.json").read_text())
    column = table["columns"][0]
    rows = table["rows"]
    def has_own_icon(name):
        value = rows.get(name, {}).get(column, "")
        return value not in ("", "None") and "SB_DEFAULT" not in value

    return [n for n in names if n != "DEFAULT_WEAPON" and not has_own_icon(n)]


def scan_content(need):
    patterns = {name: struct.pack("<i", len(name) + 1) + name.encode() + b"\0" for name in need}
    found = {name: [] for name in need}
    for path in (PROJECT / "Content").rglob("*.uasset"):
        if "__External" in str(path):
            continue
        data = path.read_bytes()
        for name, pattern in patterns.items():
            if pattern in data:
                found[name].append(path.relative_to(PROJECT).as_posix())
    return found


def scan_source(need):
    found = {name: [] for name in need}
    for path in (PROJECT / "Source/RTS_Survival").rglob("*.[ch]*"):
        text = path.read_text(encoding="utf-8", errors="ignore")
        for name in need:
            if "EWeaponName::" + name in text or '"' + name + '"' in text:
                found[name].append(path.name)
    return found


def main():
    names = weapon_names()
    (ROOT / "weapon_names.txt").write_text("\n".join(names))
    need = names_needing_icons(names)
    usage = {"need": need, "content": scan_content(need), "source": scan_source(need)}
    (ROOT / "weapon_usage.json").write_text(json.dumps(usage, indent=1))
    print(len(names), "weapons;", len(need), "without an own icon")


if __name__ == "__main__":
    main()
