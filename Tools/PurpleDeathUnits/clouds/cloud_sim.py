"""Runs the real movement code of cloud_shader.py on the processor (Windows' software renderer, ../../PurpleDeathGrowth/glass/warp.py): corners of a cloud at one moment.
    python cloud_sim.py <jobs.json>      jobs: [{unit, level, time, out, slot, set: {...}, ground: "wall", "slope" or null}, ...] -> out.npz with p, n (Unreal's world cm)"""
import json
import sys

import numpy as np

sys.dont_write_bytecode = True
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/clouds", "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass"]
import cloud_shader as S
from warp import Warp

OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/"
BATCH = 1200
KIND = {1: "float", 2: "float2", 3: "float3", 4: "float4"}
WALL_X, WALL_HALF, WALL_HIGH = 300.0, 25.0, 400.0
CELLS, CELL = 32, 100.0                                      # 32 m wrap round


def walls(kind):
    """What the game would write: the highest thing in the cell and half a cell around it."""
    h = np.zeros((CELLS, CELLS))
    for i in range(-CELLS // 2, CELLS // 2):
        x = (i + .5) * CELL
        if kind == "wall":
            h[:, i % CELLS] = WALL_HIGH if abs(x - WALL_X) < WALL_HALF + CELL else 0
        elif kind == "slope":
            h[:, i % CELLS] = 60 * np.sin(x / 260.0) + 60
    return h


def program(code, ins, outs, geometry):
    args = ", ".join("FMap GroundMap" if k == "T" else "%s %s" % (KIND[k], n) for n, k, _ in ins) + "".join(", inout %s %s" % (KIND[k], n) for n, k in outs)
    call = ", ".join("Map" if k == "T" else geometry.get(n, "c%s.%s" % (n, "xyzw"[:k])) for n, k, _ in ins) + "".join(", o%s" % n for n, _ in outs)
    held = [n for n, k, _ in ins if k != "T" and n not in geometry]
    return """cbuffer C : register(b0) { float4 Mode; %s float4 Cells[%d]; float4 Corner[%d]; };
struct FMap { float4 Load(int3 At) { int I = At.y * %d + At.x; return Cells[I / 4][I %% 4].xxxx; } };
static FMap Map;
%s
float3 Move(%s) { %s }
float4 Vs(uint i : SV_VertexID) : SV_Position { return float4(float2(i >> 1, i & 1) * 4 - 1, 0, 1); }
float4 Ps(float4 p : SV_Position) : SV_Target { int I = int(p.x) * 3; float4 D[3] = { Corner[I], Corner[I + 1], Corner[I + 2] }; float3 oNormalW = float3(0, 0, 1); float3 q = Move(%s); return float4(Mode.x > 0.5 ? oNormalW : q, 1); }
""" % (" ".join("float4 c%s;" % n for n in held), CELLS * CELLS // 4, BATCH * 3, CELLS, S.GROUND.replace("Texture2D", "FMap"), args, code.replace(S.GROUND, "").replace("Texture2D", "FMap"), call), held


LODS = {}


def run(warp, unit, level, time=5.0, ground=None, slot="Body", **own):
    if unit not in LODS:
        LODS[unit] = json.load(open(OUT + unit + ".json"))["lods"]
    lod, body = LODS[unit][level], slot == "Body"
    ins, outs = (S.SWARM_IN, S.SWARM_OUT) if body else (S.BANK_MOVE_IN, [])
    values = {n: v for n, k, v in ins if v is not None}
    values.update(S.UNITS[unit]["slots"][slot][1])
    values.update(Time=time, Origin=(0, 0, 0), GroundKnown=1.0 if ground else 0.0, GroundCells=CELLS, GroundCellCm=CELL)
    values.update(own)
    p, n, u1, u2, u3, u0 = (np.array(lod[k]) for k in ("p", "n", "uv1", "uv2", "uv3", "uv"))
    if body:
        where = {"Local": "D[0].xyz", "LocalN": "D[1].xyz", "Uv1": "D[2].xy", "Uv2": "float2(D[2].z, D[0].w)", "Uv3": "float2(D[1].w, D[2].w)", "World": "float3(0, 0, 0)"}
        data = np.c_[p, u2[:, 1], n, u3[:, 0], u1, u2[:, 0], u3[:, 1]]
    else:
        where = {"Local": "D[0].xyz", "Uv0": "D[1].xy", "Uv1": "D[2].xy", "World": "float3(0, 0, 0)"}
        data = np.c_[p, p[:, 0] * 0, u0, u0 * 0, u1, u1 * 0]
    code, held = program(S.SWARM if body else S.BANK_MOVE, ins, outs, where)
    head = [np.float32([*np.atleast_1d(values[k]), 0, 0, 0][:4]) for k in held]
    count = -(-len(data) // BATCH)
    data = np.concatenate([data, np.zeros((count * BATCH - len(data), 12))]).astype(np.float32)
    sets = [np.concatenate([np.float32([mode, 0, 0, 0]), *head, walls(ground).astype(np.float32).ravel(), data[k * BATCH:(k + 1) * BATCH].ravel()]) for mode in (0, 1) for k in range(count)]
    rows = np.concatenate([r[0, :, :3] for r in warp.draw(code, BATCH, 1, sets, [])])
    return rows[:len(p)].astype(float), rows[count * BATCH:count * BATCH + len(p)].astype(float)


if __name__ == "__main__":
    w = Warp()
    for job in json.load(open(sys.argv[1])):
        p, n = run(w, job["unit"], job.get("level", 0), job.get("time", 5.0), job.get("ground"), job.get("slot", "Body"), **job.get("set", {}))
        np.savez(job["out"], p=p, n=n)
        print("SIM", job["out"].split("/")[-1], np.isfinite(p).all(), p.min(0).round(), p.max(0).round())
