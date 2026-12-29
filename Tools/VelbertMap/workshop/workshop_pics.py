"""Stills of the workshop over a private copy of Ger_Velbert (so that terrain can go on saving the real one; ed.sh deletes the copy), light rig 2, player's camera.
    KIND=gpu bash ed.sh workshop_pics.py pics [SHOTS=part+part] [TAG=r1]       -> V:/RR_Velbert/workshop/ue/<tag>_<name>.png
"""
import copy
import json
import os
import shutil
import sys
import time
import traceback

import unreal

T = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/"
sys.path[:0] = [T + "terrain", T + "workshop"]
import vel_light  # noqa: E402
import vel_pics  # noqa: E402

COPY = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/TMP_VelWorkshopPics"
OUT, TAG = "V:/RR_Velbert/workshop/ue/", os.environ.get("TAG", "r1")
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WANT = [q for q in os.environ.get("SHOTS", "").split("+") if q]
S = dict(t=0.0, defer=None, done=False, busy=False)
A = {}


def say(text):
    unreal.log("WSP " + str(text))


def ground(x, y):
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def states(mills, yard):
    for n in (1, 2, 3):
        A["Mill_%d" % n].call_method("SetVelbertState", args=(mills, True))
    A["Evacuation"].call_method("SetVelbertState", args=(yard, True))


def private_copy():
    real = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap"
    for _ in range(40):
        a = os.stat(real)
        if time.time() - a.st_mtime > 20:                                         # not while terrain is writing it
            shutil.copyfile(real, "D:/UE5Projects/RTS_Survival/Content/" + COPY[6:] + ".umap")
            b = os.stat(real)
            if (a.st_size, a.st_mtime) == (b.st_size, b.st_mtime):
                return
        time.sleep(3)
    raise RuntimeError("no quiet moment to copy the map")


