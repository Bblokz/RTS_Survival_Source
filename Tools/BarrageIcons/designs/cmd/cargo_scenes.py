"""Matched EnterCargo / ExitCargo scenes. Each builder takes enter=True/False so the two icons of a pair are the same
objects: Enter = opening on the right, arrow from the left going in; Exit = opening on the left (mirrored), arrow
coming out and heading right. Both arrows point right, as on the old icons, so the pair reads like the originals."""
import bpy, math
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import base_parts as P


def _mirror(root):
    root.scale = (-root.scale[0], root.scale[1], root.scale[2])


# ---------------------------------------------------------------- A: armoured roof hatch
def hatch_scene(enter):
    M = P.extra_mats()
    objs = []
    hx = 0.55
    objs.append(P.slab("Deck", [P.rounded_rect(-0.25, -0.75, 1.35, 0.75, 0.12)], 0.12, 0.03, M["fieldgrey"]))
    for i in range(6):
        x = -0.15 + i * 0.3
        for y in (-0.66, 0.66):
            objs.append(P.sphere(f"Rv{i}{y}", 0.028, (x, y, 0.12), M["steel"], scale=(1, 1, 0.55)))
    objs.append(L.torus("Ring", 0.47, 0.065, (hx, 0.0, 0.15), M["steel"]))
    objs.append(P.cylinder("Hole", 0.45, 0.04, (hx, 0.0, 0.11), M["dark"], bevel=0.0))
    # lid stands open, hinged at the back edge
    lid = P.cylinder("Lid", 0.47, 0.08, (0, 0, 0), M["fieldgrey"], bevel=0.02)
    rim = L.torus("LidRim", 0.44, 0.03, (0, 0, -0.04), M["steel"])
    handle = L.bar("Handle", (0.36, 0.04, 0.04), (0, 0, -0.08), M["steel"], bevel=0.01)
    lid_root = P.parent_all("LidRoot", [lid, rim, handle])
    for o in (lid, rim, handle):
        o.location.y -= 0.47
    lid_root.location = (hx, 0.52, 0.2)
    lid_root.rotation_euler = (math.radians(-100), 0, 0)
    hinge = P.cylinder("Hinge", 0.05, 0.3, (hx, 0.52, 0.2), M["gunmetal"], rot=(0, math.pi / 2, 0), bevel=0.0)
    objs += [lid_root, hinge]
    # arrow in the XZ plane (faces the camera): over the top and down into the hole
    cx, cz, R = hx - 0.82, 0.3, 0.82
    if enter:
        a0, a1 = math.radians(168), math.radians(28)
        outline = P.curved_arrow(cx, cz, R, 0.24, a0, a1, 0.34, 0.56)
        inlay = P.curved_arrow(cx, cz, R, 0.08, a0 - 0.1, a1, 0.2, 0.26)
    else:
        # mirrored scene: start in the hole, rise and head out (after the x mirror it points right)
        a0, a1 = math.radians(4), math.radians(152)
        outline = P.curved_arrow(cx, cz, R, 0.24, a0, a1, 0.34, 0.56)
        inlay = P.curved_arrow(cx, cz, R, 0.08, a0 + 0.1, a1, 0.2, 0.26)
    arr = P.slab("Arrow", [outline], 0.16, 0.05, M["steel"], z0=-0.08)
    inl = P.slab("Inlay", [inlay], 0.04, 0.012, M["emit_orange"], z0=0.075)
    ar = P.parent_all("ArrowRoot", [arr, inl], rot=(math.pi / 2, 0, 0), loc=(0, -0.05, 0))
    objs.append(ar)
    root = P.parent_all("Scene", objs, rot=(0, 0, math.radians(6)))
    if not enter:
        _mirror(root)
    return L.make_camera("Cam", False, 46, (0.2, -6.8, 4.6), (0.25, 0.0, 0.55))


