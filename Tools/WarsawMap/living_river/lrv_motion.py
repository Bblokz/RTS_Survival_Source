"""The motion of the Warsaw river objects, written once and used twice (method of ParisMap/living/living_motion.py).

HLSL below runs in the vertex shader (M_WAR_LivingRiver, World Position Offset). The python twins are what lrv_sounds.py
listens to, so a hatch bangs in the loop at the moment its cover falls. Change both together.

Everything repeats exactly after LOOP seconds, the length of every sound loop. An actor shifts mesh and sound by the same
random phase (custom primitive data PHASE_SLOT, seconds).

Vertex data (UV channels; the FBX importer stores V as 1 - v, the shader turns it back):
  0 atlas   1 lightmap copy   2 (type, weight)   3 pivot (x, y)   4 (pivot z, amount)   5 (cycles per loop, phase)
  6 axis (yaw, pitch) in degrees, Unreal local space.   Amount: cm for cloth, flags and travel, degrees for turns.
"""
import math

LOOP = 24.0
PHASE_SLOT = 17         # custom primitive data: seconds added to the clock (16 is MotionStopped of the MF_BF kit)
STATIC, CLOTH, FLAG, SWING, SPIN, ARM, GUST, BUBBLE, RING, SLAM, BOB, CONVEY, DRIFT, FALL = range(14)

# signal arm: share of the full angle at these seconds; the wire slips, the arm drops on its stop, then is dragged up again
ARM_KEYS = ((0.0, 1.0), (3.2, 1.0), (3.65, 0.0), (9.5, 0.0), (11.6, 0.46), (13.1, 0.46), (13.4, 0.0), (17.0, 0.0), (20.4, 1.0), (24.0, 1.0))
ARM_HITS = (3.65, 13.4)      # the arm meets its stop
# loose cover or door: opens slowly until SHUT_AT of the cycle, is thrown shut in SHUT_TIME of the cycle, bounces
SHUT_AT, SHUT_TIME, BOUNCE = 0.62, 0.035, 70.0
POP = 0.75                   # a bubble bursts at this share of its cycle, and what floats on it drops back

