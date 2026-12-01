import importlib, sys, math
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
import boulevard_place as bp; importlib.reload(bp)
L = bp.L
actors, instances, decals, felled, kept = bp.collect()
gone = set(a.get_actor_label() for a in actors)
ruins = [a for a in bp.all_actors() if a.get_class().get_name().startswith("BP_BerlinRuin_")]
for a, comp, i, rec in instances:
    if not rec["owner"].startswith("FOOT_"):
        continue
    x, y = rec["loc"][0], rec["loc"][1]
    near = []
    for r in ruins:
        l = r.get_actor_location()
        d = math.hypot(l.x - x, l.y - y)
        if d < 1500:
            near.append("%s%s %.0f" % (r.get_actor_label(), "(gone)" if r.get_actor_label() in gone else "(KEPT)", d))
    print("FOOT", rec["owner"], round(x), round(y), "in_cleared(centre)", L.in_cleared((x, y)), near)
for a in actors:
    if a.get_class().get_name().startswith("BP_BerlinRuin_"):
        l = a.get_actor_location()
        print("RUIN", a.get_actor_label(), round(l.x), round(l.y), "centre in cleared", L.in_cleared((l.x, l.y)))
