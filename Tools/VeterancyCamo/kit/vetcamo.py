"""Veterancy camo kit: paints the Panzer III "M1 Eisernes Kreuz" veterancy style onto any German camo texture.

The style (do not change it per vehicle):
  * Base: "D Rangkeile" - dark grey splinter field (DARK with BLACK splinters), red diagonal bars in some splinter
    cells, light chipped lines along cell edges. RED is the team-colour key, so it must stay exactly RED.
  * Marks (only on the marked texture): 10 gold rings on the gun barrel, a red disc with a silver/black Iron Cross on
    the turret roof (point-symmetric when the roof UVs are mirrored), 15 silver kill bars around the cupola or turret
    rear, Iron Cross ribbon bar (black-white-red) + 3 silver tank-destruction strips on both turret cheeks.
  * Everything keeps the source's shading, wear and grime; bare metal, tools, grilles and markings stay as they were.

Two outputs per camo texture:
  <name>_VetPlain.png  - base only, no marks: safe on every mesh that uses the texture.
  <name>_VetMarked.png - base + marks: only on the meshes the marks were laid out for.

Units: positions are mesh-local centimetres (Unreal: +X forward, +Y right, +Z up). Texture coordinates are pixels
(x right, y down). Colours are sRGB 0-1.
"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage
from scipy.spatial import cKDTree

# --- palette (sRGB) -------------------------------------------------------------------------------------------------
RED = np.array([0.50, 0.075, 0.055])          # team-colour key: never change
DARK = np.array([0.17, 0.17, 0.175])
BLACK = np.array([0.075, 0.075, 0.08])
CHIP = np.array([0.55, 0.55, 0.54])
WHITE = np.array([0.78, 0.78, 0.76])
GOLD = np.array([0.80, 0.60, 0.20])
SILVER = np.array([0.66, 0.66, 0.64])
DARKSILVER = np.array([0.42, 0.42, 0.41])
ENAMEL = np.array([0.05, 0.05, 0.055])
COLOURS = {"red": RED, "silver": SILVER, "darksilver": DARKSILVER, "gold": GOLD, "white": WHITE, "enamel": ENAMEL,
           "black": BLACK, "dark": DARK}

# Texel density of the Panzer III camo atlas the style was designed on (texture pixels per cm on the turret); every
# pattern size scales by density / REFERENCE_PX_PER_CM, so the pattern has the same size in the world on every vehicle.
REFERENCE_PX_PER_CM = 2.938   # Panzer III hull density with its material UV scale (x2); the approved plain was made at this scale
STAMP_PX_PER_CM = 8


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def normalized_blur(values, weights, sigma):
    return ndimage.gaussian_filter(values * weights, sigma) / np.maximum(ndimage.gaussian_filter(weights, sigma), 1e-4)


def save_rgba(path, rgb, alpha):
    rgba = np.dstack([np.clip(rgb, 0, 1), alpha])
    Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA").save(path)


# --- the source camo --------------------------------------------------------------------------------------------------
class Source:
    """What the source camo tells us: where paint is, its shading, its fine detail and wear.

    paint: "chroma" (default; desert three-tone camo: painted = saturated), "luma" (grey / one-tone paint: painted =
    luminance between luma_range, minus dark cavities and bright bare steel), or a float array HxW in 0-1 you made.
    band_hues: hue ranges (degrees) of the old camo bands whose pattern must not ghost through the new paint.
    """

    # Old camo bands: (hue ranges in degrees, chroma smoothstep range, used for the band rims). Default = the Panzer
    # III desert camo: red-brown bands with dark rims, green bands.
    DESERT_BANDS = (([(0, 32), (340, 360)], (0.10, 0.16), True), ([(58, 160)], (0.05, 0.09), False))

    def __init__(self, png_path, paint="chroma", chroma_range=(0.035, 0.08), luma_range=(0.10, 0.75),
                 bands=DESERT_BANDS):
        image = np.asarray(Image.open(png_path).convert("RGBA")).astype(np.float32) / 255.0
        self.RGB, self.ALPHA = image[..., :3], image[..., 3]
        self.H, self.W = self.RGB.shape[:2]
        rgb = self.RGB
        chroma = rgb.max(2) - rgb.min(2)
        luminance = rgb @ np.array([0.2126, 0.7152, 0.0722])
        self.LUMINANCE = luminance
        hue = np.degrees(np.arctan2(np.sqrt(3) * (rgb[..., 1] - rgb[..., 2]),
                                    2 * rgb[..., 0] - rgb[..., 1] - rgb[..., 2])) % 360
        if isinstance(paint, np.ndarray):
            PAINT = paint.astype(np.float32)
        elif paint == "luma":
            PAINT = smoothstep(luma_range[0] - 0.03, luma_range[0] + 0.03, luminance) * \
                    smoothstep(luma_range[1] + 0.05, luma_range[1] - 0.05, luminance)
        else:
            PAINT = smoothstep(chroma_range[0], chroma_range[1], chroma)
        BAND = np.zeros_like(chroma)
        RIM_BAND = np.zeros_like(chroma)
        for hue_ranges, (low_chroma, high_chroma), has_rim in bands:
            in_hue = np.zeros_like(hue, bool)
            for low, high in hue_ranges:
                in_hue |= (hue >= low) & (hue < high)
            band = smoothstep(low_chroma, high_chroma, chroma) * in_hue * PAINT
            BAND = np.maximum(BAND, band)
            if has_rim:
                RIM_BAND = np.maximum(RIM_BAND, band)
        band_any = BAND > 0.2
        band_zone = ndimage.binary_dilation(band_any, iterations=4)
        painted_plates = ndimage.binary_closing(PAINT > 0.5, iterations=4)
        PAINT = np.maximum(PAINT, ndimage.gaussian_filter((band_zone & painted_plates).astype(np.float32), 1.0))
        base_only = ((PAINT > 0.5) & ~band_zone).astype(np.float32)
        if base_only.sum() < 100:            # no base coat found: shade from all paint
            base_only = (PAINT > 0.5).astype(np.float32)
        base_brightness = normalized_blur(luminance, base_only, 14)
        coverage_weight = smoothstep(0.05, 0.3, ndimage.gaussian_filter(base_only, 14))
        base_brightness = base_brightness * coverage_weight + normalized_blur(luminance, base_only, 40) * (1 - coverage_weight)
        base_local = normalized_blur(luminance, base_only, 6)
        band_core = (band_zone & (PAINT > 0.5)).astype(np.float32)
        band_local = normalized_blur(luminance, band_core, 4)
        detail_base = luminance / np.maximum(base_local, 1e-3)
        detail_band = luminance / np.maximum(band_local, 1e-3)
        zone_weight = ndimage.gaussian_filter(band_zone.astype(np.float32), 1.5)
        DETAIL = np.clip(detail_base * (1 - zone_weight) + detail_band * zone_weight, 0.5, 1.6)
        rims = ndimage.gaussian_filter(
            (band_zone & ~ndimage.binary_erosion(RIM_BAND > 0.5, iterations=3)).astype(np.float32), 1.5)
        DETAIL = DETAIL * (1 - rims) + (0.97 + 0.06 * self.value_noise(64, 7, 2)) * rims
        median = np.median(luminance[base_only > 0.5]) if (base_only > 0.5).any() else 0.4
        self.SHADE = np.clip(base_brightness / median, 0.35, 1.25)
        self.PLATES = ndimage.gaussian_filter(ndimage.binary_closing(PAINT > 0.5, iterations=12).astype(np.float32), 2.0)
        self.WEAR = smoothstep(1.18, 1.45, DETAIL) * PAINT
        self.PAINT, self.DETAIL, self.BAND = PAINT, DETAIL, BAND

    def value_noise(self, cells, seed, octaves=3):
        """Smooth noise; cells counts across the larger texture side."""
        rng = np.random.default_rng(seed)
        size = max(self.H, self.W)
        total = np.zeros((size, size), np.float32)
        amplitude, weight = 1.0, 0.0
        for octave in range(octaves):
            n = max(2, int(cells * 2 ** octave))
            grid = rng.random((n + 1, n + 1)).astype(np.float32)
            layer = ndimage.zoom(grid, size / n, order=3)[:size, :size]
            total += amplitude * layer
            weight += amplitude
            amplitude *= 0.5
        return (total / weight)[:self.H, :self.W]

    def save_analysis(self, path):
        """PAINT | DETAIL | SHADE | old bands, side by side (check that paint covers the painted plates)."""
        tiles = [self.PAINT, np.clip((self.DETAIL - 0.5) / 1.1, 0, 1), np.clip(self.SHADE / 1.25, 0, 1), self.BAND]
        small = [np.asarray(Image.fromarray((t * 255).astype(np.uint8)).resize((512, 512 * self.H // self.W)))
                 for t in tiles]
        Image.fromarray(np.hstack(small)).save(path)


# --- the base pattern: D Rangkeile -------------------------------------------------------------------------------------
class Style:
    """The D Rangkeile base pattern for one source, scaled to the texture's texel density."""

    def __init__(self, source, px_per_cm, seed_shift=100, bar_share=0.38):
        self.src = source
        self.scale = px_per_cm / REFERENCE_PX_PER_CM      # >1: texture has more pixels per cm than the Panzer III
        self.seed_shift = seed_shift
        self.bar_share = bar_share

    def _cells(self, reference_count):
        """Reference cell counts were for a 2048 px Panzer III atlas; keep cell size constant in cm."""
        size = max(self.src.H, self.src.W)
        return max(4, int(round(reference_count * (size / 2048.0) ** 2 / self.scale ** 2)))

    def voronoi(self, cell_count, seed):
        rng = np.random.default_rng(seed)
        size = max(self.src.H, self.src.W)
        sites = rng.random((cell_count, 2)) * size
        ys, xs = np.mgrid[0:self.src.H, 0:self.src.W]
        tree = cKDTree(sites)
        distances, labels = tree.query(np.stack([xs.ravel(), ys.ravel()], 1), k=2)
        return labels[:, 0].reshape(self.src.H, self.src.W), (distances[:, 1] - distances[:, 0]).reshape(self.src.H, self.src.W)

    @staticmethod
    def label_choice(labels, probabilities, seed):
        rng = np.random.default_rng(seed)
        return rng.choice(len(probabilities), size=labels.max() + 1, p=probabilities)[labels]

    def base_layer(self):
        s, k = self.scale, self.seed_shift
        labels, edge = self.voronoi(self._cells(70), 41 + k)
        classes = self.label_choice(labels, [1 - self.bar_share, self.bar_share], 42 + k)
        ys, xs = np.mgrid[0:self.src.H, 0:self.src.W]
        bar_period, bar_width = 230.0 * s, 34 * s
        phase = ((xs + ys) / np.sqrt(2)) % bar_period
        bars = smoothstep(2.0, -2.0, np.abs(phase - bar_period / 2) - bar_width) * (classes == 1)
        layer = np.empty((self.src.H, self.src.W, 3), np.float32)
        layer[:] = DARK
        splinter_labels, _ = self.voronoi(self._cells(260), 43 + k)
        layer[self.label_choice(splinter_labels, [0.78, 0.22], 44 + k) == 1] = BLACK
        noise = self.src.value_noise(max(4, 48 / s * max(self.src.H, self.src.W) / 2048), 45 + k, 3)
        bars = smoothstep(0.5 - 0.12, 0.5 + 0.12, bars * 0.75 + noise * 0.5)
        layer = layer * (1 - bars[..., None]) + RED * bars[..., None]
        line = smoothstep(5.0 * s, 5.0 * s * 0.4, edge)
        breaks = smoothstep(1 - 0.4 - 0.08, 1 - 0.4 + 0.08,
                            self.src.value_noise(max(4, 40 / s * max(self.src.H, self.src.W) / 2048), 46 + k, 3))
        lines = line * breaks
        return layer * (1 - 0.7 * lines[..., None]) + CHIP * 0.7 * lines[..., None]

    def calm_under(self, layer, mask, colour=BLACK):
        """A clean backing plate (no bars or splinters) under a marking so it reads."""
        calm = ndimage.gaussian_filter(mask.astype(np.float32), 2.0 * self.scale)
        return layer * (1 - calm[..., None]) + colour * calm[..., None]

    def paint(self, layer):
        """The new paint on the painted plates with the source's shading and wear; metal stays as it was."""
        src = self.src
        painted = layer * src.DETAIL[..., None] * src.SHADE[..., None]
        painted = painted * (1 - 0.6 * src.WEAR[..., None]) + CHIP * 0.6 * src.WEAR[..., None] * src.DETAIL[..., None]
        grime = (src.PLATES * (1 - src.PAINT))[..., None]
        kept = src.RGB * (1 - 0.8 * grime) + src.LUMINANCE[..., None] * 0.8 * grime
        return kept * (1 - src.PAINT[..., None]) + painted * src.PAINT[..., None]

    def finish(self, layer, marks, coverage, wear=0.4):
        """Paint plus marks; marks get the same shading, grime and chipping as the paint."""
        src = self.src
        painted = self.paint(layer)
        shaded = marks * src.DETAIL[..., None] * np.clip(src.SHADE, 0.6, 1.1)[..., None]
        chips = smoothstep(0.62, 0.8, src.value_noise(90, 77, 3)) * smoothstep(1.05, 1.3, src.DETAIL)
        chipped = coverage * (1 - wear * chips)
        return painted * (1 - chipped[..., None]) + shaded * chipped[..., None]


