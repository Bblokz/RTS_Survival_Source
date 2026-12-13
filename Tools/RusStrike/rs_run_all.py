"""One headless DebugGame-Cmd run: rs_import.py (meshes, textures, sockets), then rs_blueprints.py."""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
for script in ("rs_import.py", "rs_blueprints.py"):
    path = os.path.join(HERE, script)
    with open(path, encoding="utf-8") as handle:
        exec(compile(handle.read(), path, "exec"), {"__name__": "__main__", "__file__": path})
