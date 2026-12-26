"""python pixel_to_ground.py x y z arm yaw pitch groundZ u,v ...: world place of pixels (0..1280, 0..720) of a script "view" with 60 degrees, and back."""
import math, sys
def ray(v, u, w):
    x, y, z, arm, yaw, pitch = v; cy, sy, cp, sp = (f(math.radians(a)) for a in (yaw, pitch) for f in (math.cos, math.sin))
    F, R = (cp * cy, cp * sy, sp), (-sy, cy, 0); U = (F[1] * R[2] - F[2] * R[1], F[2] * R[0] - F[0] * R[2], F[0] * R[1] - F[1] * R[0]); U = tuple(c if U[2] > 0 else -c for c in U)
    k = math.tan(math.radians(30)); a, b = (u / 640 - 1) * k, (1 - w / 360) * k * 9 / 16
    return [x - F[0] * arm, y - F[1] * arm, z - F[2] * arm], [F[i] + a * R[i] + b * U[i] for i in range(3)]
if __name__ == "__main__":
    n = [float(a) for a in sys.argv[1:8]]
    for p in sys.argv[8:]:
        C, D = ray(n[:6], *map(float, p.split(","))); s = (n[6] - C[2]) / D[2]; print(p, "->", round(C[0] + D[0] * s), round(C[1] + D[1] * s))
