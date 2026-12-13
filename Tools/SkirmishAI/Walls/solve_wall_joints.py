"""Solves the gap-free joint offsets of the Soviet walkable wall pieces from joint_face_maps.py output.

python solve_wall_joints.py <faces.json>
Every joint pairs the end face of piece A with the start face of piece B. Along the walk, B is moved as far back as it
can go while no cell that both faces cover shows a gap: the closest pair of surfaces then touches and every other pair
overlaps (hidden inside the other piece). Prints, per joint, the offset T (B's local walk coordinate + T = A's local
walk coordinate), the largest overlap, and how many cells both faces share.
Cells deeper than DEPTH_LIMIT_CM behind a face's front-most point are another part of the piece seen through a hole,
not the face, and are left out. Only the body band (BODY_UP_CM, piece frame) decides the offset: above it the walkway
lips of one piece reach over the next by design, and a notch there is closed from above by that lip.
"""
import json
import sys

DEPTH_LIMIT_CM = 40.0
BODY_UP_CM = (100.0, 580.0)
CELL_CM = 5
GATE = "SM_RustedRefinery_WalkableGate"
WALL = "SM_RustedRefinery_WalkableWall"
LEFT = "SM_RustedRefinery_WalkableWallConnection_Left"

faces = json.load(open(sys.argv[1]))


def face_cells(key, scale=1.0, across_shift=0.0, across_origin=0.0, walk_flip=False):
    """@return {(across_cm, up_cm): walk coordinate} in the piece frame, scaled and shifted across."""
    face = faces[key]
    hits = face["hits"]
    values = [v for row in hits for v in row if v is not None]
    front = max(values) if face["sign"] < 0 else min(values)
    cells = {}
    for row_index, up in enumerate(face["up"]):
        for column_index, across in enumerate(face["across"]):
            value = hits[row_index][column_index]
            if value is None or abs(value - front) > DEPTH_LIMIT_CM:
                continue
            if not BODY_UP_CM[0] <= up <= BODY_UP_CM[1]:
                continue
            walk = -value if walk_flip else value
            key_across = CELL_CM * round(((across - across_origin) * scale + across_shift) / CELL_CM)
            cells[(key_across, round(up * scale))] = walk * scale
    return erode(cells, CELL_CM * scale, CELL_CM * scale)


def erode(cells, across_step, up_step):
    """Drops the face's rim: rays that graze a silhouette edge hit a chamfer at a slant, not the face."""
    kept = {}
    for (across, up), value in cells.items():
        neighbours = ((across + across_step, up), (across - across_step, up), (across, up + up_step), (across, up - up_step))
        if all(n in cells for n in neighbours):
            kept[(across, up)] = value
    return kept


def solve(name, end_cells, start_cells, quantum=5):
    shared = []
    for (across, up), a_value in end_cells.items():
        # Match on the coarser grid of the two (a scaled face has 10 cm cells).
        b_value = start_cells.get((across, up))
        if b_value is None:
            continue
        shared.append(a_value - b_value)
    if not shared:
        print(f"{name}: no shared cells")
        return None
    offset = min(shared)
    print(f"{name}: T = {offset:8.1f}   overlap max {max(shared) - offset:5.1f}   shared cells {len(shared)}")
    return offset


wall_end = face_cells(WALL + ":end")
wall_start = face_cells(WALL + ":start")
left_start = face_cells(LEFT + ":start")
gate_start = face_cells(GATE + ":start")
gate_end = face_cells(GATE + ":end")
# The stub walks along -X; its across axis is local Y with the inner face at 951.4, outward +Y.
STUB_INNER_Y = 951.4
stub_end = face_cells(LEFT + ":stub_end", across_origin=STUB_INNER_Y, walk_flip=True)

results = {
    "straight_to_straight": solve("wall end -> wall start", wall_end, wall_start),
    "straight_to_left": solve("wall end -> left start", wall_end, left_start),
    "stub_to_straight": solve("left stub end (walk = -x) -> wall start", stub_end, wall_start),
    "straight_to_gate": solve("wall end -> gate start", wall_end, gate_start),
    "gate_to_straight": solve("gate end -> wall start", gate_end, wall_start),
}
# The giant gate: scale 2, moved out across by GIANT_SHIFT so its pillar's outer face is flush with the wall's.
for shift in (18.6, 54.0):
    giant_start = face_cells(GATE + ":start", scale=2.0, across_shift=shift)
    giant_end = face_cells(GATE + ":end", scale=2.0, across_shift=shift)
    results["straight_to_giant"] = solve(f"wall end -> giant gate start (shift {shift})", wall_end, giant_start)
    results["giant_to_straight"] = solve(f"giant gate end -> wall start (shift {shift})", giant_end, wall_start)
print(json.dumps(results, indent=1))
