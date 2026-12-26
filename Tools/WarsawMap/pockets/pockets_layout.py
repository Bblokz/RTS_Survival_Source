"""The tables of the Warsaw pockets: used by the Blueprint build, the placement writer and the test. Yard-local metres, X north, Y east."""
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Pockets"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
LIVING_MASTER = ENV + "Paris/Living/Materials/M_ParisLiving"
SND, SND2 = ENV + "Paris/Living/Sounds/", ENV + "Paris/Living2/Sounds/"
LOOP_ATTENUATION = SND + "Att_ParisLiving"
FIRE_SOUND = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_BusFire"
LOOP_CONCURRENCY = SND + "SC_ParisLiving"
ATMO = ENV + "Warsaw/LivingCity/Atmosphere/NS_WAR_ATM_"                   # Berlin's smoulder systems take a district colour from Berlin's map: green elsewhere
STEAM, FIRE, HEAVY = ATMO + "Steam_Full", ATMO + "Flames", ATMO + "Smoulder_Heavy"
STONE = "/Game/RTS_Survival/ImpactSfxVfx/"
BURSTS = {      # effect, scale, sound, attenuation
    "JoinedBurst": (None, 1.0, None, None),                                    # the food bell of living-city rings
    "FallenBurst": (STONE + "4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge", 1.0, "/Game/RTS_Survival/Sounds/Explosions/Debris/CityLarge/Cue_RTSDebris_HugeExplosion",
                    "/Game/RTS_Survival/Sounds/Settings/Explosions/Att_Explosion_Tank"),
    "DigBurst": (STONE + "5Artillery/Stone/NS_Artillery_StoneImpact", 1.0, STONE + "5Artillery/Stone/Cue_Artillery_StoneImpact", LOOP_ATTENUATION),
}
# signature halls and the gun platform: they take holes but stand to the end
NEVER_FALLS = ("SM_WAR_BR_Hall", "SM_WAR_BR_Malt", "SM_WAR_PW_Turbine", "SM_WAR_PW_Boiler", "SM_WAR_PW_E1")
H, J, F, A = ["Hungry"], ["Joined"], ["Fallen"], ["Hungry", "Joined"]


def fires(spots):
    out = []
    for i, (x, y, z, s) in enumerate(spots):                                     # Flames has no smoke of its own: every fire gets the grey-black smoke of the city
        out += ([(x, y, z, FIRE, s, F)] if i % 2 == 0 else []) + [(x, y, z, HEAVY, 0.6 * s if i % 2 == 0 else s, F)]
    return out


DECALS = ENV + "Berlin/RubbleDecals/MI_BerlinRubbleDecal_"
SCORCH = {      # under the charred beams of the fallen look (generate_yards.py burnt_things): x, y
    "BR": [(13.5, 21), (20, 20.8), (10, 7.8), (16, 7.4), (-16, 22)], "PW": [(-8.6, -1.6), (3, -1), (-3.6, -7.8), (2.6, -7.6)],
    "OT": [(-14.2, -17.8), (-10, 13), (-4, 14), (-15.4, -11.8), (-9.4, -11.6), (10.6, -10.6)],
}


def scorch(yard):
    """[(x, y, yaw, scale, material)]: ash wide, charcoal over it, no two alike."""
    out = []
    for i, (x, y) in enumerate(SCORCH[yard]):
        out += [(x, y, 47 * i + 20, 1.45, DECALS + "09_AshSoot"), (x + 0.4, y - 0.3, 101 * i + 70, 0.85, DECALS + "08_CharredTimber")]
    return out


