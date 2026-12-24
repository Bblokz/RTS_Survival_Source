"""No team colour must look the same as before: compares cap/before with the Default pictures of cap/rest.
The Warmup pictures in cap/before repeat three vehicles; their difference is the noise of the capture itself."""
import glob, os
import cv2, numpy as np
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/cap/"
def show(a, b):
    if not os.path.exists(b): print("missing", os.path.relpath(b, W)); return
    x, y = (cv2.imread(f).astype(np.float32) for f in (a, b))
    if x.shape != y.shape: print("size differs", os.path.basename(a), x.shape, y.shape); return
    d = np.abs(x - y).max(-1); print("%-52s mean %.2f  pixels over 24: %.3f %%" % (os.path.basename(a), d.mean(), (d > 24).mean() * 100))
print("Noise: warm-up against default, both before")
for a in sorted(glob.glob(W + "before/Warmup*/*.png")):
    n = os.path.basename(a).split("_", 1)[1]; show(a, W + "before/Default_%s/Default_%s" % (os.path.basename(os.path.dirname(a)).split("_", 1)[1], n))
print("Before against after, no team colour")
for a in sorted(glob.glob(W + "before/Default_*/*.png")): show(a, a.replace("\\", "/").replace("/before/", "/rest/"))