# --- texel maps ---------------------------------------------------------------------------------------------------------
class MeshMap:
    """Per texel of the camo texture: where one mesh puts it (local cm), its normal and how often it is mapped.

    Loaded from texelmaps/<mesh>.npz (made by bake_texelmaps.py). COUNT > 1: the mesh shows this texel more than once
    (mirrored or reused UVs); marks there appear several times.
    """

    def __init__(self, npz_path):
        data = np.load(npz_path)
        self.name = os.path.splitext(os.path.basename(npz_path))[0]
        self.COUNT = data["COUNT"].astype(np.int32)
        self.POS = data["POS"].astype(np.float32)
        self.NRM = data["NRM"].astype(np.float32)
        self.X, self.Y, self.Z = self.POS[..., 0], self.POS[..., 1], self.POS[..., 2]
        self.COVERED = self.COUNT > 0
        self.px_per_cm = float(data["PX_PER_CM"])
        self.bounds = data["BOUNDS"]

    def region(self, x=None, y=None, z=None, normal=None, min_dot=0.7, unique=True):
        """Texels whose position lies in the given (min, max) ranges and whose normal points along normal."""
        mask = self.COVERED.copy()
        for values, limits in ((self.X, x), (self.Y, y), (self.Z, z)):
            if limits is not None:
                mask &= (values >= limits[0]) & (values <= limits[1])
        if normal is not None:
            n = np.asarray(normal, np.float32)
            mask &= (self.NRM @ (n / np.linalg.norm(n))) >= min_dot
        if unique:
            mask &= self.COUNT == 1
        return mask


