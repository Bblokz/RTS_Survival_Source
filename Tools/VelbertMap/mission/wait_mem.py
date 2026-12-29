"""wait_mem.py <GB> [minutes=30]: returns when Windows can reserve that much memory for ten seconds in a row. Exit 1 = it never could."""
import ctypes
import sys
import time


class Status(ctypes.Structure):
    _fields_ = [("size", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
        (name, ctypes.c_ulonglong) for name in ("phys", "free_phys", "commit", "free_commit", "virtual", "free_virtual", "extended")]


def free_gb():
    status = Status(size=ctypes.sizeof(Status))
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    return status.free_commit / 2**30


need, end, good = float(sys.argv[1]), time.time() + 60 * float(sys.argv[2] if len(sys.argv) > 2 else 30), 0
while time.time() < end:
    good = good + 1 if free_gb() >= need else 0
    if good >= 3:
        sys.exit(0)
    time.sleep(5)
print("wait_mem: only %.1f GB can be reserved, %.0f wanted" % (free_gb(), need))
sys.exit(1)
