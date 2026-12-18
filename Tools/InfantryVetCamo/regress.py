"""Regression: repaint the live Mosin and hazmat suits from the 2026-12-16 bakes (Saved/T34RankCamo/inf/parts) with
this tool and compare with the textures that went live. Usage: python regress.py"""
import json, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import camolib as lib
import pepelzvezda as pz
OLD = lib.PROJECT + "/Saved/T34RankCamo/inf/parts"
lib.twcamo.ROOT = OLD
lib.WORK = lib.PROJECT + "/Saved/InfantryVetCamo/regress"
cases = [("RusSoldier", OLD + "/RusSoldier/out/PepelZvezda.png"),
         ("HazmatBackroom", OLD + "/HzBackroom/out/PepelZvezda.png"),
         ("HazmatLightGreen", OLD + "/HzGreenArm/out/PepelZvezda.png")]
ok = True
for name, ref in cases:
    spec = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "specs", name + ".json")))
    png = pz.paint_suit(spec["suit"], [p["part"] for p in spec["parts"]], spec["design"], key="REGRESS")
    a = np.asarray(Image.open(png)).astype(int)
    b = np.asarray(Image.open(ref)).astype(int)
    diff = np.abs(a - b).max(-1)
    bad = int((diff > 2).sum())
    print("%-18s max diff %d, texels > 2: %d" % (name, diff.max(), bad))
    ok &= bad == 0
print("REGRESS", "PASS" if ok else "FAIL")
