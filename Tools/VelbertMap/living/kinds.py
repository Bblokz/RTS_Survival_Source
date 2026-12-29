"""The living things of Ger_Velbert in one table, read by build.py (assets), place.py (map) and coverage.py (arithmetic). No Unreal needed."""

# Attenuation: full level within the first distance, silent after both together (cm). The game hears from the ground under the camera.
ATT = {"Faint": (600.0, 1500.0), "Near": (900.0, 2200.0), "Far": (1500.0, 3000.0)}
ANY, MEDIUM, HEAVY = "ANY_TANK", "MEDIUM_OR_HEAVY_TANK", "HEAVY_TANK"


def kind(att, volume, ear, shadow=True, far=15000, hit=None, fx=(), lights=(), wind=False, travel=0, wave=None):
    """ear: height of the sound (cm).  hit: (crushed by, health, cue, tip speed, sink depth, sink seconds); None = nothing can hit it.
    fx: (system, x, y, z).  lights: (x, y, z, colour, candela, reach).  wind: the wind moves it, so it never stops.  travel: cm that its largest pale or lit part moves.  wave: it plays the loop of another kind."""
    return dict(att=att, volume=volume, ear=ear, shadow=shadow, far=far, hit=hit, fx=fx, lights=lights, wind=wind, travel=travel, wave=wave)


AMBER, FURNACE = (1.0, 0.56, 0.20), (1.0, 0.36, 0.10)
KINDS = {
    # the lie
    "FurnaceDrum": kind("Near", 0.65, 90, lights=((-60, 0, 175, FURNACE, 9.0, 1000),), travel=60),
    "WeldArc": kind("Near", 0.70, 150, travel=100),
    "FeltFlap": kind("Faint", 0.70, -60, wind=True, travel=32),
    "CanvasWall": kind("Near", 0.70, 140, hit=(ANY, 120, "FenceWood", 0.45, 330, 2.2), wind=True, travel=45),
    "SwingLamp": kind("Faint", 0.65, 280, hit=(ANY, 120, "FenceWood", 0.50, 380, 2.4), lights=((-92, 0, 262, AMBER, 7.0, 900),), wind=True, travel=60),
    "TarFire": kind("Near", 0.75, 60, fx=(("TarSmoke", 0, 0, 95),), lights=((-40, 0, 95, FURNACE, 8.0, 900),), travel=33),
    "SparkStack": kind("Near", 0.60, 380, fx=(("TarSmoke", 9, -8, 410),), hit=(ANY, 200, "ScrapMetal", 0.45, 440, 2.8), travel=40),
    # the workshop
    "TripHammer": kind("Far", 0.90, -40, travel=70),
    "MillWheel": kind("Near", 0.70, 0, travel=430),
    "ChainHoist": kind("Near", 0.65, 340, hit=(MEDIUM, 350, "ScrapMetal", 0.40, 470, 2.8), travel=40),
    "Forge": kind("Near", 0.70, 90, fx=(("ForgeSmoke", 45, 0, 335),), lights=((-50, 0, 150, FURNACE, 7.0, 800),), travel=30),
    "TestEngine": kind("Far", 0.80, 90, fx=(("Exhaust", 110, -50, 95), ("Exhaust", 110, 50, 95)), hit=(MEDIUM, 500, "ScrapMetal", 0.08, 190, 2.8), travel=60),
    "Grindstone": kind("Near", 0.60, 90, hit=(ANY, 200, "FenceWood", 0.12, 150, 2.4), travel=40),
    # the night
    "SearchBeam": kind("Near", 0.55, 0, shadow=False, far=40000, travel=2900),
    "LocatorHorns": kind("Faint", 0.60, 0, far=16000, travel=120),
    "Generator": kind("Far", 0.55, 0, shadow=False, far=14000, fx=(("Exhaust", 0, 0, 0),), travel=30, wave="TestEngine"),
    "Bats": kind("Faint", 0.45, 0, shadow=False, far=11000, wind=True, travel=800),
    "Owl": kind("Near", 0.60, 160, far=10000, hit=(ANY, 80, "FenceWood", 0.50, 220, 2.0), wind=True, travel=8),
    "TelegraphPole": kind("Near", 0.55, 600, hit=(ANY, 200, "FenceWood", 0.50, 700, 2.8), wind=True, travel=60),
    "WoodShed": kind("Faint", 0.65, 170, hit=(ANY, 250, "FenceWood", 0.10, 200, 2.6), wind=True, travel=12),
    "Shutter": kind("Near", 0.70, 60, far=12000, wind=True, travel=95),
    "FieldGate": kind("Near", 0.60, 90, hit=(ANY, 150, "FenceWood", 0.30, 190, 2.2), wind=True, travel=230),
    "BirdScarer": kind("Near", 0.60, 230, hit=(ANY, 100, "FenceWood", 0.50, 330, 2.2), wind=True, travel=140),
    "TarpPile": kind("Faint", 0.65, 70, hit=(ANY, 300, "FenceWood", 0.05, 130, 2.4), wind=True, travel=14),
    "EmberStump": kind("Faint", 0.70, 60, far=13000, fx=(("EmberSmoke", 0, 0, 58),), hit=(MEDIUM, 300, "FenceWood", 0.05, 110, 2.6), travel=40, wind=True),
    "DeadLamp": kind("Faint", 0.55, 280, hit=(ANY, 120, "FenceWood", 0.50, 360, 2.4), wind=True, travel=40),
    "FlareChute": kind("Near", 0.65, 200, hit=(ANY, 120, "FenceWood", 0.45, 320, 2.4), wind=True, travel=48),
    "FoilSnag": kind("Faint", 0.60, 70, far=11000, hit=(ANY, 60, "FenceWood", 0.20, 150, 2.0), wind=True, travel=24),
    "FoilFlat": kind("Faint", 0.50, 10, far=11000, hit=(ANY, 60, "FenceWood", 0.0, 14, 2.0), wind=True, travel=18, wave="FoilSnag"),
    "FoilWire": kind("Faint", 0.60, 80, far=11000, hit=(ANY, 60, "FenceWood", 0.35, 170, 2.0), wind=True, travel=22, wave="FoilSnag"),
    "TarpCorner": kind("Faint", 0.50, 20, far=9000, hit=(ANY, 60, "FenceWood", 0.0, 60, 2.0), wind=True, travel=24, wave="TarpPile"),
    "PostRag": kind("Faint", 0.50, 110, far=9000, hit=(ANY, 60, "FenceWood", 0.45, 190, 2.0), wind=True, travel=30, wave="FeltFlap"),
    "Reeds": kind(None, 0, 0, far=9000, hit=(ANY, 60, "FenceWood", 0.0, 150, 2.0), wind=True, travel=17),
    "ChimneyCowl": kind(None, 0, 0, far=14000, fx=(("HouseSmoke", 0, 0, 34),), wind=True, travel=300),
    "WindowLamp": kind(None, 0, 0, far=14000, lights=((26, 0, -18, AMBER, 8.0, 400),), wind=True, travel=9),
    "DriftLeaves": kind(None, 0, 0, shadow=False, far=9000, wind=True, travel=1500),
    "DriftFluff": kind(None, 0, 0, shadow=False, far=9000, wind=True, travel=1500),
    "DriftAsh": kind(None, 0, 0, shadow=False, far=9000, wind=True, travel=1700),
    "WarmSteam": kind("Faint", 0.60, 40, shadow=False, far=14000, fx=(("Steam", 0, 0, 0),), wind=True, travel=300),
}
NO_MESH = ("WarmSteam", "Generator")
POWERED = [k for k, v in KINDS.items() if not v["wind"]]

