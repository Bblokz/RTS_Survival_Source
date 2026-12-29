"""Pictures of the map exactly as it is saved: no light is set here.   LIGHT_PLAN=light_saved_plan LIGHT_DESIGNS=map LIGHT_COPY=TMP_ParisSaved (a raw copy of Coop_Paris)"""
from light_check_plan import *      # noqa: F401,F403
import light_check_plan as _c
import light_plan as _p

DESIGNS = {"map": {"as_saved": True}, "B": _p.DESIGNS["B"]}      # B only tells where sun and shade are; run with LIGHT_DESIGNS=map
SUNS, ENEMY, ONLY, SMALL = {"map": {"": None}}, 2, {}, ["1_street", "4_nest"]
VIEWS = {**{v: _p.VIEWS[v] for v in ("2_arc", "1_street", "3_tower", "4_nest", "5_low")}, **{v: _c.VIEWS[v] for v in ("base1", "base2", "film_arc")}}
ORDER = ["2_arc", "1_street", "5_low", "3_tower", "base1", "base2", "4_nest", "film_arc"]
PATIENCE, HURRY = {"film_arc": 60, "base1": 6, "base2": 6}, {"film_arc": 3.0}
