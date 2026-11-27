"""-game look check for Field_DesertFelsentor: wait for the start, take screenshots with the real game camera + exposure
(auto exposure adapts over the waiting time), quit. Run from PowerShell:
  UnrealEditor.exe <uproject> /Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_DesertFelsentor -game -windowed
      -ResX=1600 -ResY=900 -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps/dfs_gameshot.py"
      -unattended -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=...
Never touch editor subsystems in -game (access violation): the world comes from ObjectIterator.
"""
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/shots/"
STATE = {"t": 0.0, "done": set()}
PLAN = [(25.0, "game_start_a"), (32.0, "game_start_b"), (40.0, "quit")]


def _world():
    for w in unreal.ObjectIterator(unreal.World):
        if "Field_DesertFelsentor" in w.get_path_name():
            return w
    return None


def _tick(dt):
    if STATE.get("dead"):
        return
    STATE["t"] += dt
    try:
        _step()
    except Exception as exc:
        STATE["dead"] = True
        unreal.log_error("DFS_GAMESHOT failed: %s" % exc)
        w = _world()
        if w is not None:
            unreal.SystemLibrary.execute_console_command(w, "quit")


def _step():
    w = _world()
    if w is None:
        return
    for when, what in PLAN:
        if STATE["t"] < when or what in STATE["done"]:
            continue
        STATE["done"].add(what)
        if what == "quit":
            unreal.log_warning("DFS_GAMESHOT quit")
            unreal.SystemLibrary.execute_console_command(w, "quit")
        else:
            unreal.SystemLibrary.execute_console_command(w, "HighResShot 1 filename=%s%s.png" % (OUT, what))
            unreal.log_warning("DFS_GAMESHOT %s at %.1f s" % (what, STATE["t"]))


unreal.register_slate_post_tick_callback(_tick)
unreal.log_warning("DFS_GAMESHOT armed")
