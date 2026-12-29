"""The motion and the glow of the Velbert living things, written once.

BODY and GLOW are plain shader code. The game runs them in M_VEL_LIV (World Position Offset, emissive colour). Python compiles the same text as C
(twin()), so previews, bounds and sounds follow exactly what the player sees: a hammer blow is heard when the hammer lands.
Everything repeats after LOOP seconds, the length of every sound loop.

Vertex data (UV channels; the FBX importer stores V as 1 - v):
  0 atlas   1 (glow program, glow phase)   2 (type, weight)   3 pivot (x, y)   4 (pivot z, amount)   5 (cycles per loop, phase)   6 axis (yaw, pitch) in degrees, Unreal local space
Amount: degrees for turns, cm for travel, cm/s for sparks, wheel radius for WHEEL. Phase: radians for waves, share of a cycle for the cyclic ones (TRIP SLAM PUMP DRIFT FALL SPARK).
Custom primitive data: see SLOTS (the same numbers are in VelbertLivingProp.h).
"""
import ctypes
import math
import os
import subprocess

try:
    import numpy as np
except ImportError:                       # Unreal's Python: only the shader text is needed there
    np = None

LOOP = 24.0
SLOTS = dict(Phase=17, Stop=18, GlowFrom=19, GlowTo=20, GlowTime=21, Soot=22, Distance=23)
RUN_OUT, GLOW_FADE = 0.7, 0.9           # seconds: a stopped machine runs out, a lamp fades
(STATIC, CLOTH, FLAG, SWING, SPIN, TRIP, GUST, ORBIT, SWEEP, SLAM, WHEEL, CONVEY, DRIFT, FALL, PUMP, SHAKE, HEAD, SPARK) = range(18)
NAMES = "STATIC CLOTH FLAG SWING SPIN TRIP GUST ORBIT SWEEP SLAM WHEEL CONVEY DRIFT FALL PUMP SHAKE HEAD SPARK".split()
(DARK, FURNACE, WELD, BULB, EMBER, IRON, FIRE, BEAM, SPARKLE, FORGE, CONE, GLINT) = range(12)
# How bright each program is (1 = white on the screen of the light rig, version 2). Solid parts multiply it with their atlas colour, light cards with their shape.
STRENGTH = (0.0, 2.6, 9.0, 5.0, 2.4, 2.8, 2.6, 0.075, 6.0, 2.8, 0.13, 0.8)
CYCLIC = (TRIP, SLAM, PUMP, DRIFT, FALL, SPARK, CONVEY)
TRIP_AT, TRIP_FALL = 0.70, 0.075         # share of the cycle at which the cam lets go, and the time the fall takes
SHUT_AT, SHUT_TIME, BOUNCE = 0.62, 0.035, 70.0
PRESS = 0.62                             # bellows: share of the cycle in which they are pressed
WELD_CYCLES, WELD_ON = 5, 0.46           # arcs per loop, share of a cycle that burns
HAMMER, BELLOWS = 16, 6                  # cycles per loop of the trip hammer and the bellows
HEAD_KEYS = ((0.0, 0.0), (2.6, 0.0), (2.95, -0.85), (6.4, -0.85), (6.75, -0.55), (8.9, -0.55), (9.5, 0.95), (13.8, 0.95), (14.1, 0.70), (16.0, 0.70), (16.6, 0.10), (20.2, 0.10), (20.5, -0.25), (22.8, -0.25), (23.2, 0.0), (24.0, 0.0))

