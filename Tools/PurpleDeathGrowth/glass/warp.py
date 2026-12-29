"""Runs a pixel shader on the processor: Windows' own software renderer (Direct3D 11 WARP, "Microsoft Basic Render Driver"). The graphics card is never opened."""
import ctypes as C, struct
import numpy as np
from ctypes import wintypes as W
d3d, comp = C.WinDLL("d3d11"), C.WinDLL("d3dcompiler_47")
P = C.c_void_p


def call(obj, index, *args, types=()):
    table = C.cast(C.cast(obj, C.POINTER(P))[0], C.POINTER(P))
    return C.WINFUNCTYPE(C.c_long, P, *types)(table[index])(obj, *args)


def void(obj, index, *args, types=()):
    table = C.cast(C.cast(obj, C.POINTER(P))[0], C.POINTER(P))
    C.WINFUNCTYPE(None, P, *types)(table[index])(obj, *args)


def ok(hr, what):
    if hr & 0x80000000: raise RuntimeError("%s failed: %08x" % (what, hr & 0xffffffff))


U = C.c_uint
class Desc2D(C.Structure): _fields_ = [(n, U) for n in ("w", "h", "mips", "array", "format", "samples", "quality", "usage", "bind", "cpu", "misc")]
class DescBuf(C.Structure): _fields_ = [(n, U) for n in ("size", "usage", "bind", "cpu", "misc", "stride")]
class Data(C.Structure): _fields_ = [("p", P), ("row", U), ("slice", U)]
class Port(C.Structure): _fields_ = [(n, C.c_float) for n in "xywh"] + [("lo", C.c_float), ("hi", C.c_float)]
class Samp(C.Structure): _fields_ = [("filter", U), ("u", U), ("v", U), ("w", U), ("bias", C.c_float), ("aniso", U), ("cmp", U), ("border", C.c_float * 4), ("lo", C.c_float), ("hi", C.c_float)]