HLSL = """
int ty = (int)round(A.x);
if (ty == 0) return float3(0, 0, 0);
float w = 1.0 - A.y;
float3 piv = float3(B.x, 1.0 - B.y, C.x);
float amt = 1.0 - C.y;
float n = D.x;
float ph = 1.0 - D.y;
float yaw = radians(E.x);
float pit = radians(1.0 - E.y);
float3 ax = float3(cos(pit) * cos(yaw), cos(pit) * sin(yaw), sin(pit));
float t = fmod(T + Phase, 24.0);
float u = t * 0.2617993878;
float3 r = L - piv;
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
if (ty == 7 || ty == 8 || ty == 10) {
  float c = frac(n * t / 24.0 + ph);
  float up = c < 0.75 ? pow(smoothstep(0.0, 0.75, c), 0.6) * (1.0 + 0.05 * sin(c * 42.0)) : saturate(1.0 - (c - 0.75) / 0.02);
  if (ty == 7) return r * (up - 1.0);
  if (ty == 8) {
    float p = frac(c - 0.75) / 0.6;
    if (p >= 1.0) return -r;
    return float3(r.xy * (lerp(0.12, 1.0, sqrt(p)) - 1.0), r.z * ((1.0 - p) * saturate(p * 14.0) - 1.0));
  }
  float q = c - 0.75;
  float h = q < 0.0 ? smoothstep(0.06, 0.75, c) : (1.0 - smoothstep(0.0, 0.03, q)) - 0.30 * sin(q * 62.0) * exp(-13.0 * q) * smoothstep(0.0, 0.03, q);
  float b = radians(amt) * h * w;
  return r * (cos(b) - 1.0) + cross(ax, r) * sin(b) + ax * (dot(ax, r) * (1.0 - cos(b))) + float3(0.0, 0.0, amt * 1.6 * h * w);
}
if (ty == 11) return ax * (amt * frac(n * t / 24.0 * Run + ph));
if (ty == 12 || ty == 13) {
  float p = frac(n * t / 24.0 * Run + ph);
  float s = saturate(p * 9.0) * saturate((1.0 - p) * 5.0);
  if (ty == 13) return ax * (amt * p * 0.10) + float3(0.0, 0.0, -amt * p * p) + r * (s - 1.0);
  float2 side = float2(-ax.y, ax.x) * (sin(p * 9.0 + 40.0 * ph) * 0.12 + (frac(ph * 7.3) - 0.5) * 0.6) * p * amt;
  float a2 = p * 14.0 + 30.0 * ph;
  float3 spun = float3(r.x * cos(a2) - r.z * sin(a2), r.y, r.x * sin(a2) + r.z * cos(a2));
  float lift = 0.13 * sin(p * 3.4) - w * p * p + 0.02 * sin(p * 21.0 + 60.0 * ph);
  return float3(ax.xy * (amt * p) + side, amt * lift) + spun * s - r;
}
float a = 0.0;
if (ty == 3) a = radians(amt) * w * Gate * (0.65 + 0.35 * sin(2.0 * u + ph)) * (0.75 * sin(n * u + ph) + 0.25 * sin((n + 3.0) * u + 1.7 * ph));
if (ty == 4) a = (n * u + 0.2 * sin(n * u)) * Run + ph;
if (ty == 5) {
  const float2 K[ARM_COUNT] = { ARM_TABLE };
  float v = K[0].y;
  for (int i = 1; i < ARM_COUNT; i++) {
    float q = saturate((t - K[i - 1].x) / (K[i].x - K[i - 1].x));
    v = lerp(v, K[i].y, K[i].y < K[i - 1].y ? q * q : smoothstep(0.0, 1.0, q));
  }
  float hit = t > ARM_HIT1 ? t - ARM_HIT1 : (t > ARM_HIT0 ? t - ARM_HIT0 : 99.0);
  v += 0.10 * abs(sin(hit * 11.0)) * exp(-3.2 * hit) + 0.012 * sin(37.0 * u) * v;
  a = radians(amt) * w * v;
}
if (ty == 6) {
  float g = 0.5 + 0.5 * sin(n * u + ph);
  a = radians(amt) * w * Gate * (g * g * (0.85 + 0.15 * sin((3.0 * n + 5.0) * u)) - 0.3 + 0.10 * sin((2.0 * n + 7.0) * u + ph) * g);
}
if (ty == 9) {
  float c = frac(n * t / 24.0 + ph);
  float o = c < 0.62 ? smoothstep(0.0, 0.62, c) + 0.05 * sin(c * 38.0) * c : 0.0;
  float q = c - 0.62;
  if (q >= 0.0) o = q < SHUT ? (1.0 + 0.05 * sin(23.56) * 0.62) * (1.0 - (q / SHUT) * (q / SHUT)) : 0.09 * abs(sin((q - SHUT) * 70.0)) * exp(-22.0 * (q - SHUT));
  a = radians(amt) * w * o * Gate;
}
float ca = cos(a);
float sa = sin(a);
return r * ca + cross(ax, r) * sa + ax * (dot(ax, r) * (1.0 - ca)) - r;
""".replace("ARM_TABLE", ", ".join("float2(%.2f, %.2f)" % k for k in ARM_KEYS)).replace("ARM_COUNT", str(len(ARM_KEYS))) \
    .replace("ARM_HIT0", "%.2f" % ARM_HITS[0]).replace("ARM_HIT1", "%.2f" % ARM_HITS[1]).replace("SHUT", "%.3f" % SHUT_TIME)


# ---- the same curves for the sound generator (numpy arrays of t in, wind gate 1) ------------------------------------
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


def gust(np, t, n, ph):
    u = 2 * math.pi * t / LOOP
    g = 0.5 + 0.5 * np.sin(n * u + ph)
    return g * g * (0.85 + 0.15 * np.sin((3 * n + 5) * u)) - 0.3 + 0.10 * np.sin((2 * n + 7) * u + ph) * g


def arm(np, t):
    v = np.full_like(t, ARM_KEYS[0][1])
    for (t0, v0), (t1, v1) in zip(ARM_KEYS[:-1], ARM_KEYS[1:]):
        q = np.clip((t - t0) / (t1 - t0), 0, 1)
        v = v + (v1 - v) * (q * q if v1 < v0 else q * q * (3 - 2 * q))
    return v


def slam_open(np, t, n, ph):
    c = (n * t / LOOP + ph) % 1.0
    q = np.clip(c / SHUT_AT, 0, 1)
    return np.where(c < SHUT_AT, q * q * (3 - 2 * q), 0.0)


def cycle_times(n, ph, at):
    """Seconds in the loop at which a cycle motion (bubble, door) with n cycles passes the share `at`."""
    return sorted(((k + at - ph) % n) * LOOP / n for k in range(int(n)))
