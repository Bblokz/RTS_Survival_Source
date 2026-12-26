"""The fixed views as text for the running game: line 1 cameras "x,y,z,pitch,yaw;...", line 2 their names.  Runs outside the editor."""
import ast
import math
import os

SOURCE = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "paris_shots.py"), encoding="utf-8").read()
LISTS = {n.targets[0].id: ast.literal_eval(n.value) for n in ast.parse(SOURCE).body if isinstance(n, ast.Assign) and n.targets[0].id in ("VIEWS", "SPECIAL")}
cams = []
for name, x, y, h, pitch, yaw in LISTS["VIEWS"]:
    back, w = h / math.tan(math.radians(pitch)), math.radians(yaw)
    cams.append((name, x - back * math.cos(w), y - back * math.sin(w), h, -pitch, yaw))
cams += list(LISTS["SPECIAL"])
only = os.environ.get("PARIS_VIEWS", "").split()            # e.g. PARIS_VIEWS="02 31 32": only these
cams = [c for c in cams if not only or c[0].split("_")[0] in only]
print(";".join("%.0f,%.0f,%.0f,%.1f,%.1f" % c[1:] for c in cams))
print(" ".join(c[0] for c in cams))
