"""SK_Domruine late-evening look: bracket shots with real units, in the throwaway editor (dom_cmd.py).

    import dom_evening_test as T
    _defer = T.run()                     # day reference + the three evening steps, units at five test spots
    _defer = T.run(looks=["mid"])        # one look again after a retune
    T.cleanup()                          # removes the test units (run() does it too at its end)

Shots land in Saved/SkirmishMaps/Domruine/shots/eve_<look>/; `python dom_evening_test.py` (outside the editor) then
measures the unit pixels of each look against the day (mask = with units minus without units, sun shadows off).
Editor BPs wear their own camouflage textures; the team colour is added at runtime and is not in these shots.
"""
import json
import os
import sys

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/"
SHOTS = SAVED + "shots/"
TEST_PREFIX = "DOM_Test_"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
INF = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/"
TANKS = [VEH + "Ger_Heavy/PantherG/Ger_Vehicle_PantherG", VEH + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1",
         VEH + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H", VEH + "Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs",
         VEH + "Rus_Medium/T34/Rus_Vehicle_T3485_Soviet", VEH + "Rus_Medium/T34/Rus_Vehicle_T3476_Soviet"]
INFANTRY = [INF + "Ger/Ger_Inf_STG", INF + "Ger/Ger_Inf_Mauser", INF + "Rus/RusBasic/Rus_Inf_ArmoredMosin",
            INF + "Rus/AssaultSquads/Rus_Inf_Dynakonov"]
# name -> (x north, y east, tanks too): wall shadow on pale floor, open nave, dark graveyard scrub, park court,
# a walled infantry room
SPOTS = {"aisle": (-7100.0, -10000.0, True), "vessel": (-800.0, -12000.0, True), "graves": (-20000.0, 24500.0, True),
         "court": (-23200.0, -4500.0, True), "room": (-4100.0, -8000.0, False)}
LOOKS = ("day", "light", "mid", "dark")


def _editor():
    import importlib
    import unreal
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import dom_map_build as D
    import dom_capture as cap
    importlib.reload(cap)
    return unreal, D, cap


def cleanup():
    unreal, D, _cap = _editor()
    removed = D.W.clear_prefix(TEST_PREFIX)
    unreal.log_warning("DOM_EVENING test units removed %d" % removed)
    return removed


def place_units():
    unreal, D, _cap = _editor()
    cleanup()
    D.L()
    sub = D.actors_sub()
    placed, missing = 0, []

    def spawn(path, label, x, y, yaw):
        cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
        if cls is None:
            missing.append(path)
            return 0
        actor = sub.spawn_actor_from_class(cls, unreal.Vector(x, y, D.gz(x, y) + 5.0), unreal.Rotator(0.0, 0.0, yaw))
        actor.set_actor_label(TEST_PREFIX + label)
        actor.set_folder_path(D.FOLDER + "Test")
        return 1

    for name, (x, y, tanks) in SPOTS.items():
        if tanks:
            for k, path in enumerate(TANKS):
                placed += spawn(path, "%s_T%d" % (name, k), x + (350.0 if k % 2 else -150.0), y - 1900.0 + 760.0 * k,
                                (35.0, 120.0, -60.0, 200.0, 75.0, -20.0)[k])
        for k, path in enumerate(INFANTRY * 2):
            placed += spawn(path, "%s_I%d" % (name, k), x - 720.0 - 90.0 * (k % 2), y - 800.0 + 230.0 * k, 180.0)
    unreal.log_warning("DOM_EVENING test units placed %d, missing %s" % (placed, missing))
    return placed, missing


def _hide_units(unreal, D, hidden):
    for actor in D.W.all_actors():
        if actor.get_actor_label().startswith(TEST_PREFIX):
            actor.set_is_temporarily_hidden_in_editor(hidden)


def _sun_shadows(unreal, D, on):
    for actor in D.W.all_actors():
        if actor.get_class().get_name() == "DirectionalLight" and not actor.get_actor_label().startswith(D.EVENING_PREFIX):
            actor.light_component.set_editor_property("cast_shadows", on)