# ---------------------------------------------------------------- B: truck bed with the tailgate down
def truck_scene(enter):
    M = P.extra_mats()
    objs = []
    BL, BW, FZ = 1.9, 1.2, 0.62          # bed length (along +X from the open rear at x=0), width, floor height
    objs.append(L.bar("Floor", (BL, BW, 0.08), (BL / 2, 0, FZ), M["olive"], bevel=0.015))
    for s in (1, -1):
        objs.append(L.bar(f"Side{s}", (BL, 0.05, 0.3), (BL / 2, s * (BW / 2 - 0.025), FZ + 0.15), M["olive"], bevel=0.012))
        objs.append(P.cylinder(f"Wheel{s}", 0.33, 0.24, (1.25, s * 0.5, 0.33), M["rubber"], rot=(math.pi / 2, 0, 0), bevel=0.04))
        objs.append(P.cylinder(f"Hub{s}", 0.15, 0.26, (1.25, s * 0.5, 0.33), M["olive"], rot=(math.pi / 2, 0, 0), bevel=0.02))
        objs.append(L.bar(f"Guard{s}", (0.8, 0.3, 0.04), (1.25, s * 0.5, 0.71), M["olive"], bevel=0.01))
    objs.append(L.bar("Chassis", (BL + 1.3, 0.7, 0.12), ((BL + 1.3) / 2, 0, FZ - 0.1), M["darkgrey"], bevel=0.01))
    # cab + bonnet so it reads as a lorry, not a trailer
    objs.append(L.bar("Cab", (0.62, BW - 0.1, 0.78), (BL + 0.38, 0, FZ + 0.39), M["olive"], bevel=0.04))
    objs.append(L.bar("Roof", (0.7, BW - 0.06, 0.05), (BL + 0.38, 0, FZ + 0.8), M["olive"], bevel=0.02))
    for s in (1, -1):
        objs.append(L.bar(f"Window{s}", (0.36, 0.02, 0.26), (BL + 0.42, s * (BW / 2 - 0.04), FZ + 0.58), M["glass"], bevel=0.01))
    objs.append(L.bar("Bonnet", (0.62, 0.8, 0.4), (BL + 1.0, 0, FZ + 0.12), M["olive"], bevel=0.05))
    for s in (1, -1):
        objs.append(P.cylinder(f"FWheel{s}", 0.31, 0.2, (BL + 0.95, s * 0.52, 0.31), M["rubber"], rot=(math.pi / 2, 0, 0), bevel=0.04))
        objs.append(L.bar(f"FGuard{s}", (0.7, 0.26, 0.04), (BL + 0.95, s * 0.52, 0.67), M["olive"], rot=(0, math.radians(8), 0), bevel=0.01))
    # canvas tilt: half annulus profile in YZ, extruded along X
    R = BW / 2 + 0.02
    prof = P.arc(0, 0, R, 0, math.pi, 48) + P.arc(0, 0, R - 0.05, math.pi, 0, 48)
    tilt = P.slab("Tilt", [prof], BL - 0.08, 0.02, M["canvas"], z0=0.0)
    tilt.rotation_euler = (math.pi / 2, 0, math.pi / 2)
    tilt.location = (0.04, 0, FZ + 0.3)
    walls = []
    for s in (1, -1):
        w = L.bar(f"TiltWall{s}", (BL - 0.08, 0.04, 0.3), ((BL) / 2, s * (R - 0.025), FZ + 0.15 + 0.15), M["canvas"], bevel=0.01)
        walls.append(w)
    bows = [L.torus(f"Bow{i}", R + 0.005, 0.022, (0.06 + i * 0.6, 0, FZ + 0.3), M["olive"], rot=(0, math.pi / 2, 0)) for i in range(4)]
    inside = L.bar("Inside", (BL - 0.2, BW - 0.3, 0.62), (BL / 2 + 0.06, 0, FZ + 0.36), M["dark"], bevel=0.0)
    # tailgate hanging down from the rear edge
    gate = L.bar("Gate", (0.05, BW, 0.32), (-0.03, 0, FZ - 0.18), M["olive"], bevel=0.012)
    chains = [L.bar(f"Chain{s}", (0.015, 0.015, 0.2), (-0.03, s * (BW / 2 - 0.04), FZ + 0.0), M["steel"], bevel=0.003) for s in (1, -1)]
    objs += [tilt, inside, gate] + walls + bows + chains
    # arrow in the XZ plane, curving into the opening (rear faces -X)
    cx, cz, R2 = 0.25, FZ + 0.25, 0.95
    if enter:
        outline = P.curved_arrow(-1.25 + 0.0, FZ - 0.25, 1.05, 0.26, math.radians(205), math.radians(275), 0.36, 0.6)
        outline = P.curved_arrow(-0.75, FZ - 0.75, 1.2, 0.26, math.radians(160), math.radians(62), 0.38, 0.62)
    else:
        outline = P.curved_arrow(-0.75, FZ - 0.75, 1.2, 0.26, math.radians(66), math.radians(148), 0.38, 0.62)
    arr = P.slab("Arrow", [outline], 0.12, 0.04, M["emit_orange"], z0=-0.06)
    ar = P.parent_all("ArrowRoot", [arr], rot=(math.pi / 2, 0, math.radians(-30)), loc=(0, 0, 0))
    objs.append(ar)
    root = P.parent_all("Scene", objs, rot=(0, 0, math.radians(40 if enter else -40)))
    if not enter:
        _mirror(root)
    cam_x = -3.0 if enter else 3.0
    return L.make_camera("Cam", False, 44, (cam_x * 0.0 - 0.6 * (1 if enter else -1), -7.0, 4.4), (0.3 * (1 if enter else -1), 0.0, 0.7))


