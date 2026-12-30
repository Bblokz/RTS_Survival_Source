"""Only the weak lights in the moon shadow again (gen/fill.json), then the same way as resave.py: navmesh, checks, guard, save.   VELBERT_BOOT=.../req/refill.py run_editor.sh null 1500"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import vel_fill
pc.open_map()
print("actors before", len(pc.all_actors()))
vel_fill.place()
print("actors after", len(pc.all_actors()))
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/resave.py").read())
