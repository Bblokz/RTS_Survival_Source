# The rig on a finished map (Ger_Warschau, in memory only, never saved): is the night readable with real ground, houses and trees?
importlib.reload(vel_light)
unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau")
vel_light.apply()
_c = copy.deepcopy(vel_light.PLAN); _c["moon"]["intensity_lux"], _c["sky"]["intensity"] = 3.2, 1.6
_v = (("praga", 1500, 21500, 0, 5200), ("oldtown", 7300, -11800, 1200, 5200), ("saxon", -1600, -25000, 1200, 3000))
_jobs = [(OUT + "w_%s_a.png" % n,) + vel_pics.orbit(x, y, z, arm, 57, 0) for n, x, y, z, arm in _v]
_jobs += [(OUT + "w_%s_b.png" % n,) + vel_pics.orbit(x, y, z, arm, 57, 0) + (lambda: vel_light.apply(_c),) for n, x, y, z, arm in _v]
_defer = vel_pics.start(_jobs)
