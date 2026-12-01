exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/airfield/airfield_build.py', encoding='utf-8').read().replace("\nrun_step(", "\n#run_step("))
flag = [a for a in all_actors() if a.get_actor_label() == 'AF_EndFlag_0'][0]
x, y = row_point(PAD_ALONG[4] - PAD_HALF - 350.0, PAD_ACROSS + 1150.0)
flag.set_actor_location(unreal.Vector(x, y, ground(x, y)), False, False)
print('flag 0 at', flag.get_actor_location())
