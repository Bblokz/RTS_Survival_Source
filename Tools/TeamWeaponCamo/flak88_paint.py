"""Shared helpers for painting Flak 88 veterancy camo drafts in 3D and baking them into the gun's UV layout.

The Flak 88 team weapon borrows the Brummbar hull texture without its own UV layout, so patterns are painted per texel
from the texel's object-space position (flak88_maps.npz from bake_flak88_maps.py) and only texels the gun uses change.
Palette and the D "Rangkeile" look follow the Panzer III rank camo: dark grey and black splinters, red bars, light
chipped edges. The red is one flat colour so the material keys it to team colour; greys have no chroma.
"""
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.spatial import cKDTree

N = 2048
RED = np.array([0.50, 0.075, 0.055])
DARK = np.array([0.17, 0.17, 0.175])
BLACK = np.array([0.075, 0.075, 0.08])
MID = np.array([0.24, 0.24, 0.245])
LIGHT = np.array([0.40, 0.40, 0.405])
CHIP = np.array([0.55, 0.55, 0.54])
WHITE = np.array([0.78, 0.78, 0.76])
GOLD = np.array([0.80, 0.60, 0.20])
SILVER = np.array([0.66, 0.66, 0.64])
ENAMEL = np.array([0.05, 0.05, 0.055])
# Parts in flak88_maps.npz.
BASE, PEDESTAL, CRADLE, BARREL, LEGS = range(5)


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


