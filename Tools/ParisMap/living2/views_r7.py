"""views_r7.py   the camera list for the shared graphics turn with paris-atmosphere (Saved/Paris/atmo/new/more_views.txt): the player's camera over every moved piece, the flocks and the river,
and from close by the five places the check for things in the air had doubts about."""
import json, math, os
R = "D:/UE5Projects/RTS_Survival/Saved/Paris/"
now = {p["label"][9:]: p["at"] for p in json.load(open(R + "living2/placed2.json"))["placed"]}
old = {p["label"][9:]: p["at"] for p in json.load(open(R + "living2/logs/placed2_of_the_saved_map.json"))["placed"]}
air = {r["label"]: r for r in json.load(open(R + "living2/air_after_load.json"))}
moved = [n for n in now if n not in old or math.dist(now[n][:2], old[n][:2]) > 30]
VIEWS = [("kleber", ("FieldPost_01", "StopBell_01", "LiveCable_02", "QuarantineFlag_04"), 4200), ("chaillot", ("Curtain_05", "Curtain_06"), 3400), ("parachute", ("Parachute_01",), 3000), ("lamps", ("LampCluster_04",), 3000), ("harvestgate", ("FieldPost_02",), 3000),
         ("cable", ("LiveCable_03",), 3000), ("etoilepigeons", ("PigeonsGround_02",), 3000), ("champsdemars_stork", ("PigeonsGround_06", "FlockStork_00"), 3600), ("base2curtains", ("Curtain_01", "Curtain_02"), 4200), ("birhakeim", ("Curtain_08",), 3000), ("champscurtain", ("Curtain_13",), 3000),
         ("quaycurtain", ("Curtain_17",), 3000), ("towercurtain", ("Curtain_19", "Curtain_16"), 4200), ("flock_pigeons", ("FlockPigeons_05",), 4200), ("flock_river", ("FlockRiver_00",), 4600), ("river_overview", ("FlockRiver_00", "FlockRiver_01"), 9000)]
CLOSE = [("bubbles0", "PAR_LIVING_SludgeBubbles_00", 700, 25), ("bubbles2", "PAR_LIVING_SludgeBubbles_02", 700, 25), ("bubbles3", "PAR_LIVING_SludgeBubbles_03", 700, 25), ("tarp3", "PAR_LIV2_BigTarp_03", 1100, 20), ("banner3", "PAR_LIV2_WallBanner_03", 900, 12)]
cams, names = [], []
for name, on, arm in VIEWS:
    x, y = (sum(now[k][i] for k in on) / len(on) for i in (0, 1)); z = 0.0 if name.startswith(("flock", "river", "champsdemars")) else sum(now[k][2] for k in on) / len(on)
    cams.append("%d,%d,%d,-70,-90" % (x, y + arm * math.cos(math.radians(70)), z + arm * math.sin(math.radians(70)))); names.append("liv_" + name)
for name, label, arm, down in CLOSE:                       # in front of the piece, a little to its side, looking back at it
    (x, y, z), yaw = air[label]["at"], (air[label]["yaw"] + 25.0 if "Bubbles" not in label else 90.0); a, b = math.radians(yaw), math.radians(down); z -= 0 if "Bubbles" in label else 150
    cams.append("%d,%d,%d,%d,%d" % (x + arm * math.cos(b) * math.cos(a), y + arm * math.cos(b) * math.sin(a), z + arm * math.sin(b), -down, (yaw + 180.0 + 180.0) % 360.0 - 180.0)); names.append("liv_close_" + name)
seen = {k for _n, on, _a in VIEWS for k in on}
print("moved", len(moved), "without a view:", [m for m in moved if m not in seen])
os.makedirs(R + "atmo/new", exist_ok=True); open(R + "atmo/new/more_views.txt", "w", newline="\n").write(";".join(cams) + "\n" + " ".join(names) + "\n"); print(len(cams), "views written")
