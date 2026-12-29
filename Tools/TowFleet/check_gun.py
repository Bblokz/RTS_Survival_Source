"""check_gun.py [<mesh> ...] : judges guns/<mesh>.json against the vertices of the packed gun. Plain Python. Exit code 1 on FAIL."""
import glob, json, os, sys
import numpy as np
import posed
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"
HOOK_HEIGHT = 62.0  # cm above the ground, the tow hook of the SdKfz 250
failed = False


def on_hook(spec, packed, eye):
    """-> lowest point (cm above level ground) of all but the wheels, with the eye at hook height and the wheels on the ground."""
    axles = [a for a in spec["axles"] if a["carries_weight"]]
    wheels = {a[s + "_bone"] for a in spec["axles"] for s in ("left", "right")}
    rest = np.vstack([v for b, v in packed.items() if b not in wheels])
    if spec["drawbar_play"]:
        return rest[:, 2].min() - min(a["left_centre"][2] - a["radius"] for a in axles)
    centre = np.mean([(np.array(a["left_centre"]) + a["right_centre"]) / 2 for a in axles], axis=0)
    stand = axles[0]["radius"] + axles[0].get("track_thickness", 0)
    dx, dz, want = eye[0] - centre[0], eye[2] - centre[2], HOOK_HEIGHT - stand
    lift = np.arcsin(np.clip(want / np.hypot(dx, dz), -1, 1)) - np.arcsin(dz / np.hypot(dx, dz))
    out = -1 if dx < 0 else 1
    height = (rest[:, 0] - centre[0]) * out * np.sin(lift) + (rest[:, 2] - centre[2]) * np.cos(lift)
    return height.min() + stand


def check(ok, text):
    global failed
    failed |= not ok
    print("   ", "ok  " if ok else "FAIL", text)


names = sys.argv[1:] or sorted(os.path.basename(p)[:-5] for p in glob.glob(HERE + "guns/*.json"))
for name in names:
    spec = json.load(open(HERE + "guns/" + name + ".json"))
    if "travel_carriage" in spec or name.endswith("_Carriage"):  # see bofors_carriage/qa for that one
        continue
    _, poses, packed, _ = posed.load(name)
    print(name)
    everything = np.vstack(list(packed.values()))
    if not spec["axles"]:
        check(False, "no axles"); continue
    bottoms, used = [], set()
    for number, axle in enumerate(spec["axles"], 1):
        for side, sign in (("left", -1), ("right", 1)):
            bone, centre, radius = axle[side + "_bone"], np.array(axle[side + "_centre"]), axle["radius"]
            label = f"axle {number} {side} {bone}:"
            if bone not in packed or bone not in poses["bones"] or bone in used:
                check(False, label + " bone unknown, without vertices or used twice"); continue
            used.add(bone); points = packed[bone]
            check(sign * centre[1] > 0, label + " left is -Y, right is +Y")
            out = np.hypot(points[:, 0] - centre[0], points[:, 2] - centre[2])
            check(abs(out.max() - radius) < 1.5, f"{label} radius {radius:.1f}, outermost vertex {out.max():.1f}")
            # The rim seen from the centre must be equally far in every direction, or the wheel wobbles when it turns.
            angle = np.arctan2(points[:, 2] - centre[2], points[:, 0] - centre[0])
            sector = np.floor((angle + np.pi) / (2 * np.pi) * 12).astype(int) % 12
            rims = [out[sector == k].max() for k in range(12) if (sector == k).any()]
            check(len(rims) == 12 and max(rims) - min(rims) < 0.08 * radius + 0.5, f"{label} wobble {max(rims) - min(rims):.1f} cm over {len(rims)} sectors")
            check(points[:, 1].min() - 1 <= centre[1] <= points[:, 1].max() + 1, f"{label} centre lies within the width of the wheel")
            if axle["carries_weight"]:
                bottoms.append(centre[2] - radius - axle.get("track_thickness", 0))
        check(abs(axle["left_centre"][0] - axle["right_centre"][0]) < 3 and abs(axle["left_centre"][2] - axle["right_centre"][2]) < 3,
              f"axle {number}: both wheels at the same place along and up")
    check(bool(bottoms) and max(bottoms) - min(bottoms) < 3, f"undersides of the carrying wheels {np.round(bottoms, 1)}")
    eye, mass = np.array(spec["tow_eye"]), np.array(spec["centre_of_mass"])
    if bottoms:
        low = on_hook(spec, packed, eye)
        check(low > 5, f"on the hook the lowest part (spades) is {low:.0f} cm above level ground")
    nearest = np.linalg.norm(everything - eye, axis=1).min()
    # Two closed trails have the eye between them, that is why this is not zero.
    check(nearest < 45, f"tow eye {np.round(eye, 1)}: nearest vertex {nearest:.1f} cm")
    carrying = [a for a in spec["axles"] if a["carries_weight"]]
    xs = sorted((a["left_centre"][0] + a["right_centre"][0]) / 2 for a in carrying)
    middle, length = float(np.mean(xs)), abs(np.mean(xs) - eye[0])
    check(length > 60, f"drawbar length {length:.0f} cm")
    towards = (mass[0] - middle) / (eye[0] - middle)
    check(-0.02 <= towards <= 0.25, f"weight on the hook {100 * towards:.0f} % (one axle: 5 to 15)")
    width = carrying[0]["right_centre"][1] - carrying[0]["left_centre"][1]
    height = mass[2] - min(bottoms)
    check(abs(mass[1]) < 0.06 * width and 0.15 * width < height < 0.62 * width, f"centre of mass {height:.0f} cm up, track width {width:.0f} cm")
    size = np.array(spec["hull_size"])
    check(bool((size > 20).all()), f"hull size {size}")
    if len(xs) == 1 or spec["drawbar_play"] == 0:
        tilt = np.degrees(np.arctan2(HOOK_HEIGHT - (eye[2] - min(bottoms)), length))
        print(f"        on the hook the trail stands {tilt:+.0f} degrees steeper than drawn")
    if len(xs) > 1 and xs[-1] - xs[0] > 150:
        check(spec["drawbar_play"] > 0, "a wagon stands on its own axles: drawbar_play must be above 0")
        near = min(carrying, key=lambda a: abs(a["left_centre"][0] - eye[0]))
        check(near["role"] == "Steered", "the axle nearest the hook steers")
sys.exit(failed)