# In: L (local position), ty w piv amt n ph yaw pit (decoded), t (0..24), Gate (wind setting), Dist (train).  Out: return offset (local cm)
BODY = """
float3 ax = float3(cos(pit) * cos(yaw), cos(pit) * sin(yaw), sin(pit));
float u = t * 0.2617993878;
float3 r = L - piv;
float c = frac(n * t / 24.0 + ph);
float ts = c * 24.0 / max(n, 1.0);
if (ty == 1) {
  float k = dot(L, float3(0.011, 0.017, 0.013));
  float gust = 0.6 + 0.4 * sin(2.0 * u + ph) * sin(3.0 * u + 1.7 * ph);
  float s = 0.5 + 0.5 * (0.62 * sin(n * u - k + ph) + 0.38 * sin((2.0 * n + 3.0) * u - 1.9 * k + 2.0 * ph));
  return ax * (w * amt * s * gust * Gate);
}
if (ty == 2) {
  float s = 0.7 * sin(n * u - 6.0 * w + ph) + 0.3 * sin((2.0 * n + 1.0) * u - 11.0 * w + 2.0 * ph);
  return ax * (w * amt * s * (0.72 + 0.28 * sin(2.0 * u + ph)) * Gate);
}
if (ty == 7) {
  float3 p0 = float3(0.0, 0.0, 0.0);
  float3 p1 = float3(0.0, 0.0, 0.0);
  for (int k = 0; k < 2; k++) {
    float v = u + 0.012 * (float)k;
    float3 p = float3(sin(n * v + ph) + 0.45 * sin((2.0 * n + 1.0) * v + 2.3 * ph), 0.8 * cos(n * v + 1.3 * ph) + 0.4 * sin((2.0 * n + 3.0) * v + 0.7 * ph), 0.30 * sin((n + 2.0) * v + ph) + 0.14 * sin((3.0 * n + 1.0) * v + 3.0 * ph));
    if (k == 0) p0 = p; else p1 = p;
  }
  float h = atan2(p1.y - p0.y, p1.x - p0.x);
  float beat = sin(216.0 * u + 5.0 * ph) * w * pit * 57.29578;
  return p0 * amt + float3(r.x * cos(h) - r.y * sin(h), r.x * sin(h) + r.y * cos(h), r.z + beat) - r;
}
if (ty == 11) return ax * (amt * c);
if (ty == 12 || ty == 13) {
  float s = saturate(c * 9.0) * saturate((1.0 - c) * 5.0);
  if (ty == 13) return ax * (amt * c * 0.10) + float3(0.0, 0.0, -amt * c * c) + r * (s - 1.0);
  float side = (sin(c * 9.0 + 40.0 * ph) * 0.12 + (frac(ph * 7.3) - 0.5) * 0.6) * c * amt;
  float a2 = c * 14.0 + 30.0 * ph;
  float3 spun = float3(r.x * cos(a2) - r.z * sin(a2), r.y, r.x * sin(a2) + r.z * cos(a2));
  float lift = amt * (0.13 * sin(c * 3.4) - w * c * c + 0.02 * sin(c * 21.0 + 60.0 * ph));
  return float3(ax.x * amt * c - ax.y * side, ax.y * amt * c + ax.x * side, lift) + spun * s - r;
}
if (ty == 15) return ax * (amt * w * sin(n * u + ph) * (0.8 + 0.2 * sin(3.0 * u)));
if (ty == 17) {
  float s = ts < 0.6 ? 1.0 - ts / 0.6 : 0.0;
  return ax * (amt * ts * s) + float3(0.0, 0.0, -420.0 * ts * ts * s) + r * (s - 1.0);
}
float a = 0.0;
if (ty == 3) a = radians(amt) * w * Gate * (0.65 + 0.35 * sin(2.0 * u + ph)) * (0.75 * sin(n * u + ph) + 0.25 * sin((n + 3.0) * u + 1.7 * ph));
if (ty == 4) a = n * u + ph;
if (ty == 5) {
  float q = (c - TRIP_AT) / TRIP_FALL;
  float v = q < 0.0 ? smoothstep(0.02, TRIP_AT, c) : (q < 1.0 ? 1.0 - q * q : 0.06 * abs(sin((q - 1.0) * 3.1)) * exp(-1.6 * (q - 1.0)));
  a = radians(amt) * w * v;
}
if (ty == 6) {
  float g = 0.5 + 0.5 * sin(n * u + ph);
  a = radians(amt) * w * Gate * (g * g * (0.85 + 0.15 * sin((3.0 * n + 5.0) * u)) - 0.3 + 0.10 * sin((2.0 * n + 7.0) * u + ph) * g);
}
if (ty == 9) {
  float o = c < SHUT_AT ? smoothstep(0.0, SHUT_AT, c) : 0.0;
  float q = c - SHUT_AT;
  if (q >= 0.0) o = q < SHUT_TIME ? 1.0 - (q / SHUT_TIME) * (q / SHUT_TIME) : 0.09 * abs(sin((q - SHUT_TIME) * BOUNCE)) * exp(-22.0 * (q - SHUT_TIME));
  a = radians(amt) * w * o * Gate;
}
if (ty == 10) a = Dist / max(amt, 1.0);
if (ty == 14) a = radians(amt) * w * (c < PRESS ? 1.0 - smoothstep(0.0, PRESS, c) : smoothstep(PRESS, 1.0, c));
if (ty == 16) {
  const float2 K[HEAD_COUNT] = { HEAD_TABLE };
  float v = K[0].y;
  for (int i = 1; i < HEAD_COUNT; i++) v = lerp(v, K[i].y, smoothstep(K[i - 1].x, K[i].x, t));
  a = radians(amt) * w * v;
}
if (ty == 8) {
  a = radians(amt) * w * 0.22 * (0.7 * sin(3.0 * u + ph) + 0.3 * sin(5.0 * u + 2.0 * ph));
  float b = radians(amt) * (0.72 * sin(n * u + ph) + 0.28 * sin((2.0 * n + 1.0) * u + 1.7 * ph));
  float3 q = r * cos(a) + cross(ax, r) * sin(a) + ax * (dot(ax, r) * (1.0 - cos(a)));
  return float3(q.x * cos(b) - q.y * sin(b), q.x * sin(b) + q.y * cos(b), q.z) - r;
}
float ca = cos(a);
float sa = sin(a);
return r * ca + cross(ax, r) * sa + ax * (dot(ax, r) * (1.0 - ca)) - r;
"""

