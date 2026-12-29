"""Pictures of the glass shaders without Unreal and without the graphics card: the real shader code runs on the processor (warp.py) on simple stand-in shapes, lit much like Unreal does.
python preview_glass.py head|plate|growth [name=value ...]      -> Saved/PurpleFaction/glass_test/materials/preview_<shape>.png
Each sheet: close up, turned camera, game size (30 m, 1080p, 90 degrees, shown twice as big), and the same under a low evening sun."""
import sys, time
import numpy as np
from PIL import Image, ImageDraw
from glass_common import *
from warp import Warp
SHAPE = sys.argv[1]
SET = dict(a.split("=") for a in sys.argv[2:])
TEX = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/tex/T_PD_Wet_%s.png"

phi = (1 + 5 ** .5) / 2
V0 = np.array([(0, a, b * phi) for a in (1, -1) for b in (1, -1)] + [(a, b * phi, 0) for a in (1, -1) for b in (1, -1)] + [(b * phi, 0, a) for a in (1, -1) for b in (1, -1)]) / np.hypot(1, phi)
c, s = V0[0][2], V0[0][1]; turn = np.array([[1, 0, 0], [0, c, -s], [0, s, c]]); V0 = V0 @ turn.T                    # one corner on top, as in Blender
D2 = ((V0[:, None] - V0[None]) ** 2).sum(-1); near = D2[D2 > 1e-6].min() * 1.01
EDGES = [(i, j) for i in range(12) for j in range(i) if D2[i, j] < near]
FACES = [(i, j, k) for i in range(12) for j in range(i) for k in range(j) if max(D2[i, j], D2[j, k], D2[i, k]) < near]
arr = lambda name, a: "static const float3 %s[%d] = {%s};\n" % (name, len(a), ", ".join("float3(%.5f,%.5f,%.5f)" % tuple(v) for v in a))
FN = np.array([V0[list(q)].sum(0) for q in FACES]); FN /= np.linalg.norm(FN, axis=1)[:, None]

