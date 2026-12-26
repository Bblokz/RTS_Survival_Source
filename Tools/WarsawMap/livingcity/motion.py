"""The motion of the Warsaw living objects, written once and used twice: HLSL for the vertex shader (M_WAR_LCT_Shader, World Position
Offset) and python twins for the sound generator, so a hinge squeaks at the moment the mesh swings. Change both together.

Every motion repeats exactly after LOOP seconds, the length of every sound loop. Custom primitive data of a component:
  17 PhaseSeconds (added to the clock)   18 RateMinusOne (whole numbers only: 1 = double speed)   19 Stillness (0.5 = only cloth moves, 1 = no motion)
  20 Char (0..1: how burnt; read by the pixel shader)
Unset data is 0, which is "normal speed, moving". Instances of an instanced mesh get their own random phase.

Vertex data (UV channels; the FBX importer stores V as 1 - v, the shader turns it back):
  0 atlas   1 lightmap copy   2 (type, weight)   3 pivot (x, y)   4 (pivot z, amount)   5 (cycles per loop, phase rad)
  6 axis (yaw, pitch) in degrees, Unreal local space.   Amount: cm for cloth/flag/hoist, degrees for turns.
"""
import math

LOOP = 24.0
PHASE_SLOT, RATE_SLOT, STILL_SLOT, CHAR_SLOT = 17, 18, 19, 20
STATIC, CLOTH, FLAG, SWING, SPIN, HOIST, PISTON, ROCK, TREMBLE, WIND, PECK, DRUM = range(12)

# the grain hoist: (second, share of the lift). A sack goes up, waits, comes down.
HOIST_KEYS = ((0.0, 0.0), (2.0, 0.0), (10.0, 1.0), (13.5, 1.0), (20.0, 0.0), (24.0, 0.0))
# the clock hand: it tries to pass the minute, falls back. (second, strength)
TREMBLES = (1.0, 2.6, 5.2, 9.0, 10.1, 13.7, 17.5, 18.6, 21.9)

