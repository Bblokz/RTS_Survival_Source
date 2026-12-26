exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
pc.open_map()
print("open", pc.world().get_path_name())
