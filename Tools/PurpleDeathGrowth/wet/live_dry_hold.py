"""live_dry_hold.py <file> <seconds>   Holds a file as a running game does: others may read it, nobody may write it."""
import ctypes, sys, time
k = ctypes.windll.kernel32
k.CreateFileW.restype = ctypes.c_void_p
h = k.CreateFileW(sys.argv[1], 0x80000000, 1, None, 3, 0, None)
assert h != ctypes.c_void_p(-1).value
time.sleep(float(sys.argv[2]))
