"""Where the team colour bands sit (reference pose, cm, Unreal axes: +Y front, feet at z 0). One entry per material:
meshes that share a material also share the shoulder and elbow joints, so one set of numbers fits all of them."""

ARM_FROM, ARM_TO = 13.0, 22.5      # along the upper arm, from the shoulder joint
HELMET_FROM, HELMET_TO = 3.0, 7.2  # above the rim
SIDE = 0.80                        # |y - centre| / |x|: how far the side stripe runs to the front and back
HELMET_RADIUS = 20.0
# The arm limit grows from `arm` cm on the body side to `arm` + 4 cm on the outer side, so bulky sleeves are covered
# and the flank is not.
SQUADS = "/Game/RTS_Survival/Blueprints/Squads/"
UNITS = SQUADS + "SquadUnits/"
NONE = -1000.0                     # rim of a soldier without a helmet stripe


def spec(path, meshes, shoulder, elbow, rim, head_y, arm=12.0, lum=0.10, **extra):
    return dict(path=path, meshes=meshes, shoulder=shoulder, elbow=elbow, rim=rim, head_y=head_y, arm=arm, lum=lum, **extra)


UE4_L, UE4_E = [17.7, -9.7, 149.5], [37.3, -11.9, 126.4]
RUS_E = [37.7, -13.3, 128.0]
SCAV = ([24.8, -12.1, 157.4], [45.3, -11.0, 141.9])
FELS = ([36.5, -8.7, 149.3], [63.6, -11.7, 117.2])
GREEN = ([15.2, -8.0, 145.6], [37.3, -0.5, 123.0])
BACK = ([23.9, -2.9, 158.8], [38.4, 3.1, 134.2])
LG_MESHES = ["SK_RusLightGreenHazmat", "SK_RusLightGreenHazmatArmored"]
RUS_MESHES = ["SK_RussianSoldier", "SK_Rus_ArmoredMosin"]

