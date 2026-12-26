"""Waits until ONE of the given processes ends, without polling:  python wait_pid.py living-city=31912 cinema=40664

Prints the name of each process that has ended and exits. Starts no other program, so it can wait for hours for free."""
import ctypes
import sys
import time

SYNCHRONIZE = 0x00100000
INFINITE = 0xFFFFFFFF
kernel = ctypes.WinDLL("kernel32", use_last_error=True)
kernel.OpenProcess.restype = ctypes.c_void_p
kernel.WaitForMultipleObjects.argtypes = (ctypes.c_uint32, ctypes.c_void_p, ctypes.c_int, ctypes.c_uint32)

names, handles = [], []
for argument in sys.argv[1:]:
    name, pid = argument.split("=")
    handle = kernel.OpenProcess(SYNCHRONIZE, 0, int(pid))
    if not handle:
        print(f"{name} ({pid}) is not running")
        sys.exit(2)
    names.append(argument)
    handles.append(handle)
array = (ctypes.c_void_p * len(handles))(*handles)
result = kernel.WaitForMultipleObjects(len(handles), array, 0, INFINITE)
if result >= len(handles):
    print(f"waiting failed: {result} error {ctypes.get_last_error()}")
    sys.exit(3)
print(time.strftime("%H:%M:%S"), names[result], "ended; still to watch:", *(n for n in names if n != names[result]))