class Warp:
    def __init__(self):
        self.dev, self.ctx = P(), P()
        level = U()
        ok(d3d.D3D11CreateDevice(None, 5, None, 0, None, 0, 7, C.byref(self.dev), C.byref(level), C.byref(self.ctx)), "device")      # 5 = D3D_DRIVER_TYPE_WARP
        self.keep = []

    def compile(self, code, entry, target):
        blob, err = P(), P(); raw = code.encode()
        hr = comp.D3DCompile(raw, C.c_size_t(len(raw)), None, None, None, entry.encode(), target.encode(), U(1 << 15 | 1 << 12 if 0 else 1 << 15), U(0), C.byref(blob), C.byref(err))
        def text(b):
            t = C.cast(C.cast(b, C.POINTER(P))[0], C.POINTER(P))
            p, n = C.WINFUNCTYPE(P, P)(t[3])(b), C.WINFUNCTYPE(C.c_size_t, P)(t[4])(b)
            return C.string_at(p, n)
        if hr & 0x80000000: raise RuntimeError(text(err).decode()[:3000])
        return text(blob)

    def texture(self, img):
        """RGBA8 with all mips."""
        mips = [img.astype(np.float32)]
        while mips[-1].shape[0] > 1:
            a = mips[-1]; mips.append((a[::2, ::2] + a[1::2, ::2] + a[::2, 1::2] + a[1::2, 1::2]) / 4)
        raw = [np.ascontiguousarray((m + 0.5).astype(np.uint8)) for m in mips]; n = img.shape[0]
        data = (Data * len(raw))(*[Data(m.ctypes.data, m.shape[1] * 4, 0) for m in raw])
        tex, view = P(), P()
        ok(call(self.dev, 5, C.byref(Desc2D(n, n, len(raw), 1, 28, 1, 0, 0, 8, 0, 0)), data, C.byref(tex), types=(P, P, P)), "texture")
        ok(call(self.dev, 7, tex, None, C.byref(view), types=(P, P, P)), "view")
        return view

    def draw(self, code, w, h, constants, textures):
        """code: entry points Vs, Ps; returns h x w x 4 floats."""
        ctx, dev = self.ctx, self.dev
        vs, ps = P(), P(); a, b = self.compile(code, "Vs", "vs_5_0"), self.compile(code, "Ps", "ps_5_0")
        ok(call(dev, 12, a, C.c_size_t(len(a)), None, C.byref(vs), types=(C.c_char_p, C.c_size_t, P, P)), "vs"); ok(call(dev, 15, b, C.c_size_t(len(b)), None, C.byref(ps), types=(C.c_char_p, C.c_size_t, P, P)), "ps")
        target, stage, rtv = P(), P(), P()
        ok(call(dev, 5, C.byref(Desc2D(w, h, 1, 1, 2, 1, 0, 0, 32, 0, 0)), None, C.byref(target), types=(P, P, P)), "target")
        ok(call(dev, 5, C.byref(Desc2D(w, h, 1, 1, 2, 1, 0, 3, 0, 0x20000, 0)), None, C.byref(stage), types=(P, P, P)), "stage")
        ok(call(dev, 9, target, None, C.byref(rtv), types=(P, P, P)), "rtv")
        views = (P * max(len(textures), 1))(*textures)
        smp = P(); ok(call(dev, 23, C.byref(Samp(0x55, 1, 1, 1, 0, 8, 1, (C.c_float * 4)(), 0, 99)), C.byref(smp), types=(P, P)), "sampler")
        result = []
        for c in constants:      # one frame per set of constants
            raw = np.asarray(c, np.float32).tobytes(); raw += b"\0" * (-len(raw) % 16)
            buf = P(); hold = C.create_string_buffer(raw, len(raw))
            ok(call(dev, 3, C.byref(DescBuf(len(raw), 0, 4, 0, 0, 0)), C.byref(Data(C.addressof(hold), 0, 0)), C.byref(buf), types=(P, P, P)), "constants")
            void(ctx, 11, vs, None, 0, types=(P, P, U)); void(ctx, 9, ps, None, 0, types=(P, P, U))
            void(ctx, 16, 0, 1, C.byref(buf), types=(U, U, P)); void(ctx, 8, 0, len(textures), views, types=(U, U, P)); void(ctx, 10, 0, 1, C.byref(smp), types=(U, U, P))
            void(ctx, 24, 4, types=(U,))                                                   # triangle list
            void(ctx, 33, 1, C.byref(rtv), None, types=(U, P, P)); void(ctx, 44, 1, C.byref(Port(0, 0, w, h, 0, 1)), types=(U, P))
            void(ctx, 13, 3, 0, types=(U, U)); void(ctx, 47, stage, target, types=(P, P))
            m = Data(); ok(call(ctx, 14, stage, 0, 1, 0, C.byref(m), types=(P, U, U, U, P)), "map")
            result.append(np.stack([np.frombuffer(C.string_at(m.p + y * m.row, w * 16), np.float32).reshape(w, 4) for y in range(h)]))
            void(ctx, 15, stage, 0, types=(P, U))
        return result

    def name(self):
        """The adapter behind the device, to show that it is the software one."""
        class Guid(C.Structure): _fields_ = [("a", C.c_uint32), ("b", C.c_uint16), ("c", C.c_uint16), ("d", C.c_ubyte * 8)]
        iid = Guid(0x54ec77fa, 0x1377, 0x44e6, (C.c_ubyte * 8)(0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c)); dxgi, ad = P(), P()
        ok(call(self.dev, 0, C.byref(iid), C.byref(dxgi), types=(P, P)), "dxgi"); ok(call(dxgi, 7, C.byref(ad), types=(P,)), "adapter")
        raw = C.create_string_buffer(400); ok(call(ad, 8, raw, types=(P,)), "desc")
        return raw.raw[:256].decode("utf-16").split("\0")[0]


if __name__ == "__main__":
    w = Warp(); print(w.name())
    r = w.draw("cbuffer c:register(b0){float4 k;} float4 Vs(uint i:SV_VertexID):SV_Position{return float4(float2(i>>1,i&1)*4-1,0,1);} float4 Ps(float4 p:SV_Position):SV_Target{return float4(p.xy,k.xy);}", 8, 4, [[1, 2, 3, 4]], [])
    print(r[0][3, 7])
