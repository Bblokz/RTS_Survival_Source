"""python held.py [seconds]   Waits until no other process holds the files that vel_materials.py saves; prints those that are held. Exit 0 = free."""
import ctypes, sys, time, glob
D = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Terrain/"
k = ctypes.windll.kernel32
k.CreateFileW.restype = ctypes.c_void_p


def held(path):
    h = k.CreateFileW(path, 0x00010000, 7, None, 3, 0x80, None)          # asks for DELETE, what the save needs to move the old file away; opens nothing for writing
    if h in (None, ctypes.c_void_p(-1).value):
        return True
    k.CloseHandle(ctypes.c_void_p(h))
    return False


files = glob.glob(D + "*.uasset") + glob.glob(D + "Textures/T_VEL_Field*.uasset") + glob.glob(D + "Textures/T_VEL_GroundTone.uasset")
end = time.time() + float(sys.argv[1] if len(sys.argv) > 1 else 0)
while True:
    now = [f.rsplit("\\", 1)[-1].rsplit("/", 1)[-1] for f in files if held(f)]
    if not now or time.time() > end:
        break
    time.sleep(2)
print("held:", now)
sys.exit(1 if now else 0)
