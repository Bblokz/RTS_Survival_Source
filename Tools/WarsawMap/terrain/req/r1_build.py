exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
pm.step_duplicate(); pm.step_strip(); pm.step_materials(); pm.step_landscape(); pm.step_fit_level_actors()
pm.step_skirt(); pm.step_sky(); pm.step_markers(); pm.step_stand_ins(); pm.step_nav_areas(); pm.step_light()