def shared_count(mesh_maps):
    """How often the marked meshes together show each texel; marks belong where this is 1."""
    return np.sum([m.COUNT for m in mesh_maps], axis=0)


# --- stamps: drawings in cm, sampled per texel through a 2D frame on the mesh -------------------------------------------
class Stamp:
    """A drawing in cm: (0, 0) is the centre, u right, v up. Layers are painted in the order first drawn;
    a layer named 'silver#2' reuses silver's colour on a later layer."""

    def __init__(self, width_cm, height_cm):
        self.width_cm, self.height_cm = width_cm, height_cm
        self.size = (int(width_cm * STAMP_PX_PER_CM), int(height_cm * STAMP_PX_PER_CM))
        self.layers = {}

    def draw(self, layer_name):
        if layer_name not in self.layers:
            self.layers[layer_name] = Image.new("L", self.size, 0)
        return ImageDraw.Draw(self.layers[layer_name])

    def px(self, u, v):
        return ((u + self.width_cm / 2) * STAMP_PX_PER_CM, (self.height_cm / 2 - v) * STAMP_PX_PER_CM)

    def centre(self):
        return self.size[0] / 2, self.size[1] / 2

    def sample(self, layer_name, u, v):
        layer = ndimage.gaussian_filter(np.asarray(self.layers[layer_name], np.float32) / 255, 0.6)
        cols = (u + self.width_cm / 2) * STAMP_PX_PER_CM
        rows = (self.height_cm / 2 - v) * STAMP_PX_PER_CM
        return ndimage.map_coordinates(layer, [rows, cols], order=1, cval=0.0)


