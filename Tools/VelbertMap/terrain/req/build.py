exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
pm.step_duplicate(); pm.step_strip(); pm.step_landscape(); pm.step_fit_level_actors()
pm.step_camera_bounds(); pm.step_skirt(); pm.step_sky(); pm.step_haze(); pm.step_markers(); pm.step_stand_ins(); pm.step_nav_areas(); pm.step_light()
if os.path.exists(P + "/vel_dress_place.py") and os.path.exists(pc.GEN + "dress.json"):
    import vel_dress_place; importlib.reload(vel_dress_place); vel_dress_place.run()
if os.path.exists(pc.GEN + "fill.json"):
    import vel_fill; importlib.reload(vel_fill); vel_fill.place()
print("packages", imp.run_all())
