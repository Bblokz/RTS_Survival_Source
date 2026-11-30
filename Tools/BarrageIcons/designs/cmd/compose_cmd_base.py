"""Compose runner for the designs/cmd icons: pbr_icon_compose reads designs/<name>.json, so this points load_cfg
at designs/cmd/<name>.json and then calls the normal build.
Usage (from BarrageIcons): python designs/cmd/compose_cmd_base.py <render_dir> <out_dir> <Icon>_<V> [...]"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import pbr_icon_compose as C


def load_cfg(name):
    p = os.path.join(HERE, f"{name}.json")
    return json.load(open(p)) if os.path.exists(p) else {}


C.load_cfg = load_cfg

if __name__ == "__main__":
    rd, od = sys.argv[1], sys.argv[2]
    for n in sys.argv[3:]:
        C.build(rd, od, n)
