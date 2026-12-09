"""RenderingLibrary.export_texture2d (used by export_mesh_icon_sources.py because TextureExporterPNG asserts on some
sources) writes Radiance HDR data, linearised for sRGB textures, even under a .png name. This rewrites every such file
in Saved/MeshIconsPBR/src as a real 8-bit PNG (sRGB re-encoded when the texture is sRGB, per manifest.json), at most
2048 px, so Blender and PIL read them like the other exports. Usage: python convert_hdr_textures.py"""
import glob, json, os
import cv2
import numpy as np

SRC = "D:/UE5Projects/RTS_Survival/Saved/MeshIconsPBR/src"
MAX = 2048


def srgb_encode(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.power(x, 1 / 2.4) - 0.055)


cache = {}
for man_path in glob.glob(os.path.join(SRC, "*", "manifest.json")):
    folder = os.path.dirname(man_path)
    man = json.load(open(man_path))
    srgb = {}
    for slot in man["slots"]:
        for t in slot["textures"].values():
            if t.get("file"):
                srgb[t["file"]] = t["srgb"]
    for fn in glob.glob(os.path.join(folder, "*.png")):
        with open(fn, "rb") as h:
            if not h.read(10).startswith(b"#?RADIANCE"):
                continue
        name = os.path.basename(fn)
        if name not in cache:
            img = cv2.imread(fn, cv2.IMREAD_UNCHANGED).astype(np.float32)
            if max(img.shape[:2]) > MAX:
                img = cv2.resize(img, (MAX, MAX * img.shape[0] // img.shape[1]), interpolation=cv2.INTER_AREA)
            enc = srgb_encode(img) if srgb.get(name, True) else np.clip(img, 0, 1)
            cache[name] = (enc * 255.0 + 0.5).astype(np.uint8)
        cv2.imwrite(fn, cache[name])
        print("png", os.path.relpath(fn, SRC), cache[name].shape, "srgb" if srgb.get(name, True) else "linear")
