"""Writes the arrays of build_egg.py as half float EXR and reads them back."""
import os
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"
import cv2, numpy as np
O = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/egg/"
for name, file, most in (("offset", "T_PD_Egg_Offset", 0.15), ("normal", "T_PD_Egg_Normal", 0.001)):
    a = np.load(O + name + ".npy"); p = O + file + ".exr"
    assert cv2.imwrite(p, a[..., [2, 1, 0, 3]], [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF])
    b = cv2.imread(p, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]]; far = np.abs(a - b).max((0, 1)); print("TEXTURE", file, b.shape, "error", far); assert far.max() < most
