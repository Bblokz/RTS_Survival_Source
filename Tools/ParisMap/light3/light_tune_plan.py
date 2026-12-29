"""The sunlit part of B: less orange sun, a little more sky light, pd-look's calmer growth; Russians wear the enemy's colour.   LIGHT_PLAN=light_tune_plan LIGHT_DESIGNS=B,L
B = round 3 as it was.  L = sky light 12 % stronger with three suns (all about 10 % weaker on the ground than B): a rose-gold, b paler, c more rose."""
import copy
from light_check_plan import *      # noqa: F401,F403
import light_check_plan as _c

DESIGNS = {"B": _c.DESIGNS["B"], "L": copy.deepcopy(_c.DESIGNS["B"])}
DESIGNS["L"]["sky_light"]["intensity"] = 3.80
SUNS = {"B": {"": DESIGNS["B"]["sun"]}, "L": {"a": {"intensity": 3.1, "color": (1.0, 0.66, 0.46)}, "b": {"intensity": 2.9, "color": (1.0, 0.72, 0.58)}, "c": {"intensity": 3.15, "color": (1.0, 0.60, 0.50)}}}
LIVE_SUNS = ("", "a")                                   # with the live growth only these
ENEMY = 2
TRIAL = ("4_nest", "film_arc")
VIEWS = {v: _c.VIEWS[v] for v in ("2_arc", "1_street", "4_nest", "film_arc")}
ORDER = ["2_arc", "1_street", "4_nest", "film_arc"]
ONLY = {}
PATIENCE, HURRY = {"film_arc": 60}, {"film_arc": 3.0}      # three minutes of growth in one