SCENE = """
cbuffer Frame : register(b0) { float4 Cam, Right, Up, Fwd, Sun, SunCol, Res; float4 Extra; };
Texture2D Flow : register(t0); Texture2D Film : register(t1); Texture2D Fold : register(t2); SamplerState Smp : register(s0);
float4 Vs(uint i : SV_VertexID) : SV_Position { return float4(float2(i >> 1, i & 1) * 4 - 1, 0, 1); }
float H1(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5); }
float Noise(float2 p) { float2 i = floor(p), f = p - i; f = f * f * (3 - 2 * f); return lerp(lerp(H1(i), H1(i + float2(1, 0)), f.x), lerp(H1(i + float2(0, 1)), H1(i + 1), f.x), f.y); }
// Sky with soft clouds, street below the horizon; rough = how blurred
float3 Sky(float3 d, float rough)
{
	float dusk = SunCol.w;
	float3 zen = lerp(float3(0.22, 0.30, 0.46), float3(0.16, 0.19, 0.32), dusk), hor = lerp(float3(0.62, 0.62, 0.66), float3(0.80, 0.52, 0.34), dusk), gnd = float3(0.085, 0.080, 0.070);
	float w = 0.04 + rough * 0.8;
	float3 c = lerp(hor, zen, smoothstep(0.0, 0.8 + rough, d.z));
	float2 q = d.xy / max(d.z + 0.25, 0.1) * 1.3;
	c *= lerp(lerp(0.65, 1.45, smoothstep(0.35, 0.7, 0.65 * Noise(q * 1.5) + 0.35 * Noise(q * 3.7))), 1, saturate(rough * 2.2));
	return lerp(gnd, c, smoothstep(-w, w, d.z + 0.02));
}
float3 Light(float3 pos, float3 v, float3 n, float3 base, float metal, float rough, float spec, float ao, float3 glow, float shadow)
{
	float3 f0 = lerp(0.08 * spec, base, metal), dif = base * (1 - metal), l = Sun.xyz, h = normalize(l + v);
	float nl = saturate(dot(n, l)), nv = saturate(abs(dot(n, v)) + 1e-5), nh = saturate(dot(n, h)), vh = saturate(dot(v, h));
	float a = max(rough * rough, 0.002), a2 = a * a, dd = (nh * a2 - nh) * nh + 1, D = a2 / (3.14159 * dd * dd);
	float vis = 0.5 / (nl * (nv * (1 - a) + a) + nv * (nl * (1 - a) + a) + 1e-5), fc = pow(1 - vh, 5);
	float3 F = saturate(50 * f0.g) * fc + (1 - fc) * f0;
	float3 c = (dif / 3.14159 + min(D * vis, 400) * F) * SunCol.xyz * nl * shadow;
	c += dif * Sky(n, 1.0) * ao;
	float4 r = rough * float4(-1, -0.0275, -0.572, 0.022) + float4(1, 0.0425, 1.04, -0.04); float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
	float2 ab = float2(-1.04, 1.04) * a004 + r.zw;
	c += (f0 * ab.x + saturate(50 * f0.g) * ab.y) * Sky(reflect(-v, n), rough) * saturate(ao + 0.3);
	return c + glow * 3;
}
float3 Street(float3 pos, float3 v, float shadow)
{
	float2 b = pos.xy / float2(24, 12); b.x += 0.5 * fmod(abs(floor(b.y)), 2); float2 f = abs(frac(b) - 0.5); float far = saturate(length(Cam.xyz - pos) / 2500);
	float gap = lerp(smoothstep(0.42, 0.48, max(f.x, f.y)), 0.2, far);
	return Light(pos, v, float3(0, 0, 1), lerp(0.10 + 0.05 * H1(floor(b)) * (1 - far), 0.03, gap) * float3(1.05, 1, 0.9), 0, 0.85, 0.3, 1, 0, shadow);
}
"""
MAIN = """
float4 Ps(float4 p : SV_Position) : SV_Target
{
	float2 q = (p.xy + Extra.xy - 0.5 * Res.xy) / Res.z; float3 d = normalize(Fwd.xyz + Right.xyz * q.x - Up.xyz * q.y);
	View.MaterialTextureDerivativeMultiply = 1; View.AtmosphereLightDirection[0] = float4(Sun.xyz, 0);
	FParam Pa; Pa.CameraVector = -d; Pa.TangentToWorld = float3x3(1, 0, 0, 0, 1, 0, 0, 0, 1);
	float3 g = Cam.xyz - d * Cam.z / d.z;
	return float4(d.z < 0 ? Shape(d, g, Pa) : Sky(d, 0), 1);
}
"""
HEAD = arr("FN", FN) + arr("EA", [V0[i] for i, j in EDGES]) + arr("EB", [V0[j] for i, j in EDGES]) + """
static const float3 C0 = float3(0, 0, 195), R0 = float3(57.2, 57.2, 72.8); static const float In = 0.79465;
bool Ico(float3 o, float3 d, out float t) { float a = -1e9, b = 1e9; for (int i = 0; i < 20; ++i) { float k = dot(FN[i], d), m = In * 0.97 - dot(FN[i], o), s = m / k; if (k < 0) { a = max(a, s); } else { b = min(b, s); } } t = a; return a < b && b > 0; }
float Rib(float3 o, float3 d, float3 a, float3 b, float r) { float3 ba = b - a, oa = o - a; float bb = dot(ba, ba), bd = dot(ba, d), bo = dot(ba, oa), rd = dot(d, oa), oo = dot(oa, oa);
	float A = bb - bd * bd, B = bb * rd - bo * bd, C = bb * oo - bo * bo - r * r * bb, h = B * B - A * C; if (h < 0) return 1e9; float t = (-B - sqrt(h)) / A, y = bo + t * bd; if (y > 0 && y < bb) return t;
	float3 oc = y <= 0 ? oa : o - b; B = dot(d, oc); C = dot(oc, oc) - r * r; h = B * B - C; return h > 0 ? -B - sqrt(h) : 1e9; }
float3 Shape(float3 d, float3 g, FParam Pa)
{
	float3 o = (Cam.xyz - C0) / R0, e = d / R0; float t; bool hit = Ico(o, e, t);
	float ts; bool dark = Ico((g - C0) / R0, Sun.xyz / R0, ts);
	float3 col = Street(g, -d, dark ? 0.0 : 1.0);
	float3 P = Cam.xyz + d * t, pn = (P - C0) / R0; float3 n = 0; for (int i = 0; i < 20; ++i) n += FN[i] / R0 * exp(130 * (dot(FN[i], pn) - In)); n = normalize(n);
	float3 N = n, Gl = 0; float Ro = 0, Sp = 0;
	float3 base = FnSpecimen(P, Cam.xyz - P, n, n, PARAMS, N, Gl, Ro, Sp, Pa);
	if (hit) col = Light(P, -d, N, base, 0, Ro, Sp, 1, Gl, 1);
	float tr = 1e9; int k = 0; for (int j = 0; j < 30; ++j) { float x = Rib(Cam.xyz, d, C0 + EA[j] * R0 * 0.99, C0 + EB[j] * R0 * 0.99, 4.6); if (x < tr) { tr = x; k = j; } }
	if (tr < 1e8 && (!hit || tr < t)) { float3 Pr = Cam.xyz + d * tr, a = C0 + EA[k] * R0, b = C0 + EB[k] * R0, ba = b - a; float3 nr = normalize(Pr - a - ba * saturate(dot(Pr - a, ba) / dot(ba, ba)));
		nr = normalize(nr + 0.25 * sin(Pr.yzx * 0.6)); col = Light(Pr, -d, nr, float3(0.045, 0.012, 0.050), 0.3, 0.32, 0.35, 0.8, 0, 1); }
	return col;
}
"""
PLATE = """
static const float3 RB = float3(170, 85, 95);
float3 Shape(float3 d, float3 g, FParam Pa)
{
	float3 o = Cam.xyz / RB, e = d / RB; float A = dot(e, e), B = dot(o, e), C = dot(o, o) - 1, h = B * B - A * C; float t = (-B - sqrt(max(h, 0))) / A;
	float3 so = g / RB, se = Sun.xyz / RB; float sb = dot(so, se), sh = sb * sb - dot(se, se) * (dot(so, so) - 1);
	float3 col = Street(g, -d, sh > 0 ? 0.0 : 1.0);
	float3 P = Cam.xyz + d * t, n = normalize(P / RB / RB);
	// plates: a grid over the back, each a pillow
	float2 uv = float2(P.x / 85.0 + 0.5, atan2(P.y, P.z) / 0.72 + 0.5), c = (frac(uv) - 0.5) * 2; float2 k = pow(abs(c), 5) * sign(c);
	float3 ay = normalize(float3(0, n.z, -n.y)); float edge = max(abs(c.x), abs(c.y));
	float3 np = normalize(n + float3(1, 0, 0) * k.x * 1.2 + ay * k.y * 1.2);
	float3 N = np, oil = FnVolcanic(P, Cam.xyz - P, np, PARAMS, N, Pa); float Ro = 0, Sp = 0, Me = 0; float3 Nw = N;
	float3 base = FnVolcanicEnd(N, oil, PARAMS2, Nw, Ro, Sp, Me, Pa);
	if (h > 0 && P.z > 0) col = edge < 0.93 ? Light(P, -d, Nw, base, Me, Ro, Sp, saturate(1.4 - edge * 0.6), 0, 1) : Light(P, -d, n, float3(0.045, 0.012, 0.050), 0.3, 0.35, 0.3, 0.3, 0, 1);
	return col;
}
"""
GROWTH = """
float Tall(float2 p, float lod) { float r = length(p) / 500 + 0.25 * (Noise(p / 90) - 0.5); float m = smoothstep(1.0, 0.72, r); return m * (14 + 34 * Fold.SampleLevel(Smp, p / 900, lod).z) - 2; }
float3 Shape(float3 d, float3 g, FParam Pa)
{
	float3 a = Cam.xyz + d * (50 - Cam.z) / d.z; float t = 0, span = length(g - a); bool hit = false; float3 P = g;
	for (int i = 0; i < 90; ++i) { float3 q = a + d * span * i / 90.0; if (q.z < Tall(q.xy, 1)) { hit = true; P = q; break; } }
	if (hit) { float3 lo = P - d * span / 90.0, hi = P; for (int j = 0; j < 7; ++j) { float3 m = (lo + hi) / 2; if (m.z < Tall(m.xy, 1)) hi = m; else lo = m; } P = hi; }
	float2 e = float2(4, 0); float3 n = normalize(float3(Tall(P.xy - e.xy, 1) - Tall(P.xy + e.xy, 1), Tall(P.xy - e.yx, 1) - Tall(P.xy + e.yx, 1), 8));
	float3 tx = normalize(cross(float3(0, 1, 0), n)), ty = cross(n, tx); Pa.TangentToWorld = float3x3(tx, ty, n);
	// The skin of today with a stand-in for the baked relief
	float2 Uv = P.xy / 1000 + 0.5; float4 f = Flow.Sample(Smp, P.xy / 420); float3 nm = float3((f.xy * 2 - 1) * 0.8, 0); nm.z = sqrt(saturate(1 - dot(nm.xy, nm.xy)));
	float4 mk = float4(saturate(0.35 + f.z * 1.1), smoothstep(0.35, 0.7, f.w), 0, 0);
	float3 sn = n, sg = 0; float sr = 0, ss = 0, sa = 0;
	float3 skin = FnBody(mk, Uv, nm, float3(0.25, 0.019, 0.225), 0.02, 0.3, 0, 0, 0, 5.0, 1.25, 0.48, 0, 0, Flow, Smp, Film, Smp, 0.43, 0.20, 0.14, 0.34, 1.6, 0.22, 1.0, sn, sg, sr, ss, sa, Pa);
	float4 st = 0; float3 bent = n; float3 dead = FnBomb(P, P, Cam.xyz - P, n, mk.r, PARAMS, st, bent, Pa);
	float3 bt = mul(Pa.TangentToWorld, bent), N = 0, Gl = 0; float Ro = 0, Sp = 0, Ao = 0;
	float3 base = FnBombEnd(dead, st, bt, nm, mk.r, skin, sn, sr, ss, sa, sg, PARAMS2, N, Gl, Ro, Sp, Ao, Pa);
	return hit ? Light(P, -d, normalize(mul(N, Pa.TangentToWorld)), base, 0, Ro, Sp, Ao, Gl, 1) : Street(g, -d, 1);
}
"""