# In: gl (program), gp (phase), t.  Out: linear light colour, 1 = the usual strength
GLOW = """
float u = t * 0.2617993878;
float3 none = float3(0.0, 0.0, 0.0);
if (gl == 1) return float3(1.0, 0.36, 0.07) * (0.62 + 0.24 * sin(2.0 * u + gp) + 0.12 * sin(5.0 * u + 2.0 * gp) + 0.05 * sin(37.0 * u) * sin(11.0 * u + gp));
if (gl == 2) {
  float c = frac(WELD_CYCLES * t / 24.0 + gp);
  float arc = sin(233.0 * u) * sin(371.0 * u + 1.0) + 0.35 * sin(97.0 * u);
  return c < WELD_ON ? float3(0.55, 0.78, 1.0) * (arc > -0.12 ? 0.75 + 0.5 * arc : 0.06) : none;
}
if (gl == 3 || gl == 10) {
  float dip = saturate((sin(7.0 * u + gp) * sin(11.0 * u + 2.0 * gp) - 0.72) * 6.0);
  return float3(1.0, 0.56, 0.20) * (1.0 - dip * (0.45 + 0.35 * sin(230.0 * u)));
}
if (gl == 4) return float3(1.0, 0.25, 0.04) * (0.55 + 0.28 * sin(3.0 * u + gp) + 0.17 * sin(7.0 * u + 2.0 * gp));
if (gl == 5) {
  float c = frac(HAMMER * t / 24.0 + gp);
  float since = frac(c - TRIP_AT - TRIP_FALL) * 24.0 / HAMMER;
  return float3(1.0, 0.33, 0.06) * (0.60 + 0.95 * exp(-7.0 * since));
}
if (gl == 6) return float3(1.0, 0.40, 0.09) * (0.72 + 0.20 * sin(41.0 * u + gp) * sin(23.0 * u) + 0.12 * sin(97.0 * u + gp));
if (gl == 7) return float3(0.72, 0.86, 1.0);
if (gl == 8) return float3(1.0, 0.52, 0.16);
if (gl == 9) {
  float c = frac(BELLOWS * t / 24.0 + gp);
  return float3(1.0, 0.27, 0.045) * (0.40 + 0.75 * (c < PRESS ? sin(3.14159265 * c / PRESS) : 0.0));
}
if (gl == 11) {
  float a = saturate(0.5 + 0.5 * sin(11.0 * u + gp) * sin(5.0 * u + 1.7 * gp) + 0.3 * sin(29.0 * u + 2.3 * gp));
  return float3(0.80, 0.90, 1.0) * (0.05 + 0.95 * a * a * a * a * a);
}
return none;
"""


