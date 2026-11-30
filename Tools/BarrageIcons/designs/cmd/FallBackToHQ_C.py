"""FallBackToHQ C: emblem relief - three stacked bevelled retreat chevrons (gunmetal, steel, glowing orange lead)
falling back toward a brass mast flying a swallow-tail "HQ" command pennant."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P


def chevron(x, h, w, t):
    """Right-pointing chevron, apex at x, half-height h, arm thickness t (horizontal), arm width w."""
    return [(x - w, h), (x - w + t, h), (x + t, 0.0), (x - w + t, -h), (x - w, -h), (x, 0.0)]


def build():
    M = P.extra_mats()
    mats = ["gunmetal", "steel", "emit_orange"]
    for i, m in enumerate(mats):
        x = -0.85 + i * 0.42
        P.slab(f"Chev{i}", [chevron(x, 0.62, 0.62, 0.26)], 0.16 + 0.02 * i, 0.045, M[m])
    # mast lying in the relief
    P.slab("Mast", [P.rect(0.6, -0.95, 0.74, 0.9)], 0.13, 0.035, M["brass"])
    P.sphere("Knob", 0.09, (0.67, 0.93, 0.08), M["brass"])
    P.slab("Foot", [P.rect(0.48, -1.0, 0.86, -0.88)], 0.13, 0.035, M["brass"])
    pen = [(0.74, 0.9), (1.85, 0.86), (1.6, 0.45), (1.85, 0.04), (0.74, 0.0)]
    P.slab("Pennant", [pen], 0.1, 0.03, M["cream"])
    P.text("HQ", "HQ", 0.6, 0.07, 0.01, M["black"], loc=(1.2, 0.45, 0.1))
    return L.make_camera("Cam", False, 60, (0.45, -1.0, 12.0), (0.45, 0.0, 0.1))


L.run("FallBackToHQ_C", build, rim=P.RIM_BLUE)