# lights: x, y, z, tags, candela, radius cm. effects: x, y, z, system, scale, tags. sounds: x, y, z, sound, volume, tags. points: x, y, z, yaw
YARDS = {
    "BR": dict(
        bp="BP_WAR_Pocket_Brewery", tag="WAR_Parts_Brewery", mission_tag="WAR_Pocket_Brewery", centre=(-13500, -27500), ground=1200, food=3, inner=(25, 25),
        nav=[(17.8, 18.2, 23.2, 23.8), (-23.4, 20.9, -8.8, 24.4)],
        lights=[(19.6, 13.4, 3.3, J, 90, 1100), (8.6, 15.8, 3.3, J, 90, 1100), (20.4, 20.8, 3.2, J, 70, 900), (14.0, 22.6, 1.6, J, 60, 700), (-12.5, 4.0, 4.0, J, 70, 1000), (8.6, 15.8, 3.3, H, 18, 600)],
        effects=[(15.05, 21.2, 3.4, STEAM, 0.8, J)] + fires([(18, -4, 5.0, 1.0), (-19, 10, 9.0, 1.0), (14, 21, 0.4, 0.7), (-16, -29, 8.5, 1.0)]),
        sounds=[(22.6, 11.0, 8, SND + "S_ParisLiving_Flag", 0.7, A), (13.6, 21.4, 1, FIRE_SOUND, 0.35, J), (-19, -4.8, 17, SND2 + "S_ParisLiving2_RedMill", 0.5, []), (16, 5, 3, FIRE_SOUND, 1.0, F)],
        points={"Delivery": [(3.5, 8.0, 0, -90)], "SmokeTop": [(22.0, -16.2, 27.1, 0)], "Burst": [(16, 2, 2, 0), (-15, 8, 2, 0), (12, 20, 1, 0)],
                "Defender": [(6.8, 21.9, 0, 90), (-5.37, 22.25, 0, 90), (4.74, -22.76, 0, -90), (-5.3, -22.5, 0, -90), (23.66, 13.97, 0, 0), (-9.5, 0.0, 0, 0)]},
        gates=[("E", (0, 33), (0, 21), 14.0, True), ("W", (0, -33), (0, -21), 14.0, True), ("N", (33, 14), (21, 14), 4.5, False)],
        barricades=[(-5.3, 22.4, 90), (5.3, -22.0, 90)]),
    "PW": dict(
        bp="BP_WAR_Pocket_PowerStation", tag="WAR_Parts_Power", mission_tag="WAR_Pocket_Power", centre=(-10800, -2200), ground=0, food=2, inner=(25, 19),
        nav=[(-0.2, -3.8, 8.8, 1.4)],
        lights=[(-3.0, 1.6, 3.3, J, 90, 1100), (9.4, 1.8, 3.3, J, 90, 1100), (-8.6, -0.4, 1.6, J, 60, 700), (-1.0, -11.8, 4.8, J, 80, 1000), (18, -5, 5.0, J, 130, 1300), (-3.0, 1.6, 3.3, H, 18, 600)],
        effects=[(-7.15, -1.8, 3.4, STEAM, 0.8, J)] + fires([(18, -4, 6.0, 1.0), (-19, 1, 6.0, 1.0), (-1, -7.7, 0.5, 0.8), (-12, -23, 8.0, 1.0)]),
        sounds=[(9.6, -11.0, 9, SND + "S_ParisLiving_Flag", 0.7, A), (10.2, -8.5, 1.4, SND + "S_ParisLiving_Pump", 0.9, J), (-13.8, -12.4, 7, SND + "S_ParisLiving_VentFan", 0.7, J),
                (-8.6, -1.6, 1, FIRE_SOUND, 0.35, J), (10, -5, 3, FIRE_SOUND, 1.0, F)],
        points={"Delivery": [(0.0, 8.5, 0, 0)], "SmokeTop": [(-21.4, -10.85, 17.1, 0), (-16.6, -10.85, 17.9, 0)], "Burst": [(14, 0, 2, 0), (-13, 0, 2, 0), (-1, -9, 1, 0)],
                "GunMount": [],      # filled from the kit: roof of PW_E1
                "Defender": [(23.08, 15.67, 0, 0), (23.52, 6.93, 0, 0), (-24.12, 15.67, 0, 180), (-22.0, 6.73, 0, 180), (-3.8, 15.87, 0, 90), (7.6, 15.67, 0, 90)]},
        gates=[("N", (33, 11), (21, 11), 14.0, True), ("S", (-33, 11), (-21, 11), 14.0, True), ("E", (-6, 27), (-6, 15), 4.5, False)],
        barricades=[(22.0, 16.2, 0), (-22.0, 5.8, 0)]),
    "OT": dict(
        bp="BP_WAR_Pocket_OldTown", tag="WAR_Parts_OldTown", mission_tag="WAR_Pocket_OldTown", centre=(7300, -12600), ground=1200, food=1, inner=(22, 22),
        nav=[(-13.2, 11.4, -2.0, 17.0), (-22.0, 5.8, -19.2, 11.4), (0.9, 15.7, 2.3, 17.1)],
        lights=[(-5.6, 9.0, 3.3, J, 90, 1100), (-9.0, -9.2, 3.3, J, 90, 1100), (-7.6, 14.2, 3.2, J, 70, 900), (-14.2, -16.4, 1.6, J, 60, 700), (12.0, -12.8, 2.2, A, 45, 700), (-5.6, 9.0, 3.3, H, 18, 600)],
        effects=[(-12.75, -18.0, 3.4, STEAM, 0.8, J)] + fires([(-17, -25, 8.0, 1.0), (10, -25, 9.0, 1.0), (-12.5, -11.7, 0.5, 0.8), (26, -8, 7.0, 1.0)]),
        sounds=[(-4.9, -14.6, 8, SND + "S_ParisLiving_Flag", 0.7, A), (-14.2, -17.8, 1, FIRE_SOUND, 0.35, J), (9.2, -15.6, 1, SND + "S_ParisLiving_Shutter", 0.35, A), (-10, -12, 3, FIRE_SOUND, 1.0, F)],
        points={"Delivery": [(-10.0, -5.0, 0, 0)], "SmokeTop": [], "Burst": [(-12, -20, 2, 0), (10, -19, 2, 0), (18, 0, 2, 0)], "Dig": [(12.4, -13.6, 1.0, 217), (13.0, -7.4, 0.5, 0)],
                "Defender": [(19.15, 6.37, 0, 0), (18.67, 18.6, 0, 0), (-21.18, 2.3, 0, 180), (-18.67, -6.6, 0, 180), (4.03, -19.03, 0, -90), (-0.45, -18.39, 0, -90)]},
        gates=[("N", (33, 12), (18, 12), 14.0, True), ("S", (-33, 0), (-18, 0), 14.0, True), ("W", (3, -33), (3, -18), 4.5, False)],
        barricades=[(19.4, 6.7, 0), (-19.4, -5.3, 0)]),
}