def apply_stamp(marks, coverage, stamp, mask, u, v, colours=None):
    """Paints the stamp on the texels in mask; u, v (HxW, cm) are those texels' stamp coordinates."""
    colours = {**COLOURS, **(colours or {})}
    ys, xs = np.nonzero(mask)
    for layer_name in stamp.layers:
        colour = colours[layer_name.split("#")[0]]
        alpha = stamp.sample(layer_name, u[ys, xs], v[ys, xs])
        marks[ys, xs] = marks[ys, xs] * (1 - alpha[:, None]) + colour * alpha[:, None]
        coverage[ys, xs] = np.maximum(coverage[ys, xs], alpha)


def new_marks(source):
    return np.zeros((source.H, source.W, 3), np.float32), np.zeros((source.H, source.W), np.float32)


def planar_frame(mesh_map, centre, right, up):
    """Stamp coordinates on a flat-ish face: u along right, v along up (both unit vectors, mesh space, cm)."""
    offset = mesh_map.POS - np.asarray(centre, np.float32)
    return offset @ np.asarray(right, np.float32), offset @ np.asarray(up, np.float32)


def cylinder_frame(mesh_map, axis_point, axis_dir, radius, zero_dir, up_along_axis=True):
    """Unrolled cylinder (cupola wall, barrel): u = arc length from zero_dir around the axis, v = along the axis."""
    axis = np.asarray(axis_dir, np.float32) / np.linalg.norm(axis_dir)
    zero = np.asarray(zero_dir, np.float32)
    zero = zero - axis * (zero @ axis)
    zero /= np.linalg.norm(zero)
    side = np.cross(axis, zero)
    offset = mesh_map.POS - np.asarray(axis_point, np.float32)
    along = offset @ axis
    angle = np.arctan2(offset @ side, offset @ zero)
    return angle * radius, along if up_along_axis else -along


