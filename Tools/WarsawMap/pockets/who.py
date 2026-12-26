"""Which processes hold the pocket assets (Windows Restart Manager, read only). who.py"""
import ctypes
import glob
from ctypes import wintypes as w


class Proc(ctypes.Structure):
    _fields_ = [("pid", w.DWORD), ("start", w.FILETIME), ("app", w.WCHAR * 256), ("service", w.WCHAR * 64), ("kind", ctypes.c_int), ("status", w.ULONG), ("session", w.DWORD), ("restart", w.BOOL)]


def holders(files):
    rm, handle = ctypes.WinDLL("rstrtmgr"), w.DWORD()
    rm.RmStartSession(ctypes.byref(handle), 0, ctypes.create_unicode_buffer(33))
    try:
        rm.RmRegisterResources(handle, len(files), (w.LPCWSTR * len(files))(*files), 0, None, 0, None)
        need, count, why, out = w.UINT(), w.UINT(32), w.DWORD(), (Proc * 32)()
        code = rm.RmGetList(handle, ctypes.byref(need), ctypes.byref(count), out, ctypes.byref(why))
        return [("error", code)] if code else [(out[i].pid, out[i].app) for i in range(count.value)]
    finally:
        rm.RmEndSession(handle)


if __name__ == "__main__":
    print(holders([f.replace("/", "\\") for f in glob.glob("D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Pockets/**/*.uasset", recursive=True)]))
