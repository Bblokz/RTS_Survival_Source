# Puma sprung-wheel trial

**Values in use (quality check, 2026-12-27): 20 degrees of steering, 6 cm up, 12 cm down.** The no-contact limits below (4 degrees, 1.1 cm) would hide the whole
effect. The clips of the regular Puma steer axles 1 and 2 by 30 degrees in a curve and 45 on the spot, through the same bodywork, so that is the baseline.
`check_wheels.py` therefore reports contact for these values. The rest of this file describes the no-contact measurement.

The Sd.Kfz. 234 Puma used independent suspension and steered all eight wheels. All four axles are
`Steered` and ordered front to rear. The trial keeps the existing bodywork, wheel geometry, and paint.

The four axle radii are 55.90 cm. Their reference centres are at Z +54.65 cm, so level ground is Z
−1.25 cm in mesh space, 1.25 cm below the origin. The modelled tread radius over a full turn is
55.89–55.90 cm. In the exported rest pose the 18-sided treads are 0.01–0.86 cm above that plane,
depending on their roll phase. A single axle radius serves both tyres.

The selected travel is +1.1 cm bump and −22 cm droop, with ±4° of steering (0.06981317 radians).
At rest, the tyre envelopes already enter the inboard hull by 4.89 cm on the left and 4.29 cm on
the right. The sweep measures added penetration against the rest depth at each hull sample.
The largest measured increase is 1.51 cm on that inboard surface. The 2 cm allowance applies only to the
inboard hull section within 92 cm of the centreline. The outboard skin must clear the tyre.

`check_wheels.py Puma --limits` uses NumPy, SciPy and Pillow. It samples the exported hull
triangles at up to 0.75 cm intervals. The wheel profile is built from the exported vertices and
revolved around the axle to enclose every roll phase. For each 0.125° yaw sample, the radial
profile gives the worst point over the entire vertical interval. The checker also tests each of
the four endpoint poses explicitly. It reserves 0.52 cm of sampled clearance to cover the spatial
and angular sampling and the export rounding. The tightest front guard occurs near an intermediate
steering angle. The front guard has only about 0.02 cm of sampled clearance at +2 cm within the
±4° sweep.

| Axle, front to rear | Minimum sampled guard clearance at trial settings | Bump limit at ±4° | Lock limit at +1.1/−22 cm |
|---|---:|---:|---:|
| 1 | 0.56 cm | +1.10 cm | ±5.125° |
| 2 | 5.79 cm | +6.35 cm | ±5.125° |
| 3 | 5.79 cm | +6.35 cm | ±5.125° |
| 4 | 3.18 cm | +5.10 cm | ±5.125° |

The independent limit columns hold the other setting at its trial value. The front mudguard
limits bump. The growth of inboard overlap limits lock on all four axles.

The raised physics spheres keep their original radius and X/Y. With +1.1 cm bump, their target
bottom is 10.1 cm above the reference ground, at mesh Z +8.85 cm. With the Root at Z +90.70 cm,
that places the eight radius-55 cm sphere centres at body-local Z −26.85 cm.

For editor QA, use the staged wheel-aware runtime. Follow the editor status and lock instructions
in the guide, then run `build_wheels.py` and `make_trial_blueprint.py`. Both default to Puma,
accept a gear name, and support `--verify-only` for a fresh read-back run. The child Blueprint
lives beside the three assets in `Puma/SprungWheels`, matching the QA class path. Check for no new
dirty packages outside that folder, then repeat the build and compare the trial and regular Puma
in a low side view over uneven ground. Pay particular attention to the leading mudguard as the
wheel rises and steers.