def roof_frame(mesh_map, centre_xy, forward=(1, 0, 0)):
    """Seen from above with forward pointing up the stamp."""
    f = np.asarray(forward, np.float32)
    right = np.array([-f[1], f[0], 0.0], np.float32)   # Unreal +Y is right when +X is forward
    return planar_frame(mesh_map, (centre_xy[0], centre_xy[1], 0.0), right, f)


def side_frame(mesh_map, side, centre_xz):
    """Upright view of a vehicle side from outside. side = 'left' (-Y in Unreal) or 'right' (+Y)."""
    centre = (centre_xz[0], 0.0, centre_xz[1])
    right = (1.0, 0.0, 0.0) if side == "right" else (-1.0, 0.0, 0.0)   # outside the right side the front is on the right
    return planar_frame(mesh_map, centre, right, (0.0, 0.0, 1.0))


# --- mark shapes --------------------------------------------------------------------------------------------------------
def star_points(cx, cy, outer, inner, points, rotation=90):
    result = []
    for i in range(points * 2):
        radius = outer if i % 2 == 0 else inner
        angle = np.radians(rotation + i * 180 / points)
        result.append((cx + radius * np.cos(angle), cy - radius * np.sin(angle)))
    return result


def cross_pattee(draw, cx, cy, radius, centre_half_width, tip_half_width, rotation=0.0):
    """Cross pattee (the Iron Cross outline): four arms flaring from the centre to straight tips."""
    c = np.array([cx, cy])
    for arm in range(4):
        a = np.radians(rotation + arm * 90)
        direction = np.array([np.cos(a), -np.sin(a)])
        side = np.array([-direction[1], direction[0]])
        mid = c + direction * radius * 0.45
        mid_half = centre_half_width + (tip_half_width - centre_half_width) * 0.28
        tip = c + direction * radius
        draw.polygon([tuple(c - side * centre_half_width), tuple(mid - side * mid_half), tuple(tip - side * tip_half_width),
                      tuple(tip + side * tip_half_width), tuple(mid + side * mid_half),
                      tuple(c + side * centre_half_width)], fill=255)
    draw.rectangle([cx - centre_half_width, cy - centre_half_width, cx + centre_half_width, cy + centre_half_width],
                   fill=255)


