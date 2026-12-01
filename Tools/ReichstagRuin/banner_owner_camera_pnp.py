import numpy as np, cv2, math, json
# Blender assembly frame (m) -> layout_A.png pixel
P = [
    # Low tower (front face y -35.7, hoods/sills project to -36.0)
    ((39.3, -36, 14.0), (1087.3, 231)), ((43.5, -36, 14.0), (1132, 231)), ((47.7, -36, 14.0), (1177.3, 231)),
    ((39.3, -36, 9.6), (1073, 270.5)), ((43.5, -36, 9.6), (1117, 270.5)), ((47.7, -36, 9.6), (1161, 270.5)),
    ((39.3, -36, 7.8), (1067.5, 287)), ((43.5, -36, 7.8), (1110.7, 287)), ((47.7, -36, 7.8), (1153.7, 287)),
    ((43.5, -36, 3.6), (1099, 323)), ((47.7, -36, 3.6), (1140.4, 323)),
    # Mid tower
    ((-47.7, -36, 14.0), (159, 230.5)), ((-43.5, -36, 14.0), (203.6, 230.5)),
    ((-47.7, -36, 9.6), (172.5, 270.75)), ((-43.5, -36, 9.6), (215.9, 270.75)),
    ((-47.7, -36, 7.8), (177.1, 286.25)), ((-43.5, -36, 7.8), (219.7, 286.25)),
    ((-47.7, -36, 3.6), (188.75, 323)), ((-43.5, -36, 3.6), (230.4, 323)),
    # Mid turret cap apexes
    ((-51.7, -35.7, 26.5), (77.5, 102.5)), ((-35.3, -35.7, 26.5), (267.5, 102.5)),
    # portico: cornice front-top corners, column shaft bottoms (front)
    ((-16, -42.4, 18.4), (487.5, 209)), ((16, -42.4, 18.4), (862.5, 212.5)),
    ((-14, -41.8, 3.6), (516, 356)), ((-5, -41.8, 3.6), (615, 356)), ((5, -41.8, 3.6), (720, 356)), ((14, -41.8, 3.6), (817.5, 356)),
]
X = np.array([p[0] for p in P], np.float64)
x = np.array([p[1] for p in P], np.float64)
W, H = 1300, 532


def solve(f, cx, cy):
    K = np.array([[f, 0, cx], [0, f, cy], [0, 0, 1]], np.float64)
    ok, rv, tv = cv2.solvePnP(X, x, K, None, flags=cv2.SOLVEPNP_ITERATIVE)
    ok, rv, tv = cv2.solvePnP(X, x, K, None, rv, tv, True, flags=cv2.SOLVEPNP_ITERATIVE)
    pr, _ = cv2.projectPoints(X, rv, tv, K, None)
    err = np.linalg.norm(pr.reshape(-1, 2) - x, axis=1)
    return math.sqrt((err ** 2).mean()), rv, tv, K, err


best = None
for f in np.arange(400, 3000, 10):
    for cx in (W / 2,):
        for cy in np.arange(-200, 700, 20):
            r = solve(f, cx, cy)
            if best is None or r[0] < best[0][0]:
                best = (r, f, cx, cy)
(rms, rv, tv, K, err), f, cx, cy = best
# refine finely
for f2 in np.arange(f - 15, f + 15, 1):
    for cy2 in np.arange(cy - 25, cy + 25, 2):
        for cx2 in np.arange(cx - 60, cx + 60, 10):
            r = solve(f2, cx2, cy2)
            if r[0] < rms:
                rms, rv, tv, K, err = r
                f, cx, cy = f2, cx2, cy2
print('f', f, 'cx', cx, 'cy', cy, 'rms px', round(rms, 2), 'max', round(err.max(), 2))
print('per point', [round(e, 1) for e in err])
R, _ = cv2.Rodrigues(rv)
C = (-R.T @ tv).ravel()                 # camera centre, Blender frame
fwd = R.T @ np.array([0, 0, 1.0])        # optical axis
up = -(R.T @ np.array([0, 1.0, 0]))
print('cam centre (blender m)', C.round(2), 'fwd', fwd.round(3), 'up', up.round(3))
# Blender assembly -> UE world (ruin at (8112,-15995,0), yaw 90): worldX = 8112 + 100*y, worldY = -15995 + 100*x
def ue(p):
    return [8112 + 100 * p[1], -15995 + 100 * p[0], 100 * p[2]]
def ue_dir(d):
    return [d[1], d[0], d[2]]
Cu, Fu, Uu = ue(C), ue_dir(fwd), ue_dir(up)
yaw = math.degrees(math.atan2(Fu[1], Fu[0]))
pitch = math.degrees(math.asin(Fu[2]))
# roll: angle between up and the no-roll up vector
right_nr = np.cross([0, 0, 1.0], Fu); right_nr /= np.linalg.norm(right_nr)  # left-handed subtleties: report only
hfov = 2 * math.degrees(math.atan(W / 2 / f))
# principal point offset -> UE: if the shot was cropped, the full frame centre is off (cx-W/2, cy-H/2)
print('UE cam', [round(v, 1) for v in Cu], 'yaw', round(yaw, 2), 'pitch', round(pitch, 2), 'up', np.round(Uu, 3), 'hfov(1300px)', round(hfov, 2))
json.dump({'f': float(f), 'cx': float(cx), 'cy': float(cy), 'ue_loc': Cu, 'yaw': yaw, 'pitch': pitch, 'up_ue': [float(u) for u in Uu],
           'fwd_ue': [float(v) for v in Fu], 'rms': rms}, open('cam_fit.json', 'w'), indent=1)
