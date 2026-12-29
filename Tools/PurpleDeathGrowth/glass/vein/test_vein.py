"""Numbers for the glass line, on the processor: does it keep its colour with distance, does it flicker when the camera creeps, which way do the drops run, what does Alarm do.
A single flat strip of line seen straight from above, so that nothing but the shader changes."""
import sys; sys.argv = sys.argv[:1]
from preview_vein import *
STRIP = """
float4 Ps(float4 p : SV_Position) : SV_Target
{
	// a straight line along y, radius Rl cm, seen from above; Res.z = cm in one pixel, Extra.xy = shift in pixels, Extra.z = time, Extra.w = Alarm, Cam.x = tilt of the eye
	View.MaterialTextureDerivativeMultiply = 1; View.AtmosphereLightDirection[0] = float4(0.4, 0.3, 0.86, 0); PreviewPix = Res.z;
	const float Rl = Cam.y; float2 c = (p.xy + Extra.xy - 0.5 * Res.xy) * Res.z; float x = c.x / Rl;
	if (abs(x) >= 1) return 0;
	float3 n = float3(x, 0, sqrt(1 - x * x)), T = float3(n.z, 0, -n.x), B = float3(0, 1, 0);
	FParam Pa; Pa.TangentToWorld = float3x3(T, B, n); Pa.CameraVector = normalize(float3(0, Cam.x, 1));
	float Ra = Rl; float3 N = 0, Gl = 0; float Ro = 0, Sp = 0, Me = 0;
	float3 base = FnVein(float2(0.5 + atan2(n.x, n.z) / 6.2832, c.y / 100), Extra.z, PARAMS, N, Gl, Ro, Sp, Me, Pa);
	return float4(base, 1);
}
"""
code = (C.PARAM + SCENE + C.function("Vein") + STRIP).replace("PARAMS", params()).replace("static FView View;", "static FView View; static float PreviewPix;")


def strip(cm, w_, h_, shift=(0, 0), t=3.0, alarm=0.0, radius=8.0):
    k = np.concatenate([[0.3, radius, 0, 0], np.zeros(20), [w_, h_, cm, 0], [*shift, t, alarm]])
    return w.draw(code, w_, h_, [k], tex)[0]


truth = strip(0.1, 400, 7200)[..., :3].sum((0, 1)) / (160 * 7200)
bad = 0
for metres in (15, 25, 30, 40, 60, 90):
    cm = metres * 100 / 960; hh = int(round(720 / cm)); rows = []
    for i in range(16):
        q = strip(cm, 24, hh, (i / 16, 0.37 * i)); rows.append(q[..., :3].sum((0, 1)) / q[..., 3].sum())       # per covered pixel: the outline itself is the work of the anti-aliasing
    r = np.array(rows)[:, 0]; k_ = np.array(rows).mean(0); print("%2d m: line %.1f px wide, red %.2f of the true one, moves %.1f%% while the camera creeps by one pixel" % (metres, 16 / cm, r.mean() / truth[0], 100 * r.std() / r.mean()))
run = np.ones(60) / 60          # over 30 cm: the wound cords stand still, the drops run through them
a, b = [np.convolve(strip(0.5, 40, 1440, t=t)[..., 0].mean(1), run, 'same') for t in (3.0, 3.5)]
shift = max(range(-120, 121), key=lambda s: -((np.roll(a, s) - b)[150:-150] ** 2).sum()); print("drops moved %+.1f cm along V in 0.5 s (Speed says %+.1f)" % (shift * 0.5, 0.22 * 50))
e = [strip(0.5, 40, 1440, alarm=x)[..., 0].mean() for x in (0, 0.25, 0.5, 0.75, 1)]; print("brightness over Alarm 0..1:", " ".join("%.2f" % (x / e[0]) for x in e))
j = [np.abs(strip(0.5, 40, 1440, alarm=0.5, t=t + 0.016)[..., 0] - strip(0.5, 40, 1440, alarm=0.5, t=t)[..., 0]).max() for t in (100.0, 4090.9, 7000.0)]; print("largest change of one pixel in one frame, early and late in a match:", " ".join("%.3f" % x for x in j))
print("mean colour near:", truth, " far:", k_)