class Flak88Canvas:
    """The used texels of the atlas as flat arrays (index i = one used texel), painted in 3D, written back to 2D."""

    def __init__(self, folder):
        self.folder = folder
        maps = np.load(os.path.join(folder, "flak88_maps.npz"))
        part = maps["part"]
        self.used = part >= 0
        self.ys, self.xs = np.nonzero(self.used)
        self.part = part[self.ys, self.xs]
        self.pos = maps["pos"][self.ys, self.xs]
        self.nrm = maps["nrm"][self.ys, self.xs]
        # Texels whose sharing triangles sit in different places (not just left/right mirror twins): position-driven
        # marks would show up somewhere else too, so marks skip them.
        self.shared = maps["spread"][self.ys, self.xs] > 0.06
        atlas = np.asarray(Image.open(os.path.join(folder, "Brummbar_Yelow_Camo.png")).convert("RGBA"))
        self.atlas = atlas.astype(np.float32) / 255.0
        luminance = self.atlas[..., :3] @ np.array([0.2126, 0.7152, 0.0722])
        weights = self.used.astype(np.float32)
        blur = ndimage.gaussian_filter(luminance * weights, 3) / np.maximum(ndimage.gaussian_filter(weights, 3), 1e-4)
        # Fine detail of whatever atlas bits the gun samples today (rivets, scratches), kept faint as grime.
        self.detail = np.clip(luminance / np.maximum(blur, 1e-3), 0.75, 1.25)[self.ys, self.xs]
        self.count = len(self.ys)

    # --- 3D pattern helpers ---------------------------------------------------------------------------------------
    def noise(self, cell, seed, octaves=3):
        """Smooth value noise over the texels' 3D positions, 0..1."""
        rng = np.random.default_rng(seed)
        total = np.zeros(self.count, np.float32)
        amplitude, weight = 1.0, 0.0
        for octave in range(octaves):
            size = cell / 2 ** octave
            offset = rng.random(3) * 100
            p = self.pos / size + offset
            base = np.floor(p).astype(np.int64)
            frac = p - base
            fade = frac * frac * (3 - 2 * frac)
            table = rng.random(4096).astype(np.float32)
            layer = np.zeros(self.count, np.float32)
            for corner in range(8):
                bits = np.array([(corner >> axis) & 1 for axis in range(3)])
                c = base + bits
                h = (c[:, 0] * 73856093 ^ c[:, 1] * 19349663 ^ c[:, 2] * 83492791) % 4096
                w = np.prod(np.where(bits, fade, 1 - fade), axis=1)
                layer += table[h] * w
            total += amplitude * layer
            weight += amplitude
            amplitude *= 0.5
        return total / weight

    def voronoi(self, cell, seed, stretch=(1.0, 1.0, 1.0)):
        """3D Voronoi cells about `cell` metres wide: per texel the cell label and the distance to the cell edge."""
        rng = np.random.default_rng(seed)
        low, high = self.pos.min(0) - cell, self.pos.max(0) + cell
        count = int(np.prod((high - low) / cell)) + 8
        sites = low + rng.random((count, 3)) * (high - low)
        scale = np.array(stretch)
        distances, labels = cKDTree(sites / scale).query(self.pos / scale, k=2)
        return labels[:, 0], distances[:, 1] - distances[:, 0]

    @staticmethod
    def choose(labels, probabilities, seed):
        rng = np.random.default_rng(seed)
        return rng.choice(len(probabilities), size=labels.max() + 1, p=probabilities)[labels]

    def stripes(self, direction, period, half_width, phase=0.0):
        """Parallel bands through 3D space, so they wrap over every surface in the same direction."""
        d = np.asarray(direction, np.float64)
        d = d / np.linalg.norm(d)
        t = (self.pos @ d + phase) % period
        return smoothstep(0.01, -0.01, np.abs(t - period / 2) - half_width)

    def chipped_lines(self, edge_distance, width, seed, coverage=0.5):
        line = smoothstep(width, width * 0.4, edge_distance)
        return line * smoothstep(1 - coverage - 0.08, 1 - coverage + 0.08, self.noise(0.4, seed))

    # --- D "Rangkeile" base ---------------------------------------------------------------------------------------
    def rangkeile(self, seed=40, bar_share=0.4, bar_direction=(1.0, 0.35, 1.0), bar_period=0.8, bar_half_width=0.12,
                  splinter_share=0.24):
        """Dark grey plates with black splinters, red diagonal bars on some plates, light chipped plate edges."""
        layer = np.empty((self.count, 3), np.float32)
        layer[:] = DARK
        splinters, _ = self.voronoi(0.28, seed + 3, stretch=(1.6, 1.0, 1.0))
        layer[self.choose(splinters, [1 - splinter_share, splinter_share], seed + 4) == 1] = BLACK
        plates, plate_edge = self.voronoi(0.85, seed + 1)
        barred = self.choose(plates, [1 - bar_share, bar_share], seed + 2) == 1
        bars = self.stripes(bar_direction, bar_period, bar_half_width) * barred
        # ragged paint edges
        bars = smoothstep(0.35, 0.65, bars * 0.8 + self.noise(0.12, seed + 5, 2) * 0.4 - 0.2 + 0.1)
        layer = layer * (1 - bars[:, None]) + RED * bars[:, None]
        lines = self.chipped_lines(plate_edge, 0.035, seed + 6, 0.4)
        return layer * (1 - 0.7 * lines[:, None]) + CHIP * 0.7 * lines[:, None]

    # --- marks ----------------------------------------------------------------------------------------------------
    def stamp(self, layer, image, centre, normal, up, size, max_offset=0.06, min_facing=0.6, allow_shared=False):
        """Projects an RGBA stamp onto the surfaces near `centre` that face `normal`; unshared texels only.

        `up` is the stamp's up direction in 3D; size is the stamp's width and height in metres."""
        normal = np.asarray(normal, np.float64) / np.linalg.norm(normal)
        up = np.asarray(up, np.float64)
        up = up - normal * (up @ normal)
        up /= np.linalg.norm(up)
        right = np.cross(up, normal)
        rel = self.pos - np.asarray(centre)
        u = rel @ right / size + 0.5
        v = 0.5 - rel @ up / size
        facing = self.nrm @ normal
        hit = (u >= 0) & (u < 1) & (v >= 0) & (v < 1) & (np.abs(rel @ normal) < max_offset) & (facing > min_facing)
        if not allow_shared:
            hit &= ~self.shared
        pixels = np.asarray(image.convert("RGBA")).astype(np.float32) / 255.0
        h, w = pixels.shape[:2]
        sample = pixels[np.clip((v[hit] * h).astype(int), 0, h - 1), np.clip((u[hit] * w).astype(int), 0, w - 1)]
        alpha = sample[:, 3:4]
        layer[hit] = layer[hit] * (1 - alpha) + sample[:, :3] * alpha
        return hit.sum()

    def barrel_rings(self, layer, rings, colour, start_x, pitch, width, band=None, allow_shared=True):
        """Kill rings around the barrel ahead of the cradle (the barrel has texels for x 1.4-2.45 m). The barrel's
        faces share its UV strip with offsets, so rings use shared texels too unless told not to."""
        barrel = self.part == BARREL
        if not allow_shared:
            barrel &= ~self.shared
        x = self.pos[:, 0]
        ring = np.zeros(self.count, np.float32)
        for i in range(rings):
            ring = np.maximum(ring, smoothstep(width / 2 + 0.004, width / 2 - 0.004, np.abs(x - (start_x + i * pitch))))
        ring *= barrel
        layer[:] = layer * (1 - ring[:, None]) + colour * ring[:, None]
        if band is not None:
            band_colour, band_start, band_end = band
            b = smoothstep(0.004, -0.004, np.maximum(band_start - x, x - band_end)) * barrel
            layer[:] = layer * (1 - b[:, None]) + band_colour * b[:, None]

    # --- output ---------------------------------------------------------------------------------------------------
    def finish(self, layer, name, wear=0.5, grime=0.35):
        """Shading, grime and wear in 3D, the atlas' fine detail, then bakes into the 2048 texture."""
        z = self.pos[:, 2]
        low = smoothstep(0.9, 0.25, z)                         # dust and soot towards the ground
        under = smoothstep(0.0, -0.8, self.nrm[:, 2])          # undersides darker
        shade = (1 - grime * 0.55 * low) * (1 - 0.3 * under)
        chips = smoothstep(0.74, 0.8, self.noise(0.06, 91, 3)) * wear
        colour = layer * shade[:, None] * (0.6 + 0.4 * self.detail[:, None])
        colour = colour * (1 - chips[:, None]) + CHIP * 0.8 * chips[:, None]
        dust = smoothstep(0.55, 0.85, self.noise(0.5, 92, 3)) * low * grime
        colour = colour * (1 - dust[:, None]) + np.array([0.33, 0.30, 0.26]) * dust[:, None]
        self.colour = np.clip(colour, 0, 1)
        out = self.atlas.copy()
        out[self.ys, self.xs, :3] = self.colour
        # bleed into the gutters so filtering and mips do not pull the atlas in at island edges
        grown = ndimage.binary_dilation(self.used, iterations=4) & ~self.used
        _, (iy, ix) = ndimage.distance_transform_edt(~self.used, return_indices=True)
        out[grown, :3] = out[iy[grown], ix[grown], :3]
        os.makedirs(os.path.join(self.folder, "drafts"), exist_ok=True)
        Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(
            os.path.join(self.folder, "drafts", name + ".png"))
        return self.colour

    def preview(self, colour, yaw_deg=70.0, pitch_deg=-62.0, size=700, team=None):
        """CPU preview: texels splatted at their 3D positions, lit by their normals, seen like the RTS camera."""
        colour = colour.copy()
        if team is not None:
            key = np.abs(colour - RED).sum(1) < 0.25
            colour[key] = np.asarray(team) * (colour[key].sum(1, keepdims=True) / RED.sum())
        yaw, pitch = np.radians(yaw_deg), np.radians(pitch_deg)
        forward = np.array([np.cos(pitch) * np.cos(yaw), np.cos(pitch) * np.sin(yaw), np.sin(pitch)])
        right = np.cross(forward, [0, 0, 1.0])
        right /= np.linalg.norm(right)
        up = np.cross(right, forward)
        centre = (self.pos.min(0) + self.pos.max(0)) / 2
        rel = self.pos - centre
        sx = rel @ right
        sy = rel @ up
        depth = rel @ forward
        scale = size * 0.9 / 8.0
        px = (size / 2 + sx * scale).astype(int)
        py = (size / 2 - sy * scale).astype(int)
        light = np.clip(self.nrm @ -np.array([0.4, -0.3, -0.85]) / np.linalg.norm([0.4, -0.3, -0.85]), 0, 1)
        lit = colour * (0.35 + 0.75 * light[:, None])
        image = np.full((size, size, 3), 0.42, np.float32)
        zbuffer = np.full((size, size), np.inf, np.float32)
        order = np.argsort(-depth)
        for dx in (0, 1):
            for dy in (0, 1):
                x = np.clip(px[order] + dx, 0, size - 1)
                y = np.clip(py[order] + dy, 0, size - 1)
                image[y, x] = lit[order]
        return Image.fromarray((np.clip(image, 0, 1) * 255).astype(np.uint8))


