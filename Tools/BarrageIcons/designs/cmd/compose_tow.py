"""Compose wrapper for designs/cmd icons: pbr_icon_compose reads designs/<name>.json, ours live in designs/cmd.
Usage: python designs/cmd/compose_tow.py <render_dir> <out_dir> <Name> [...]"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import pbr_icon_compose as C


def load_cfg(name):
    return json.load(open(os.path.join(HERE, f"{name}.json")))


C.load_cfg = load_cfg
if __name__ == "__main__":
    for n in sys.argv[3:]:
        C.build(sys.argv[1], sys.argv[2], n)
