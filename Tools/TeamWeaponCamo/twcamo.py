"""Shared toolkit for painting team weapon veterancy camos in 3D and baking them into each gun's real UV layout.

Generalised from the Flak 88 work (flak88_paint.py, make_flak88_f2_final.py). Per weapon, a folder
Saved/TeamWeaponCamo/weapons/<Weapon>/ holds:
  weapon.json  mesh, camo material slot ids, UV transform into the camo texture, camo texture png
  tris.npz     every camo triangle: positions (m, Unreal axes: X forward, Y right, Z up), texture UVs per corner
               (texture space, v DOWN: row = v * N), normals, strongest bone per corner (-1 unknown)
  other.npz    the rest of the mesh (wheels, other materials), for the renderer only
  maps.npz     per texel: used, position, normal, sharing spread (written by bake())

Facts learned on the Flak 88 that hold for every gun here:
  * UVs must come from Unreal (inventory_team_weapons.py); an FBX round trip gave a different layout.
  * MM_Ger_PostApoTank_NoBlend is an atlas material: TankDiffuse covers the mesh's top-left UV quadrant at UV x 2.
  * UV islands overlap heavily, so a mark painted for one spot can show on other surfaces. Every mark must pass
    leak_report() (area-weighted, m2) and leaky texels are masked with texels_seen_outside().
  * The team colour key is one flat red (RED); keep other colours away from it (gold, silver, greys are safe).
"""
import json
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.spatial import cKDTree

ROOT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons"
N = 2048
# Panzer III "Rangkeile" palette (sRGB). RED is the team colour key: the material swaps it for the player's colour.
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


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def folder(weapon):
    return os.path.join(ROOT, weapon)


def load_config(weapon):
    with open(os.path.join(folder(weapon), "weapon.json")) as handle:
        return json.load(handle)


