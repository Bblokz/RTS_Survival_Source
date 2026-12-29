"""V:/RR_Velbert/decoy/placement.json: three lies, twelve dummies, the lamp of the opening film. python make_placement.py"""
import json

import decoy_layout as DL

HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Decoy/"


def actor(name, at, tag):
    return {"label": "VEL_DEC_" + name.replace("BP_VEL_", ""), "class": HOME + "%s.%s_C" % (name, name), "at": [round(q, 1) for q in at], "yaw": 0.0, "scale": 1.0, "ground": True, "tags": [tag], "props": {}}


out = []
for lie in (1, 2, 3):
    out.append(actor("BP_VEL_Lie_%d" % lie, (*DL.CENTRE[lie], DL.HILL), "VEL_Lie_%d" % lie))
    for n in (1, 2, 3, 4):
        out.append(actor("BP_VEL_Dummy_%d_%d" % (lie, n), DL.plot(lie, n)["at"], "VEL_Dummy_%d_%d" % (lie, n)))
out.append(actor("BP_VEL_OpeningLamp", (400.0, -21600.0, 0.0), "VEL_OpeningLamp"))
json.dump({"package": "decoy", "prefix": "VEL_DEC_", "actors": out}, open("V:/RR_Velbert/decoy/placement.json", "w"), indent=1)
print(len(out), "actors")
