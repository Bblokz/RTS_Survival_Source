import json, sys, os
from PIL import Image
ROOT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/"
wt = json.load(open(ROOT + "work_table.json")); src = json.load(open(ROOT + "sources.json"))
id2p = {v["id"]: k for k, v in src.items()}
bad = 0
for tid in sys.argv[1:]:
    p = ROOT + "out/" + tid + "/spec.json"
    if not os.path.exists(p):
        print("NO SPEC", tid); bad += 1; continue
    s = json.load(open(p)); tex = id2p[tid]
    meshes = {m.split(".")[0] for m, _, _ in wt[tex]["slots"]}
    errs = []
    if s["texture"].split(".")[0] != tex: errs.append("texture path " + s["texture"])
    w, h = src[tex]["w"], src[tex]["h"]
    for png in [s["plain"]] + [m["png"] for m in s.get("marked", [])]:
        if not os.path.exists(png): errs.append("missing " + png); continue
        if Image.open(png).size != (w, h): errs.append("size %s %s" % (os.path.basename(png), Image.open(png).size))
    nm = 0
    for m in s.get("marked", []):
        for mesh in m["meshes"]:
            nm += 1
            if mesh.split(".")[0] not in meshes: errs.append("mesh not a user " + mesh)
    print(("OK  " if not errs else "BAD ") + tid, "marked meshes", nm, "team_key", s.get("team_key", True), errs)
    bad += bool(errs)
sys.exit(bad)