def load_texture(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(np.float32) / 255.0


# --- preparation (done by the integrator once per weapon) ---------------------------------------------------------
def read_obj(path):
    positions, uvs, faces = [], [], []
    for line in open(path):
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "v":
            positions.append([float(x) for x in parts[1:4]])
        elif parts[0] == "vt":
            uvs.append([float(x) for x in parts[1:3]])
        elif parts[0] == "f":
            faces.append([[int(i) - 1 for i in corner.split("/")] for corner in parts[1:4]])
    return np.array(positions) / 100.0, np.array(uvs), np.array(faces)


def prepare(weapon):
    """weapon.json -> tris.npz/other.npz. Config keys: mesh_obj, camo_slots (material ids), uv_region [u0, v0, u1, v1]
    of mesh UV (Unreal, v down) that samples the camo texture, uv_scale (texture UV = (uv - region origin) * scale)."""
    config = load_config(weapon)
    positions, uvs, faces = read_obj(config["mesh_obj"])
    base = os.path.splitext(config["mesh_obj"])[0]
    materials = np.loadtxt(base + ".mat", dtype=int, ndmin=1) if os.path.exists(base + ".mat") \
        else np.zeros(len(faces), int)
    bones = np.loadtxt(base + ".bone", dtype=int, ndmin=1) if os.path.exists(base + ".bone") else None
    tri_positions = positions[faces[:, :, 0]]
    tri_uvs = uvs[faces[:, :, 1]]
    normals = np.cross(tri_positions[:, 1] - tri_positions[:, 0], tri_positions[:, 2] - tri_positions[:, 0])
    normals /= np.linalg.norm(normals, axis=1, keepdims=True) + 1e-12
    u0, v0, u1, v1 = config.get("uv_region", [0, 0, 1, 1])
    centre = tri_uvs.mean(1)
    in_region = (centre[:, 0] >= u0) & (centre[:, 0] < u1) & (centre[:, 1] >= v0) & (centre[:, 1] < v1)
    camo = np.isin(materials, config["camo_slots"]) & in_region
    scale = np.asarray(config.get("uv_scale", [1, 1]), np.float64)
    texture_uvs = (tri_uvs - np.array([u0, v0])) * scale
    tri_bones = bones[faces[:, :, 0]] if bones is not None else np.full(faces.shape[:2], -1)
    np.savez_compressed(os.path.join(folder(weapon), "tris.npz"), positions=tri_positions[camo],
                        uvs=texture_uvs[camo], normals=normals[camo], bones=tri_bones[camo],
                        index=np.flatnonzero(camo), materials=materials[camo])
    np.savez_compressed(os.path.join(folder(weapon), "other.npz"), positions=tri_positions[~camo],
                        normals=normals[~camo])
    print(f"{weapon}: {camo.sum()} camo triangles of {len(faces)}")


def bake(weapon):
    """Rasterises the camo triangles into the texture: per texel position/normal of the biggest triangle using it, and
    how far apart (m) the triangles sharing it are (spread)."""
    tris = np.load(os.path.join(folder(weapon), "tris.npz"))
    positions, uvs, normals = tris["positions"], tris["uvs"], tris["normals"]
    used = np.zeros((N, N), bool)
    pos = np.zeros((N, N, 3), np.float32)
    nrm = np.zeros((N, N, 3), np.float32)
    best_area = np.zeros((N, N), np.float32)
    low = np.full((N, N, 3), np.inf, np.float32)
    high = np.full((N, N, 3), -np.inf, np.float32)
    for index in range(len(positions)):
        ys, xs, weights = _raster(uvs[index] * N)
        if ys is None:
            continue
        p = positions[index]
        points = weights @ p
        mirrored = points.copy()
        mirrored[:, 1] = np.abs(mirrored[:, 1])
        low[ys, xs] = np.minimum(low[ys, xs], mirrored)
        high[ys, xs] = np.maximum(high[ys, xs], mirrored)
        used[ys, xs] = True
        area = np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5
        take = area > best_area[ys, xs]
        pos[ys[take], xs[take]] = points[take]
        nrm[ys[take], xs[take]] = normals[index]
        best_area[ys[take], xs[take]] = area
    spread = np.where(used[..., None], high - low, 0).max(2).astype(np.float32)
    np.savez_compressed(os.path.join(folder(weapon), "maps.npz"), used=used, pos=pos, nrm=nrm, spread=spread)
    print(f"{weapon}: used {used.mean():.3f} of the texture, shared (spread>6cm) {(spread > 0.06).sum()} texels")


def _raster(uv):
    x0, y0 = np.floor(uv.min(0)).astype(int)
    x1, y1 = np.ceil(uv.max(0)).astype(int)
    x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, N - 1), min(y1, N - 1)
    if x1 < x0 or y1 < y0:
        return None, None, None
    ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
    px, py = xs + 0.5, ys + 0.5
    (ax, ay), (bx, by), (cx, cy) = uv
    den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
    if abs(den) < 1e-9:
        return None, None, None
    w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den
    w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den
    w2 = 1 - w0 - w1
    margin = -0.5 / max(np.sqrt(abs(den)), 1.0)
    inside = (w0 >= margin) & (w1 >= margin) & (w2 >= margin)
    if not inside.any():
        return None, None, None
    return ys[inside], xs[inside], np.stack([w0[inside], w1[inside], w2[inside]], 1)


