"""Berlin heavy tank battalion (owner 2026-12-09): data asset + placed AEnemyBattalionMuster on Ger_Berlin.

After the alarm, heavy tanks spawn one by one on the harbour quay, drive to a muster by the boulevard airstrip on the
side opposite the Reichstag (south of the strip), and attack the player HQ as one battalion when it is full.

One-shot run (PowerShell, so /Game paths survive; the editor quits itself):
    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
        -ExecCmds="py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nullrhi
Env BATTALION_DRY_RUN=1 only probes and prints. Before saving it backs the umap up, rebuilds the navmesh and refuses a
save that shrinks the map by more than 5%. Idempotent: reuses the asset, replaces the actor labelled LABEL.
Prints BATTALION_PLACE OK / FAIL.
"""
import math
import os
import shutil
import time

import unreal

DRY_RUN = os.environ.get("BATTALION_DRY_RUN") == "1"
UMAP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap"
BACKUP_DIR = "D:/UE5Projects/RTS_Survival/Saved/BerlinBattalion/backup"

DA_DIR = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets"
DA_NAME = "DA_Berlin_HeavyTankBattalion"
LABEL = "RT_HeavyTankBattalion"
FOLDER = "Mission/ReichstagBase"
FACTORY_LABEL = "RT_Base_Rus_Building_Factory_1"

# Harbour B (BerlinHarbour.md): basin X 9400..11800, Y -48500..-41500 on the south bank; heavies use the quay.
SPAWN_DESIRED = [(8500.0, -44000.0), (8500.0, -46000.0)]
# South of the strip (axis X -2200, paved to X -4400, felled to X -6700), level with the Reichstag (Y -16268),
# between the flak ring (-7400, -16600) and revetment 2 (-7900, -22800).
MUSTER_DESIRED = (-6400.0, -19600.0)
# Every slot stays west of this X: the strip is paved to X -4400 (Il-2 take-off roll).
STRIP_CLEAR_X = -4600.0
UNITS_PER_ROW = 4
SLOT_SPACING = 1300.0
MAX_SLOTS = 13
# Facing the Gate / the player's side of the map (+Y).
FACING_YAW = 90.0
# The way out: back onto the strip's east end, through the Gate (boulevard_layout GATE_W / GATE_E).
LEAD_IN = [(-2200.0, -10700.0), (0.0, -5600.0)]
HQ = (13542.0, 44444.0)

AGENT = "HeavyTank"
LEG = 25000.0


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def ground(world, x, y):
    hits = unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x, y, 8000), unreal.Vector(x, y, -8000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        t = hit.to_tuple()
        if t[9] and "Landscape" in t[9].get_class().get_name():
            return t[4].z
    return 0.0


class Nav:
    def __init__(self, world):
        self.world = world
        actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh)
        self.navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in actors}
        self.filter = unreal.EditorAssetLibrary.load_blueprint_class(
            "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_HeavyTanks")
        print("navmeshes: %s" % sorted(self.navs.keys()))

    def project(self, x, y, extent=1500.0):
        return unreal.NavigationSystemV1.project_point_to_navigation(
            self.world, unreal.Vector(x, y, ground(self.world, x, y) + 30.0), self.navs[AGENT], self.filter,
            unreal.Vector(extent, extent, 1000.0))

    def full_path(self, a, b):
        start, end = self.project(*a), self.project(*b)
        if start is None or end is None:
            return False, "noproj"
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(self.world, start, end,
                                                                           self.navs[AGENT], self.filter)
        if path is None or not path.is_valid() or len(path.path_points) < 2:
            return False, "nopath"
        last = path.path_points[-1]
        miss = math.hypot(last.x - end.x, last.y - end.y) / 100.0
        if path.is_partial() or miss > 3.0:
            return False, "partial %.0f m short at (%.0f, %.0f)" % (miss, last.x, last.y)
        return True, "%.0f m" % (path.get_path_length() / 100.0)

    def legged_ok(self, a, b, name):
        dist = math.hypot(b[0] - a[0], b[1] - a[1])
        count = max(1, math.ceil(dist / LEG))
        points = [a] + [(a[0] + (b[0] - a[0]) * k / count, a[1] + (b[1] - a[1]) * k / count)
                        for k in range(1, count)] + [b]
        ok_all = True
        for p, q in zip(points, points[1:]):
            ok, info = self.full_path(p, q)
            print("  %s leg (%.0f, %.0f) -> (%.0f, %.0f): %s" % (name, p[0], p[1], q[0], q[1], info))
            ok_all = ok_all and ok
        return ok_all

    def blocker(self, x, y, clear=450.0):
        """None when a heavy tank can stand here: on its navmesh, bare landscape around it. Else the reason."""
        point = self.project(x, y, extent=150.0)
        if point is None or math.hypot(point.x - x, point.y - y) > 150.0:
            return "off-nav"
        for dx, dy in ((0, 0), (clear, 0), (-clear, 0), (0, clear), (0, -clear)):
            hits = unreal.SystemLibrary.line_trace_multi(self.world, unreal.Vector(x + dx, y + dy, 6000),
                                                         unreal.Vector(x + dx, y + dy, -6000),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                         unreal.DrawDebugTrace.NONE, True)
            first = hits[0].to_tuple()[9] if hits else None
            if first is None:
                return "no-ground"
            if "Landscape" not in first.get_class().get_name():
                return "covered by " + first.get_actor_label()
        return None

    def is_open(self, x, y, clear=450.0):
        return self.blocker(x, y, clear) is None


