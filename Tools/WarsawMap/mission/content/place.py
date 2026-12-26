"""Second half of the delivery to Ger_Warschau. The importer of the terrain agent calls run(world) after it placed placement.json."""
import importlib
import sys

CONTENT = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content"
MODULES = ("plan", "ue", "wire_map")


def _load():
    """Fresh copies of our modules. The map editor stays open and other folders have a module "ue" too, so what it holds is put back."""
    held = {name: sys.modules.pop(name) for name in MODULES if name in sys.modules}
    sys.path.insert(0, CONTENT)
    try:
        importlib.invalidate_caches()
        return [importlib.import_module(name) for name in MODULES]
    finally:
        sys.path.remove(CONTENT)
        for name in MODULES:
            sys.modules.pop(name, None)
        sys.modules.update(held)


def run(world):
    _plan, ue, wire_map = _load()
    wired = wire_map.wire(world)
    if ue.PROBLEMS:
        raise RuntimeError("; ".join(ue.PROBLEMS))
    return "; ".join(wired)