# --- painting -----------------------------------------------------------------------------------------------------
class Canvas:
    """The used texels of one weapon's camo texture as flat arrays (index i = one texel), painted in 3D."""

    def __init__(self, weapon):
        self.weapon = weapon
        self.folder = folder(weapon)
        self.config = load_config(weapon)
        maps = np.load(os.path.join(self.folder, "maps.npz"))
        self.used = maps["used"]
        self.ys, self.xs = np.nonzero(self.used)
        self.pos = maps["pos"][self.ys, self.xs].astype(np.float64)
        self.nrm = maps["nrm"][self.ys, self.xs].astype(np.float64)
        self.shared = maps["spread"][self.ys, self.xs] > 0.06
        self.count = len(self.ys)
        atlas = np.asarray(Image.open(self.config["texture_png"]).convert("RGBA").resize((N, N)))
        self.atlas = atlas.astype(np.float32) / 255.0
        luminance = self.atlas[..., :3] @ np.array([0.2126, 0.7152, 0.0722])
        weights = self.used.astype(np.float32)
        blur = ndimage.gaussian_filter(luminance * weights, 3) / np.maximum(ndimage.gaussian_filter(weights, 3), 1e-4)
        # fine detail of what the gun samples today (rivets, scratches), kept faint as grime
        self.detail = np.clip(luminance / np.maximum(blur, 1e-3), 0.75, 1.25)[self.ys, self.xs]
        self.texel_index = np.full((N, N), -1, np.int64)
        self.texel_index[self.ys, self.xs] = np.arange(self.count)

    def noise(self, cell, seed, octaves=3):
        rng = np.random.default_rng(seed)
        total = np.zeros(self.count, np.float32)
        amplitude, weight = 1.0, 0.0
        for octave in range(octaves):
            size = cell / 2 ** octave
            p = self.pos / size + rng.random(3) * 100
            base = np.floor(p).astype(np.int64)
            frac = p - base
            fade = frac * frac * (3 - 2 * frac)
            table = rng.random(4096).astype(np.float32)
            layer = np.zeros(self.count, np.float32)
            for corner in range(8):
                bits = np.array([(corner >> axis) & 1 for axis in range(3)])
                c = base + bits
                h = (c[:, 0] * 73856093 ^ c[:, 1] * 19349663 ^ c[:, 2] * 83492791) % 4096
                layer += table[h] * np.prod(np.where(bits, fade, 1 - fade), axis=1)
            total += amplitude * layer
            weight += amplitude
            amplitude *= 0.5
        return total / weight

    def voronoi(self, cell, seed, stretch=(1.0, 1.0, 1.0)):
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
        d = np.asarray(direction, np.float64)
        d = d / np.linalg.norm(d)
        t = (self.pos @ d + phase) % period
        return smoothstep(0.01, -0.01, np.abs(t - period / 2) - half_width)

    def rangkeile(self, seed=40, bar_share=0.4, bar_direction=(1.0, 0.35, 1.0), bar_period=0.8, bar_half_width=0.12,
                  splinter_share=0.24, scale=1.0):
        """The Panzer III D look: dark grey plates, black splinters, red (team colour) diagonal bars on some plates,
        light chipped plate edges. scale shrinks the pattern for small guns (0.6 for a Pak 38)."""
        layer = np.empty((self.count, 3), np.float32)
        layer[:] = DARK
        splinters, _ = self.voronoi(0.28 * scale, seed + 3, stretch=(1.6, 1.0, 1.0))
        layer[self.choose(splinters, [1 - splinter_share, splinter_share], seed + 4) == 1] = BLACK
        plates, plate_edge = self.voronoi(0.85 * scale, seed + 1)
        barred = self.choose(plates, [1 - bar_share, bar_share], seed + 2) == 1
        bars = self.stripes(bar_direction, bar_period * scale, bar_half_width * scale) * barred
        bars = smoothstep(0.35, 0.65, bars * 0.8 + self.noise(0.12 * scale, seed + 5, 2) * 0.4 - 0.1)
        layer = layer * (1 - bars[:, None]) + RED * bars[:, None]
        line = smoothstep(0.035 * scale, 0.014 * scale, plate_edge)
        lines = line * smoothstep(0.52, 0.68, self.noise(0.4 * scale, seed + 6))
        return layer * (1 - 0.7 * lines[:, None]) + CHIP * 0.7 * lines[:, None]

    def stamp(self, layer, image, centre, normal, up, size, max_offset=0.06, min_facing=0.6, mask=None):
        """Projects an RGBA image onto texels near `centre` facing `normal` (up = image up in 3D, size in m).
        mask: texels allowed to change (pass ~texels_seen_outside(...) to keep the mark from leaking).
        Returns a boolean array of the texels changed."""
        normal = np.asarray(normal, np.float64) / np.linalg.norm(normal)
        up = np.asarray(up, np.float64)
        up = up - normal * (up @ normal)
        up /= np.linalg.norm(up)
        right = np.cross(up, normal)
        rel = self.pos - np.asarray(centre)
        u = rel @ right / size + 0.5
        v = 0.5 - rel @ up / size
        hit = (u >= 0) & (u < 1) & (v >= 0) & (v < 1) & (np.abs(rel @ normal) < max_offset) & \
              (self.nrm @ normal > min_facing)
        if mask is not None:
            hit &= mask
        pixels = np.asarray(image.convert("RGBA")).astype(np.float32) / 255.0
        h, w = pixels.shape[:2]
        sample = pixels[np.clip((v[hit] * h).astype(int), 0, h - 1), np.clip((u[hit] * w).astype(int), 0, w - 1)]
        alpha = sample[:, 3:4]
        layer[hit] = layer[hit] * (1 - alpha) + sample[:, :3] * alpha
        changed = np.zeros(self.count, bool)
        changed[np.flatnonzero(hit)[alpha[:, 0] > 0.02]] = True
        return changed

    def ring(self, layer, colour, axis_point, axis_direction, radius, at, width, mask=None):
        """A band round a cylinder (barrel): texels within `radius` m of the axis whose distance along the axis from
        axis_point is within width/2 of `at`. Returns the texels changed."""
        d = np.asarray(axis_direction, np.float64)
        d /= np.linalg.norm(d)
        rel = self.pos - np.asarray(axis_point)
        along = rel @ d
        off_axis = np.linalg.norm(rel - np.outer(along, d), axis=1)
        band = smoothstep(width / 2 + 0.004, width / 2 - 0.004, np.abs(along - at)) * (off_axis < radius)
        if mask is not None:
            band = band * mask
        layer[:] = layer * (1 - band[:, None]) + np.asarray(colour) * band[:, None]
        return band > 0.02

    # --- leak checking --------------------------------------------------------------------------------------------
    def sample_mesh(self, density=24):
        """Every camo triangle on a barycentric grid: points (m), the texel each samples (-1 none), area per sample."""
        if getattr(self, "_samples", None) is not None:
            return self._samples
        tris = np.load(os.path.join(self.folder, "tris.npz"))
        grid = np.linspace(0, 1, density)
        weights = np.array([(a, b, 1 - a - b) for a in grid for b in grid if a + b <= 1])
        points, ids, areas = [], [], []
        for p, uv in zip(tris["positions"], tris["uvs"]):
            texels = np.clip((weights @ uv * N).astype(int), 0, N - 1)
            points.append(weights @ p)
            ids.append(self.texel_index[texels[:, 1], texels[:, 0]])
            areas.append(np.full(len(weights), np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5 / len(weights)))
        self._samples = (np.concatenate(points), np.concatenate(ids), np.concatenate(areas))
        return self._samples

    def texels_seen_outside(self, intended):
        """Texels that some surface outside `intended` (a function of points -> bool) also samples."""
        points, ids, _ = self.sample_mesh()
        outside = (ids >= 0) & ~intended(points)
        seen = np.zeros(self.count, bool)
        seen[ids[outside]] = True
        return seen

    def where_shown(self, mask):
        """Area (m2) on which texels in `mask` show, grouped in 0.3 m cells: [(area, cell centre)], biggest first."""
        points, ids, areas = self.sample_mesh()
        on = (ids >= 0) & mask[np.maximum(ids, 0)]
        if not on.any():
            return []
        cells, inverse = np.unique(np.round(points[on] / 0.3) * 0.3, axis=0, return_inverse=True)
        totals = np.bincount(inverse.ravel(), areas[on])
        return [(float(totals[i]), np.round(cells[i], 1).tolist()) for i in np.argsort(-totals)]

    def leak_report(self, marks):
        """marks: {name: (texel mask, intended(points) -> bool)}. Prints shown and stray area; returns True when every
        mark has under 5 % of its area outside its intended spot."""
        points, ids, areas = self.sample_mesh()
        ok = True
        for name, (mask, intended) in marks.items():
            on = (ids >= 0) & mask[np.maximum(ids, 0)]
            stray = on & ~intended(points)
            shown, lost = areas[on].sum(), areas[stray].sum()
            print(f"leak {name}: shows on {shown:.3f} m2, {lost:.3f} m2 outside its spot")
            if lost > 0.05 * max(shown, 1e-9):
                ok = False
                cells, inverse = np.unique(np.round(points[stray] / 0.3) * 0.3, axis=0, return_inverse=True)
                totals = np.bincount(inverse.ravel(), areas[stray])
                for i in np.argsort(-totals)[:8]:
                    print(f"   stray {totals[i]:.4f} m2 near {np.round(cells[i], 1).tolist()}")
        return ok

    # --- output ---------------------------------------------------------------------------------------------------
    def finish(self, layer, name, wear=0.5, grime=0.35, ground_z=0.0):
        """Shading, grime and wear in 3D plus the old texture's fine detail; writes <weapon>/out/<name>.png (2048,
        the original texture everywhere the gun does not sample)."""
        z = self.pos[:, 2] - ground_z
        low = smoothstep(0.9, 0.25, z)
        under = smoothstep(0.0, -0.8, self.nrm[:, 2])
        shade = (1 - grime * 0.55 * low) * (1 - 0.3 * under)
        chips = smoothstep(0.74, 0.8, self.noise(0.06, 91, 3)) * wear
        colour = layer * shade[:, None] * (0.6 + 0.4 * self.detail[:, None])
        colour = colour * (1 - chips[:, None]) + CHIP * 0.8 * chips[:, None]
        dust = smoothstep(0.55, 0.85, self.noise(0.5, 92, 3)) * low * grime
        colour = colour * (1 - dust[:, None]) + np.array([0.33, 0.30, 0.26]) * dust[:, None]
        out = self.atlas.copy()
        out[self.ys, self.xs, :3] = np.clip(colour, 0, 1)
        grown = ndimage.binary_dilation(self.used, iterations=4) & ~self.used
        _, (iy, ix) = ndimage.distance_transform_edt(~self.used, return_indices=True)
        out[grown, :3] = out[iy[grown], ix[grown], :3]
        os.makedirs(os.path.join(self.folder, "out"), exist_ok=True)
        path = os.path.join(self.folder, "out", name + ".png")
        Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(path)
        return path


