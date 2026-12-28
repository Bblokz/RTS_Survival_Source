"""Prints every running gear with its axle bones, front to back."""
import collections
import json

data = json.load(open("D:/UE5Projects/RTS_Survival/Saved/TrackFleet/inventory.json"))
users = collections.defaultdict(list)
for path, vehicle in data["vehicles"].items():
    for c in vehicle["components"]:
        if c.get("mesh") and c["name"] in ("TrackMesh", "Chasis"):
            users[c["mesh"]].append((path.split("/")[-1], c))
for mesh, who in sorted(users.items(), key=lambda g: -len(g[1])):
    m = data["meshes"][mesh]
    print("\n#", mesh.replace("/Game/RTS_Survival/Blueprints/GroundVehicles/", "~"), "users", len(who), "ext", m["extent"], "origin", m["origin"], "verts", m["verts"])
    print("  slots", [(s[0], (s[1] or "-").split("/")[-1]) for s in m["slots"]], "scales", {tuple(c["scale"]) for _, c in who}, "phys override", {c["physics"] for _, c in who if c["physics"]})
    for side in ("left", "right"):
        rows = [(n, b["at"]) for n, b in m["bones"].items() if (b["at"][1] < -1) == (side == "left") and abs(b["at"][1]) > 1]
        print("  " + side[0], " ".join("%s(%.0f,%.0f,%.0f)" % (n, *at) for n, at in sorted(rows, key=lambda r: -r[1][0])))
    mids = [(n, b["at"], b["rot"]) for n, b in m["bones"].items() if abs(b["at"][1]) <= 1]
    print("  mid", mids)
