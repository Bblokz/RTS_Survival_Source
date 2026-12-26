"""Which films look past the play area, on which side and how far. For whoever dresses the edge of the map.

    python -X utf8 -B edges.py           # table on screen and Saved/Warsaw/cinema/edges.json
"""
import json

import build_cinema as build
import camera as cam

HALF = cam.DATA["bounds"]["half_size"]
SIDES = {"north": (0, 1), "south": (0, -1), "east": (1, 1), "west": (1, -1)}      # +X is north, +Y is east


def seen(state):
    """Points of the ground outside the play area in one frame, per side, and the part of the frame they fill."""
    out, total = {side: [] for side in SIDES}, 0
    for i in range(33):
        for j in range(19):
            point = cam.ground(state, i / 16 - 1, (j / 9 - 1) * 0.8, cam.LOW)
            total += 1
            for side, (axis, sign) in SIDES.items():
                if point is None or point[axis] * sign > HALF[axis]:
                    out[side].append(point)
    return out, total


def main():
    rows = []
    for film, data in build.load("shots.json")["source"].items():
        for index, shot in enumerate(data["Shots"]):
            worst = {}
            for step in range(int(shot["Seconds"] * 2) + 1):
                state = cam.pose(data["Shots"], index, step / 2)
                sides, total = seen(state)
                for side, points in sides.items():
                    if points and len(points) / total > worst.get(side, {"part": 0})["part"]:
                        axis, sign = SIDES[side]
                        along = [p[1 - axis] for p in points if p]
                        worst[side] = {"part": round(len(points) / total, 3), "second": step / 2, "yaw": round(state[1]),
                                       "camera": [round(v) for v in cam.camera(state)], "from_to": [round(min(along)), round(max(along))],
                                       "beyond": round(max(p[axis] * sign for p in points if p) - HALF[axis])}
            rows += [{"film": film, "shot": index + 1, "side": side, **data_} for side, data_ in worst.items()]
    rows.sort(key=lambda row: (row["side"], -row["part"]))
    (cam.ROOT / "Saved/Warsaw/cinema/edges.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    for r in rows:
        axis = "y" if SIDES[r["side"]][0] == 0 else "x"
        print(f"{r['side']:5s} {r['film']} {r['shot']}: {r['part']:.1%} of the frame at {r['second']:g} s, camera {r['camera']}, yaw {r['yaw']},"
              f" edge from {axis} {r['from_to'][0]} to {r['from_to'][1]}, {r['beyond'] / 100:.0f} m beyond")


if __name__ == "__main__":
    main()
