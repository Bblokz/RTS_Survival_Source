import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vg_geo as G, vg_atlas as A, vg_machines as B
G.reset()
A.build("Machines", B.modules(), 2048, north=0, margin_px=2)
