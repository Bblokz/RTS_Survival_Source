"""Finds models that are inside out. The game draws only the front of a face, Blender draws both, so a preview never shows this fault.

    python check_winding.py <folder with .fbx> [more folders] [--name PART,PART] [--two-sided SLOT,SLOT] [--from 5] [--json out.json]

Read only, no Unreal. Looks at every mesh from 16 directions above the ground and counts what it hits first:
    back    share of hits that are the back of a face: the game shows a hole or the inner wall there
    closed  the part of 'back' on faces of closed bodies that look inwards: a certain fault
    open    the part on open sheets (cloth, roofs, tubes, leaves): a fault unless the material is two-sided or it is only seen from inside
    2-sided the part on slots given with --two-sided (a slot name that contains the word): no fault
Verdict: FAULT closed >= --from per cent; look open >= --from; ok. The worst slots are named. Collision hulls (UCX, UBX, UCP, USP) and LOD1+ are left out."""
import json
import os
import subprocess
import sys

BLENDER = "D:/Blender/BlenderSoftware/4.0/blender.exe"


def arguments(argv):
    out = {"folders": [], "name": [], "two-sided": [], "from": 5.0, "json": ""}
    i = 0
    while i < len(argv):
        if argv[i].startswith("--"):
            key, value = argv[i][2:], argv[i + 1]
            out[key] = float(value) if key == "from" else value if key == "json" else [v for v in value.split(",") if v]
            i += 2
        else:
            out["folders"].append(argv[i])
            i += 1
    return out


def look(path, two_sided):
    import math

    import bpy
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    co, tris, slot, names = [], [], [], []
    for o in bpy.context.scene.objects:
        if o.type != "MESH" or o.name[:4].upper() in ("UCX_", "UBX_", "UCP_", "USP_") or any("_LOD%d" % n in o.name for n in range(1, 9)):
            continue
        m, base = o.data, len(co)
        m.calc_loop_triangles()
        w = np.array(o.matrix_world)
        co += (np.array([v.co for v in m.vertices]) @ w[:3, :3].T + w[:3, 3]).tolist()
        mirrored = np.linalg.det(w[:3, :3]) < 0                               # Unreal turns the faces of a mirrored object itself
        for t in m.loop_triangles:
            a, b, c = (base + v for v in t.vertices)
            tris.append((a, c, b) if mirrored else (a, b, c))
            mat = m.materials[t.material_index] if len(m.materials) else None
            name = mat.name if mat else "-"
            if name not in names:
                names.append(name)
            slot.append(names.index(name))
    if not tris:
        return None
    P, T, slot = np.array(co, float), np.array(tris), np.array(slot)
    # parts, welded by position; closed = every edge has exactly one partner that runs the other way
    weld = {}
    W = np.array([weld.setdefault(tuple(q), i) for i, q in enumerate(np.round(P, 5).tolist())])[T]
    root = {}

    def find(i):
        root.setdefault(i, i)
        while root[i] != i:
            root[i] = root[root[i]]
            i = root[i]
        return i
    for a, b, c in W.tolist():
        root[find(a)] = root[find(b)] = find(c)
    part = np.array([find(a) for a in W[:, 0].tolist()])
    # a body is closed when every edge has two faces, whichever way they run: then the right side of every face is known (neighbours agree, volume positive)
    six = np.einsum("ij,ij->i", P[T[:, 0]], np.cross(P[T[:, 1]], P[T[:, 2]]))
    members, closed, wrong = {}, {}, np.zeros(len(T), bool)
    for t, k in enumerate(part.tolist()):
        if len(set(W[t].tolist())) == 3:
            members.setdefault(k, []).append(t)
    for k, tt in members.items():
        at = {}
        for t in tt:
            a, b, c = W[t].tolist()
            for x, y in ((a, b), (b, c), (c, a)):
                at.setdefault((min(x, y), max(x, y)), []).append((t, x < y))
        closed[k] = all(len(e) == 2 for e in at.values())
        if not closed[k]:
            continue
        near = {}
        for (t0, d0), (t1, d1) in at.values():
            near.setdefault(t0, []).append((t1, d0 == d1))
            near.setdefault(t1, []).append((t0, d0 == d1))
        turned, todo = {tt[0]: False}, [tt[0]]
        while todo:
            t = todo.pop()
            for o, differs in near[t]:
                if o not in turned:
                    turned[o] = turned[t] != differs
                    todo.append(o)
        inside_out = sum(six[t] * (-1 if turned.get(t) else 1) for t in tt) < 0
        for t in tt:
            wrong[t] = bool(turned.get(t)) != inside_out
    tree = BVHTree.FromPolygons([Vector(v) for v in co], tris)
    lo, hi = P.min(0), P.max(0)
    mid, reach = (lo + hi) / 2, np.linalg.norm(hi - lo) / 2
    hits = back = shut = both = 0
    slots = {}
    for pitch in (32, 58):
        for turn in range(0, 360, 45):
            p, y = math.radians(pitch), math.radians(turn + 11)
            d = Vector((math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), -math.sin(p)))
            right = d.cross(Vector((0, 0, 1))).normalized()
            up = right.cross(d)
            for u in np.linspace(-reach, reach, 34):
                for v in np.linspace(-reach, reach, 34):
                    h = tree.ray_cast(Vector(mid) + right * u + up * v - d * reach * 2.5, d)
                    if h[0] is None:
                        continue
                    hits += 1
                    if h[1].dot(d) <= 0:
                        continue
                    back += 1
                    name = names[slot[h[2]]]
                    k = part[h[2]]
                    if any(s.lower() in name.lower() for s in two_sided):
                        both += 1
                    else:
                        shut += bool(wrong[h[2]])
                        slots[name] = slots.get(name, 0) + 1
    share = lambda n: round(100.0 * n / max(hits, 1), 1)
    worst = sorted(slots.items(), key=lambda q: -q[1])[:3]
    return dict(mesh=os.path.basename(path)[:-4], tris=len(T), back=share(back), closed=share(shut), open=share(back - shut - both), two_sided=share(both),
                turned_bodies="%d of %d" % (sum(closed[k] and any(wrong[t] for t in members[k]) for k in closed), sum(closed.values())), slots=" ".join("%s %.0f" % (n, share(c)) for n, c in worst))