def iron_cross(stamp, size_cm, rim="silver", core="enamel", rotation=0.0):
    cx, cy = stamp.centre()
    r = size_cm / 2 * STAMP_PX_PER_CM
    cross_pattee(stamp.draw(rim), cx, cy, r, r * 0.17, r * 0.46, rotation)
    cross_pattee(stamp.draw(core), cx, cy, r * 0.87, r * 0.10, r * 0.37, rotation)


def tank_silhouette(draw, x, y, length, facing=1):
    """Small side-view tank for kill marks; x, y = centre in stamp pixels."""
    l, h = length, length * 0.42
    hull = [(-0.5, 0.15), (0.5, 0.15), (0.42, 0.45), (-0.46, 0.45)]
    turret = [(-0.22, -0.12), (0.18, -0.12), (0.22, 0.15), (-0.26, 0.15)]
    pts = lambda shape: [(x + facing * px * l, y + py * h * 1.6 - h * 0.2) for px, py in shape]
    draw.polygon(pts(hull), fill=255)
    draw.polygon(pts(turret), fill=255)
    gun_y = y - 0.02 * h * 1.6 - h * 0.2
    x0, x1 = sorted([x + facing * 0.15 * l, x + facing * 0.62 * l])
    draw.rectangle([x0, gun_y - l * 0.035, x1, gun_y + l * 0.035], fill=255)


def destruction_strip(stamp, cx, cy, width, height, layer_strip, layer_edge, layer_tank, facing=1):
    """Panzervernichtungsabzeichen: braid strip with dark edge cords and a small tank in the middle."""
    stamp.draw(layer_strip).rectangle([cx - width / 2, cy - height / 2, cx + width / 2, cy + height / 2], fill=255)
    edge = stamp.draw(layer_edge)
    cord = height * 0.12
    edge.rectangle([cx - width / 2, cy - height / 2, cx + width / 2, cy - height / 2 + cord], fill=255)
    edge.rectangle([cx - width / 2, cy + height / 2 - cord, cx + width / 2, cy + height / 2], fill=255)
    tank_silhouette(stamp.draw(layer_tank), cx, cy + height * 0.05, height * 0.95, facing)


# --- the M1 marks -------------------------------------------------------------------------------------------------------
def m1_roof_sigil(size_cm=72.0):
    """Red disc (team colour) with a silver-rimmed black Iron Cross; point-symmetric. Disc radius 30/72 of size."""
    stamp = Stamp(size_cm, size_cm)
    k = size_cm / 72.0
    cx, cy = stamp.centre()
    r = 30 * k * STAMP_PX_PER_CM
    stamp.draw("red").ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
    iron_cross(stamp, 50 * k, "silver", "enamel")
    return stamp


def m1_cheek(side, size_cm=44.0, strips=3):
    """Iron Cross ribbon bar (black-white-red) above three silver tank-destruction strips, upright on one side."""
    stamp = Stamp(size_cm, size_cm)
    k = size_cm / 44.0
    S = STAMP_PX_PER_CM * k
    facing = 1 if side == "right" else -1
    cx, cy = stamp.px(0, 9 * k)
    w, h = 30 * S, 5 * S
    stamp.draw("enamel").rectangle([cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2], fill=255)
    stamp.draw("white").rectangle([cx - w / 2, cy - h * 0.28, cx + w / 2, cy + h * 0.28], fill=255)
    stamp.draw("red").rectangle([cx - w / 2, cy - h * 0.1, cx + w / 2, cy + h * 0.1], fill=255)
    for i in range(strips):
        sx, sy = stamp.px((-11 + i * 11) * k * (1 if strips > 1 else 0), -4 * k)
        destruction_strip(stamp, sx, sy, 9 * S, 8 * S, "silver", "enamel#2", "enamel#2", facing)
    return stamp