def slot_offsets():
    rows = math.ceil(MAX_SLOTS / UNITS_PER_ROW)
    yaw = math.radians(FACING_YAW)
    fwd = (math.cos(yaw), math.sin(yaw))
    right = (-math.sin(yaw), math.cos(yaw))
    out = []
    for i in range(MAX_SLOTS):
        f = ((rows - 1) * 0.5 - i // UNITS_PER_ROW) * SLOT_SPACING
        r = (i % UNITS_PER_ROW - (UNITS_PER_ROW - 1) * 0.5) * SLOT_SPACING
        out.append((fwd[0] * f + right[0] * r, fwd[1] * f + right[1] * r))
    return out


def find_muster(nav):
    offsets = slot_offsets()
    best = None
    for radius in [0.0] + list(range(500, 8001, 500)):
        steps = 1 if radius == 0 else max(8, int(2 * math.pi * radius / 700))
        for k in range(steps):
            angle = 2 * math.pi * k / steps
            cx = MUSTER_DESIRED[0] + radius * math.cos(angle)
            cy = MUSTER_DESIRED[1] + radius * math.sin(angle)
            if max(cx + ox for ox, _ in offsets) > STRIP_CLEAR_X:
                # Keep every slot off the paved strip (Il-2 take-off roll).
                continue
            open_slots = sum(1 for ox, oy in offsets if nav.is_open(cx + ox, cy + oy))
            if best is None or open_slots > best[2]:
                best = (cx, cy, open_slots)
            if open_slots == MAX_SLOTS:
                print("muster: (%.0f, %.0f), all %d slots open, %.0f m from the desired spot" % (
                    cx, cy, MAX_SLOTS, radius / 100.0))
                return cx, cy, open_slots
    print("muster: best (%.0f, %.0f) with %d/%d open slots" % (best[0], best[1], best[2], MAX_SLOTS))
    for index, (ox, oy) in enumerate(offsets):
        print("  slot %d (%.0f, %.0f): %s" % (index, best[0] + ox, best[1] + oy,
                                             nav.blocker(best[0] + ox, best[1] + oy) or "open"))
    return best


def find_spawn(nav, muster):
    for desired in SPAWN_DESIRED:
        for radius in [0.0] + list(range(400, 4001, 400)):
            steps = 1 if radius == 0 else max(8, int(2 * math.pi * radius / 600))
            for k in range(steps):
                angle = 2 * math.pi * k / steps
                x, y = desired[0] + radius * math.cos(angle), desired[1] + radius * math.sin(angle)
                if nav.is_open(x, y, clear=350.0) and nav.full_path((x, y), muster)[0]:
                    print("spawn: (%.0f, %.0f) near (%.0f, %.0f)" % (x, y, desired[0], desired[1]))
                    return x, y
    return None


def ensure_asset():
    path = DA_DIR + "/" + DA_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.EnemyBattalionMusterData)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(DA_NAME, DA_DIR, unreal.EnemyBattalionMusterData,
                                                                     factory)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def spawn(actor_class, location):
    """EditorActorSubsystem spawns crash a -nullrhi editor (viewport placement divides by zero)."""
    return unreal.MissionMapTestLibrary.map_test_spawn_actor(editor_world(), actor_class, location,
                                                             unreal.Rotator(0, 0, 0))


