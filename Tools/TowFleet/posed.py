"""Puts the vertices of a gun where they are with its trails packed. Plain Python with numpy."""
import json
import numpy as np
R = "D:/UE5Projects/RTS_Survival/Saved/TowFleet/"


def matrix(row):
    x, y, z, w = row["quat"]
    m = np.eye(4)
    # Column vectors; the same rotation as FQuat::RotateVector.
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(row["scale"])
    m[:3, 3] = row["at"]
    return m


def load(name):
    """-> facts, poses, {bone: vertices when packed}, {bone: vertices in the reference pose}"""
    facts = json.load(open(R + "facts/" + name + ".json"))
    poses = json.load(open(R + "poses.json"))[name]
    points, owner = np.array(facts["points"]), np.array(facts["bone"])
    packed, ref = {}, {}
    for index, bone in enumerate(facts["bone_names"]):
        mine = points[owner == index]
        if not len(mine):
            continue
        ref[bone] = mine
        rows = poses["bones"].get(bone)
        move = matrix(rows["packed"]) @ np.linalg.inv(matrix(rows["ref"])) if rows else np.eye(4)
        packed[bone] = (move @ np.c_[mine, np.ones(len(mine))].T).T[:, :3]
    return facts, poses, packed, ref
