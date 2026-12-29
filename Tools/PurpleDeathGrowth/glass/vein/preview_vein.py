"""Pictures of the glass line without Unreal and without the graphics card: the real shader code runs on the processor (../warp.py, Windows' software renderer) on a bent worm body
with half-sunk lines (four long ones, three rings), lit much like Unreal does.   python preview_vein.py [name=value ...] [tag=x] [alarm=1] [far=1] [film=1]
-> Saved/PurpleFaction/units/glass_lines/shader/vein<tag>.png"""
import re, sys, time
import numpy as np
from PIL import Image, ImageDraw
from vein_common import *
from warp import Warp
SET = dict(a.split("=") for a in sys.argv[1:])
src = open(os.path.join(os.path.dirname(HERE), "preview_glass.py"), encoding="utf-8").read()
SCENE = re.search(r'SCENE = """(.*?)"""', src, re.S).group(1); MAIN = re.search(r'\nMAIN = """(.*?)"""', src, re.S).group(1)
TEX = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/tex/T_PD_Wet_%s.png"
# The screen derivatives of a ray hit are wrong at every outline; the size of a pixel is known here, so it is filled in.
code_, ins_, outs_ = C.NODES["Vein"]
C.NODES["Vein"] = (code_.replace("min(length(ddx(Q)), length(ddy(Q)))", "PreviewPix / LineRadius"), ins_, outs_)

WORM = """
static float PreviewPix;
static const float Rb = 240, Rw = 60, Rl = LINE;       // bend of the body, body, line (cm)
static const float Ang[4] = {0.25, 1.35, -0.85, 2.7}; static const float Ring[3] = {0.95, 1.35, 1.75};
// x = distance, y = 0 skin, 1..4 long line, 5..7 ring
float2 Map(float3 p)
{
	float phi = atan2(p.z, p.x), q = length(p.xz) - Rb; float2 c = float2(q, p.y); float r = length(c), a = atan2(c.y, c.x);
	float body = r - Rw * (1 + 0.035 * sin(phi * 34)) - 1.2 * sin(p.x * 0.13 + 2 * sin(p.y * 0.07)) * sin(p.z * 0.11);
	float2 o = 1e9;
	for (int i = 0; i < 4; ++i) { float d = length(c - (Rw + 0.1 * Rl) * float2(cos(Ang[i]), sin(Ang[i]))) - Rl; if (d < o.x) o = float2(d, 1 + i); }
	if (ONLYLINES < 0.5) for (int j = 0; j < 3; ++j) { float d = length(float2(r - Rw, (phi - Ring[j]) * (Rb + q))) - Rl * 0.8; if (d < o.x) o = float2(d, 5 + j); }
	// the skin rises in a lip along the line, and is dug out under it
	body -= 4.5 * exp(-pow((o.x - 1.0) / 4.5, 2)); body = max(body, -(o.x - 0.3));
	return body < o.x ? float2(body, 0) : o;
}
float3 Shape(float3 d, float3 g, FParam Pa)
{
	float t = max(length(Cam.xyz) - 420, 1); float2 m = 0; bool hit = false;
	for (int i = 0; i < 160; ++i) { m = Map(Cam.xyz + d * t); if (m.x < 0.02) { hit = true; break; } t += m.x * 0.7; if (t > length(g - Cam.xyz)) break; }
	float ts = 4; bool dark = false; float3 P = hit ? Cam.xyz + d * t : g;
	float2 e = float2(0.15, 0);
	float3 n = normalize(float3(Map(P + e.xyy).x - Map(P - e.xyy).x, Map(P + e.yxy).x - Map(P - e.yxy).x, Map(P + e.yyx).x - Map(P - e.yyx).x));
	for (int k = 0; k < 70; ++k) { float s = Map(P + (hit ? n : float3(0, 0, 1)) * 0.6 + Sun.xyz * ts).x; if (s < 0.05) { dark = true; break; } ts += max(s * 0.8, 0.5); if (ts > 700) break; }
	if (!hit) return Street(g, -d, dark ? 0.0 : 1.0);
	float ao = saturate(0.35 + 0.65 * Map(P + n * 9).x / 9);
	if (m.y < 0.5)
	{
		float2 w = float2(atan2(P.z, P.x) * 2.4, atan2(P.y, length(P.xz) - Rb) * 0.6); float4 f = Fold.SampleGrad(Smp, w * 0.75, float2(PreviewPix / 100, 0), float2(0, PreviewPix / 100));
		float2 s = (f.xy * 2 - 1) * 0.8; float3 al = normalize(float3(-P.z, 0, P.x)), ar = cross(n, al); float3 nn = normalize(n + al * s.x + ar * s.y);
		return Light(P, -d, nn, lerp(float3(0.010, 0.0045, 0.012), float3(0.036, 0.010, 0.040), f.z), 0.0, 0.44, 0.30, ao * lerp(0.5, 1, f.z), 0, dark ? 0.0 : 1.0);
	}
	float phi = atan2(P.z, P.x), q = length(P.xz) - Rb; float2 c = float2(q, P.y); float3 T, B; float2 Uv; float Ra = Rl;
	if (m.y < 4.5) { int i = (int)(m.y - 0.5); B = float3(-sin(phi), 0, cos(phi)); T = cross(B, n); float2 k = c - Rw * float2(cos(Ang[i]), sin(Ang[i])); Uv = float2(atan2(k.y, k.x) / 6.2832, phi * (Rb + Rw * cos(Ang[i])) / 100 + i * 0.37); }
	else { int j = (int)(m.y - 4.5); float a = atan2(c.y, c.x); float3 rad = float3(cos(phi), 0, sin(phi)); B = -sin(a) * rad + cos(a) * float3(0, 1, 0); T = cross(B, n); Ra = Rl * 0.8; Uv = float2(atan2((phi - Ring[j]) * (Rb + q), length(c) - Rw) / 6.2832, a * Rw / 100 + j * 0.61); }
	B = normalize(B - n * dot(B, n)); T = normalize(T); Pa.TangentToWorld = float3x3(T, B, n);
	float3 N = 0, Gl = 0; float Ro = 0, Sp = 0, Me = 0;
	float3 base = FnVein(Uv, Extra.z, PARAMS, N, Gl, Ro, Sp, Me, Pa);
	return Light(P, -d, normalize(mul(N, Pa.TangentToWorld)), base, Me, Ro, Sp, ao, Gl, dark ? 0.0 : 1.0);
}
"""


