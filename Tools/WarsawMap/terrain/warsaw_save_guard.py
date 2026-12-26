"""Asked before the map is saved: who holds the file, and what does the owner do. Changes nothing.

    python warsaw_save_guard.py [seconds to wait]     exit 0 = free and allowed"""
import ctypes, os, subprocess, sys, time
from ctypes import wintypes

MAP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau.umap"
STATUS = "D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1"


class _Proc(ctypes.Structure):
    _fields_ = [("pid", wintypes.DWORD), ("start", wintypes.FILETIME), ("app", wintypes.WCHAR * 256), ("svc", wintypes.WCHAR * 64),
                ("kind", ctypes.c_int), ("status", wintypes.ULONG), ("session", wintypes.DWORD), ("restartable", wintypes.BOOL)]


def holders(path=MAP):
    """Process ids that have the file open (Windows Restart Manager, asks only), without this process."""
    rm, session, key = ctypes.WinDLL("rstrtmgr"), wintypes.DWORD(), ctypes.create_unicode_buffer(33)
    if rm.RmStartSession(ctypes.byref(session), 0, key):
        raise RuntimeError("Restart Manager does not answer")
    try:
        if rm.RmRegisterResources(session, 1, (wintypes.LPCWSTR * 1)(os.path.normpath(path)), 0, None, 0, None):
            raise RuntimeError("Restart Manager refuses the file")
        need, count, reason, rows = wintypes.UINT(), wintypes.UINT(64), wintypes.DWORD(), (_Proc * 64)()
        if rm.RmGetList(session, ctypes.byref(need), ctypes.byref(count), rows, ctypes.byref(reason)):
            raise RuntimeError("Restart Manager gives no list")
        return [rows[i].pid for i in range(count.value) if rows[i].pid != os.getpid()]
    finally:
        rm.RmEndSession(session)


def writable(path=MAP):
    try:
        with open(path, "r+b"):
            return True
    except OSError:
        return False


def owner():
    out = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", STATUS], capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL).stdout
    return (out.split() or ["NO ANSWER"])[0]


def allowed(own_handle=False):
    """(True, text). own_handle: this process has the map loaded itself, so only the others count."""
    who, state = holders(), owner()
    free = not who and (own_handle or writable())
    return free and state in ("AWAY", "WORKING"), "map file held by %s, writable %s, owner %s" % (who or "nobody else", "not asked" if own_handle else writable(), state)


if __name__ == "__main__":
    end = time.time() + (float(sys.argv[1]) if len(sys.argv) > 1 else 0)
    while True:
        ok, text = allowed()
        if ok or time.time() >= end:
            break
        time.sleep(5)
    print(time.strftime("%H:%M:%S"), "GO" if ok else "NO", text)
    sys.exit(0 if ok else 4)
