"""Pictures of the glass test (Tests/Glass) from the game camera, beside today's wet look. Runs in glass_look.sh; no map or asset is saved.

Uses the stage of Source/Tools/ParisMap/spines/sp_look.py (its settings, camera, soldiers, tank and tick) with scenes of its own.
SP_SHOTS=paris_crawlers,ram limits the scenes, SP_TAG names the pictures, SP_DRY=1 = without the graphics card.
Names that start with paris_ stand in the light of Coop_Paris, the others on RTS_ToCopySmall. cost_* write a GPU profile to the log. orbit_* are rows of
pictures with a camera that walks round, for a short film. Output: Saved/PurpleFaction/glass_test/look/
"""
STAGE = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/spines/sp_look.py"
source = open(STAGE, encoding="utf-8").read()
source = source[:source.index('S["handle"] = ')].replace('NEXT = "', 'NEXT = "D:/none/" + "')
exec(compile(source, STAGE, "exec"))

OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/glass_test/look/"
os.makedirs(OUT, exist_ok=True)
G = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass/"
MASTERS = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/"
OWN = {"SM_PDG_Crawler": {"Glass": "MI_PDG_CrawlerHead"}, "SM_PDG_Ram": {"Plate": "MI_PDG_RamPlate"}}


def find(name):
    for folder in ("", "Meshes/", "Materials/"):
        if unreal.EditorAssetLibrary.does_asset_exist(G + folder + name):
            return unreal.load_asset(G + folder + name)
    log("MISSING " + name)
    return None


def put(mesh, x, y, yaw=0.0, slots=None, size=1.0, up=0.0, **numbers):
    """A model with the glass on its slots. slots: slot name -> material name, or "" = as imported."""
    m = find(mesh)
    if not m:
        return None
    a = spawn(unreal.StaticMeshActor, V(x, y, ground(x, y) + up), yaw)
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(m)
    a.set_actor_scale3d(V(size, size, size))
    names = [str(n) for n in c.get_material_slot_names()]
    for slot, material in (OWN.get(mesh, {}) if slots is None else slots).items():
        if material and slot in names:
            c.set_material(names.index(slot), find(material))
        elif material:
            log("NO SLOT %s on %s (%s)" % (slot, mesh, names))
    if numbers:
        for i in range(c.get_num_materials()):
            d = c.create_dynamic_material_instance(i, c.get_material(i))
            for key, value in numbers.items():
                d.set_vector_parameter_value(key, value) if isinstance(value, unreal.LinearColor) else d.set_scalar_parameter_value(key, value)
    return c


PACK = ((-260, -120, 20), (-90, 150, -35), (130, -170, 50), (300, 110, -10), (60, 20, 80))


def pack(mesh, cx, cy, **k):
    for x, y, yaw in PACK:
        put(mesh, cx + x, cy + y, yaw, **k)


def crawlers(cx, cy):
    """Left today, right the glass heads."""
    pack("SM_PDG_CrawlerToday", cx, cy - 480)
    pack("SM_PDG_Crawler", cx, cy + 480)
    men(cx - 330, cy - 60, 3)


def rams(cx, cy):
    """Left with plates of today's skin, right volcanic glass."""
    for side, slots in ((-1, {"Plate": "MI_PDG_Ram_Flesh"}), (1, None)):
        put("SM_PDG_Ram", cx + 230, cy + side * 480 - 150, 60, slots=slots)
        put("SM_PDG_Ram", cx - 230, cy + side * 480 + 130, 200, slots=slots)
    men(cx, cy - 60, 2)


def growths(cx, cy, stages=(0.0, 430.0, 1500.0)):
    """The same patch: alive, half burnt, burnt."""
    for n, radius in enumerate(stages):
        y = cy + (n - (len(stages) - 1) / 2) * 1150
        put("SM_PDG_Growth", cx, y, 0, slots={"Flesh": "MI_PDG_Growth"}, BurnRadius=radius, BurnOrigin=unreal.LinearColor(cx - 330, y + 330, ground(cx, y), 0))
    men(cx - 620, cy - 60, 3)