def params():
    out = []
    for n, k, v in S.VEIN_IN[2:]:
        v = SET.get(n, v); v = [float(x) for x in v.split(",")] if isinstance(v, str) else v
        if n == "Alarm": out.append("Extra.w")
        elif n == "LineRadius": out.append("Ra")
        else: out.append("float3(%s)" % ", ".join("%f" % x for x in v) if k == 3 else "%f" % (v[0] if isinstance(v, list) else v))
    return ", ".join(out)


w = Warp(); t0 = time.time(); assert "Basic Render" in w.name(), "not the software renderer"
code = C.PARAM + SCENE + WORM.split("float3 Shape(")[0] + C.function("Vein") + "float3 Shape(" + WORM.split("float3 Shape(")[1] + MAIN
code = code.replace("PARAMS", params()).replace("LINE;", SET.get("LineRadius", "8.0") + ";").replace("ONLYLINES", SET.get("lines", "0")).replace("static float PreviewPix;", "")
code = code.replace("float3 Shape(float3 d, float3 g, FParam Pa)\n{", "float3 Shape(float3 d, float3 g, FParam Pa)\n{\n\tPreviewPix = length(Cam.xyz - float3(0, 0, 240)) / Res.z;").replace("static FView View;", "static FView View; static float PreviewPix;")
tex = [w.texture(np.asarray(Image.open(TEX % n))) for n in ("Flow", "Film", "Fold")]
AIM = (0, 0, 245)


def shot(W, H, dist, pitch, yaw, focal, sun, dusk, alarm=0.0, when=3.0, aim=AIM, aa=4):
    p, y = np.radians(pitch), np.radians(yaw); fwd = np.array([np.cos(p) * np.cos(y), np.cos(p) * np.sin(y), -np.sin(p)])
    right = np.cross(fwd, (0, 0, 1)); right /= np.linalg.norm(right); up = np.cross(right, fwd)
    e, a = np.radians(sun[0]), np.radians(sun[1]); s = (np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)); col = np.array((3.6, 2.2, 1.2) if dusk else (4.2, 3.9, 3.4))
    cs = [np.concatenate([[*(np.array(aim) - fwd * dist), 0], [*right, 0], [*up, 0], [*fwd, 0], [*s, 0], [*col, dusk], [W, H, focal, 0], [jx, jy, when, alarm]]) for jx, jy in [(-.375, -.125), (.125, -.375), (.375, .125), (-.125, .375)][:aa]]
    img = np.mean([np.minimum(np.nan_to_num(i[..., :3], nan=50.0), 12) for i in w.draw(code, W, H, cs, tex)], 0) * 0.95
    img = img * (2.51 * img + 0.03) / (img * (2.43 * img + 0.59) + 0.14)
    return Image.fromarray((np.clip(img, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8))


day, low, W, H = (50, -35), (12, 60), 640, 460
if __name__ == "__main__":
    al = float(SET.get("alarm", 0))
    game = lambda d, sun, dusk, **k: shot(W // 2, H // 2, d, 56, 60, 960, sun, dusk, **k).resize((W, H), 0)
    views = [("near, day", shot(W, H, 420, 35, 60, 620, day, 0, al)), ("very near", shot(W, H, 210, 45, 80, 620, day, 0, al)), ("near, low sun ahead", shot(W, H, 420, 35, 60, 620, low, 1, al)),
             ("Alarm 1", shot(W, H, 420, 35, 60, 620, day, 0, 1.0)), ("Alarm 1, 0.3 s later", shot(W, H, 420, 35, 60, 620, day, 0, 1.0, 3.3)), ("low sun behind the camera", shot(W, H, 420, 35, 60, 620, (12, 240), 1, al)),
             ("25 m, game camera (x2)", game(2500, day, 0)), ("40 m, day (x2)", game(4000, day, 0)), ("30 m, low sun ahead (x2)", game(3000, low, 1))]
    sheet = Image.new("RGB", (W * 3, H * 3))
    for i, (t, im) in enumerate(views):
        ImageDraw.Draw(im).text((8, 6), t, fill=(255, 255, 255)); sheet.paste(im, (W * (i % 3), H * (i // 3)))
    sheet.save(OUT + "vein%s.png" % SET.get("tag", "")); print("%.0f s" % (time.time() - t0))
