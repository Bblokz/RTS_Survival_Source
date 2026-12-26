"""Heights every 2 m (complex rays, so holes and wall tops count) and every actor with its box -> Saved/Paris/living2/survey.json / heights.f32"""
import array
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/"
SL = unreal.SystemLibrary
V = unreal.TraceTypeQuery.TRACE_TYPE_QUERY1
X0, Y0, STEP, NX, NY = -24000, -36000, 200, 241, 361
rows, who = array.array("f"), {}
index = array.array("i")
t0 = time.time()
for iy in range(NY):
    y = Y0 + iy * STEP
    for ix in range(NX):
        x = X0 + ix * STEP
        h = SL.line_trace_single(W2, unreal.Vector(x, y, 9000.0), unreal.Vector(x, y, -1500.0), V, True, [], unreal.DrawDebugTrace.NONE, True)
        t = h.to_tuple() if h is not None else None
        if t is None or not t[0]:
            rows.append(-9999.0); index.append(-1); continue
        rows.append(t[4].z)
        n = t[9].get_actor_label() if t[9] else "?"
        index.append(who.setdefault(n, len(who)))
rows.tofile(open(OUT + "heights.f32", "wb")); index.tofile(open(OUT + "heights_who.i32", "wb"))
print("rays", NX * NY, "in", round(time.time() - t0, 1), "s")
acts = []
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.get_actor_label().startswith("PAR_LIV2_"): continue        # our own, from an earlier run
    o, e = a.get_actor_bounds(False)
    p, r = a.get_actor_location(), a.get_actor_rotation()
    acts.append([a.get_actor_label(), a.get_class().get_name(), [round(p.x), round(p.y), round(p.z)], round(r.yaw, 1), [round(v) for v in (o.x, o.y, o.z, e.x, e.y, e.z)], round(a.get_actor_scale3d().x, 3)])
json.dump(dict(x0=X0, y0=Y0, step=STEP, nx=NX, ny=NY, who=list(who), actors=acts), open(OUT + "survey.json", "w"))
print("actors", len(acts))
