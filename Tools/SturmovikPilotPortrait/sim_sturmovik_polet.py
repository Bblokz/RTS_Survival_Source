"""CPU port of sturmovik_polet.hlsl for checks and a preview GIF (before or without Unreal).
python sim_sturmovik_polet.py [size_h=540]
Checks: everything off == the Blender beauty render; with the propeller shadow off the pilot's pixels never change.
Writes sim_strip.png, sim_talk.gif and sim_talk_1to1.gif (176 x 232) into CommanderPortraits/Renders/Sturmovik/Passes."""
import json
import math
import sys

import numpy as np
from PIL import Image

R = "D:/UE5Projects/RTS_Survival/CommanderPortraits/Renders/Sturmovik/Passes/"
HQ = int(sys.argv[1]) if len(sys.argv) > 1 else 540


def lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def enc(c):
    c = np.maximum(c, 0.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def load(name, mode, srgb=True):
    a = np.asarray(Image.open(R + name).convert(mode)).astype(np.float32) / 255.0
    if srgb:
        a = a.copy()
        a[..., :3] = lin(a[..., :3])
    return a


FG = load("SturmovikPilot_FG.png", "RGBA")
OFF = load("SturmovikPilot_SunOff.png", "RGBA")
SKY = load("SturmovikPilot_Sky.png", "RGB")
MASK = load("SturmovikPilot_Mask.png", "RGB", srgb=False)
AN = json.load(open(R + "Sturmovik_anchors.json"))
H0, W0 = FG.shape[:2]
ASPECT = W0 / H0
HUB = (-0.35, -0.25)


def sample(img, u, v):
    """Bilinear sample with clamp, u/v arrays in 0..1."""
    h, w = img.shape[:2]
    x = np.clip(u * w - 0.5, 0, w - 1.001)
    y = np.clip(v * h - 0.5, 0, h - 1.001)
    x0, y0 = x.astype(int), y.astype(int)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    a, b = img[y0, x0], img[y0, x0 + 1]
    c, d = img[y0 + 1, x0], img[y0 + 1, x0 + 1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def h11(n):
    return (np.sin(n * 12.9898) * 43758.5453) % 1.0


def noise1(x):
    i = math.floor(x)
    f = x - i
    f = f * f * (3 - 2 * f)
    return h11(i) * (1 - f) + h11(i + 1) * f


def env(t):
    s = max(0.0, min(1.0, math.sin(t * 2 * math.pi * 3.3 + 1.7 * math.sin(t * 1.3)) * 0.5 + 0.5)) ** 1.5
    s = 0.35 + 0.65 * s
    wd = math.sin(t * 3.2) + 0.6 * math.sin(t * 1.376 + 1.0) + 0.3 * math.sin(t * 5.824 + 2.0)
    g = max(0.0, min(1.0, (wd + 1.05) / 0.45))
    g = g * g * (3 - 2 * g)
    return 0.05 + 0.95 * s * g


def frame(t, hq=HQ, voice=1.0, tremor=1.0, prop=1.0, flow=1.0):
    wq = int(round(hq * ASPECT))
    v, u = np.mgrid[0:hq, 0:wq].astype(np.float32)
    u, v = (u + 0.5) / wq, (v + 0.5) / hq
    px, py = u * ASPECT, v
    e = 0.5 * env(t) + 0.3 * env(t - 0.06) + 0.2 * env(t - 0.13)
    rev = 0.35 + (e - 0.35) * voice
    tx = (noise1(t * 41.0) - 0.5) * (0.0018 + 0.0033 * rev) + math.sin(t * 7.3 + 0.5 * math.sin(t * 1.1)) * (0.00045 + 0.00075 * rev)
    ty = (noise1(t * 57.0 + 9.0) - 0.5) * (0.0018 + 0.0033 * rev) + math.sin(t * 5.2 + 1.0) * (0.00045 + 0.00075 * rev)
    tx, ty = tx * tremor, ty * tremor
    hold = sample(MASK, u, v)[..., 0]
    qx, qy = px - tx * (1 - hold), py - ty * (1 - hold)
    uq = qx / ASPECT
    fg = sample(FG, uq, qy)
    off = sample(OFF, uq, qy)[..., :3]
    vx, vy = AN["vanish"]
    sky = np.zeros(fg.shape[:2] + (3,), np.float32)
    for k in range(2):
        f = (t / 2.4 + 0.5 * k) % 1.0
        w = 1 - abs(2 * f - 1)
        s = math.exp(0.6 * flow * f)
        su, sv = vx + (uq - vx) * s, vy + (qy - vy) * s
        sky += w * sample(SKY, 0.5 + (su - 0.5) * 0.5, 0.5 + (sv - 0.5) * 0.5)
    col = fg[..., :3] + (1 - fg[..., 3:4]) * sky
    dx, dy = px - HUB[0], py - HUB[1]
    ang = np.arctan2(dy, dx)
    spin = t * 2 * math.pi * 0.55 + 2.0 * math.sin(t * 0.6) + 0.5 * rev
    blade = np.cos(3 * (ang - spin))
    band = np.clip((blade - 0.72) / 0.21, 0, 1)
    band = (band * band * (3 - 2 * band) * (0.75 + 0.25 * rev) * prop)[..., None]
    sun = np.maximum(fg[..., :3] - off, 0)
    col = col - band * (0.9 * sun + 0.25 * fg[..., :3])
    return np.maximum(col, 0), hold


def to8(c):
    return (enc(c) * 255 + 0.5).clip(0, 255).astype(np.uint8)


if __name__ == "__main__":
    beauty = np.asarray(Image.open(R + "../Sturmovik_B.png").convert("RGB")).astype(np.float32)
    still, hold = frame(0.0, hq=H0, tremor=0, prop=0, flow=0)
    d = np.abs(to8(still).astype(np.float32) - beauty)
    print("STILL vs beauty mean %.2f p99 %.1f" % (d.mean(), np.percentile(d, 99)))
    pilot = sample(MASK, *np.meshgrid((np.arange(W0) + 0.5) / W0, (np.arange(H0) + 0.5) / H0))[..., 1] > 0.5
    ts = [round(0.1 * i, 2) for i in range(40)]
    geo = [to8(frame(t, hq=H0, prop=0)[0]).astype(np.float32) for t in ts[:12]]
    dif = [np.abs(geo[i + 1] - geo[i]).mean(-1) for i in range(len(geo) - 1)]
    print("PROP OFF pilot change mean %.4f max %.1f | frame change mean %.3f" % (
        np.mean([x[pilot].mean() for x in dif]), max(x[pilot].max() for x in dif), np.mean([x.mean() for x in dif])))
    frames = [to8(frame(t)[0]) for t in ts]
    Image.fromarray(np.concatenate(frames[:6], 1)).save(R + "sim_strip.png")
    ims = [Image.fromarray(f) for f in frames]
    ims[0].save(R + "sim_talk.gif", save_all=True, append_images=ims[1:], duration=100, loop=0)
    small = [im.resize((176, 232), Image.LANCZOS) for im in ims]
    small[0].save(R + "sim_talk_1to1.gif", save_all=True, append_images=small[1:], duration=100, loop=0)
    print("SIM done", len(frames))