def filled(code):
    table = ", ".join("float2(%.2f, %.2f)" % k for k in HEAD_KEYS)
    for name, value in (("HEAD_TABLE", table), ("HEAD_COUNT", str(len(HEAD_KEYS))), ("TRIP_AT", "%.3f" % TRIP_AT), ("TRIP_FALL", "%.3f" % TRIP_FALL), ("SHUT_AT", "%.3f" % SHUT_AT), ("SHUT_TIME", "%.3f" % SHUT_TIME),
                        ("BOUNCE", "%.1f" % BOUNCE), ("PRESS", "%.3f" % PRESS), ("WELD_CYCLES", "%.1f" % WELD_CYCLES), ("WELD_ON", "%.3f" % WELD_ON), ("HAMMER", "%.1f" % HAMMER), ("BELLOWS", "%.1f" % BELLOWS)):
        code = code.replace(name, value)
    return code


CLOCK = """
float Te = Stop > 0.0 && T > Stop ? Stop + RUN_OUT * (1.0 - exp(-(T - Stop) / RUN_OUT)) : T;
float t = fmod(Te + Phase, 24.0);
""".replace("RUN_OUT", "%.2f" % RUN_OUT)
HLSL_MOTION = """int ty = (int)round(A.x);
if (ty == 0) return float3(0, 0, 0);
float w = 1.0 - A.y;
float3 piv = float3(B.x, 1.0 - B.y, C.x);
float amt = 1.0 - C.y;
float n = D.x;
float ph = 1.0 - D.y;
float yaw = radians(E.x);
float pit = radians(1.0 - E.y);
""" + CLOCK + """if (ty == 7 && amt < 100.0 && GlowTo < 0.5) return piv - L;      // the moths leave a dark lamp
""" + filled(BODY)
HLSL_GLOW = """int gl = (int)round(G.x);
if (gl == 0) return float3(0, 0, 0);
float gp = 1.0 - G.y;
float Level = lerp(GlowFrom, GlowTo, saturate((T - GlowTime) / GLOW_FADE));
""".replace("GLOW_FADE", "%.2f" % GLOW_FADE) + CLOCK + "float3 Light = float3(0, 0, 0);\n" + filled(GLOW).replace("return none;", "").replace("return ", "Light = ") + "const float Bright[%d] = { %s };\nreturn Light * Level * Bright[gl];" % (len(STRENGTH), ", ".join("%.3f" % s for s in STRENGTH))