def main():
    world = editor_world()
    nav = Nav(world)
    muster = find_muster(nav)
    spawn_xy = find_spawn(nav, (muster[0], muster[1]))
    if spawn_xy is None:
        print("BATTALION_PLACE FAIL: no open harbour spawn with a heavy tank path to the muster")
        return
    route_ok = nav.legged_ok(spawn_xy, (muster[0], muster[1]), "approach")
    previous = (muster[0], muster[1])
    for point in LEAD_IN:
        route_ok = nav.full_path(previous, point)[0] and route_ok
        print("  lead-in (%.0f, %.0f) -> (%.0f, %.0f): %s" % (previous[0], previous[1], point[0], point[1],
                                                              nav.full_path(previous, point)[1]))
        previous = point
    route_ok = nav.legged_ok(previous, HQ, "attack") and route_ok
    print("routes %s" % ("OK" if route_ok else "NOT all full paths (see legs)"))
    if DRY_RUN:
        print("BATTALION_PLACE DRY OK")
        return

    data = ensure_asset()
    factory = None
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in subsystem.get_all_level_actors():
        label = actor.get_actor_label()
        if label == LABEL:
            subsystem.destroy_actor(actor)
        elif label == FACTORY_LABEL:
            factory = actor
    if factory is None:
        print("BATTALION_PLACE FAIL: no %s on the map" % FACTORY_LABEL)
        return
    origin = unreal.Vector(spawn_xy[0], spawn_xy[1], ground(world, *spawn_xy))
    muster_actor = spawn(unreal.EnemyBattalionMuster, origin)
    muster_actor.set_actor_label(LABEL)
    muster_actor.set_folder_path(FOLDER)
    muster_actor.set_editor_property("muster_id", "BerlinHeavyTankBattalion")
    muster_actor.set_editor_property("muster_data", data)
    muster_actor.set_editor_property("muster_only_while_alive", factory)
    muster_actor.set_editor_property("spawn_points", [unreal.Vector(0, 0, 0)])
    muster_z = ground(world, muster[0], muster[1])
    muster_actor.set_editor_property("muster_point", unreal.Vector(muster[0], muster[1], muster_z) - origin)
    muster_actor.set_editor_property("attack_lead_in_points", [
        unreal.Vector(x, y, ground(world, x, y)) - origin for x, y in LEAD_IN])
    formation = muster_actor.get_editor_property("formation")
    formation.set_editor_property("units_per_row", UNITS_PER_ROW)
    formation.set_editor_property("slot_spacing", SLOT_SPACING)
    formation.set_editor_property("facing_yaw", FACING_YAW)
    muster_actor.set_editor_property("formation", formation)
    print("placed %s at %s, muster (%.0f, %.0f)" % (LABEL, muster_actor.get_actor_location(), muster[0], muster[1]))

    os.makedirs(BACKUP_DIR, exist_ok=True)
    size_before = os.path.getsize(UMAP)
    shutil.copy2(UMAP, os.path.join(BACKUP_DIR, "Ger_Berlin_%s.umap" % time.strftime("%Y%m%d_%H%M%S")))
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    unreal.EditorLoadingAndSavingUtils.save_map(world, world.get_path_name().split(".")[0])
    size_after = os.path.getsize(UMAP)
    print("map saved: %d -> %d bytes" % (size_before, size_after))
    if size_after < 0.95 * size_before:
        print("BATTALION_PLACE FAIL: map shrank, restore the backup in " + BACKUP_DIR)
        return
    print("BATTALION_PLACE OK")


# A freshly loaded Ger_Berlin builds its navmeshes for minutes: wait until navigation is built and stays built for
# 20 s (harbour_navwait pattern), then work and quit. Up to 40 minutes.
_STATE = {"handle": None, "t0": time.time(), "ok_since": None, "seen_building": False, "ticks": 0}


def _nav_ready():
    world = editor_world()
    building = unreal.NavigationSystemV1.is_navigation_being_built(world)
    now = time.time()
    if building:
        _STATE["seen_building"] = True
        _STATE["ok_since"] = None
    elif _STATE["ok_since"] is None:
        _STATE["ok_since"] = now
    if _STATE["ok_since"] is not None and now - _STATE["ok_since"] > 20 and now - _STATE["t0"] > 60:
        print("nav ready after %.0f s (saw building: %s)" % (now - _STATE["t0"], _STATE["seen_building"]))
        return True
    if now - _STATE["t0"] > 2400:
        raise RuntimeError("nav never finished")
    return False


def _on_tick(delta_seconds):
    _STATE["ticks"] += 1
    if _STATE["ticks"] < 60:
        return
    try:
        if not _nav_ready():
            return
    except Exception as error:  # noqa: BLE001
        print("BATTALION_PLACE FAIL: %s" % error)
        unreal.unregister_slate_post_tick_callback(_STATE["handle"])
        unreal.SystemLibrary.quit_editor()
        return
    unreal.unregister_slate_post_tick_callback(_STATE["handle"])
    try:
        main()
    except Exception as error:  # noqa: BLE001 - report and still quit the throwaway editor
        import traceback
        print("BATTALION_PLACE FAIL: %s %s" % (error, traceback.format_exc()))
    unreal.SystemLibrary.quit_editor()


_STATE["handle"] = unreal.register_slate_post_tick_callback(_on_tick)