def inside_blender(arg):
    rows = []
    for folder in arg["folders"]:
        for f in sorted(os.listdir(folder)):
            if f.lower().endswith(".fbx") and (not arg["name"] or any(n in f for n in arg["name"])):
                try:
                    row = look(os.path.join(folder, f), arg["two-sided"])
                except Exception as e:                                        # noqa: BLE001  one broken file must not hide the others
                    print("WINDING_ERROR", f, repr(e))
                    continue
                if row:
                    row["verdict"] = "FAULT" if row["closed"] >= arg["from"] else "look" if row["open"] >= arg["from"] else "ok"
                    rows.append(row)
    rows.sort(key=lambda q: (-{"FAULT": 2, "look": 1, "ok": 0}[q["verdict"]], -q["back"]))
    print("WINDING %-44s %6s %6s %6s %6s %7s  %-12s %s" % ("mesh", "tris", "back", "closed", "open", "2-sided", "turned", "worst slots (per cent)"))
    for q in rows:
        if q["verdict"] != "ok":
            print("WINDING %-44s %6d %6.1f %6.1f %6.1f %7.1f  %-12s %s  %s" % (q["mesh"], q["tris"], q["back"], q["closed"], q["open"], q["two_sided"], q["turned_bodies"], q["slots"], q["verdict"]))
    n = lambda v: sum(q["verdict"] == v for q in rows)
    print("WINDING SUM %d meshes: %d FAULT, %d look, %d ok" % (len(rows), n("FAULT"), n("look"), n("ok")))
    if arg["json"]:
        json.dump(rows, open(arg["json"], "w"), indent=1)


if __name__ == "__main__":
    if "bpy" in sys.modules or "--" in sys.argv:
        inside_blender(arguments(sys.argv[sys.argv.index("--") + 1:]))
    elif len(sys.argv) < 2:
        print(__doc__)
    else:
        run = subprocess.run([BLENDER, "--background", "--factory-startup", "--python", os.path.abspath(__file__), "--", *sys.argv[1:]], capture_output=True, text=True, encoding="utf-8", errors="replace")
        print("\n".join(line[8:] if line.startswith("WINDING ") else line for line in run.stdout.splitlines() if line.startswith("WINDING")) or run.stdout[-1500:] + run.stderr[-1500:])
