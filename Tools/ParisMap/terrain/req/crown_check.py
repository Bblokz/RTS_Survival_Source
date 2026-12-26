# Share of each capture circle a unit can stand in, per class, and the arch and wing gaps. Writes <tag>/crowns.txt, saves nothing.
import math, os
def _crowns(tag):
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
    filt = {k: unreal.EditorAssetLibrary.load_blueprint_class(paris_nav_check.FILTERS + f) for k, f in paris_nav_check.AGENTS}
    names = [k for k, _ in paris_nav_check.AGENTS]
    lines = ["%-34s" % "standing room in the 12 m circle" + "".join("%-14s" % n for n in names)]
    for key, (cx, cy) in (("Tower", (-4300, -4900)), ("Arc", (14000, 4000)), ("Invalides", (-13500, 8000))):
        spots = [(cx + dx, cy + dy) for dx in range(-1150, 1151, 100) for dy in range(-1150, 1151, 100) if math.hypot(dx, dy) <= 1200]
        row = []
        for n in names:
            good = 0
            for x, y in spots:
                q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, pc.ground_z(x, y)), navs[n], filt[n], unreal.Vector(30, 30, 120))
                good += q is not None and math.hypot(q.x - x, q.y - y) < 45
            row.append("%d%%" % round(100.0 * good / len(spots)))
        lines.append("%-34s" % key + "".join("%-14s" % r for r in row))
    lines.append("straight through (metres)")
    for key, a, b in (("Arc main passage (along Y)", (14000, 1300), (14000, 3700)), ("Arc side passage (along X)", (15900, 2500), (12100, 2500)),
                      ("Invalides west wing gap", (-11457, 3700), (-11457, 5300)), ("Invalides east wing gap", (-11160, 12300), (-11160, 10700))):
        want, row = math.hypot(a[0] - b[0], a[1] - b[1]) / 100.0, []
        for n in names:
            d = paris_nav_check._leg(navs[n], filt[n], a, b)
            row.append("closed" if d is None else "%.0f/%.0f%s" % (d, want, "" if d < want * 1.25 + 3 else " round"))
        lines.append("%-34s" % key + "".join("%-14s" % r for r in row))
    text = "\n".join(lines); print(text)
    open(pc.WORK + tag + "/crowns.txt", "w").write(text + "\n")
_crowns(os.environ.get("PARIS_TAG", "r2"))
