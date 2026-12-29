"""The fixed picture list of the map (same views every round). view = (name, x, y, arm, pitch, yaw). play = True: counts for the mean brightness of 45 to 70."""
VIEWS = [("overview", 0, 0, 62000, 74, 0, False), ("overview_low", -6000, 0, 36000, 42, 0, False),
         ("start", -21000, -29600, 5200, 58, 0, True), ("workshop", -5600, -30200, 5200, 58, 0, True),
         ("lie1", -400, -10800, 5200, 58, 0, True), ("lie2", 4200, 11200, 5200, 58, 0, True), ("lie3", 11000, 32000, 5200, 58, 0, True),
         ("ravine1", 9000, -2600, 5200, 58, 0, True), ("ravine2", -9000, 18800, 5200, 58, 0, True),
         ("bridge_hb1", None, "hb1", 5200, 58, 0, True), ("bridge_hb2", None, "hb2", 5200, 58, 0, True), ("footbridge", None, "f1", 5200, 58, 0, True),
         ("ramp1", None, "r1", 5200, 58, 0, True), ("north_road", 22000, -14000, 5200, 58, 0, True), ("east_exit", 24560, 34500, 5200, 40, 60, False), ("fob", -16800, 12000, 5200, 58, 0, True),
         ("zoom_road", -15900, -17000, 3000, 58, 0, True), ("zoom_moor", 14000, 15000, 3000, 58, 0, True), ("zoom_hill", -3000, -14500, 3000, 58, 0, True)]


def jobs(folder, ground, orbit, only=None):
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/bridges")
    import brg_plan as brg
    out = []
    for name, x, y, arm, pitch, yaw, _ in VIEWS:
        if only and name not in only:
            continue
        if x is None:
            x, y = brg.at(y, 0.0)
        z = max(ground(x, y), 0.0) if arm < 20000 else 0.0
        at, p, w = orbit(x, y, z, arm, pitch, yaw)
        out.append((folder + name + ".png", at, p, w))
    return out
