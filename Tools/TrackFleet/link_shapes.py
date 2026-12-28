"""Building blocks for one track link, in link space (centimetres).

X  along the track; the next link is at +X. The link reaches from -pitch/2 to +pitch/2.
Y  across the track; +Y is the side away from the hull. The builder mirrors it for the left track.
Z  out of the loop: +Z meets the ground, -Z faces the wheels. The middle of the plate is about 0, wheels roll at
   -track_thickness/2, the ground is at +track_thickness/2.

Every corner has its own normal and texture place, so edges stay hard."""
import json
import math


def sub(a, b):
    return tuple(p - q for p, q in zip(a, b))


def cross(a, b):
    return a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]


def unit(a):
    n = math.sqrt(sum(p * p for p in a)) or 1.0
    return tuple(p / n for p in a)


class Link:
    def __init__(self):
        self.points, self.normals, self.uvs, self.triangles = [], [], [], []

    def face(self, corners, uvs, normal=None):
        """A flat convex polygon; corners go around counterclockwise seen from outside. uvs: one (u, v) per corner."""
        normal = normal or unit(cross(sub(corners[1], corners[0]), sub(corners[2], corners[0])))
        first = len(self.points)
        self.points += [tuple(map(float, c)) for c in corners]
        self.normals += [normal] * len(corners)
        self.uvs += [tuple(map(float, q)) for q in uvs]
        self.triangles += [(first, first + i, first + i + 1) for i in range(1, len(corners) - 1)]

    def hexa(self, low, high, uv, skip=()):
        """A solid between two four-sided faces. low and high: 4 corners each, both counterclockwise seen from +Z.
        uv(face, x, y, z) -> (u, v) with face in top (+Z), bottom, side0..side3 (side i runs from corner i to i+1)."""
        faces = [("top", high), ("bottom", low[::-1])]
        for i in range(4):
            j = (i + 1) % 4
            faces.append(("side%d" % i, [low[i], low[j], high[j], high[i]]))
        for name, corners in faces:
            if name not in skip:
                self.face(corners, [uv(name, *c) for c in corners])

    def box(self, lo, hi, uv, skip=()):
        """An axis aligned box. side0 = -Y, side1 = +X, side2 = +Y, side3 = -X."""
        (x0, y0, z0), (x1, y1, z1) = lo, hi
        around = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        self.hexa([(x, y, z0) for x, y in around], [(x, y, z1) for x, y in around], uv, skip)

    def prism(self, outline, y0, y1, uv, skip=()):
        """An outline of (x, z) points pushed across the track from y0 to y1. Outline counterclockwise with X right and Z up.
        Faces: near (-Y), far (+Y), side0.. (from outline point i to i+1)."""
        near, far = [(x, y0, z) for x, z in outline], [(x, y1, z) for x, z in outline]
        faces = [("near", near), ("far", far[::-1])]
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            faces.append(("side%d" % i, [near[j], near[i], far[i], far[j]]))
        for name, corners in faces:
            if name not in skip:
                self.face(corners, [uv(name, *c) for c in corners])

    def save(self, path):
        json.dump({"points": self.points, "normals": self.normals, "uvs": self.uvs, "triangles": self.triangles}, open(path, "w"))
        print(path, len(self.triangles), "triangles")


def patch(u0, u1, v0, v1, x0, x1, y0, y1):
    """uv() that lays one rectangle of the texture flat over the link seen from above: X -> v, Y -> u."""
    def uv(face, x, y, z):
        return u0 + (u1 - u0) * (y - y0) / (y1 - y0), v0 + (v1 - v0) * (x - x0) / (x1 - x0)
    return uv
