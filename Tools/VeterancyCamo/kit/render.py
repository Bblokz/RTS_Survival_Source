"""Software preview: draws dumped meshes with a camo texture from a few views, so marks can be checked on the 3D shape.

Not the game's shading (no normal maps, no team colour); only for placement. Final checks are Unreal captures.

    from render import render_views
    render_views([{"mesh": "SK_PanzerIII_M_Turret", "slots": [0], "texture": "out/X_VetMarked.png"}], "preview.png")

Views (azimuth, elevation in degrees; azimuth 0 looks at the front, 90 at the right side, 180 at the rear) default to
front-right RTS view, top, left, right, rear, plus a close top view.
"""
import numpy as np
from PIL import Image, ImageDraw

from meshes import load_mesh

DEFAULT_VIEWS = [("rts", 35, 55), ("top", 0, 89.9), ("left", -90, 10), ("right", 90, 10), ("rear", 180, 20),
                 ("front", 0, 15)]


def _view_basis(azimuth, elevation):
    a, e = np.radians(azimuth), np.radians(elevation)
    # Direction from the camera toward the model; azimuth 0 = camera in front (+X) looking back.
    to_camera = np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)])
    forward = -to_camera
    up_world = np.array([0.0, 0.0, 1.0]) if abs(elevation) < 89 else np.array([1.0, 0.0, 0.0])
    right = np.cross(up_world, forward)       # Unreal is left-handed; this keeps +Y on screen right from the front
    right /= np.linalg.norm(right)
    up = np.cross(forward, right)
    return right, up, forward


def _load_texture(texture):
    if isinstance(texture, str):
        return np.asarray(Image.open(texture).convert("RGB")).astype(np.float32) / 255
    return texture


def render(entries, azimuth, elevation, size=520, light=(0.4, 0.3, 0.85)):
    tris, uvs, tex_index, colours = [], [], [], []
    textures = []
    for entry in entries:
        mesh = load_mesh(entry["mesh"])
        offset = np.asarray(entry.get("offset", (0, 0, 0)), np.float32)
        texture = _load_texture(entry["texture"]) if entry.get("texture") is not None else None
        textures.append(texture)
        uv = mesh["UV%d" % entry.get("uv_channel", 0)] * np.asarray(entry.get("uv_scale", (1, 1)), np.float32)
        camo = np.isin(mesh["SLOT"], entry.get("slots", []))
        tris.append(mesh["TRI"] + offset)
        uvs.append(uv)
        tex_index.append(np.where(camo, len(textures) - 1, -1))
    tris, uvs, tex_index = np.concatenate(tris), np.concatenate(uvs), np.concatenate(tex_index)
    right, up, forward = _view_basis(azimuth, elevation)
    points = tris.reshape(-1, 3)
    sx, sy, depth = points @ right, points @ up, points @ forward
    span = max(sx.max() - sx.min(), sy.max() - sy.min()) * 1.06
    cx, cy = (sx.max() + sx.min()) / 2, (sy.max() + sy.min()) / 2
    px = ((sx - cx) / span + 0.5) * size
    py = (0.5 - (sy - cy) / span) * size
    screen = np.stack([px, py, depth], 1).reshape(-1, 3, 3)
    zbuf = np.full((size, size), np.inf, np.float32)
    image = np.zeros((size, size, 3), np.float32) + np.array([0.23, 0.25, 0.27])
    light = np.asarray(light, np.float32) / np.linalg.norm(light)
    normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    for i in range(len(screen)):
        p = screen[i]
        x0, y0 = max(int(p[:, 0].min()), 0), max(int(p[:, 1].min()), 0)
        x1, y1 = min(int(p[:, 0].max()) + 1, size - 1), min(int(p[:, 1].max()) + 1, size - 1)
        if x1 < x0 or y1 < y0:
            continue
        d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
        if abs(d) < 1e-9:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        qx, qy = xs + 0.5, ys + 0.5
        w0 = ((p[1, 1] - p[2, 1]) * (qx - p[2, 0]) + (p[2, 0] - p[1, 0]) * (qy - p[2, 1])) / d
        w1 = ((p[2, 1] - p[0, 1]) * (qx - p[2, 0]) + (p[0, 0] - p[2, 0]) * (qy - p[2, 1])) / d
        w2 = 1 - w0 - w1
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not inside.any():
            continue
        z = w0 * p[0, 2] + w1 * p[1, 2] + w2 * p[2, 2]
        yy, xx, zz = ys[inside], xs[inside], z[inside]
        nearer = zz < zbuf[yy, xx]
        if not nearer.any():
            continue
        yy, xx, zz = yy[nearer], xx[nearer], zz[nearer]
        a, b, c = w0[inside][nearer], w1[inside][nearer], w2[inside][nearer]
        zbuf[yy, xx] = zz
        n = normals[i] if normals[i] @ forward < 0 else -normals[i]
        shade = 0.35 + 0.65 * max(0.0, float(n @ light))
        texture_id = tex_index[i]
        if texture_id < 0:
            image[yy, xx] = np.array([0.42, 0.42, 0.40]) * shade
            continue
        texture = textures[texture_id]
        th, tw = texture.shape[:2]
        uv = a[:, None] * uvs[i, 0] + b[:, None] * uvs[i, 1] + c[:, None] * uvs[i, 2]
        tx = np.mod(uv[:, 0], 1.0) * (tw - 1)
        ty = np.mod(uv[:, 1], 1.0) * (th - 1)
        image[yy, xx] = texture[ty.astype(int), tx.astype(int)] * shade
    return np.clip(image, 0, 1)


def render_views(entries, out_path, views=DEFAULT_VIEWS, size=520):
    tiles = []
    for name, azimuth, elevation in views:
        tile = Image.fromarray((render(entries, azimuth, elevation, size) * 255).astype(np.uint8))
        ImageDraw.Draw(tile).text((6, 4), name, fill=(255, 255, 255))
        tiles.append(tile)
    columns = 3
    rows = (len(tiles) + columns - 1) // columns
    sheet = Image.new("RGB", (columns * size, rows * size), (20, 20, 20))
    for index, tile in enumerate(tiles):
        sheet.paste(tile, ((index % columns) * size, (index // columns) * size))
    sheet.save(out_path)
    return out_path