def params(name, over={}):
    out = []
    for n, k, v in NODES[name][1]:
        if k == "T": out.append("%s, Smp" % n)
        elif v is None: continue
        else:
            v = SET.get(n, over.get(n, v)); v = [float(x) for x in v.split(",")] if isinstance(v, str) else v
            out.append("float3(%s)" % ", ".join("%f" % x for x in v) if k == 3 else "%f" % (v[0] if isinstance(v, list) else v))
    return ", ".join(out)


FNS = {"head": ["Specimen"], "plate": ["Volcanic", "VolcanicEnd"], "growth": ["Body", "Bomb", "BombEnd"]}[SHAPE]
over = {"BurnRadius": 520, "BurnOrigin": (420, -80, 0)} if SHAPE == "growth" else {}
shape = {"head": HEAD, "plate": PLATE, "growth": GROWTH}[SHAPE].replace("PARAMS2", params(FNS[-1])).replace("PARAMS", params(FNS[1] if SHAPE == "growth" else FNS[0], over))
if "steps" in SET: B.WET, FNSTEP = B.WET, NODES["Specimen"]; NODES["Specimen"] = (FNSTEP[0].replace("I < 12", "I < " + SET["steps"]).replace("max(Gap, 0.035)", "max(Gap * 0.7, 0.004)"), *FNSTEP[1:])
code = PARAM + SCENE + "".join(function(n) for n in FNS) + shape + MAIN
aim = {"head": (0, 0, 190), "plate": (0, 0, 45), "growth": (0, 0, 10)}[SHAPE]; near_ = {"head": 230, "plate": 400, "growth": 1500}[SHAPE]
w = Warp(); t0 = time.time()
assert "Basic Render" in w.name(), "not the software renderer"
tex = [w.texture(np.asarray(Image.open(TEX % n))) for n in ("Flow", "Film", "Fold")] if True else []