def together(cx, cy):
    """What a fight could look like: a pack and a ram on growth that is being burnt from the near side."""
    burn = dict(BurnRadius=520.0, BurnOrigin=unreal.LinearColor(cx - 700, cy + 100, ground(cx, cy), 0))
    for x, y, yaw in ((-150, -300, 0), (250, 250, 130)):
        put("SM_PDG_Growth", cx + x, cy + y, yaw, slots={"Flesh": "MI_PDG_Growth"}, **burn)
    pack("SM_PDG_Crawler", cx + 260, cy - 350)
    put("SM_PDG_Ram", cx + 200, cy + 420, 200)
    tank = spawn(unreal.EditorAssetLibrary.load_blueprint_class(PANZER), V(cx - 850, cy + 650, ground(cx - 850, cy + 650) + 5), 10)
    log("tank %s" % bool(tank))
    men(cx - 850, cy - 250, 3)


def crowd(mesh, slots=None):
    def build(cx, cy):
        for i in range(60):
            put(mesh, cx + (i // 10 - 2.5) * 260, cy + (i % 10 - 4.5) * 260, i * 37, slots=slots)
    return build


def carpet(radius):
    """Growth over most of the picture, alive or burnt: the worst case for a ground of glass."""
    def build(cx, cy):
        for i in range(24):
            x, y = cx + (i // 6 - 1.5) * 800, cy + (i % 6 - 2.5) * 850
            put("SM_PDG_Growth", x, y, i * 60, slots={"Flesh": "MI_PDG_Growth"}, BurnRadius=radius, BurnOrigin=unreal.LinearColor(cx, cy, ground(cx, cy), 0))
    return build


def nothing(cx, cy):
    pass


def turned(cx, cy):
    """Heads at different sizes, angles and places: the thread must sit in the middle of each one."""
    for n in range(6):
        put("SM_PDG_Crawler", cx + 200 * (n // 3) - 100, cy + (n % 3 - 1) * 330, 60 * n, size=(0.6, 1.0, 1.5)[n % 3], up=60 * (n // 3))


SCENES = [("day_none", nothing, 3000, 0), ("paris_crawlers", crawlers, 3000, 100), ("paris_crawlers_near", crawlers, 1500, 100), ("paris_rams", rams, 3000, 60), ("paris_rams_near", rams, 1700, 60),
          ("paris_growths", growths, 3600, 0), ("paris_growths_near", growths, 2100, 0), ("paris_together", together, 3400, 60), ("paris_together_near", together, 1900, 60),
          ("paris_heads", turned, 900, 130),
          ("crawlers", crawlers, 3000, 100), ("crawlers_near", crawlers, 1500, 100), ("rams", rams, 3000, 60), ("rams_near", rams, 1700, 60), ("growths", growths, 3600, 0),
          ("heads", turned, 900, 130),
          ("cost_empty", nothing, 3000, 60), ("cost_today", crowd("SM_PDG_CrawlerToday"), 3000, 60), ("cost_glass", crowd("SM_PDG_Crawler"), 3000, 60),
          ("cost_growth_today", carpet(0.0), 3000, 0), ("cost_growth_glass", carpet(5000.0), 3000, 0), ("cost_ram_today", crowd("SM_PDG_Ram", {"Plate": "MI_PDG_Ram_Flesh"}), 3000, 60), ("cost_ram_glass", crowd("SM_PDG_Ram"), 3000, 60),
          ("paris_orbit_heads", turned, 1300, 120), ("paris_orbit_all", together, 2400, 60)]
SCENES.sort(key=lambda j: j[0].startswith("paris"))              # the small map is left once
MATERIALS = []


def sunny():
    """A flat open place near the old one where the low sun reaches the street."""
    sun = max(unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.DirectionalLight), key=lambda a: a.light_component.intensity)
    back = sun.get_actor_forward_vector() * -1.0
    best = None
    for i in range(-14, 15):
        for j in range(-14, 15):
            x, y = PARIS[0] + i * 1000.0, PARIS[1] + j * 1000.0
            zs, lit = [], 0
            for dx in (-600, 0, 600):
                for dy in (-900, 0, 900):
                    z = ground(x + dx, y + dy)
                    zs.append(z)
                    a = V(x + dx, y + dy, z + 60)
                    lit += not unreal.SystemLibrary.line_trace_single(world(), a, a + back * 40000, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
            flat = max(zs) - min(zs)
            score = lit - flat / 40.0 - 0.02 * math.hypot(i, j)
            if best is None or score > best[0]:
                best = (score, x, y, lit, flat)
    log("sunny place %s, sun %s" % (best, sun.get_actor_rotation()))
    return best[1], best[2]


def daylight():
    """The small map without its fog and with a high sun: only in memory."""
    for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):
        if "Fog" in a.get_class().get_name():
            a.set_is_temporarily_hidden_in_editor(True)
            for c in a.get_components_by_class(unreal.ExponentialHeightFogComponent):
                c.set_visibility(False)
    for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.DirectionalLight):
        log("sun was %s %.1f" % (a.get_actor_rotation(), a.light_component.intensity))
        a.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=-48, yaw=50), False)
        a.light_component.set_light_color(unreal.LinearColor(1.0, 0.95, 0.88))


def hide_start():
    for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):
        if "Start" in a.get_class().get_name():
            a.set_is_temporarily_hidden_in_editor(True)
