"""Probe: who holds Ger_Turret_PZ_II_F.uasset open after loading it (Windows Restart Manager). Read-only, never saves.
Result: Saved/LongRangeAudio/probe_lock.json
"""
import ctypes
import json
import os
from ctypes import wintypes

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/probe_lock.json'
F = r'D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints\Turrets\German\Light\PZII_Turret\Ger_Turret_PZ_II_F.uasset'
BP = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F'


class RM_UNIQUE_PROCESS(ctypes.Structure):
    _fields_ = [('dwProcessId', wintypes.DWORD), ('ProcessStartTime', wintypes.FILETIME)]


class RM_PROCESS_INFO(ctypes.Structure):
    _fields_ = [('Process', RM_UNIQUE_PROCESS), ('strAppName', wintypes.WCHAR * 256),
                ('strServiceShortName', wintypes.WCHAR * 64), ('ApplicationType', ctypes.c_int),
                ('AppStatus', wintypes.ULONG), ('TSSessionId', wintypes.DWORD), ('bRestartable', wintypes.BOOL)]


def lockers(path):
    rm = ctypes.WinDLL('rstrtmgr')
    h = wintypes.DWORD()
    key = ctypes.create_unicode_buffer(64)
    if rm.RmStartSession(ctypes.byref(h), 0, key):
        return 'start failed'
    try:
        arr = (ctypes.c_wchar_p * 1)(path)
        rm.RmRegisterResources(h, 1, arr, 0, None, 0, None)
        need, n, reason = wintypes.UINT(0), wintypes.UINT(16), wintypes.DWORD()
        info = (RM_PROCESS_INFO * 16)()
        rc = rm.RmGetList(h, ctypes.byref(need), ctypes.byref(n), info, ctypes.byref(reason))
        return dict(rc=rc, procs=[(info[i].Process.dwProcessId, info[i].strAppName) for i in range(n.value)])
    finally:
        rm.RmEndSession(h)


R = {'self_pid': os.getpid(), 'before_load': lockers(F)}
bp = unreal.load_asset(BP)
R['after_load'] = lockers(F)
unreal.SystemLibrary.collect_garbage()
R['after_gc'] = lockers(F)
json.dump(R, open(OUT, 'w'), indent=1, default=str)
unreal.log_warning('LR_LOCK %s' % json.dumps(R, default=str))
