"""Step 8: the city goes on past the map's edge and sinks into fog (open map). Re-runnable; does not save.

The ruins of Ger_Berlin stop about 300 m (x) and 550 m (y) from the middle; behind them the menu's landmark moves showed
bare landscape and the flat horizon planes. This step adds, outside that core only:

  MenuEdge_Ruin_*   city blocks of the Berlin ruin kit, one instanced component per mesh and tint. Look only: no collision,
                    no navigation. Pieces stand along streets, denser near the city.
  MenuEdge_Fog_*    two belts of engine Local Fog Volumes, the far one much thicker: the first fades the new ruins, the
                    bank hides where they end. They need no height fog (owner rule: none on Berlin).

Run parts alone with EDGE_PARTS = ("fog",) or ("ruins",) set before."""
import json
import math
import random

import unreal

PREFIX = "MenuEdge_"
FOLDER = "MenuEdge"
KIT = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
FOOT_TABLE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/footprint_table.json"
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

# x0, y0, x1, y1 of the city that is there already; nothing is placed inside it.
# The south side starts early: its last 30 m were open ground, and no battle comes within 100 m of it.
CORE = (-24000.0, -51300.0, 27300.0, 54200.0)
REACH = 33000.0             # how far the ruins go on past the core
LAND_EDGE = 59700.0         # the landscape ends at 59850, the skirt planes (no collision, so no trace hit) go on
SKIRT_Z = 419.7
RIVER_Z = -60.0
BLOCK = (8600.0, 10800.0)   # one block with its street, x and y
STREET = 1700.0
FULL_DETAIL = 13000.0       # past this distance no courtyards and footprints, and no shadows
CAMERA_ROOM = 2600.0

# piece: (length along the street, depth, weight near, weight far). The street side of a piece is its long side, local y.
PIECES = {
    "E3_CoreRow": (3000.0, 1480.0, 3, 6), "E2_Courtyard": (1860.0, 2640.0, 3, 5), "E1_CornerTower": (2160.0, 1860.0, 3, 5),
    "B7_WallCore": (1600.0, 1280.0, 3, 5), "B3_Facade4St": (1300.0, 500.0, 3, 2), "B4_Firewall": (1300.0, 480.0, 2, 2),
    "B2_Facade2St_A": (1300.0, 500.0, 2, 0), "B2_Facade2St_B": (1300.0, 470.0, 2, 0), "B5_CornerL": (860.0, 850.0, 2, 1),
    "E7_HalfHouse_A": (850.0, 670.0, 2, 0), "E7_HalfHouse_B": (850.0, 650.0, 2, 0), "E5_Shell1St_A": (1260.0, 1060.0, 2, 1),
    "E5_Shell1St_B": (1260.0, 1060.0, 2, 1),
}
YARD = ("E6_HeapFin_A", "E6_HeapFin_B", "E4_StubRing_A", "B8_DebrisBed")
HEAP = "SM_BerlinFoot_CollapseHeap_L"
# tint RGB, soot, rubble desaturation, in the range of the city's own ruins (berlin_dress_gen.py)
TINTS = ((0.95, 0.92, 0.88, 0.80, 0.15), (0.80, 0.80, 0.80, 1.20, 0.35), (0.88, 0.84, 0.80, 1.00, 0.25))

# Belts: distance of the centres outside the core, radius, spacing (cm); optical depth from the middle to the rim; height (cm)
# over which the fog thins out to a third. A third, thinner belt closer in changed the picture by less than 0.3 % per volume
# on average, because these two already cover it.
BELTS = globals().get("EDGE_BELTS") or (
    ("Middle", 36000.0, 38000.0, 53500.0, 2.9957, 4200.0),
    ("Bank", 98000.0, 96000.0, 116000.0, 9.2103, 7500.0),
)
# The engine sorts all volumes of the map by distance and drops all but the nearest 32 of them in every view
# (r.LocalFogVolume.TileMaxInstanceCount), so a 33rd volume takes the far bank away.
FOG_LIMIT = 32
FOG_ALBEDO = globals().get("EDGE_ALBEDO") or (0.62, 0.61, 0.60)
FOG_BASE_RADIUS = 500.0     # ULocalFogVolumeComponent::GetBaseVolumeSize


