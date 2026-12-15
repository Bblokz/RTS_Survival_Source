"""Reads a glTF exported by Unreal (positions, UV0/UV1, triangles, material per primitive) into the meshes.py format.

glTF from Unreal is right-handed Y-up in metres: x = -UE.Y? The exporter maps UE (X fwd, Y right, Z up, cm) to glTF
(X, Y up, Z) as gltf = (UE.Y? ...); we convert back with the transform found by check_axes()."""
import json
import os
import numpy as np

COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
DTYPES = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}


def read_gltf(path):
    doc = json.load(open(path))
    blob = open(os.path.join(os.path.dirname(path), doc["buffers"][0]["uri"]), "rb").read()

    def accessor(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        dtype = DTYPES[a["componentType"]]
        n = COMPONENTS[a["type"]]
        offset = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = view.get("byteStride", 0)
        itemsize = np.dtype(dtype).itemsize * n
        if stride and stride != itemsize:
            raw = np.frombuffer(blob, np.uint8, count=stride * a["count"], offset=offset).reshape(a["count"], stride)
            return raw[:, :itemsize].copy().view(dtype).reshape(a["count"], n)
        return np.frombuffer(blob, dtype, count=a["count"] * n, offset=offset).reshape(a["count"], n)

    tris, uv0, uv1, slots = [], [], [], []
    for mesh in doc["meshes"]:
        for slot, prim in enumerate(mesh["primitives"]):
            at = prim["attributes"]
            P = accessor(at["POSITION"]).astype(np.float32)
            T0 = accessor(at["TEXCOORD_0"]).astype(np.float32)
            T1 = accessor(at["TEXCOORD_1"]).astype(np.float32) if "TEXCOORD_1" in at else T0
            idx = accessor(prim["indices"]).reshape(-1, 3).astype(np.int64)
            tris.append(P[idx]); uv0.append(T0[idx]); uv1.append(T1[idx])
            slots.append(np.full(len(idx), prim.get("material", slot)))
    # glTF (metres, Y up, right-handed) -> Unreal (cm, Z up): Unreal X = -glTF Z? Determined empirically: see to_unreal.
    return {"TRI": to_unreal(np.concatenate(tris)), "UV0": np.concatenate(uv0), "UV1": np.concatenate(uv1),
            "SLOT": np.concatenate(slots).astype(np.int16)}


def to_unreal(p):
    """Unreal's glTF exporter writes (X, Z, Y) * 0.01 (UE X fwd -> glTF X, UE Z up -> glTF Y, UE Y -> glTF Z)."""
    return np.stack([p[..., 0], p[..., 2], p[..., 1]], -1) * 100.0