FRAMES, EVERY = 90, 4


def walk_round(n, place, distance, up):
    """Camera swings 24 degrees to each side: shows whether the inside really lies inside."""
    a, p = math.radians(24 * math.sin(n / FRAMES * 2 * math.pi)), math.radians(48)
    z = ground(*place)
    target = V(place[0], place[1], z + up)
    eye = V(place[0] - distance * math.cos(p) * math.cos(a), place[1] - distance * math.cos(p) * math.sin(a), z + up + distance * math.sin(p))
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, unreal.MathLibrary.find_look_at_rotation(eye, target))


stage_tick = tick


def tick(delta):
    global PARIS
    job, n = (S["jobs"][0] if S["phase"] == "shots" and S["jobs"] else None), S["n"]
    if job and not S["busy"] and not DRY and n > 130:
        name, _, distance, up = job
        if "orbit" in name:
            place = PARIS if name.startswith("paris") else (0.0, 0.0)
            k = n - 131
            if k % EVERY == 0 and k // EVERY < FRAMES:
                walk_round(k // EVERY, place, distance, up)
            elif k % EVERY == EVERY - 1 and k // EVERY < FRAMES:
                unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, OUT + "%s_%s_%03d.png" % (TAG, name, k // EVERY))
            if k < FRAMES * EVERY + 20:
                S["n"] += 1
                return
            log("film " + name)
            clear()
            S["jobs"].pop(0)
            S["n"] = 0
            return
        if name.startswith("cost"):                       # without this the profiled frame holds only the windows of the editor
            levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
            levels.editor_set_viewport_realtime(True)
            levels.editor_invalidate_viewports()
        if name.startswith("cost") and n in (134, 138, 142, 146, 154, 158, 162, 166, 170):
            log("PROFILE " + name)
            unreal.SystemLibrary.execute_console_command(world(), "ProfileGPU")
    if job and not S["busy"] and n == 1:
        if job[0].startswith("paris"):
            if not S.get("sunny"):
                S["sunny"] = True
                hide_start()
        elif not S.get("day") and not S.get("paris"):
            S["day"] = True
            daylight()
    if job and n == -250 and not S.get("moved"):
        S["moved"] = True
        PARIS = sunny()
        aim(*PARIS, job[2], job[3])
    stage_tick(delta)


S["handle"] = unreal.register_slate_post_tick_callback(tick)
