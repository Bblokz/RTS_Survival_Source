"""The motion of the Paris living objects, written once and used twice.

HLSL below runs in the vertex shader (M_ParisLiving, World Position Offset). The python twins below it are what the
sound generator listens to, so a hinge squeaks in the loop at the moment the mesh swings. Change both together.

Every motion repeats exactly after LOOP seconds, the length of every sound loop. An actor shifts its mesh and its sound
by the same random phase (custom primitive data PHASE_SLOT, seconds), so copies never move or sound in step.

Vertex data (static mesh UV channels; the FBX importer stores V as 1 - v, the shader turns it back):
  0 atlas   1 lightmap copy   2 (type, weight)   3 pivot (x, y)   4 (pivot z, amount)   5 (cycles per loop, phase rad)
  6 axis (yaw, pitch) in degrees, Unreal local space.   Amount: cm for cloth/flag/piston, degrees for turns.
"""
import math

LOOP = 24.0
PHASE_SLOT = 17         # custom primitive data: seconds added to the clock (16 is MotionStopped of the MF_BF kit)
STATIC, CLOTH, FLAG, SWING, SPIN, CREEP, PISTON, ROCK, BUBBLE, RING, SLAM, PECK = range(12)

# carousel: a slip starts at T, lasts SLIP seconds and ends at this share of the full angle
SLIP = 1.15
CREEP_KEYS = ((1.6, 0.0), (1.6, 0.34), (4.3, 0.61), (7.2, 1.0), (13.4, 0.72), (16.2, 0.27), (19.8, 0.0))
SHUT_AT = 0.62          # share of the cycle at which a shutter is thrown shut
SHUT_TIME = 0.03
BUBBLE_POP = 0.75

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
if (ty == 6) return ax * (amt * (0.5 - 0.5 * cos(n * u * Run + ph)));
if (ty == 8 || ty == 9) {
  float c = frac(n * t / 24.0 + ph);
  if (ty == 8) {
    float s = c < 0.75 ? pow(smoothstep(0.0, 0.75, c), 0.6) * (1.0 + 0.05 * sin(c * 42.0)) : saturate(1.0 - (c - 0.75) / 0.02);
    return r * (s - 1.0);
  }
  float p = frac(c - 0.75) / 0.6;
  if (p >= 1.0) return -r;
  return float3(r.xy * (lerp(0.12, 1.0, sqrt(p)) - 1.0), r.z * ((1.0 - p) * saturate(p * 14.0) - 1.0));
}
float a = 0.0;
if (ty == 3) a = radians(amt) * w * Gate * (0.65 + 0.35 * sin(2.0 * u + ph)) * (0.75 * sin(n * u + ph) + 0.25 * sin((n + 3.0) * u + 1.7 * ph));
if (ty == 4) a = (n * u + 0.2 * sin(n * u)) * Run + ph;
if (ty == 5) {
  const float2 K[7] = { CREEP_TABLE };
  float v = 0.0;
  for (int i = 1; i < 7; i++) {
    float q = t - K[i].x;
    if (q > 0.0) v = lerp(K[i - 1].y, K[i].y, smoothstep(0.0, SLIP_TIME, q)) + 0.05 * sin(max(q - SLIP_TIME, 0.0) * 6.5) * exp(-1.6 * max(q - SLIP_TIME, 0.0)) * sign(K[i].y - K[i - 1].y);
  }
  a = radians(amt) * w * v * Gate;
}
if (ty == 7) a = radians(amt) * cos(n * u * Run + ph);
if (ty == 10) {
  float c = frac(n * t / 24.0 + ph);
  float o = c < 0.62 ? smoothstep(0.0, 0.62, c) + 0.05 * sin(c * 38.0) * c : 0.0;
  float q = c - 0.62;
  if (q >= 0.0) o = q < 0.03 ? 1.0 - (q / 0.03) * (q / 0.03) : 0.09 * abs(sin((q - 0.03) * 70.0)) * exp(-22.0 * (q - 0.03));
  a = radians(amt) * w * o * Gate;
}
if (ty == 11) {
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
""".replace("CREEP_TABLE", ", ".join("float2(%.2f, %.2f)" % k for k in CREEP_KEYS)).replace("SLIP_TIME", "%.2f" % SLIP)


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


def cycle_times(n, ph, at):
    """Seconds in the loop at which a cycle motion (bubble, shutter) with n cycles passes the share `at`."""
    return sorted(((k + at - ph) % n) * LOOP / n for k in range(int(n)))
