"""Exit 0 when no program has one of my live fog and smoke files open (a run on any copy of the Paris map holds them, and then a save fails).  Opens for reading only, changes nothing.
    python files_free.py [minutes to wait]"""
import ctypes
import glob
import sys
import time

HOME = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
FILES = [f for k in ("NS_ParisAtmo_Smoulder_*", "M_ParisAtmo_Fog", "MI_ParisAtmo_Fog_*", "SM_ParisAtmo_Fog_*") for f in glob.glob(HOME + k + ".uasset")]
api = ctypes.WinDLL("kernel32", use_last_error=True)
api.CreateFileW.restype = ctypes.c_void_p
api.CreateFileW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p]
api.CloseHandle.argtypes = [ctypes.c_void_p]


def held():
    out = []
    for f in FILES:
        h = api.CreateFileW(f, 0x80000000, 0, None, 3, 0x80, None)          # read, share with nobody
        if h in (None, ctypes.c_void_p(-1).value):
            out.append(f.rsplit("/", 1)[-1].rsplit("\\", 1)[-1])
        else:
            api.CloseHandle(h)
    return out


end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 0)
assert len(FILES) == 8, FILES
while held() and time.time() < end:
    time.sleep(3)
left = held()
print("free" if not left else "held by another program: %s" % left)
sys.exit(1 if left else 0)