def kill_bars(count=15, spacing_cm=3.6, bar_height_cm=9.0, bar_width_cm=1.1, length_cm=None):
    """Tally bars in groups of five (every fifth a slash through the group), centred on the stamp, layer 'silver'."""
    length_cm = length_cm or count * spacing_cm + 10
    stamp = Stamp(length_cm, bar_height_cm + 6)
    draw = stamp.draw("silver")
    S = STAMP_PX_PER_CM
    first = -(count - 1) / 2 * spacing_cm
    for i in range(count):
        cx, cy = stamp.px(first + i * spacing_cm, 0)
        if i % 5 == 4:
            x0, _ = stamp.px(first + (i - 4) * spacing_cm - 1.2, 0)
            draw.line([(x0, cy + bar_height_cm / 2 * S), (cx + 1.2 * S, cy - bar_height_cm / 2 * S)], fill=255,
                      width=int(bar_width_cm * S))
        else:
            draw.rectangle([cx - bar_width_cm / 2 * S, cy - bar_height_cm / 2 * S, cx + bar_width_cm / 2 * S,
                            cy + bar_height_cm / 2 * S], fill=255)
    return stamp


def barrel_rings(marks, coverage, mask, along_cm, first_cm, count=10, pitch_cm=2.1, width_cm=1.0, colour=GOLD):
    """Gold kill rings around the barrel: along_cm = each texel's position along the barrel (cm, HxW), rings start at
    first_cm and go toward the muzzle. Panzer III: 10 rings, 2.1 cm pitch, 1.0 cm wide, from just ahead of the
    mantlet sleeve."""
    ring = np.zeros(mask.shape, np.float32)
    for i in range(count):
        centre = first_cm + i * pitch_cm
        ring = np.maximum(ring, smoothstep(width_cm / 2 + 0.25, width_cm / 2 - 0.25, np.abs(along_cm - centre)))
    ring *= mask
    marks[:] = marks * (1 - ring[..., None]) + colour * ring[..., None]
    coverage[:] = np.maximum(coverage, ring)


# --- output -------------------------------------------------------------------------------------------------------------
def write_pair(style, base_layer, marked_layer, marks, coverage, out_dir, name, wear=0.4):
    """Writes <name>_VetPlain.png (base only) and <name>_VetMarked.png (with the calm plates and marks)."""
    os.makedirs(out_dir, exist_ok=True)
    plain = style.paint(base_layer)
    save_rgba(os.path.join(out_dir, name + "_VetPlain.png"), plain, style.src.ALPHA)
    marked = style.finish(marked_layer, marks, coverage, wear)
    save_rgba(os.path.join(out_dir, name + "_VetMarked.png"), marked, style.src.ALPHA)
    return plain, marked


def write_pair_over_source(source, marks, coverage, out_dir, name, wear=0.4, calm_mask=None):
    """For textures that already wear black and red (E-50, E-75): plain = the source unchanged; marked = the source
    plus the marks (optionally on a calm BLACK plate), with the same shading and chipping as write_pair."""
    os.makedirs(out_dir, exist_ok=True)
    save_rgba(os.path.join(out_dir, name + "_VetPlain.png"), source.RGB, source.ALPHA)
    base = source.RGB.copy()
    if calm_mask is not None:
        calm = ndimage.gaussian_filter(calm_mask.astype(np.float32), 2.0)[..., None]
        base = base * (1 - calm) + BLACK * source.DETAIL[..., None] * calm
    shaded = marks * source.DETAIL[..., None] * np.clip(source.SHADE, 0.6, 1.1)[..., None]
    chips = smoothstep(0.62, 0.8, source.value_noise(90, 77, 3)) * smoothstep(1.05, 1.3, source.DETAIL)
    chipped = coverage * (1 - wear * chips)
    marked = base * (1 - chipped[..., None]) + shaded * chipped[..., None]
    save_rgba(os.path.join(out_dir, name + "_VetMarked.png"), marked, source.ALPHA)
    return source.RGB, marked


def stamp_sheet(stamps, path, tile=300):
    """Flat close-ups of stamps for checking shapes."""
    sheet = Image.new("RGB", (len(stamps) * tile, tile), (40, 40, 42))
    for index, stamp in enumerate(stamps):
        canvas = np.zeros((stamp.size[1], stamp.size[0], 3), np.float32) + 0.17
        for layer_name in stamp.layers:
            alpha = np.asarray(stamp.layers[layer_name], np.float32)[..., None] / 255
            canvas = canvas * (1 - alpha) + COLOURS[layer_name.split("#")[0]] * alpha
        sheet.paste(Image.fromarray((canvas * 255).astype(np.uint8)).resize((tile, tile)), (index * tile, 0))
    sheet.save(path)
