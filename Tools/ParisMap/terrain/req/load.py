exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/setup.py").read())
pc.open_map()
print("loaded", len(pc.all_actors()), "actors")