def outside(x, y):
    """Distance of a point past the core, 0 inside it."""
    dx = max(CORE[0] - x, 0.0, x - CORE[2])
    dy = max(CORE[1] - y, 0.0, y - CORE[3])
    return math.hypot(dx, dy)


def clear_previous(kind):
    for actor in SUB.get_all_level_actors():
        if actor.get_actor_label().startswith(PREFIX + kind):
            SUB.destroy_actor(actor)


def land_z(x, y):
    """Ground height, or None where something else already stands."""
    if abs(x) > LAND_EDGE or abs(y) > LAND_EDGE:
        return SKIRT_Z
    hit = unreal.SystemLibrary.line_trace_single(WORLD, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -5000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    values = hit.to_tuple()
    return values[4].z if isinstance(values[9], unreal.LandscapeProxy) else None


def standing_things():
    """Places of everything taller than 1.5 m near or outside the core's border, on a 20 m grid."""
    taken = {}
    for actor in SUB.get_all_level_actors():
        if actor.get_actor_label().startswith((PREFIX, "SKIRT_", "MenuHorizon_", "ATM_")):
            continue
        for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
            mesh = comp.static_mesh
            if mesh is None:
                continue
            box = mesh.get_bounding_box()
            if isinstance(comp, unreal.InstancedStaticMeshComponent):
                if box.max.z - box.min.z < 150.0:
                    continue
                places = [comp.get_instance_transform(i, True) for i in range(comp.get_instance_count())]
            else:
                places = [comp.get_world_transform()]
            radius = 0.5 * max(box.max.x - box.min.x, box.max.y - box.min.y)
            for t in places:
                size = max(abs(t.scale3d.x), abs(t.scale3d.y))
                p = t.translation
                if (box.max.z - box.min.z) * abs(t.scale3d.z) < 150.0 or radius * size > 6000.0:
                    continue
                if p.x > CORE[0] + 4000 and p.x < CORE[2] - 4000 and p.y > CORE[1] + 4000 and p.y < CORE[3] - 4000:
                    continue
                taken.setdefault((p.x // 2000.0, p.y // 2000.0), []).append((p.x, p.y, radius * size))
    return taken


def camera_lines():
    lines = []
    for actor in SUB.get_all_level_actors():
        if isinstance(actor, unreal.RTSMenuBattleVista):
            t = actor.get_actor_transform()
            points = [t.transform_location(actor.get_editor_property(k)) for k in ("m_camera_start", "m_camera_end", "m_look_start")]
            lines += [(points[0], points[1]), (points[0], points[2]), (points[1], points[2])]
    return lines


def line_distance(x, y, line):
    ax, ay, bx, by = line[0].x, line[0].y, line[1].x, line[1].y
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / max(dx * dx + dy * dy, 1.0)))
    return math.hypot(x - ax - t * dx, y - ay - t * dy)


class City(object):
    def __init__(self):
        self.rng = random.Random(1945)
        self.taken = standing_things()
        self.lines = camera_lines()
        self.feet = json.load(open(FOOT_TABLE))["pieces"]
        self.groups = {}
        self.refused = {"core": 0,  "taken": 0, "camera": 0, "ground": 0}
        self.count = 0

    def is_free(self, x, y, radius):
        for gx in range(-2, 3):
            for gy in range(-2, 3):
                for (px, py, pr) in self.taken.get((x // 2000.0 + gx, y // 2000.0 + gy), ()):
                    if math.hypot(px - x, py - y) < (pr + radius) * 0.8:
                        return False
        return True

    def add(self, folder, mesh, x, y, z, yaw, tint, far):
        self.groups.setdefault((folder, mesh, tint, far), []).append(
            unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), unreal.Vector(1, 1, 1)))

    def place(self, piece, x, y, yaw, half, avoids_standing=True):
        """One piece on the lowest ground under it; refused where it would cut into the city, a camera or a slope."""
        away = outside(x, y)
        reason = None
        if away < half * 0.6:
            reason = "core"
        elif any(line_distance(x, y, line) < CAMERA_ROOM + half for line in self.lines):
            reason = "camera"
        elif avoids_standing and not self.is_free(x, y, half):
            reason = "taken"
        else:
            heights = [land_z(x + ox * half * 0.7, y + oy * half * 0.7)
                       for ox, oy in ((0, 0), (1, 1), (1, -1), (-1, 1), (-1, -1))]
            if None in heights or min(heights) < RIVER_Z or max(heights) - min(heights) > 260.0:
                reason = "ground"
        if reason:
            self.refused[reason] += 1
            return False
        tint, far, z = self.rng.randrange(len(TINTS)), away > FULL_DETAIL, min(heights) + 5.0
        if piece.startswith("SM_"):
            self.add("Footprints/", piece, x, y, z, yaw, tint, far)
        else:
            self.add("Meshes/", "SM_BerlinRuin_" + piece, x, y, z, yaw, tint, far)
        self.count += 1
        if not far:
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            for foot in self.feet.get(piece, {}).get("footprints", []):
                self.add("Footprints/", foot["mesh"], x + foot["x"] * c - foot["y"] * s, y + foot["x"] * s + foot["y"] * c,
                         z, yaw + foot["yaw"], tint, far)
        return True

    def street_side(self, cx, cy, along, front_yaw, length, offset, far):
        """Pieces along one side of a block. `along` is the unit vector of the street, front_yaw points to the street."""
        names = list(PIECES)
        weights = [PIECES[n][3 if far else 2] for n in names]
        face = (math.cos(math.radians(front_yaw)), math.sin(math.radians(front_yaw)))
        at = -length * 0.5 + self.rng.uniform(0.0, 500.0)
        while at < length * 0.5 - 700.0:
            piece = self.rng.choices(names, weights)[0]
            size, depth = PIECES[piece][:2]
            if at + size > length * 0.5 + 300.0:
                piece = "B5_CornerL"
                size, depth = PIECES[piece][:2]
            mid = at + size * 0.5
            back = offset - depth * 0.5 + self.rng.uniform(-90.0, 60.0)
            x, y = cx + along[0] * mid + face[0] * back, cy + along[1] * mid + face[1] * back
            if self.rng.random() < (0.10 if far else 0.14):
                self.place(HEAP, x, y, self.rng.uniform(0, 360), 600.0)
            else:
                # Mostly facing the street; the shells also stand with the back to it.
                turn = 180.0 if self.rng.random() < 0.25 else 0.0
                self.place(piece, x, y, front_yaw + turn + self.rng.uniform(-3.0, 3.0), 0.5 * max(size, depth))
            at += size + self.rng.uniform(80.0, 700.0 if far else 500.0)

    def block(self, cx, cy):
        away = outside(cx, cy)
        far = away > FULL_DETAIL
        hx, hy = (BLOCK[0] - STREET) * 0.5, (BLOCK[1] - STREET) * 0.5
        self.street_side(cx, cy, (0.0, 1.0), 0.0, 2 * hy, hx, far)
        self.street_side(cx, cy, (0.0, 1.0), 180.0, 2 * hy, hx, far)
        self.street_side(cx, cy, (1.0, 0.0), 90.0, 2 * hx - 4400.0, hy, far)
        self.street_side(cx, cy, (1.0, 0.0), 270.0, 2 * hx - 4400.0, hy, far)
        for _ in range(1 if far else 6):
            self.place(self.rng.choice(YARD), cx + self.rng.uniform(-900, 900), cy + self.rng.uniform(-2600, 2600),
                       self.rng.uniform(0, 360), 520.0)

    def build(self):
        nx, ny = int((CORE[2] + REACH) / BLOCK[0]) + 2, int((CORE[3] + REACH) / BLOCK[1]) + 2
        for i in range(-nx, nx + 1):
            for j in range(-ny, ny + 1):
                # Every other row of blocks is shifted, so no street runs straight out to the horizon.
                cx = i * BLOCK[0] + self.rng.uniform(-250, 250)
                cy = (j + 0.35 * (i % 3)) * BLOCK[1] + self.rng.uniform(-250, 250)
                if 0.0 < outside(cx, cy) + 4000.0 and outside(cx, cy) < REACH:
                    if CORE[0] + 5000 < cx < CORE[2] - 5000 and CORE[1] + 6000 < cy < CORE[3] - 6000:
                        continue
                    self.block(cx, cy)
        self.spawn()

    def spawn(self):
        subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        library = unreal.SubobjectDataBlueprintFunctionLibrary
        triangles = 0
        for (folder, name, tint, far), places in sorted(self.groups.items()):
            mesh = unreal.load_asset(KIT + folder + name)
            if mesh is None:
                raise RuntimeError("no mesh " + name)
            actor = SUB.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
            actor.set_actor_label("%sRuin_%s_%d%s" % (PREFIX, name.replace("SM_Berlin", ""), tint, "_Far" if far else ""))
            actor.set_folder_path(FOLDER + "/Ruins")
            root = subobjects.k2_gather_subobject_data_for_instance(actor)[0]
            handle, _ = subobjects.add_new_subobject(unreal.AddNewSubobjectParams(
                parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
            comp = library.get_object(library.get_data(handle))
            comp.set_static_mesh(mesh)
            comp.set_mobility(unreal.ComponentMobility.STATIC)
            # The profile too: with the enabled flag alone, saved pieces came back as BlockAll.
            comp.set_collision_profile_name("NoCollision")
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            comp.set_editor_property("can_ever_affect_navigation", False)
            comp.set_editor_property("cast_shadow", not far)
            for index, value in enumerate(TINTS[tint]):
                comp.set_default_custom_primitive_data_float(index, value)
            comp.add_instances(places, False, True)
            triangles += len(places) * mesh.get_num_triangles(0)
        print("edge ruins: %d pieces, %d components, %.2f M triangles in all, refused %s"
              % (self.count, len(self.groups), triangles / 1e6, self.refused))


def rounded_ring(distance, spacing):
    """Points `spacing` apart on the line that runs `distance` outside the core, with round corners."""
    points = []
    corners = ((CORE[2], CORE[3], 0.0), (CORE[0], CORE[3], 90.0), (CORE[0], CORE[1], 180.0), (CORE[2], CORE[1], 270.0))
    outline = []
    for x, y, start in corners:
        for step in range(0, 91, 5):
            a = math.radians(start + step)
            outline.append((x + math.cos(a) * distance, y + math.sin(a) * distance))
    outline.append(outline[0])
    total = sum(math.dist(a, b) for a, b in zip(outline, outline[1:]))
    count = max(4, int(round(total / spacing)))
    step, left = total / count, 0.0
    for a, b in zip(outline, outline[1:]):
        length = math.dist(a, b)
        while left < length and len(points) < count:
            points.append((a[0] + (b[0] - a[0]) * left / length, a[1] + (b[1] - a[1]) * left / length))
            left += step
        left -= length
    return points


def place_fog():
    rng = random.Random(77)
    total = 0
    for name, distance, radius, spacing, depth, height in BELTS:
        points = rounded_ring(distance, spacing)
        for index, (x, y) in enumerate(points):
            size = radius * rng.uniform(0.92, 1.08)
            actor = SUB.spawn_actor_from_class(unreal.LocalFogVolume, unreal.Vector(x, y, SKIRT_Z))
            actor.set_actor_label("%sFog_%s_%02d" % (PREFIX, name, index))
            actor.set_folder_path(FOLDER + "/Fog")
            actor.set_actor_scale3d(unreal.Vector(1, 1, 1) * (size / FOG_BASE_RADIUS))
            comp = actor.get_component_by_class(unreal.LocalFogVolumeComponent)
            comp.set_editor_property("radial_fog_extinction", depth / (size / 100.0))
            comp.set_editor_property("height_fog_extinction", 1.0)
            # The renderer multiplies the falloff by 0.01 and works in units of the radius.
            comp.set_editor_property("height_fog_falloff", 100.0 * size / height)
            comp.set_editor_property("height_fog_offset", 0.0)
            comp.set_editor_property("fog_phase_g", 0.1)
            comp.set_editor_property("fog_albedo", unreal.LinearColor(FOG_ALBEDO[0], FOG_ALBEDO[1], FOG_ALBEDO[2], 1.0))
        total += len(points)
        print("fog belt %s: %d volumes, radius %.0f m" % (name, len(points), radius / 100))
    count = len([a for a in SUB.get_all_level_actors() if isinstance(a, unreal.LocalFogVolume)])
    print("fog volumes", total, "in the map", count)
    if count > FOG_LIMIT:
        raise RuntimeError("%d fog volumes, the engine draws %d" % (count, FOG_LIMIT))


if WORLD.get_name() != "StartGame":
    raise RuntimeError("open map is %s, not StartGame" % WORLD.get_path_name())
PARTS = globals().get("EDGE_PARTS") or ("ruins", "fog")
if "ruins" in PARTS:
    clear_previous("Ruin_")
    City().build()
if "fog" in PARTS:
    clear_previous("Fog_")
    place_fog()