def build():
    private_copy()
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(COPY)
    if not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_path_name().startswith(COPY):
        raise RuntimeError("wrong map")
    rows = json.load(open("V:/RR_Velbert/workshop/placement.json"))["actors"]
    trial = os.environ.get("WS_TRIAL")                                             # the yard of the trial folder in place of the placed one
    there = {a.get_actor_label().replace("VEL_WS_", "", 1): a for a in SUB.get_all_level_actors() if a.get_actor_label().startswith(("VEL_WS_", "STAND_workshop"))}
    placed = all(r["label"] in there and there[r["label"]].get_class().get_path_name().split(".")[0] == r["class"].split(".")[0] for r in rows)
    say("the map's own workshop: %s" % placed)                                    # terrain has placed it: these actors are judged, not new ones
    if placed:
        A.update({r["label"]: there[r["label"]] for r in rows})
        for r in rows:
            at = A[r["label"]].get_actor_location()
            say("PLACED %s %.0f %.0f %.1f yaw %.0f (wanted %s yaw %s)" % (r["label"], at.x, at.y, at.z, A[r["label"]].get_actor_rotation().yaw, r["at"], r["yaw"]))
    for a in ([] if placed else there.values()):
        SUB.destroy_actor(a)
    for row in ([] if placed else rows):
        x, y, z = row["at"]
        a = SUB.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(row["class"].split(".")[0]), unreal.Vector(x, y, ground(x, y) if row["ground"] else z), unreal.Rotator(0, 0, row["yaw"]))
        A[row["label"]] = a
    if trial:
        old, cls = A["WorkshopYard"], unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/Environment/Velbert/WorkshopTrial/BP_VEL_WorkshopYard")
        A["WorkshopYard"] = SUB.spawn_actor_from_class(cls, old.get_actor_location(), old.get_actor_rotation())
        SUB.destroy_actor(old)
        say("trial yard: %d decals" % len(A["WorkshopYard"].get_components_by_class(unreal.DecalComponent)))
    vel_light.apply()
    say("light faults %s, actors %d" % (vel_light.faults(), len(A)))
    day = copy.deepcopy(vel_light.PLAN)
    day["moon"].update(intensity_lux=6.0, color=[1.0, .96, .90])
    day["sky"].update(intensity=2.2, color=[1.0, .95, .86])
    jobs = []

    def job(name, x, y, arm, pitch, mills, yard, up=200, light=None):
        if WANT and not any(q in name for q in WANT):
            return

        def before():
            vel_light.apply(light)
            states(mills, yard)
            for a in A.values():                                               # smoke and fire as after ten seconds
                for c in a.get_components_by_class(unreal.NiagaraComponent):
                    if c.is_visible():
                        c.activate(True), c.advance_simulation(100, .1)
        jobs.append((OUT + "%s_%s.png" % (TAG, name),) + vel_pics.orbit(x, y, up, arm, pitch, 0) + (before,))
    job("whole", -6300, -30300, 9000, 57, 0, 0)
    for n, y in ((1, -34400), (2, -30000), (3, -25500)):
        job("mill%d_lit" % n, -5000, y, 3600, 57, 0, 0)
        job("mill%d_near" % n, -5600, y, 2000, 42, 0, 0)
        job("mill%d_dark" % n, -5000, y, 3600, 57, 1, 0)
        job("mill%d_ruin" % n, -5000, y, 3600, 57, 2, 0)
        job("mill%d_day" % n, -5000, y, 3600, 52, 0, 0, light=day)
    job("yard_stands", -6300, -32400, 2600, 55, 0, 0)
    job("yard_column", -7300, -31600, 3400, 57, 0, 1)
    job("shed", -9900, -28000, 3000, 57, 0, 0), job("siding", -8300, -33600, 3200, 57, 0, 0), job("points", -8900, -39400, 2600, 57, 0, 0), job("crossing", -8700, -29630, 2400, 50, 0, 0)
    job("chimney", -5900, -27400, 3000, 50, 0, 0, 700), job("yard_day", -6500, -31500, 4200, 55, 0, 0, light=day)
    if "smoke" in WANT:                                                       # smoke in its own time: one view, picture after picture, nothing advanced by hand
        def report(mark):
            for n, a in A.items():
                for c in a.get_components_by_class(unreal.NiagaraComponent):
                    if c.is_visible():
                        say("SMOKE %s %s %s active %s" % (mark, n, c.get_name(), c.is_active()))

        def shot(name, x, y, z, arm, mills, first):
            def before():
                if first:
                    vel_light.apply()
                    states(mills, 0)
                report(name)
            jobs.append((OUT + "%s_%s.png" % (TAG, name),) + vel_pics.orbit(x, y, z, arm, 45, 0) + (before,))
        for i in range(3):
            shot("smoke_stack1_%d" % i, -4300, -35100, 1700, 1500, 0, i == 0)
        for i in range(2):
            shot("smoke_stack3_%d" % i, -3900, -26900, 1800, 1500, 0, False)
        for i in range(4):
            shot("smoke_ruin1_%d" % i, -4400, -34700, 500, 2400, 2, i == 0)
        for i in range(2):
            shot("smoke_ruin2_%d" % i, -4400, -30300, 500, 2400, 2, False)
        for i in range(2):                                                    # a checkpoint raises the mill again: its smoke must come back
            shot("smoke_back_%d" % i, -4300, -35100, 1700, 1500, 0, i == 0)
    say("%d pictures" % len(jobs))
    S["defer"] = vel_pics.start(jobs)


def tick(delta):
    S["t"] += delta
    if S["done"] or S["busy"]:
        return
    S["busy"] = True
    try:
        if S["defer"] is None and S["t"] > 12:
            build()
        elif S["defer"] is not None and S["defer"]():
            S["done"] = True
            say("RESULT pictures done")
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        say("ERR " + traceback.format_exc()[-900:].replace("\n", " | "))
        S["done"] = True
        unreal.SystemLibrary.quit_editor()
    finally:
        S["busy"] = False


unreal.register_slate_post_tick_callback(tick)
