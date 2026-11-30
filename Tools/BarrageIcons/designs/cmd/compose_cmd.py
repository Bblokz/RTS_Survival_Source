"""Compose wrapper for the combat command icons: pbr_icon_compose.py only reads designs/<Name>.json, these
configs live in designs/cmd/. Same usage: python designs/cmd/compose_cmd.py <render_dir> <out_dir> <Name> [...]"""
import json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import pbr_icon_compose as C


def load_cfg(name):
    for p in (os.path.join(HERE, f"{name}.json"), os.path.join(C.HERE, "designs", f"{name}.json")):
        if os.path.exists(p):
            return json.load(open(p))
    return {}


C.load_cfg = load_cfg

if __name__ == "__main__":
    rd, od = sys.argv[1], sys.argv[2]
    for n in sys.argv[3:]:
        C.build(rd, od, n)