def text_stamp(text, size_px=256, colour=(255, 255, 255, 255), font="impact.ttf", height=0.6):
    from PIL import ImageFont
    image = Image.new("RGBA", (size_px, size_px), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    font_object = ImageFont.truetype(font, int(size_px * height))
    box = draw.textbbox((0, 0), text, font=font_object)
    draw.text(((size_px - (box[2] - box[0])) / 2 - box[0], (size_px - (box[3] - box[1])) / 2 - box[1]), text,
              fill=colour, font=font_object)
    return image


class Flak88Renderer:
    """Software render of the real Flak 88 triangles sampling a baked texture through their UVs (shows leaks where
    UV islands overlap, which the per-texel canvas cannot)."""

    def __init__(self, parts_path):
        dump = np.load(parts_path)
        uvs = dump["uvs"].astype(np.float64)
        unreal_v = 1 - uvs[..., 1]
        # The atlas material samples TankDiffuse at mesh UV x 2 in the top-left quadrant; the rest of the hull
        # material samples other textures (fuel can, antenna), and the wheels have their own material.
        tank = (dump["materials"] == 0) & (uvs[..., 0].mean(1) < 0.5) & (unreal_v.mean(1) < 0.5)
        self.positions = dump["positions"][tank].astype(np.float64)
        self.uvs = np.stack([uvs[tank, :, 0] * 2, 1 - unreal_v[tank] * 2], 2)
        self.normals = dump["normals"][tank].astype(np.float64)
        self.wheels = dump["positions"][~tank].astype(np.float64)
        self.wheel_normals = dump["normals"][~tank].astype(np.float64)

    def render(self, texture, yaw_deg=70.0, pitch_deg=-62.0, size=700, extent=8.0, team=None):
        """texture: HxWx3 float sRGB. team: replaces the keyed red with this colour, like the material's TC key."""
        tex = texture.copy()
        if team is not None:
            key = np.abs(tex - RED).sum(2) < 0.2
            tex[key] = np.asarray(team) * (tex[key].sum(1, keepdims=True) / RED.sum())
        h, w = tex.shape[:2]
        yaw, pitch = np.radians(yaw_deg), np.radians(pitch_deg)
        forward = np.array([np.cos(pitch) * np.cos(yaw), np.cos(pitch) * np.sin(yaw), np.sin(pitch)])
        right = np.cross(forward, [0, 0, 1.0])
        right /= np.linalg.norm(right)
        up = np.cross(right, forward)
        centre = np.array([0.3, 0.0, 1.0])
        scale = size / extent
        sun = -np.array([0.4, -0.3, -0.85])
        sun /= np.linalg.norm(sun)
        image = np.full((size, size, 3), 0.42)
        zbuf = np.full((size, size), np.inf)

        def draw(positions, uvs, normals, flat_colour=None):
            rel = positions - centre
            sx = size / 2 + (rel @ right) * scale
            sy = size / 2 - (rel @ up) * scale
            depth = rel @ forward
            for t in range(len(positions)):
                if normals[t] @ forward > 0.2:     # back faces (loosely: thin parts are two-sided)
                    continue
                ax, bx, cx = sx[t]
                ay, by, cy = sy[t]
                x0, x1 = int(max(min(ax, bx, cx), 0)), int(min(max(ax, bx, cx) + 1, size - 1))
                y0, y1 = int(max(min(ay, by, cy), 0)), int(min(max(ay, by, cy) + 1, size - 1))
                if x1 < x0 or y1 < y0:
                    continue
                den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
                if abs(den) < 1e-9:
                    continue
                ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
                px, py = xs + 0.5, ys + 0.5
                w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den
                w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den
                w2 = 1 - w0 - w1
                inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
                if not inside.any():
                    continue
                z = w0 * depth[t][0] + w1 * depth[t][1] + w2 * depth[t][2]
                yy, xx, zz = ys[inside], xs[inside], z[inside]
                front = zz < zbuf[yy, xx]
                yy, xx, zz = yy[front], xx[front], zz[front]
                if not len(yy):
                    continue
                zbuf[yy, xx] = zz
                light = 0.35 + 0.75 * max(abs(normals[t] @ sun), 0)
                if flat_colour is not None:
                    image[yy, xx] = flat_colour * light
                    continue
                ww = np.stack([w0[inside][front], w1[inside][front], w2[inside][front]], 1)
                uv = ww @ uvs[t]
                tx = np.clip((uv[:, 0] * w).astype(int), 0, w - 1)
                ty = np.clip(((1 - uv[:, 1]) * h).astype(int), 0, h - 1)
                image[yy, xx] = tex[ty, tx] * light

        draw(self.positions, self.uvs, self.normals)
        draw(self.wheels, None, self.wheel_normals, flat_colour=np.array([0.16, 0.16, 0.16]))
        return Image.fromarray((np.clip(image, 0, 1) * 255).astype(np.uint8))


def load_texture(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(np.float32) / 255.0