# ---- the same code as C -------------------------------------------------------------------------------------------------------
SHIM = r"""
#include <cmath>
#include <algorithm>
struct float2 { float x, y; float2(double a, double b) : x((float)a), y((float)b) {} };
struct float3 { float x, y, z; float3() : x(0), y(0), z(0) {} float3(double a, double b, double c) : x((float)a), y((float)b), z((float)c) {} };
static float3 operator+(float3 a, float3 b) { return float3(a.x + b.x, a.y + b.y, a.z + b.z); }
static float3 operator-(float3 a, float3 b) { return float3(a.x - b.x, a.y - b.y, a.z - b.z); }
static float3 operator-(float3 a) { return float3(-a.x, -a.y, -a.z); }
static float3 operator*(float3 a, double s) { return float3(a.x * s, a.y * s, a.z * s); }
static float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float3 cross(float3 a, float3 b) { return float3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double frac(double x) { return x - std::floor(x); }
static double saturate(double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static double lerp(double a, double b, double s) { return a + (b - a) * s; }
static double smoothstep(double a, double b, double x) { double q = saturate((x - a) / (b - a)); return q * q * (3 - 2 * q); }
static double radians(double x) { return x * 0.017453292519943295; }
template <class A, class B> static double max(A a, B b) { return (double)a > (double)b ? (double)a : (double)b; }
using std::sin; using std::cos; using std::abs; using std::exp; using std::atan2; using std::sqrt;
static float3 body(float3 L, int ty, float w, float3 piv, float amt, float n, float ph, float yaw, float pit, float t, float Gate, float Dist) {
BODY_HERE
}
static float3 glow(int gl, float gp, float t) {
GLOW_HERE
}
extern "C" __declspec(dllexport) void Motion(int count, const float* L, const float* D, float t, float Dist, float* out) {
  for (int i = 0; i < count; i++) { const float* p = L + 3 * i; const float* d = D + 10 * i; int ty = (int)std::floor(d[0] + 0.5f); float3 o;
    if (ty != 0) o = body(float3(p[0], p[1], p[2]), ty, d[1], float3(d[2], d[3], d[4]), d[5], d[6], d[7], (float)radians(d[8]), (float)radians(d[9]), t, 1.0f, Dist);
    out[3 * i] = o.x; out[3 * i + 1] = o.y; out[3 * i + 2] = o.z; } }
extern "C" __declspec(dllexport) void Track(int count, const float* t, const float* L, const float* d, float* out) {
  for (int i = 0; i < count; i++) { float3 o = body(float3(L[0], L[1], L[2]), (int)std::floor(d[0] + 0.5f), d[1], float3(d[2], d[3], d[4]), d[5], d[6], d[7], (float)radians(d[8]), (float)radians(d[9]), t[i], 1.0f, 0.0f);
    out[3 * i] = o.x; out[3 * i + 1] = o.y; out[3 * i + 2] = o.z; } }
extern "C" __declspec(dllexport) void Glow(int count, const int* gl, const float* gp, const float* t, float* out) {
  for (int i = 0; i < count; i++) { float3 o = glow(gl[i], gp[i], t[i]); out[3 * i] = o.x; out[3 * i + 1] = o.y; out[3 * i + 2] = o.z; } }
"""
WORK = "V:/RR_Velbert/living/twin/"
_LIB = None


def twin():
    """The compiled motion; built again when the text above changes."""
    global _LIB
    if _LIB is not None:
        return _LIB
    import glob
    import hashlib
    source = SHIM.replace("BODY_HERE", filled(BODY)).replace("GLOW_HERE", filled(GLOW))
    name = "motion_" + hashlib.md5(source.encode()).hexdigest()[:10]
    if not os.path.exists(WORK + name + ".dll"):
        os.makedirs(WORK, exist_ok=True)
        with open(WORK + name + ".cpp", "w") as f:
            f.write(source)
        found = sorted(glob.glob("C:/Program Files*/Microsoft Visual Studio/*/*/VC/Auxiliary/Build/vcvars64.bat"))
        if not found:
            raise RuntimeError("no Visual Studio compiler found")
        with open(WORK + name + ".bat", "w") as f:
            f.write('@call "%s" >nul\n@cl /nologo /O2 /LD /EHsc /wd4244 /wd4305 %s.cpp /Fe%s.dll\n' % (found[-1].replace("/", "\\"), name, name))
        done = subprocess.run(["cmd", "/c", (WORK + name + ".bat").replace("/", "\\")], cwd=WORK, capture_output=True, text=True)
        if not os.path.exists(WORK + name + ".dll"):
            raise RuntimeError(done.stdout + done.stderr)
    _LIB = ctypes.CDLL(WORK + name + ".dll")
    return _LIB