# ---- how a thing looks in each state of the actor it follows: (visible, runs, sounds, effects, glow, soot)
ON, OFF, GONE = (True, True, True, True, 1.0, 0.0), (True, False, False, False, 0.0, 0.0), (False, False, False, False, 0.0, 0.0)
CHARRED = (True, False, False, False, 0.0, 0.85)
WINDY, WINDY_DARK = ON, (True, True, True, False, 0.0, 0.0)          # cloth and lamps move with or without current
WINDY_CHARRED = (True, True, True, False, 0.0, 0.8)
STILL_BURNS = (True, True, True, True, 0.8, 0.6)
LOOKS = {      # family: (powered things, things in the wind, fires)
    "VEL_Lie": ({0: OFF, 1: ON, 2: CHARRED}, {0: WINDY_DARK, 1: WINDY, 2: WINDY_CHARRED}, {0: OFF, 1: ON, 2: STILL_BURNS}),
    "VEL_Dummy": ({0: GONE, 1: OFF, 2: ON, 3: GONE}, {0: GONE, 1: WINDY_DARK, 2: WINDY, 3: GONE}, {0: GONE, 1: OFF, 2: ON, 3: STILL_BURNS}),
    "VEL_Mill": ({0: ON, 1: OFF, 2: GONE}, {0: WINDY, 1: WINDY_DARK, 2: WINDY_CHARRED}, {0: ON, 1: OFF, 2: GONE}),
    "VEL_GunPlace": ({0: GONE, 1: ON, 2: GONE}, {0: WINDY_DARK, 1: WINDY, 2: WINDY_CHARRED}, {0: GONE, 1: ON, 2: GONE}),
    "VEL_Evacuation": ({0: OFF, 1: ON, 2: OFF}, {}, {}),
}
FIRES = ("TarFire",)


def looks(name, tag):
    """{state: look} for a thing of this kind that follows the actor with this tag; -1 = that actor is gone."""
    family = next((f for f in LOOKS if tag.startswith(f)), None)
    if family is None:
        return {}
    table = dict(LOOKS[family][2 if name in FIRES else (1 if KINDS[name]["wind"] else 0)])
    table[-1] = GONE if name not in FIRES else CHARRED
    return table


# ---- the train: five vehicles, engine first; where each lies after the derailment, seen from its place on the rails (forward, right, up, pitch, yaw, roll)
GAP = 5.0
CARS = (("TrainEngine", (70, 175, 34, -6, 24, 74)), ("TrainLadle", (40, 120, 6, 4, 38, 21)), ("TrainIngots", (-30, -95, 4, -3, -31, -14)), ("TrainLadle", (10, 160, 38, 2, 17, 82)), ("TrainCovered", (-10, 26, 9, 5, 12, 9)))
