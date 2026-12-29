"""Shared helpers of the Ger_Velbert build steps (editor side). Adapted from BerlinMap/berlin_map_build.py."""
import array
import json
import math
import os
import shutil
import time

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
WORK = "V:/RR_Velbert/terrain/"
MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert"
UMAP = ROOT + "Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap"
BACKUPS = "V:/RR_Velbert/map_backups/"
GEN = WORK + os.environ.get("VELBERT_GEN", "gen") + "/"
LAYOUT_FILE = GEN + "Ger_Velbert_layout.json"
ASSETS = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain"
FOLDER = "Velbert/"
LANDSCAPE_LABEL = "Velbert_Landscape"

LAYOUT = {}
MISSING = set()          # assets a step asked for and did not find; the build prints them last
HEIGHTS = None


def log(text):
    unreal.log_warning("VELBERT_MAP " + str(text))
    print(text)


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def all_actors():
    return actors_sub().get_all_level_actors()


def require_map():
    path = world().get_path_name().split(".")[0]
    if path != MAP_PATH:
        raise RuntimeError("open level is %s, expected %s" % (path, MAP_PATH))


def open_map():
    if world().get_path_name().split(".")[0] != MAP_PATH:
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    require_map()


class _NullSpawner:
    """The editor's actor subsystem for runs without graphics: its spawn call asks the viewport what is under the mouse and
    crashes there. Everything else goes to the real subsystem. Packages get it too, through unreal.get_editor_subsystem."""
    def __init__(self, real):
        self._real = real

    def __getattr__(self, name):
        return getattr(self._real, name)

    def spawn_actor_from_class(self, cls, location, rotation=None, transient=False):
        rotation = rotation or unreal.Rotator(0.0, 0.0, 0.0)
        actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, location, rotation)
        if actor is None:
            return None
        if actor.root_component is None:                                     # an empty Actor: the first box would become its root
            add_component(actor, unreal.SceneComponent)
        actor.set_actor_location_and_rotation(location, rotation, False, True)   # the spawn may have moved it off a neighbour
        return actor

    def spawn_actor_from_object(self, asset, location, rotation=None, transient=False):
        if isinstance(asset, unreal.StaticMesh):
            actor = self.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
            actor.static_mesh_component.set_static_mesh(asset)
            return actor
        if isinstance(asset, unreal.Blueprint):
            return self.spawn_actor_from_class(asset.generated_class(), location, rotation)
        raise RuntimeError("no spawn without graphics for " + asset.get_path_name())


def without_graphics():
    """Call once per editor started with -nullrhi."""
    real = getattr(unreal, "_vel_real_subsystem", None) or unreal.get_editor_subsystem
    unreal._vel_real_subsystem = real
    unreal.get_editor_subsystem = lambda cls: _NullSpawner(real(cls)) if cls is unreal.EditorActorSubsystem else real(cls)


def load_layout():
    global LAYOUT, HEIGHTS
    with open(LAYOUT_FILE, "r") as handle:
        LAYOUT = json.load(handle)
    HEIGHTS = None
    return LAYOUT


def feature(fid):
    return next(f for f in LAYOUT["features"] if f["id"] == fid)


def path(pid):
    return next(p for p in LAYOUT["paths"] if p["id"] == pid)


def by_label():
    return {actor.get_actor_label(): actor for actor in all_actors()}


OTHERS = ()              # prefixes that other teams place in the saved map themselves: no step here may remove or place them


def clear_prefix(prefix):
    doomed = [a for a in all_actors() if a.get_actor_label().startswith(prefix) and not (OTHERS and a.get_actor_label().startswith(OTHERS))]
    for actor in doomed:
        actors_sub().destroy_actor(actor)
    return len(doomed)


def ground_z(x, y):
    """Landscape height from the generator file (bilinear): placed actors can never get in the way."""
    global HEIGHTS
    lay = LAYOUT["landscape"]
    if HEIGHTS is None:
        with open(LAYOUT["files"]["height"], "rb") as handle:
            HEIGHTS = array.array("H", handle.read())
    vx, vy = lay["verts_x"], lay["verts_y"]
    fx = min(max((x - lay["corner"][0]) / lay["quad_cm"], 0.0), vx - 1.001)
    fy = min(max((y - lay["corner"][1]) / lay["quad_cm"], 0.0), vy - 1.001)
    ix, iy = int(math.floor(fx)), int(math.floor(fy))
    tx, ty = fx - ix, fy - iy

    def h(i, j):
        return (HEIGHTS[j * vx + i] - 32768.0) * 100.0 / 128.0

    return (h(ix, iy) * (1 - tx) * (1 - ty) + h(ix + 1, iy) * tx * (1 - ty) +
            h(ix, iy + 1) * (1 - tx) * ty + h(ix + 1, iy + 1) * tx * ty)


def rot(yaw=0.0, pitch=0.0, roll=0.0):
    return unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)


def spawn(cls, x, y, z, yaw=0.0, label=None, folder=None, scale=None):
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(x, y, z), rot(yaw))
    if actor is None:
        raise RuntimeError("spawn failed: %s" % cls)
    if scale is not None:
        s = scale if isinstance(scale, (list, tuple)) else [scale] * 3
        actor.set_actor_scale3d(unreal.Vector(*[float(v) for v in s]))
    if label:
        actor.set_actor_label(label)
    if folder:
        actor.set_folder_path(folder)
    return actor