def _p(a, kind=ctypes.c_float):
    return a.ctypes.data_as(ctypes.POINTER(kind))


def offsets(L, D, seconds, distance=0.0):
    """L (n, 3) Unreal local cm, D (n, 10) = UV pairs 2..6 as (type, weight, px, py, pz, amount, cycles, phase, yaw, pitch)."""
    L, D = np.ascontiguousarray(L, np.float32), np.ascontiguousarray(D, np.float32)
    out = np.zeros((len(L), 3), np.float32)
    twin().Motion(len(L), _p(L), _p(D), ctypes.c_float(seconds % LOOP), ctypes.c_float(distance), _p(out))
    return out


def track(times, kind, pivot=(0, 0, 0), axis=(0, 0), amount=1.0, cycles=1.0, phase=0.0, weight=1.0, point=(0, 0, 0)):
    """Path of one point over an array of times: what the sound generator listens to."""
    times = np.ascontiguousarray(times, np.float32)
    data = np.array([kind, weight, *pivot, amount, cycles, phase, *axis], np.float32)
    out = np.zeros((len(times), 3), np.float32)
    twin().Track(len(times), _p(times), _p(np.array(point, np.float32)), _p(data), _p(out))
    return out


def turn(times, kind, amount=1.0, cycles=1.0, phase=0.0):
    """Angle (degrees) of a turning part over time."""
    p = track(times, kind, axis=(0, 90), amount=amount, cycles=cycles, phase=phase, point=(100, 0, 0))
    return np.degrees(np.arctan2(p[:, 1], 100 + p[:, 0]))


def glow(program, phase, seconds):
    program = np.ascontiguousarray(program, np.int32)
    phase = np.ascontiguousarray(np.broadcast_to(np.asarray(phase, np.float32), program.shape))
    seconds = np.ascontiguousarray(np.broadcast_to(np.asarray(seconds, np.float32) % LOOP, program.shape))
    out = np.zeros((len(program), 3), np.float32)
    twin().Glow(len(program), _p(program, ctypes.c_int32), _p(phase), _p(seconds), _p(out))
    return out


def cycle_times(cycles, phase, share):
    """Seconds in the loop at which a cyclic motion passes `share` of its cycle."""
    return sorted(((k + share - phase) % cycles) * LOOP / cycles for k in range(int(cycles)))


if __name__ == "__main__":
    t = np.linspace(0, LOOP, 24001)[:-1]
    for kind in range(1, len(NAMES)):
        p = track(t, kind, pivot=(5, 0, 80), axis=(20, 30), amount=30.0, cycles=6, phase=0.4, point=(60, 10, 0))
        seam = np.linalg.norm(p[0] - p[-1])
        step = np.linalg.norm(np.diff(p, axis=0), axis=1)
        print("%-7s travel %7.1f cm   seam step %6.2f   largest step %6.2f" % (NAMES[kind], np.linalg.norm(p - p[0], axis=1).max(), seam, step.max()))
    hits = cycle_times(HAMMER, 0.0, TRIP_AT + TRIP_FALL)
    a = turn(t, TRIP, 20, HAMMER)
    print("hammer lands at", [round(h, 3) for h in hits[:4]], "angle there", [round(float(a[int(h * 1000)]), 2) for h in hits[:4]], "highest", round(float(a.max()), 1))
    g = glow(np.full(len(t), WELD), 0.0, t)
    print("weld lit %.0f %% of the time" % (100 * (g[:, 2] > 0.3).mean()))