HLSL = """
int ty = (int)round(A.x);
if (ty == 0) return float3(0, 0, 0);
float w = 1.0 - A.y;
float3 piv = float3(B.x, 1.0 - B.y, C.x);
float amt = (1.0 - C.y);
float n = D.x;
float ph = 1.0 - D.y;
float yaw = radians(E.x);
float pit = radians(1.0 - E.y);
float3 ax = float3(cos(pit) * cos(yaw), cos(pit) * sin(yaw), sin(pit));
float t = fmod(T * (1.0 + RateMinusOne) + Phase + 24.0 * Rnd, 24.0);
float u = t * 0.2617993878;
float Soft = saturate(2.0 - 2.0 * Stillness);
float Gate = saturate(1.0 - 2.0 * Stillness);
float3 r = L - piv;
if (ty == 1) {
  float k = dot(L, float3(0.011, 0.017, 0.013));
  float gust = 0.6 + 0.4 * sin(2.0 * u + ph) * sin(3.0 * u + 1.7 * ph);
  float s = 0.5 + 0.5 * (0.62 * sin(n * u - k + ph) + 0.38 * sin((2.0 * n + 3.0) * u - 1.9 * k + 2.0 * ph));
  return ax * (w * amt * s * gust * Soft);
}
if (ty == 2) {
  float s = 0.7 * sin(n * u - 6.0 * w + ph) + 0.3 * sin((2.0 * n + 1.0) * u - 11.0 * w + 2.0 * ph);
  return ax * (w * amt * s * (0.72 + 0.28 * sin(2.0 * u + ph)) * Soft);
}
float lift = 0.0;
const float2 K[6] = { HOIST_TABLE };
for (int i = 1; i < 6; i++) if (t >= K[i - 1].x) lift = lerp(K[i - 1].y, K[i].y, smoothstep(K[i - 1].x, K[i].x, t));
if (ty == 5) return ax * (amt * w * lift * Gate);
if (ty == 6) return ax * (amt * (0.5 - 0.5 * cos(n * u + 0.2 * sin(n * u) + ph)) * Gate);
float a = 0.0;
if (ty == 3) a = radians(amt) * w * Gate * (0.65 + 0.35 * sin(2.0 * u + ph)) * (0.75 * sin(n * u + ph) + 0.25 * sin((n + 3.0) * u + 1.7 * ph));
if (ty == 4) a = (n * u + 0.2 * sin(n * u)) * Gate + ph;
if (ty == 7) a = radians(amt) * cos(n * u + ph) * Gate;
if (ty == 8) {
  const float Q[9] = { TREMBLE_TABLE };
  for (int j = 0; j < 9; j++) { float q = t - Q[j]; if (q > 0.0) a += exp(-3.2 * q) * (0.55 + 0.45 * sin(q * 46.0)) * saturate(q * 14.0); }
  a = radians(amt) * (min(a, 1.2) + 0.05 * sin(97.0 * u)) * Gate;
}
if (ty == 9) a = radians(amt) * Gate * (0.6 * sin(u + ph) + 0.28 * sin(2.0 * u + 2.1 * ph) + 0.12 * sin(5.0 * u + 0.7 * ph) + 0.035 * sin(17.0 * u));
if (ty == 11) a = radians(amt) * lift * Gate;
if (ty == 10) {
  float look = sin(3.0 * u + ph) * sin(5.0 * u + 2.3 * ph);
  look = sign(look) * smoothstep(0.12, 0.5, abs(look));
  float peck = pow(saturate(sin(n * u + 3.0 * ph)), 10.0);
  float ya = look * 0.7 * w;
  float pa = -peck * 0.9 * w;
  float3 q = float3(r.x * cos(ya) - r.y * sin(ya), r.x * sin(ya) + r.y * cos(ya), r.z);
  float3 fwd = float3(ax.x, ax.y, 0.0);
  float along = dot(q, fwd);
  float3 side = q - fwd * along - float3(0, 0, q.z);
  q = side + fwd * (along * cos(pa) - q.z * sin(pa)) + float3(0, 0, along * sin(pa) + q.z * cos(pa));
  return q - r;
}
float ca = cos(a);
float sa = sin(a);
return r * ca + cross(ax, r) * sa + ax * (dot(ax, r) * (1.0 - ca)) - r;
""".replace("HOIST_TABLE", ", ".join("float2(%.2f, %.2f)" % k for k in HOIST_KEYS)).replace("TREMBLE_TABLE", ", ".join("%.2f" % q for q in TREMBLES))


# ---- the same curves for the sound generator (numpy arrays of t in) ---------------------------------------------------
def swing(np, t, n, ph, amount=1.0):
    u = 2 * math.pi * t / LOOP
    return amount * (0.65 + 0.35 * np.sin(2 * u + ph)) * (0.75 * np.sin(n * u + ph) + 0.25 * np.sin((n + 3) * u + 1.7 * ph))


def cloth(np, t, n, ph):
    u = 2 * math.pi * t / LOOP
    gust = 0.6 + 0.4 * np.sin(2 * u + ph) * np.sin(3 * u + 1.7 * ph)
    return gust * (0.5 + 0.5 * (0.62 * np.sin(n * u + ph) + 0.38 * np.sin((2 * n + 3) * u + 2 * ph)))


def flag(np, t, n, ph, w=1.0):
    u = 2 * math.pi * t / LOOP
    return (0.72 + 0.28 * np.sin(2 * u + ph)) * (0.7 * np.sin(n * u - 6 * w + ph) + 0.3 * np.sin((2 * n + 1) * u - 11 * w + 2 * ph))


def wind(np, t, ph):
    u = 2 * math.pi * t / LOOP
    return 0.6 * np.sin(u + ph) + 0.28 * np.sin(2 * u + 2.1 * ph) + 0.12 * np.sin(5 * u + 0.7 * ph) + 0.035 * np.sin(17 * u)


def hoist(np, t):
    v = np.zeros_like(t)
    for (a, p), (b, q) in zip(HOIST_KEYS[:-1], HOIST_KEYS[1:]):
        s = np.clip((t - a) / (b - a), 0, 1)
        v = np.where(t >= a, p + (q - p) * s * s * (3 - 2 * s), v)
    return v
