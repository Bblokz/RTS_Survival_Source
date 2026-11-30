"""pbr_icon_compose.py for the designs/cmd icons: same build(), but the json is read from designs/cmd/<name>.json
(the stock load_cfg only looks in designs/). Also writes a 72 px check + dark contact sheet when asked.
Usage: python designs/cmd/movement_compose.py <render_dir> <out_dir> <Name> [<Name> ...]
       python designs/cmd/movement_compose.py --sheet <out_dir> <sheet.png> <Name> [<Name> ...]"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import pbr_icon_compose as C
from PIL import Image


def load_cfg(name):
    p = os.path.join(HERE, f"{name}.json")
    return json.load(open(p)) if os.path.exists(p) else {}


C.load_cfg = load_cfg


def sheet(out_dir, dst, names):
    cell, small = 540, 72
    w = len(names)
    im = Image.new("RGB", (cell * w, cell + small + 20), (38, 38, 40))
    for i, n in enumerate(names):
        p = Image.open(os.path.join(out_dir, "preview", f"{n}_540.png")).convert("RGBA")
        im.paste(p, (i * cell, 0), p)
        s = p.resize((small, small), Image.LANCZOS)
        im.paste(s, (i * cell + cell // 2 - small // 2, cell + 10), s)
    im.save(dst)


if __name__ == "__main__":
    if sys.argv[1] == "--sheet":
        sheet(sys.argv[2], sys.argv[3], sys.argv[4:])
    else:
        rd, od = sys.argv[1], sys.argv[2]
        for n in sys.argv[3:]:
            C.build(rd, od, n)
