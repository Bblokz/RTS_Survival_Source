"""street_sheet.py views: camera places for street_shots.sh.  street_sheet.py: the sheet shots/sheet_street_yard.jpg from its pictures, and sheet_street_yard_close.jpg (the middle of the normal ones)."""
import json, sys
D = "D:/UE5Projects/RTS_Survival/Saved/"; new = json.load(open(D + "Paris/living2/placed2.json"))["placed"]; old = [tuple(p["at"][:2]) for p in json.load(open(D + "Paris/living2/placed2_round7.json"))["placed"] if p["kind"] in ("LampCluster", "LiveCable")]
moved = [p for p in new if p["kind"] in ("LampCluster", "LiveCable") and all(abs(p["at"][0] - x) + abs(p["at"][1] - y) > 20 for x, y in old)]
# the pigeons over the still empty Soviet base (two places on their path) and the pieces that left its building ground, 26 Dec 04:06
for n, x, y in (("FlockPigeons_07 north half", 8350, -28000), ("FlockPigeons_07 south half", 8350, -29600)): moved.append(dict(label="PAR_LIV2_" + n, why="Harvest base", kind="view", at=[x, y, 0]))
moved += [p for p in new if p["label"][9:] in ("QuarantineFlag_02", "Searchlight_00", "Searchlight_01", "PennantLine_03") or p["kind"] == "Parachute" and "west" in p["why"]]
if "views" in sys.argv: print(";".join("%d,%d,%d,-70,-90" % (p["at"][0], p["at"][1] + 1000, p["at"][2] + 2819) for p in moved)); sys.exit()
from PIL import Image, ImageDraw
W = Image.new("RGB", (4 * 640, ((len(moved) * 2 - 1) // 4 + 1) * 360)); C = Image.new("RGB", (4 * 480, ((len(moved) - 1) // 4 + 1) * 450)); n = 0
for v, p in enumerate(moved):
    for q in ("normal", "lowest"):
        full = Image.open(D + "Paris/living2/shots/street/%s_%d.png" % (q, v)).convert("RGB"); i = full.resize((640, 360), 3); text = "%s %s | %s" % (p["label"][9:], p["why"], q)
        ImageDraw.Draw(i).text((5, 5), text, fill=(255, 255, 0)); W.paste(i, (n % 4 * 640, n // 4 * 360)); n += 1
        if q == "normal": i = full.crop((620, 225, 980, 563)).resize((480, 450), 3); ImageDraw.Draw(i).text((5, 5), text, fill=(255, 255, 0)); C.paste(i, (v % 4 * 480, v // 4 * 450))
W.save(D + "Paris/living2/shots/sheet_street_yard.jpg", quality=90); C.save(D + "Paris/living2/shots/sheet_street_yard_close.jpg", quality=92); print("sheet", W.size)
