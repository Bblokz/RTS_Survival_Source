"""Writes Saved/Paris/arcinvalides/placement.json (format: ParisCoopBuild.md section 4). Plain Python: python pai_placement.py"""
import json
import math

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/ArcInvalides/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/arcinvalides/placement.json"
CIRCLE = (-13500, 8000, 1200)                                   # Invalides capture circle: nothing loose inside it
ROWS = [
    ("Arc", "BP_Paris_ArcDeTriomphe", 14000, 2500, 0),
    ("Dome", "BP_Paris_InvalidesDome", -16200, 8000, 0),
    ("Wing_W", "BP_Paris_InvalidesWing_W", -12200, 4500, 0),
    ("Wing_E", "BP_Paris_InvalidesWing_E", -12200, 11500, 0),   # modelled facing the court: no turn needed
    # the old battery stands across the north side of the court, muzzles to the esplanade; 33 m between the rows stay open
    ("Cannons_W", "BP_Paris_Inv_CannonRow", -10550, 5900, 0),
    ("Cannons_E", "BP_Paris_Inv_CannonRow", -10550, 10200, 180),
    ("CannonFallen", "BP_Paris_Inv_CannonFallen", -11250, 9250, 35),
    ("Statue_W", "BP_Paris_Inv_Statue_A", -14600, 6250, 90),
    ("Statue_E", "BP_Paris_Inv_Statue_B", -14600, 9750, -90),
    ("Drums_NE", "BP_Paris_Inv_ColumnDrums_A", -12900, 10250, 20),
    ("Drums_W", "BP_Paris_Inv_ColumnDrums_B", -12500, 5700, 0),
    ("Drums_SE", "BP_Paris_Inv_ColumnDrums_B", -14700, 10700, 130),
]
actors = []
for label, bp, x, y, yaw in ROWS:
    if "_Inv_" in bp:
        d = math.hypot(x - CIRCLE[0], y - CIRCLE[1])
        assert d > CIRCLE[2] + 400, (label, d)
    actors.append({"label": "PAR_ARCINV_" + label, "class": "%s%s.%s_C" % (HOME, bp, bp), "at": [x, y, 0], "yaw": yaw, "scale": 1,
                   "ground": True, "props": {}})
json.dump({"package": "ArcInvalides", "prefix": "PAR_ARCINV_", "actors": actors}, open(OUT, "w"), indent=1)
print(len(actors), "actors ->", OUT)
