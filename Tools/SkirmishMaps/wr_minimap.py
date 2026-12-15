"""Export SK_Wrack's REAL (lb_minimap.py pointed at Wrack, 2026-12-12) in-game minimap (the game's own terrain capture, -MinimapTerrainExport) and write a
north-up, tonemapped PNG for the critique evidence.

    python wr_minimap.py o5      -> Saved/SkirmishMaps/Wrack/shots/ingame_minimap_<tag>.png

Needs a free GPU (it runs -game -RenderOffscreen). The subprocess call keeps Git Bash from rewriting /Game paths.
"""
import os
import subprocess
import sys

os.environ.setdefault("OPENCV_IO_ENABLE_OPENEXR", "1")
import cv2  # noqa: E402
import numpy as np  # noqa: E402

ROOT = "D:/UE5Projects/RTS_Survival/"
EXE = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
EXR = ROOT + "Saved/InfoTakeover/Minimap/SK_Wrack.exr"
OUT = ROOT + "Saved/SkirmishMaps/Wrack/shots/"


def export():
    if os.path.exists(EXR):
        os.remove(EXR)
    subprocess.run([EXE, ROOT + "RTS_Survival.uproject", "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack", "-game",
                    "-RenderOffscreen", "-windowed", "-ResX=1280", "-ResY=720", "-unattended", "-nosound",
                    "-MinimapTerrainExport", "-DisablePlugins=Fab,BpGeneratorUltimate",
                    "-abslog=" + ROOT + "Saved/SkirmishMaps/logs/wr_minimap.log"], timeout=900)
    return os.path.exists(EXR)


def to_png(tag):
    a = cv2.imread(EXR, cv2.IMREAD_UNCHANGED)[..., :3].astype(np.float32)
    lum = a.mean(axis=2)
    rows = np.where((lum > 1e-4).any(axis=1))[0]
    a = a[rows[0]:rows[-1] + 1]
    x = a / np.median(lum[lum > 1e-4]) * 0.35
    y = np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0, 1)
    s = np.where(y <= 0.0031308, 12.92 * y, 1.055 * np.power(y, 1 / 2.4) - 0.055)
    img = cv2.rotate((s * 255).astype(np.uint8), cv2.ROTATE_90_COUNTERCLOCKWISE)     # the capture's +X is image left
    path = OUT + "ingame_minimap_%s.png" % tag
    cv2.imwrite(path, img)
    return path


if __name__ == "__main__":
    ok = export()
    print(to_png(sys.argv[1]) if ok else "MINIMAP EXPORT FAILED")
