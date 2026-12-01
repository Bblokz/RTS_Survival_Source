"""Cube-face direction table (D3D convention on UE world vectors) + DDS RGBA16F cubemap writer."""
import struct
import numpy as np

FACES = ['+X', '-X', '+Y', '-Y', '+Z', '-Z']


def face_dirs(face, n, u0=0, u1=None, v0=0, v1=None):
    """Unit direction per texel of a cube face (D3D layout). Returns (h, w, 3) float64."""
    u1 = n if u1 is None else u1
    v1 = n if v1 is None else v1
    s = (2.0 * (np.arange(u0, u1) + 0.5) / n - 1.0)[None, :]
    t = (2.0 * (np.arange(v0, v1) + 0.5) / n - 1.0)[:, None]
    s = np.broadcast_to(s, (v1 - v0, u1 - u0))
    t = np.broadcast_to(t, (v1 - v0, u1 - u0))
    one = np.ones_like(s)
    if face == 0:
        d = (one, -t, -s)
    elif face == 1:
        d = (-one, -t, s)
    elif face == 2:
        d = (s, one, t)
    elif face == 3:
        d = (s, -one, -t)
    elif face == 4:
        d = (s, -t, one)
    else:
        d = (-s, -t, -one)
    d = np.stack(d, axis=-1)
    return d / np.linalg.norm(d, axis=-1, keepdims=True)


def write_dds_cube(path, faces):
    """faces: list of 6 arrays (n, n, 3) float, order +X -X +Y -Y +Z -Z. Writes RGBA16F DX10 DDS."""
    n = faces[0].shape[0]
    hdr = struct.pack('<4sIIIIIII', b'DDS ', 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x8, n, n, n * 8, 0, 1)
    hdr += b'\0' * 44
    hdr += struct.pack('<II4sIIIII', 32, 0x4, b'DX10', 0, 0, 0, 0, 0)
    hdr += struct.pack('<IIIII', 0x1000 | 0x8, 0x200 | 0xFC00, 0, 0, 0)
    hdr += struct.pack('<IIIII', 10, 3, 0x4, 1, 0)
    with open(path, 'wb') as f:
        f.write(hdr)
        for a in faces:
            assert a.shape == (n, n, 3)
            assert np.isfinite(a).all() and (a >= 0).all(), 'non-finite or negative texel'
            rgba = np.ones((n, n, 4), np.float16)
            rgba[..., :3] = np.clip(a, 0, 60000.0).astype(np.float16)
            f.write(rgba.tobytes())
