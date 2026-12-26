"""Waits until no other program holds the package's files: an editor that has them loaded makes a save fail. wait_free.py [minutes]"""
import ctypes
import glob
import sys
import time

ROOT = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Paris/Catacombs/"
OPEN = ctypes.windll.kernel32.CreateFileW
OPEN.restype = ctypes.c_void_p
NONE = ctypes.c_void_p(-1).value


def held(path):
    handle = OPEN(path, 0xC0000000, 0, None, 3, 0, None)            # read and write, shared with nobody
    if handle == NONE:
        return True
    ctypes.windll.kernel32.CloseHandle(ctypes.c_void_p(handle))
    return False


end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 60)
while time.time() < end:
    busy = [f for f in glob.glob(ROOT + "Textures/*.uasset") + glob.glob(ROOT + "BP_*.uasset") if held(f)]
    if not busy:
        print("files free", time.strftime("%H:%M:%S"))
        sys.exit(0)
    time.sleep(4)
print("still held:", busy)
sys.exit(1)
