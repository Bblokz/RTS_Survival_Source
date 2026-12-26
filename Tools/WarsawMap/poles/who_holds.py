"""who_holds.py <file> ...    prints the processes that keep a file open (Windows Restart Manager, read only)."""
import ctypes as C
import sys
from ctypes import wintypes as W


class Proc(C.Structure):
    _fields_ = [("pid", W.DWORD), ("t0", W.DWORD), ("t1", W.DWORD), ("app", W.WCHAR * 256), ("svc", W.WCHAR * 64), ("type", C.c_int), ("status", W.ULONG), ("session", W.DWORD), ("restart", W.BOOL)]


def holders(path):
    rm, h, key = C.WinDLL("rstrtmgr"), W.DWORD(), C.create_unicode_buffer(64)
    rm.RmStartSession(C.byref(h), 0, key)
    try:
        rm.RmRegisterResources(h, 1, (W.LPCWSTR * 1)(path.replace("/", "\\")), 0, None, 0, None)
        need, n, why, rows = W.UINT(), W.UINT(64), W.DWORD(), (Proc * 64)()
        rm.RmGetList(h, C.byref(need), C.byref(n), rows, C.byref(why))
        return [(r.pid, r.app) for r in rows[:n.value]]
    finally:
        rm.RmEndSession(h)


if __name__ == "__main__":
    for p in sys.argv[1:]:
        print(p.rsplit("/", 1)[-1], holders(p))
