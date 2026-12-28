"""Groups the vehicles of Saved/TrackFleet/inventory.json by the chassis mesh their Blueprint really uses."""
import collections
import json
import re

data = json.load(open("D:/UE5Projects/RTS_Survival/Saved/TrackFleet/inventory.json"))
groups = collections.defaultdict(list)
for path, vehicle in data["vehicles"].items():
    for c in vehicle["components"]:
        if c.get("mesh"):
            groups[c["mesh"]].append((path.split("/")[-1], c["name"], (c["anim"] or "-").split(".")[-1]))
print("vehicles", len(data["vehicles"]), "meshes", len(groups), "errors", data["errors"][:3])
for mesh, users in sorted(groups.items(), key=lambda g: -len(g[1])):
    m = data["meshes"].get(mesh) or {}
    families = collections.Counter(re.sub(r"\d+$", "", b) for b in m.get("bones", {}))
    print("\n%s | users %d | comps %s | anims %s" % (mesh.replace("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/", "~"), len(users),
          dict(collections.Counter(u[1] for u in users)), sorted({u[2] for u in users})[:3]))
    print("   bones", dict(families.most_common(9)), "| slots", len(m.get("slots", [])), "| lods", m.get("verts"), "| bodies",
          [(b["bone"], len(b["spheres"]), b["boxes"], b["capsules"], b["hulls"]) for b in m.get("bodies", [])][:3])
    print("   e.g.", ", ".join(u[0] for u in users[:4]))
