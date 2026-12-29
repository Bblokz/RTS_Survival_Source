import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vg_geo as G, vg_atlas as A, vg_tower as B
G.reset()
A.build("Tower", B.modules(), 2048, north=-10, margin_px=2)