def add_component(actor, cls):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=cls, blueprint_context=None))
    comp = lib.get_object(lib.get_data(handle))
    if comp is None:
        raise RuntimeError("component failed: %s" % fail)
    return comp


def instance_actor(label, folder, mesh, transforms, collision=True, material=None, cpd=None):
    """One actor with one hierarchical instanced mesh component."""
    actor = spawn(unreal.Actor, 0.0, 0.0, 0.0, label=label, folder=folder)
    comp = add_component(actor, unreal.HierarchicalInstancedStaticMeshComponent)
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    if material is not None:
        for slot in range(max(1, comp.get_num_materials())):
            comp.set_material(slot, material)
    if not collision:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
    if cpd is not None:
        for index, value in enumerate(cpd):
            comp.set_default_custom_primitive_data_float(index, float(value))
    comp.add_instances(transforms, False, True)
    return actor


def transform(x, y, z, yaw=0.0, pitch=0.0, roll=0.0, scale=1.0):
    s = scale if isinstance(scale, (list, tuple)) else [scale] * 3
    return unreal.Transform(unreal.Vector(x, y, z), rot(yaw, pitch, roll), unreal.Vector(*[float(v) for v in s]))


def _same_instance(mi, parent, scalars, vectors, textures):
    mel, near = unreal.MaterialEditingLibrary, lambda a, b: abs(a - b) < 1e-4
    old = mi.get_editor_property("parent")
    if old is None or old != unreal.load_asset(parent):
        return False
    for key, value in (scalars or {}).items():
        if not near(mel.get_material_instance_scalar_parameter_value(mi, key), float(value)):
            return False
    for key, value in (vectors or {}).items():
        c = mel.get_material_instance_vector_parameter_value(mi, key)
        if not all(near(a, b) for a, b in zip((c.r, c.g, c.b, c.a), value)):
            return False
    return all(mel.get_material_instance_texture_parameter_value(mi, key) == unreal.load_asset(value) for key, value in (textures or {}).items())


def make_instance(name, parent, scalars=None, vectors=None, switches=None, textures=None, folder=ASSETS):
    """Creates or refreshes a material instance in the terrain folder and saves it."""
    mel = unreal.MaterialEditingLibrary
    path_ = folder + "/" + name
    mi = unreal.load_asset(path_) if unreal.EditorAssetLibrary.does_asset_exist(path_) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    elif not switches and _same_instance(mi, parent, scalars, vectors, textures):
        return mi                                               # nothing to write: other people's games may hold the file
    mel.set_material_instance_parent(mi, unreal.load_asset(parent))
    for key, value in (switches or {}).items():
        mel.set_material_instance_static_switch_parameter_value(mi, key, value)
    for key, value in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, key, float(value))
    for key, value in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value))
    for key, value in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, key, unreal.load_asset(value))
    mel.update_material_instance(mi)
    if os.environ.get("VELBERT_NOSAVE"):
        return mi                                           # a trial changes nothing on disk
    if not unreal.EditorAssetLibrary.save_loaded_asset(mi, False):
        UNSAVED.append(mi)                                  # another editor holds the file: save_assets() tries again
    return mi


UNSAVED = []


def save_assets():
    for attempt in range(8):
        UNSAVED[:] = [a for a in UNSAVED if not unreal.EditorAssetLibrary.save_loaded_asset(a, False)]
        if not UNSAVED:
            return
        time.sleep(20)
    log("PROBLEM not saved, held by another editor: " + ", ".join(a.get_name() for a in UNSAVED))


# ---- navigation ------------------------------------------------------------------------------------------------------
def rebuild_navigation():
    start = time.time()
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")
    log("navigation rebuilt in %.0f s, still building: %s" % (time.time() - start, nav_busy()))


def nav_busy():
    return unreal.NavigationSystemV1.is_navigation_being_built(world())


def save_map():
    """Backup, save the map package only, compare the size. Refuses while the navmesh builds."""
    require_map()
    if nav_busy():
        raise RuntimeError("navigation still building: not saved")
    os.makedirs(BACKUPS, exist_ok=True)
    before = os.path.getsize(UMAP) if os.path.exists(UMAP) else 0
    if before:
        shutil.copy2(UMAP, BACKUPS + "Ger_Velbert_%s.umap" % time.strftime("%m%d_%H%M%S"))
        kept = sorted(f for f in os.listdir(BACKUPS) if f.startswith("Ger_Velbert_") and f.endswith(".umap"))
        for old in kept[:-6]:
            os.remove(BACKUPS + old)
    for attempt in range(36):                               # another editor with the map open holds the file for a while
        stamp = os.path.getmtime(UMAP) if before else 0
        ok = unreal.EditorLoadingAndSavingUtils.save_packages([world().get_outermost()], False)
        if ok and os.path.getmtime(UMAP) > stamp:
            break
        ok = False
        log("save attempt %d failed, see the editor log" % (attempt + 1))
        time.sleep(20)
    after = os.path.getsize(UMAP)
    log("saved %s: %.1f MB -> %.1f MB" % (ok, before / 1e6, after / 1e6))
    if before > 40e6 and after < before * 0.6:
        log("WARNING: the map shrank a lot, the navmesh may be lost")
    if not ok:
        raise RuntimeError("the map was NOT saved")
    return ok
