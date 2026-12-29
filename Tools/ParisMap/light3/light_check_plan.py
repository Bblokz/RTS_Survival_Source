"""Whole-map check of design B: all bases, crowns, entrances, edges, zoom and pan rows, film shots, and riflemen of both sides in sun and shade.   LIGHT_PLAN=light_check_plan"""
import json, math, sys
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/cinema", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain"]
from light_plan import *      # noqa: F401,F403
import light_plan as _p
import camera as _film

DESIGNS = {"today": {}, "B": _p.DESIGNS["B"]}
MOSIN = "/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin"
UNITS = list(_p.UNITS) + [(MOSIN, 12500, 9500, 600, -90, 200), (MOSIN, 12500, 10800, 600, -90, 200)]


def _game(x, y, z=0, height=4200, pitch=58, yaw=-90):
    back, a = height / math.tan(math.radians(pitch)), math.radians(yaw)
    return x - back * math.cos(a), y - back * math.sin(a), z + height, -pitch, yaw


def _shot(cut, index, part):
    row = json.load(open(_film.__file__.replace("camera.py", "shots.json"), encoding="utf-8"))["source"][cut]["Shots"][index]["Shot"]
    state = _film.move(row, row["Seconds"] * part)
    return (*_film.camera(state), _film.ARM_PITCH + state[2], state[1])


VIEWS = {
    "2_arc": _p.VIEWS["2_arc"], "1_street": _p.VIEWS["1_street"], "4_nest": _p.VIEWS["4_nest"],
    "base1": _game(-12800, 27500), "base2": _game(13000, 22800), "soviet": _game(8500, -28500), "tower": _game(-7000, -4600, 0, 5200, 55), "tower_entrance": _game(-9000, -10300), "invalides": _game(-14000, 8000, 0, 4600, 55),
    "invalides_entrance": _game(-16200, 1600), "bridge": _game(700, -4400), "bir_hakeim": _game(-3850, -20000), "river": _game(-800, 12600), "metro_south": _game(-5200, 14900), "metro_north": _game(6900, 14300),
    "kleber": _game(11000, -10500), "court": _game(13400, -9600), "field": _game(8660, 29700),
    "edge_north": (20798, 6000, 4097, -52, 0), "edge_south": (-20798, -6000, 4097, -52, 180), "edge_east": (9000, 31798, 4097, -52, 90), "edge_west": (-9000, -31798, 4097, -52, -90),
    "zoom_1": _game(-13800, 19000, 0, 2000), "zoom_2": _game(-13800, 19000, 0, 2800), "zoom_3": _game(-13800, 19000, 0, 3600), "zoom_4": _game(-13800, 19000, 0, 4400),
    "pan_1": _game(-13800, 17500), "pan_2": _game(-13800, 17800), "pan_3": _game(-13800, 18100), "low": _p.VIEWS["5_low"],
    "film_river": _shot("Opening", 1, .5), "film_tower": _shot("Opening", 2, .6), "film_arc": _shot("Opening", 3, .5)}
FIRST = ["2_arc", "1_street"]
ORDER = FIRST + [v for v in VIEWS if v not in FIRST + ["4_nest"]] + ["4_nest"]
ONLY = {"today": ["2_arc", "1_street", "4_nest"]}                       # today's light is only needed for the numbers
SMALL = ["2_arc", "1_street", "4_nest"]
# riflemen put on open ground of the view: middle of the search, reach.  Three Germans and three Russians in the sun and as many in the shade of B's sun
STAGE = {"2_arc": (15800, 600, 2600), "1_street": (-13700, 18600, 2300), "4_nest": (15900, -1900, 2400)}