# --- stamps -------------------------------------------------------------------------------------------------------
def rgba(colour, alpha=255):
    return tuple(int(c * 255 + 0.5) for c in colour) + (alpha,)


def cross_pattee(draw, cx, cy, radius, centre_half, tip_half, fill):
    c = np.array([cx, cy])
    for arm in range(4):
        a = np.radians(arm * 90)
        d = np.array([np.cos(a), -np.sin(a)])
        side = np.array([-d[1], d[0]])
        mid = c + d * radius * 0.45
        mid_half = centre_half + (tip_half - centre_half) * 0.28
        tip = c + d * radius
        draw.polygon([tuple(c - side * centre_half), tuple(mid - side * mid_half), tuple(tip - side * tip_half),
                      tuple(tip + side * tip_half), tuple(mid + side * mid_half), tuple(c + side * centre_half)],
                     fill=fill)
    draw.rectangle([cx - centre_half, cy - centre_half, cx + centre_half, cy + centre_half], fill=fill)


def iron_cross_medal(size_px=512):
    """The Flak 88's F2 mark: red (team colour) disc with a gold rim, silver-bordered black cross pattee."""
    image = Image.new("RGBA", (size_px, size_px), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = size_px / 2
    draw.ellipse([s * 0.02, s * 0.02, size_px - s * 0.02, size_px - s * 0.02], fill=rgba(GOLD))
    draw.ellipse([s * 0.11, s * 0.11, size_px - s * 0.11, size_px - s * 0.11], fill=rgba(RED))
    radius = s * 0.76
    cross_pattee(draw, s, s, radius, radius * 0.17, radius * 0.46, rgba(SILVER))
    cross_pattee(draw, s, s, radius * 0.85, radius * 0.10, radius * 0.37, rgba(ENAMEL))
    return image


# --- preview ------------------------------------------------------------------------------------------------------
class Renderer:
    """Software render of the real triangles sampling textures through their UVs: shows what the game shows, leaks
    included. Renderer("Pak40") draws one part; Renderer(["SFH18_Gun", "SFH18_Trail"]) draws several parts of one
    mesh, each with its own texture (render(texture=[tex_gun, tex_trail])). Triangles of no listed part draw grey."""

    def __init__(self, parts):
        self.parts = [parts] if isinstance(parts, str) else list(parts)
        self.part_tris = []
        taken = set()
        for part in self.parts:
            tris = np.load(os.path.join(folder(part), "tris.npz"))
            self.part_tris.append((tris["positions"], tris["uvs"], tris["normals"]))
            taken.update(tris["index"].tolist())
        positions, _, faces = read_obj(load_config(self.parts[0])["mesh_obj"])
        rest = np.array([i for i in range(len(faces)) if i not in taken], np.int64)
        self.other = positions[faces[rest, :, 0]] if len(rest) else np.zeros((0, 3, 3))
        normals = np.cross(self.other[:, 1] - self.other[:, 0], self.other[:, 2] - self.other[:, 0])
        self.other_normals = normals / (np.linalg.norm(normals, axis=1, keepdims=True) + 1e-12)
        everything = positions
        self.centre = (everything.min(0) + everything.max(0)) / 2
        self.extent = float(np.max(everything.max(0) - everything.min(0))) * 1.1

    def render(self, texture, yaw_deg=70.0, pitch_deg=-62.0, size=700, extent=None, team=None, centre=None):
        """texture: HxWx3 float sRGB (load_texture), or a list with one per part. yaw/pitch like the RTS camera
        (yaw 70, pitch -62); side view yaw 90 pitch -20. team: rgb that replaces the keyed red, like the material."""
        textures = texture if isinstance(texture, (list, tuple)) else [texture]
        keyed = []
        for tex in textures:
            tex = tex.copy()
            if team is not None:
                key = np.abs(tex - RED).sum(2) < 0.2
                tex[key] = np.asarray(team) * (tex[key].sum(1, keepdims=True) / RED.sum())
            keyed.append(tex)
        yaw, pitch = np.radians(yaw_deg), np.radians(pitch_deg)
        forward = np.array([np.cos(pitch) * np.cos(yaw), np.cos(pitch) * np.sin(yaw), np.sin(pitch)])
        right = np.cross(forward, [0, 0, 1.0])
        right /= np.linalg.norm(right)
        up = np.cross(right, forward)
        centre = self.centre if centre is None else np.asarray(centre)
        scale = size / (extent or self.extent)
        sun = -np.array([0.4, -0.3, -0.85])
        sun /= np.linalg.norm(sun)
        image = np.full((size, size, 3), 0.42)
        zbuf = np.full((size, size), np.inf)

        def draw(positions, uvs, normals, flat=None, tex=None):
            h, w = (tex.shape[:2] if tex is not None else (1, 1))
            rel = positions - centre
            sx = size / 2 + (rel @ right) * scale
            sy = size / 2 - (rel @ up) * scale
            depth = rel @ forward
            for t in range(len(positions)):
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
                light = 0.35 + 0.75 * abs(normals[t] @ sun)
                if flat is not None:
                    image[yy, xx] = flat * light
                    continue
                ww = np.stack([w0[inside][front], w1[inside][front], w2[inside][front]], 1)
                uv = ww @ uvs[t]
                tx = np.clip((uv[:, 0] * w).astype(int), 0, w - 1)
                ty = np.clip((uv[:, 1] * h).astype(int), 0, h - 1)
                image[yy, xx] = tex[ty, tx] * light

        for (positions, uvs, normals), tex in zip(self.part_tris, keyed):
            draw(positions, uvs, normals, tex=tex)
        draw(self.other, None, self.other_normals, flat=np.array([0.16, 0.16, 0.16]))
        return Image.fromarray((np.clip(image, 0, 1) * 255).astype(np.uint8))


def debug_texture(weapon, name="Z_Debug"):
    """A 25 cm 3D checker with axis-coloured tint and shared texels striped: render it to learn the gun's layout."""
    canvas = Canvas(weapon)
    p = canvas.pos
    checker = ((np.floor(p[:, 0] / 0.25) + np.floor(p[:, 1] / 0.25) + np.floor(p[:, 2] / 0.25)) % 2)[:, None]
    span = (p - p.min(0)) / np.maximum(p.max(0) - p.min(0), 1e-6)
    layer = (0.35 + 0.5 * span) * (0.6 + 0.4 * checker)
    stripe = canvas.shared & ((canvas.xs + canvas.ys) % 8 < 3)
    layer[stripe] = [1.0, 0.0, 1.0]
    return canvas.finish(layer.astype(np.float32), name, wear=0, grime=0)