# ---------------------------------------------------------------- C: doorway + brass running statuette (relief)
def door_scene(enter):
    M = P.extra_mats()
    objs = []
    # door on the right for enter, on the left for exit; the figure always runs right
    dx = 0.55 if enter else -0.95
    fx = -0.85 if enter else 0.15
    W, H, F = 0.78, 1.75, 0.11
    frame = [(dx, 0), (dx, H), (dx + W, H), (dx + W, 0), (dx + W - F, 0), (dx + W - F, H - F), (dx + F, H - F), (dx + F, 0)]
    objs.append(P.slab("Frame", [frame], 0.16, 0.035, M["steel"]))
    objs.append(P.slab("Opening", [P.rect(dx + F, 0.0, dx + W - F, H - F)], 0.05, 0.01, M["dark"]))
    objs.append(P.slab("Sill", [P.rect(dx - 0.12, -0.1, dx + W + 0.12, 0.0)], 0.16, 0.03, M["gunmetal"]))
    # open leaf swung toward the viewer on the hinge (right) side, drawn as a foreshortened panel
    # enter: hinge on the right (leaf swings out toward the arrow side); exit: hinge on the left, clear of the runner
    sg = 1 if enter else -1
    hx = dx + W if enter else dx
    leaf = [(hx, 0.02), (hx + sg * 0.42, -0.14), (hx + sg * 0.42, H + 0.04), (hx, H - 0.02)]
    if not enter:
        leaf.reverse()
    objs.append(P.slab("Leaf", [leaf], 0.1, 0.03, M["darkgrey"], z0=0.02))
    objs.append(P.sphere("Knob", 0.05, (hx + sg * 0.34, 0.85, 0.15), M["brass"]))
    # statuette lying in the relief (side view up the screen)
    fig = P.figure("Fig", M["brass"], radii={k: v * 1.4 for k, v in P.RUN_RADII.items()})
    base = P.parent_all("FigRoot", fig, rot=(-math.pi / 2, 0, 0), loc=(fx, 0.02, 0.22), scale=1.0)
    # orange arrow
    if enter:
        a = P.straight_arrow(dx - 0.55, 0.92, dx + W - 0.18, 0.92, 0.2, 0.36, 0.52)
    else:
        a = P.straight_arrow(fx + 0.68, 0.92, fx + 1.55, 0.92, 0.2, 0.36, 0.52)
    objs.append(P.slab("Arrow", [a], 0.12, 0.035, M["emit_orange"], z0=0.2))
    return L.make_camera("Cam", False, 60, (0.0, -1.3, 12.0), (0.0, 0.9, 0.1))
