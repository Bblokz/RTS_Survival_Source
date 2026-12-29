"""The yard decals from above without Unreal: V:/RR_Velbert/workshop/pics/yard_plan.png, north up, 1 pixel = 8 cm."""
from PIL import Image

import workshop_layout as L

X0, X1, Y0, Y1, S = -12500, -5000, -37500, -23000, 8.0
T = "V:/RR_Velbert/workshop/tex/T_VEL_WS_%s_BCO.png"
sheets = {k: Image.open(T % k) for k in ("Yard", "Print")}
im = Image.new("RGB", (int((Y1 - Y0) / S), int((X1 - X0) / S)), (84, 73, 58))
for n, x, y, yaw, h in L.YARD_DECALS:
    c, src = (L.PRINT_CELLS[n], sheets["Print"]) if n in L.PRINT_CELLS else (L.DECAL_CELLS[n], sheets["Yard"])
    w = src.size[0] // 4
    h = h if isinstance(h, tuple) else (h, h)
    t = src.crop((c % 4 * w, c // 4 * w, c % 4 * w + w, c // 4 * w + w)).resize((int(2 * h[1] / S), int(2 * h[0] / S))).rotate(90 - yaw, expand=True)      # height of the cell runs along the decal's own +Y
    im.paste(t, (int((y - Y0) / S - t.size[0] / 2), int((X1 - x) / S - t.size[1] / 2)), t)
im.save("V:/RR_Velbert/workshop/pics/yard_plan.png")
print(len(L.YARD_DECALS), "decals")