# kind: splice = the master itself gets the function; instance = parameter values on an existing instance of a spliced
# master; general = instance of M_General (shared with buildings), moved to a copy of it that has the function;
# new_instance = a new instance of a spliced master for one Blueprint.
MATERIALS = {
    "MM_GerSolder": spec(UNITS + "Skeletons/GermanSoldier/Materials/MM_GerSolder", ["SK_Ger_Armored", "SK_Ger_HeavilyArmored",
                         "SK_WWII_GermanSoldier_varA"], UE4_L, UE4_E, 170.0, -1.5, lum=0.11, kind="splice"),
    "M_ScavengerNoCamo": spec(UNITS + "Skeletons/PostApocalyptic/Material/M_ScavengerNoCamo", ["SK_PostApoSoldier", "SK_RailTrooper"],
                              *SCAV, 180.0, 0.6, arm=14.0, lum=0.05, kind="splice"),
    "M_RailTrooperArmor": spec(SQUADS + "Ger/EliteInfantry/RailTroopers/Material/M_RailTrooperArmor", ["SK_RailTrooper"],
                               *SCAV, 180.0, 0.6, arm=14.0, kind="splice"),
    "MI_BurrowerKumpel_Cloth": spec(SQUADS + "Ger/Burrowers/Material/MI_BurrowerKumpel_Cloth", ["SK_BurrowerKumpel"],
                                    *SCAV, 176.2, -2.1, lum=0.05, kind="instance"),
    "MI_BurrowerKumpel_Kit": spec(SQUADS + "Ger/Burrowers/Material/MI_BurrowerKumpel_Kit", ["SK_BurrowerKumpel"],
                                  *SCAV, 176.2, -2.1, kind="instance"),
    "M_CyborgAtlas": spec(UNITS + "Skeletons/CyborgInf(Flame)/Atlas/M_CyborgAtlas", ["SK_cyborginfantry1", "SK_Cyborg_Armored"],
                          [25.9, -5.5, 153.8], [40.0, -8.8, 130.1], 179.0, 5.8, arm=14.0, kind="splice"),
    "M_DystopianAtlas": spec(UNITS + "Skeletons/Dystopian/DysAtlas/M_DystopianAtlas", ["SK_RTSDystopia_Soldier"],
                             UE4_L, UE4_E, 172.7, 0.7, arm=12.0, kind="splice"),
    "M_GerHazmat": spec(UNITS + "Skeletons/GerHazmat/M_GerHazmat", ["SK_GerHazmat"], [22.0, -3.5, 155.9], [36.5, -3.7, 129.3],
                        186.0, 4.4, arm=13.0, lum=0.62, kind="splice"),
    "M_FemaleSniper": spec(UNITS + "Skeletons/FemaleSniper/M_FemaleSniper", ["SK_GerFemaleSniper"], UE4_L, UE4_E, 169.8, -1.7,
                           arm=11.0, kind="splice"),
    "M_Esa0": spec(UNITS + "Skeletons/GerWalkerProject/EsaSphere0/M_Esa0", ["EspSphere_01"], [30.2, -6.1, 171.6], [51.7, -8.5, 146.2],
                   NONE, 0.0, kind="splice"),
    "MI_Esa0_FelsKrieger": spec(UNITS + "Skeletons/GerWalkerProject/EsaSphere0/MI_Esa0_FelsKrieger", ["SK_FelsKrieger"], *FELS,
                                NONE, 0.0, arm=13.0, kind="new_instance",
                                blueprint=SQUADS + "Ger/Walkers/FelsKrieger/Ger_Inf_Walker_FelsKrieger"),
    "M_EsaSphere04": spec(UNITS + "Skeletons/GerWalkerProject/EsaSphere04/M_EsaSphere04", ["EspSphere_04"], [19.9, 34.2, 150.4],
                          [36.6, 32.3, 130.6], NONE, 0.0, kind="splice"),
    "M_RusSoldier": spec(UNITS + "SkeletonsRus/RusSoldier/Atlas/M_RusSoldier", RUS_MESHES, UE4_L, RUS_E, 171.5, -3.8, lum=0.13,
                         kind="splice"),
    "M_SovInfVet_RusSoldier_PepelZvezda": spec(UNITS + "SkeletonsRus/RusSoldier/VeterancyCamo/M_SovInfVet_RusSoldier_PepelZvezda",
                                               RUS_MESHES, UE4_L, RUS_E, 171.5, -3.8, lum=0.08, kind="splice"),
    "M_RusLightGreenHazmatAtlas": spec(UNITS + "Skeletons/RusLightGreenhzmt/M_RusLightGreenHazmatAtlas", LG_MESHES, *GREEN, 173.3, -0.8,
                                       kind="splice"),
    "M_SovHzVet_LightGreen_PepelZvezda": spec(UNITS + "Skeletons/RusLightGreenhzmt/VeterancyCamo/M_SovHzVet_LightGreen_PepelZvezda",
                                              LG_MESHES, *GREEN, 173.3, -0.8, lum=0.08, kind="splice"),
    "MI_SovietHazmat": spec(UNITS + "SkeletonsRus/Hazmat/Material/MI_SovietHazmat", ["SK_SovietBackroomHazmat"], *BACK, 188.0, 4.3,
                            arm=13.0, lum=0.05, kind="general"),
    "MI_SovHzVet_Backroom_PepelZvezda": spec(UNITS + "SkeletonsRus/Hazmat/VeterancyCamo/MI_SovHzVet_Backroom_PepelZvezda",
                                             ["SK_SovietBackroomHazmat"], *BACK, 188.0, 4.3, arm=13.0, lum=0.05, kind="general"),
    "M_RusCyborg": spec(UNITS + "Skeletons/RusCyborg/M_RusCyborg", ["SK_RusCyborg"], [17.7, -0.6, 149.5], [37.3, -1.9, 130.9], 172.8, 4.7,
                        kind="splice"),
    "M_RusDystopianGeneral": spec(UNITS + "Rus/DystopianGeneral/Full/Material/M_RusDystopianGeneral", ["SK_Rus_CortexOfficer"],
                                  UE4_L, UE4_E, 173.0, -2.3, kind="splice"),
    "M_Project24": spec(UNITS + "SkeletonsRus/Projekt24/Mat/M_Project24", ["SK_Rus_Project24"], [42.0, -2.0, 186.1], [64.0, -1.1, 153.7],
                        NONE, 0.0, arm=16.0, kind="splice"),
}
MESHES = {}
for _name, _spec in MATERIALS.items():
    for _mesh in _spec["meshes"]:
        MESHES.setdefault(_mesh, _spec)


def band(x, a, b):
    return (x > a) & (x < b)


def masks(name, p):
    import numpy as np  # not in Unreal's Python
    q = MESHES[name]
    a, b = np.array(q["shoulder"]), np.array(q["elbow"])
    ax = (b - a) / np.linalg.norm(b - a)
    m = np.c_[abs(p[:, 0]), p[:, 1:]] - a          # both arms mirror onto the left one
    t = m @ ax
    off = m - t[:, None] * ax                      # away from the arm's axis
    inward = -np.eye(3)[0] + ax[0] * ax            # towards the body, square to the arm
    inward /= np.linalg.norm(inward)
    d = np.linalg.norm(off, axis=1)
    arm = band(t, ARM_FROM, ARM_TO) & (d < q["arm"] + 2 - 2 * (off @ inward) / np.maximum(d, 1e-3))
    dy = p[:, 1] - q["head_y"]
    helmet = band(p[:, 2], q["rim"] + HELMET_FROM, q["rim"] + HELMET_TO) & (abs(dy) < SIDE * abs(p[:, 0])) \
        & (np.hypot(p[:, 0], dy) < HELMET_RADIUS)
    return arm, helmet
