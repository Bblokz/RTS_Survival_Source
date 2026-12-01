"""Which process holds these .uasset files open (Windows Restart Manager)? Plain Python, read-only.
  python bb_who_locks.py <file> [<file> ...]"""
import ctypes
import os
import sys
from ctypes import wintypes


class RM_UNIQUE_PROCESS(ctypes.Structure):
    _fields_ = [('dwProcessId', wintypes.DWORD), ('ProcessStartTime', wintypes.FILETIME)]


class RM_PROCESS_INFO(ctypes.Structure):
    _fields_ = [('Process', RM_UNIQUE_PROCESS), ('strAppName', wintypes.WCHAR * 256),
                ('strServiceShortName', wintypes.WCHAR * 64), ('ApplicationType', ctypes.c_int),
                ('AppStatus', wintypes.ULONG), ('TSSessionId', wintypes.DWORD), ('bRestartable', wintypes.BOOL)]


def lockers(path):
    rm = ctypes.windll.rstrtmgr
    session = wintypes.DWORD()
    key = ctypes.create_unicode_buffer(64)
    if rm.RmStartSession(ctypes.byref(session), 0, key):
        return None
    try:
        files = (wintypes.LPCWSTR * 1)(path)
        if rm.RmRegisterResources(session, 1, files, 0, None, 0, None):
            return None
        needed, count, reasons = wintypes.UINT(0), wintypes.UINT(16), wintypes.DWORD()
        info = (RM_PROCESS_INFO * 16)()
        rm.RmGetList(session, ctypes.byref(needed), ctypes.byref(count), info, ctypes.byref(reasons))
        return [(info[i].Process.dwProcessId, info[i].strAppName) for i in range(count.value)]
    finally:
        rm.RmEndSession(session)


for name in sys.argv[1:]:
    print(os.path.basename(name), lockers(os.path.normpath(name)))
