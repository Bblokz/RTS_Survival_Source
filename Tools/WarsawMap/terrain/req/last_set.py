# The rest of round 6 after the crash of 08:25:59 (Windows out of memory while the game started): view 04 and the repaired places once more -> r6/again/, then play_look.py.
_views = {"tick": warsaw_shots.start("r6/again", ["04_", "05_", "06_", "12_", "15_", "31_"]), "step": 0}
_names = globals()
def _defer():
    if not _views["tick"]():
        return False
    if _views["step"] == 0:
        _views["step"] = 1
        unreal.SystemLibrary.collect_garbage()
        _space = dict(_names)
        exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/play_look.py").read(), _space)
        _views["tick"] = _space["_defer"]
        return False
    return True
