"""Avenue atlas for Paris: Berlin's M_A without the tram rails. The rail strip gets the setts of D_A at the same stone size.
Reads the Berlin atlas PNGs, writes Saved/Paris/terrain/texsrc/T_ParisRoad_M_A_{BC,N,M}.png."""
import numpy as np
from PIL import Image
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRoads/Concepts/atlas/T_BerlinRoad_%s_%s.png"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/texsrc/"
HALF_M, D_M, D_D = 3.24, 14.0, 8.4                          # half of the rail strip, half atlas widths of M_A and D_A (metres)
for suf in ("BC", "N", "M"):
    road, side = Image.open(SRC % ("M_A", suf)), Image.open(SRC % ("D_A", suf)).convert(Image.open(SRC % ("M_A", suf)).mode)
    w, h = road.size
    a, b = round(w * (0.5 - HALF_M / (2 * D_M))), round(w * (0.5 + HALF_M / (2 * D_M)))
    sa, sb = side.size[0] * (0.5 - HALF_M / (2 * D_D)), side.size[0] * (0.5 + HALF_M / (2 * D_D))
    strip = side.resize((b - a, h), Image.LANCZOS, box=(sa, 0, sb, side.size[1]))
    if suf == "BC":                                         # the strip as dark as the strip it replaces
        px, old = np.asarray(strip.convert("RGB")).astype(float), np.asarray(road.convert("RGB")).astype(float)[:, a:b]
        strip = Image.fromarray(np.clip(px * (old.mean() / px.mean()), 0, 255).astype(np.uint8)).convert(road.mode)
    out = road.copy()
    out.paste(strip, (a, 0))
    out.save(OUT + "T_ParisRoad_M_A_%s.png" % suf)
    print(suf, road.mode, (a, b))
