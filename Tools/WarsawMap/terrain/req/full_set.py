# clouds stay ON, as in the game: without their shadow every picture is about 20 points too bright. The clock of the materials stands still
# (warsaw_shots.CLOUD_TIME), so two sets have the same clouds; the running game that play_look.py starts keeps that clock.
import os
_tag = open(pc.WORK + "tag.txt").read().strip() if os.path.exists(pc.WORK + "tag.txt") else os.environ.get("WARSAW_TAG", "r1")
import time
os.makedirs(pc.WORK + _tag, exist_ok=True)
_umap = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau.umap"
open(pc.WORK + _tag + "/map_time.txt", "w").write("pictures of the map saved " + time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(os.path.getmtime(_umap))) + "\n")
_state = {"tick": warsaw_shots.start(_tag, [v for v in os.environ.get("WARSAW_VIEWS", "").split(",") if v] or None)}
_names, _T = globals(), "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/"
def _defer():
    if not _state["tick"]():
        return False
    for _flag, _file in (("tune.flag", "tune.py"), ("play.flag", "play_look.py")):       # more sets in the same editor: look variants, then the running game
        if os.path.exists(pc.WORK + _flag):
            os.remove(pc.WORK + _flag)
            _space = dict(_names)
            exec(open(_T + _file).read(), _space)
            _state["tick"] = _space["_defer"]
            return False
    return True