def shot(W, H, dist, pitch, yaw, focal, sun, dusk, aa=4):
    p, y = np.radians(pitch), np.radians(yaw); fwd = np.array([np.cos(p) * np.cos(y), np.cos(p) * np.sin(y), -np.sin(p)])
    right = np.cross(fwd, (0, 0, 1)); right /= np.linalg.norm(right); right = -right if False else right; up = np.cross(right, fwd)
    e, a = np.radians(sun[0]), np.radians(sun[1]); s = (np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)); col = np.array((3.6, 2.2, 1.2) if dusk else (4.2, 3.9, 3.4))
    cs = [np.concatenate([[*(np.array(aim) - fwd * dist), 0], [*right, 0], [*up, 0], [*fwd, 0], [*s, 0], [*col, dusk], [W, H, focal, 0], [jx, jy, 0, 0]]) for jx, jy in [(-.375, -.125), (.125, -.375), (.375, .125), (-.125, .375)][:aa]]
    img = np.mean([np.minimum(np.nan_to_num(i[..., :3], nan=50.0), 12) for i in w.draw(code, W, H, cs, tex)], 0) * 0.95
    img = img * (2.51 * img + 0.03) / (img * (2.43 * img + 0.59) + 0.14)
    return Image.fromarray((np.clip(img, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8))


day, low = (50, -35), (12, 60)
views = [("close, day", shot(620, 460, near_, 35, 60, 620, day, 0)), ("camera turned 35 degrees", shot(620, 460, near_, 35, 95, 620, day, 0)) if SHAPE != "growth" else ("very close", shot(620, 460, 420, 50, 60, 620, day, 0)), ("close, low sun ahead", shot(620, 460, near_, 35, 60, 620, low, 1)),
         ("30 m, game camera, day (x2)", shot(310, 230, 3000, 56, 60, 960, day, 0).resize((620, 460), 0)), ("20 m, day (x2)", shot(310, 230, 2000, 56, 60, 960, day, 0).resize((620, 460), 0)), ("30 m, low sun ahead (x2)", shot(310, 230, 3000, 56, 60, 960, low, 1).resize((620, 460), 0))]
sheet = Image.new("RGB", (620 * 3, 460 * 2))
for i, (t, im) in enumerate(views):
    ImageDraw.Draw(im).text((8, 6), t, fill=(255, 255, 255)); sheet.paste(im, (620 * (i % 3), 460 * (i // 3)))
if "round" in SET:      # python preview_glass.py head round=1: the game camera from eight sides, 30 m (x4), above the same close up
    sheet = Image.new("RGB", (8 * 230, 460))
    for i in range(8):
        sheet.paste(shot(58, 58, 3000, 56, 45 * i, 960, day, 0).resize((230, 230), 0), (230 * i, 0)); sheet.paste(shot(230, 230, 420, 56, 45 * i, 560, day, 0), (230 * i, 230))
if "zoom" in SET: sheet = shot(1100, 1000, near_, 35, 60, 1500, day, 0)
sheet.save(OUT + "preview_%s%s.png" % (SHAPE, SET.get("tag", ""))); print(SHAPE, "%.0f s" % (time.time() - t0))
