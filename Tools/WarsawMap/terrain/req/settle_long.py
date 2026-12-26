# settle.py, then 200 ticks: what was compiled registers its collision.
_m = unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
_wait = [200]
def _defer():
    _wait[0] -= 1
    return _wait[0] <= 0
print("asset compilation finished, waiting 200 ticks")
