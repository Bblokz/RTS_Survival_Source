exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import vel_pics, vel_views
for _m in (vel_pics, vel_views): importlib.reload(_m)
pc.open_map()
print("track marks taken out in memory:", pc.clear_prefix("DECAL_"))
unreal.SystemLibrary.execute_console_command(pc.world(), "scalability 3")
_only = [v for v in os.environ.get("VELBERT_ONLY", "").split(",") if v]
_defer = vel_pics.start(vel_views.jobs(pc.WORK + os.environ.get("VELBERT_TAG", "r1") + "/", pc.ground_z, vel_pics.orbit, _only))