def run(looks=LOOKS, wait_ticks=50, masks=True, far=("hero_from_south", "rts_nave"), suffix=""):
    """Deferred sequence: [mask pair in the day look] then each look with the units standing."""
    unreal, D, cap = _editor()
    place_units()
    unreal.EditorLevelLibrary.editor_set_game_view(True)
    views = {"t_" + name: (x, y, 0) for name, (x, y, _t) in SPOTS.items()}
    cap.S.GAME_VIEWS = views
    cap.S.FAR_VIEWS = tuple(far)
    stages = []
    if masks:
        def mask_empty():
            D.step_lighting()
            D.W.clear_prefix(D.EVENING_PREFIX)
            _sun_shadows(unreal, D, False)
            _hide_units(unreal, D, True)
        def mask_units():
            _hide_units(unreal, D, False)
        stages += [("eve_mask_empty", mask_empty, False), ("eve_mask_units", mask_units, False)]
    for look in looks:
        def setup(look=look):
            _hide_units(unreal, D, False)
            D.step_lighting()
            if look == "day":
                D.W.clear_prefix(D.EVENING_PREFIX)
            else:
                D.step_evening(look)
        stages.append(("eve_" + look + suffix, setup, True))
    state = {"i": 0, "tick": None}

    def tick():
        if state["tick"] is None:
            if state["i"] >= len(stages):
                D.step_look()
                cleanup()
                unreal.log_warning("DOM_EVENING run done %s" % [s[0] for s in stages])
                return True
            tag, setup, with_far = stages[state["i"]]
            setup()
            state["tick"] = cap.shots_hrs(tag, wait_ticks=wait_ticks, only=list(views) + list(far), far=with_far)
            return False
        if state["tick"]():
            state["tick"] = None
            state["i"] += 1
        return False
    return tick


# ---- offline: measure the unit pixels -------------------------------------------------------------------------------
def measure(looks=LOOKS):
    import numpy as np
    from PIL import Image

    def load(tag, name):
        path = SHOTS + tag + "/" + name + ".png"
        return np.asarray(Image.open(path).convert("RGB"), dtype=np.float32) if os.path.exists(path) else None

    def luma(img):
        return img[..., 0] * 0.2126 + img[..., 1] * 0.7152 + img[..., 2] * 0.0722

    rows = []
    for name in SPOTS:
        a, b = load("eve_mask_empty", "g_t_" + name), load("eve_mask_units", "g_t_" + name)
        if a is None or b is None:
            continue
        mask = np.abs(a - b).max(axis=2) > 22.0
        # the ground round the units: the mask grown by 12 px, minus the mask
        grown = mask.copy()
        for _ in range(12):
            g = grown.copy()
            g[1:, :] |= grown[:-1, :]
            g[:-1, :] |= grown[1:, :]
            g[:, 1:] |= grown[:, :-1]
            g[:, :-1] |= grown[:, 1:]
            grown = g
        ring = grown & ~mask
        for look in looks:
            img = load("eve_" + look, "g_t_" + name)
            if img is None:
                continue
            lu = luma(img)
            unit, ground = lu[mask], lu[ring]
            chroma = (img.max(axis=2) - img.min(axis=2))[mask]
            rows.append(dict(spot=name, look=look, pixels=int(mask.sum()), unit_p10=float(np.percentile(unit, 10)),
                             unit_p50=float(np.percentile(unit, 50)), unit_p90=float(np.percentile(unit, 90)),
                             unit_spread=float(unit.std()), unit_chroma=float(chroma.mean()),
                             ground_p50=float(np.percentile(ground, 50)), frame_mean=float(lu.mean())))
    day = {r["spot"]: r for r in rows if r["look"] == "day"}
    print("%-7s %-6s %6s | unit p10  p50  p90 | spread chroma | ground | frame | vs day: p50  spread chroma" % (
        "spot", "look", "px"))
    for r in rows:
        d = day.get(r["spot"])
        rel = "" if d is None else "%5.0f%% %5.0f%% %5.0f%%" % (
            100.0 * r["unit_p50"] / max(d["unit_p50"], 1.0), 100.0 * r["unit_spread"] / max(d["unit_spread"], 1.0),
            100.0 * r["unit_chroma"] / max(d["unit_chroma"], 1.0))
        print("%-7s %-6s %6d |    %5.0f %4.0f %4.0f | %6.1f %6.1f | %6.0f | %5.0f | %s" % (
            r["spot"], r["look"], r["pixels"], r["unit_p10"], r["unit_p50"], r["unit_p90"], r["unit_spread"],
            r["unit_chroma"], r["ground_p50"], r["frame_mean"], rel))
    with open(SAVED + "evening_measure.json", "w") as handle:
        json.dump(rows, handle, indent=1)
    return rows


if __name__ == "__main__":
    measure(sys.argv[1:] or LOOKS)
