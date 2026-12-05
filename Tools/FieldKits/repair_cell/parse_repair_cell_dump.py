"""Parses RepairCellDump.log (run_repair_cell_test.sh dump) into Saved/FieldKits/RepairCell/hosts.json and writes
hull_meshes.json (every visible mesh asset of every host, for probe_repair_cell_assets.py).

    python parse_repair_cell_dump.py [log]
"""
import json
import re
import sys
from pathlib import Path

OUT = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell")
LOG = Path(sys.argv[1]) if len(sys.argv) > 1 else OUT / "RepairCellDump.log"
NUMBER = r"(-?[\d.]+(?:e[-+]?\d+)?)"
MESH = re.compile(
    r"RTS_REPAIRCELL_TEST MESH (\S+) actor=(\S+) component=(\S+) parent=(\S+) socket=(\S+) asset=(\S+) visible=(\d) "
    r"loc=\(" + ",".join([NUMBER] * 3) + r"\) rot=\(p" + NUMBER + ",y" + NUMBER + ",r" + NUMBER + r"\) scale=\(" +
    ",".join([NUMBER] * 3) + r"\) bounds_center=V\(X=" + NUMBER + ", Y=" + NUMBER + ", Z=" + NUMBER +
    r"\) bounds_extent=V\(X=" + NUMBER + ", Y=" + NUMBER + ", Z=" + NUMBER + r"\)")
CLASS = re.compile(r"RTS_REPAIRCELL_TEST CLASS (\S+) subtype=(\S+) parent=(\S+)")


def main():
    hosts = {}
    classes = []
    for line in LOG.read_text(encoding="utf-8", errors="replace").splitlines():
        match = CLASS.search(line)
        if match:
            classes.append({"class": match.group(1), "subtype": match.group(2), "parent": match.group(3)})
            continue
        match = MESH.search(line)
        if not match:
            continue
        values = match.groups()
        numbers = [float(v) for v in values[7:]]
        hosts.setdefault(values[0], []).append({
            "actor": values[1], "component": values[2], "parent": values[3], "socket": values[4], "asset": values[5],
            "visible": values[6] == "1", "loc": numbers[0:3], "rot_pyr": numbers[3:6], "scale": numbers[6:9],
            "bounds_center": numbers[9:12], "bounds_extent": numbers[12:15]})
    (OUT / "hosts.json").write_text(json.dumps({"hosts": hosts, "classes": classes}, indent=1))
    assets = sorted({mesh["asset"].split(".")[0] for meshes in hosts.values() for mesh in meshes
                     if mesh["visible"] and mesh["asset"].startswith("/Game/")})
    (OUT / "hull_meshes.json").write_text(json.dumps(assets, indent=1))
    print(f"hosts={len(hosts)} classes={len(classes)} assets={len(assets)}")


main()
