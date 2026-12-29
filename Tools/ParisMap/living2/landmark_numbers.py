"""Puts the landmark health of landmark_health.py into the two builder scripts, so that a rebuild keeps it."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/"
def change(f, pairs):
    s = open(R + f, encoding="utf-8", newline="").read()
    for a, b in pairs:
        if b in s: continue
        assert s.count(a) == 1, (f, a, s.count(a)); s = s.replace(a, b)
    open(R + f, "w", encoding="utf-8", newline="").write(s); print("changed", f)
change("arcinvalides/pai_ue_build.py", [
    ('("BP_Paris_ArcDeTriomphe", 40000,', '("BP_Paris_ArcDeTriomphe", 4000000,'), ('("BP_Paris_InvalidesDome", 40000,', '("BP_Paris_InvalidesDome", 4000000,'),
    ('("BP_Paris_InvalidesWing_W", 18000,', '("BP_Paris_InvalidesWing_W", 1800000,'), ('("BP_Paris_InvalidesWing_E", 18000,', '("BP_Paris_InvalidesWing_E", 1800000,'),
    ('        hole.set_editor_property("max_hole_radius", float(max_hole))', '        hole.set_editor_property("max_hole_radius", float(max_hole)); hole.set_editor_property("max_hidden_share_while_alive", 65.0)      # 100 times the health and the share: never dies, same holes (living2/landmark_health.py)')])
change("landmarks/landmarks_build.py", [("HEALTH, REDUCTION, HIDDEN_SHARE = 100000.0, 15.0, 60.0", "HEALTH, REDUCTION, HIDDEN_SHARE = 2000000.0, 15.0, 1200.0")])
