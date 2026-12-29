"""THE OWNER CHOSE B (26 December). A and C stay here only as a record.
The numbers of the light designs: today, A low sun, B violet dusk, C dead storm light. Used by light_shots.py (pictures) and later by the map build after the owner's choice.
Only differences to today are written down. mpc = factor on the smoke and fog colours (they are unlit), fires / lamps = factor on the existing lights."""
VIOLET = (1.0, 0.80, 1.18)

DESIGNS = {
    "today": {},
    "A": {
        "sun": {"intensity": 5.0, "color": (1.0, 0.86, 0.68), "pitch": -23.0, "yaw": -50.0, "angle": 0.5},
        "sky_light": {"intensity": 2.30, "color": (1.0, 0.75, 1.0)},
        "clouds": (3.0, 0.010, 0.50, 0.30),
        "pp": {"saturation": 0.90, "white_temp": 6600.0, "exposure": (0.90, 1.00), "contrast": 1.03, "vignette": 0.55},
        "sky": {"Horizon": (0.074, 0.065, 0.068, 2.0), "High": (0.022, 0.021, 0.029, 1), "Cloud": (1.2, 2.4, 0.50, 0), "SunSide": (-0.64, 0.77, 6, 0.03), "Glow": (0.10, 0.07, 0.035, 0.12), "Omen": (0.046, 0.035, 0.058, 0.40)},
        "haze": {"HazeColor": (0.048, 0.043, 0.050, 0.50), "HazeShape": (9500, 45000, 5, 0), "SunHaze": (0.10, 0.075, 0.05, 0.6), "SunSide": (-0.64, 0.77, 0, 0), "LowColor": (0.058, 0.046, 0.070, 0.30), "LowShape": (-480, 140, 0.30, 0),
                 "NestColor": (0.060, 0.042, 0.080, 0.12), "NestShape": (1200, 4.0, 0, 0),
                 "GlowColor": (0.23, 0.07, 0.62, 0.08), "GlowShape": (1500, 1.8, 0, 0)},
        "mpc": (0.55, 0.55, 0.45), "fires": 1.2, "lamps": 1.1,
        "omen_lights": {"intensity": 6.0, "radius": 1500.0, "color": (0.30, 0.11, 1.0)}},
    "B": {
        "sun": {"intensity": 3.8, "color": (1.0, 0.58, 0.29), "pitch": -12.0, "yaw": 108.0, "angle": 3.0},
        "sky_light": {"intensity": 3.40, "color": (1.0, 0.62, 0.68)},
        "clouds": (2.0, 0.008, 0.46, 0.50),
        "pp": {"saturation": 0.92, "white_temp": 6500.0, "exposure": (0.90, 1.00), "contrast": 1.03, "vignette": 0.55},
        "sky": {"Horizon": (0.050, 0.044, 0.053, 2.4), "High": (0.019, 0.018, 0.026, 1), "Cloud": (1.0, 2.4, 0.50, 0), "SunSide": (0.31, -0.95, 9, 0.0), "Glow": (0.62, 0.28, 0.055, 0.05), "Omen": (0.034, 0.024, 0.048, 0.70)},
        "haze": {"HazeColor": (0.036, 0.031, 0.041, 0.80), "HazeShape": (9500, 26000, 4, 0), "SunHaze": (0.16, 0.080, 0.030, 0.75), "SunSide": (0.31, -0.95, 0, 0), "LowColor": (0.044, 0.036, 0.053, 0.35), "LowShape": (-480, 160, 0.32, 0),
                 "TowerColor": (0.030, 0.021, 0.041, 0.35), "TowerShape": (12000, 1.8, 0, 0), "NestColor": (0.042, 0.029, 0.058, 0.10), "NestShape": (2400, 3.0, 0, 0),
                 "GlowColor": (0.23, 0.07, 0.62, 0.10), "GlowShape": (1500, 1.8, 0, 0)},
        "mpc": (0.40, 0.42, 0.36), "fires": 1.6, "lamps": 1.0,
        "omen_lights": {"intensity": 7.0, "radius": 1500.0, "color": (0.30, 0.11, 1.0)}},
    "C": {
        "sun": {"intensity": 2.7, "color": (0.80, 0.83, 1.0), "pitch": -56.0, "yaw": -120.0, "angle": 6.0},
        "sky_light": {"intensity": 1.20, "color": (0.97, 0.76, 1.0)},
        "clouds": (2.2, 0.014, 0.52, 0.45),
        "pp": {"saturation": 0.84, "white_temp": 6300.0, "exposure": (0.90, 1.00), "contrast": 1.04, "vignette": 0.6},
        "sky": {"Horizon": (0.044, 0.041, 0.055, 1.8), "High": (0.0128, 0.0116, 0.0180, 1), "Cloud": (1.5, 3.0, 0.62, 0), "SunSide": (1, 0, 6, 0.03), "Glow": (0, 0, 0, 0.1), "Omen": (0.034, 0.025, 0.046, 0.5)},
        "haze": {"HazeColor": (0.025, 0.0225, 0.031, 0.75), "HazeShape": (9500, 32000, 5, 0), "LowColor": (0.028, 0.025, 0.036, 0.25), "LowShape": (-480, 140, 0.30, 0),
                 "GlowColor": (0.23, 0.07, 0.62, 0.14), "GlowShape": (1500, 1.8, 0, 0)},
        "mpc": (0.32, 0.55, 0.28), "fires": 2.6, "lamps": 2.2,
        "omen_lights": {"intensity": 10.0, "radius": 1500.0, "color": (0.30, 0.11, 1.0)}},
}
OMEN_PLACES = [(-9000, -10300, -260), (16200, -2700, -100), (-16200, 1600, -280)]

G = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
P4, TIGER, P38, PANTHER = G + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H", G + "Ger_Heavy/Tiger/Ger_Vehicle_TigerE", G + "Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T", G + "Ger_Heavy/PantherG/Ger_Vehicle_PantherG"
MAUSER = "/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser"
# class, x, y, ground z, yaw, half width that must be free
UNITS = [(TIGER, -13900, 19100, 0, -80, 300), (P4, -13150, 19700, 0, -95, 260), (P38, -13450, 17500, 0, -70, 220), (MAUSER, -14300, 20000, 0, -90, 160), (MAUSER, -13650, 18350, 0, -90, 160),
         (P4, 13200, 600, 600, -60, 260), (PANTHER, 14700, -700, 510, -40, 300), (TIGER, 17200, -600, 430, -110, 300), (P38, 15200, -1500, 400, -10, 220),
         (MAUSER, 15000, 9000, 600, -90, 200)]
# camera x, y, z, pitch, yaw
VIEWS = {"1_street": (-13800, 21624, 4200, -58, -90), "2_arc": (16300, 3500, 4700, -52, -90), "3_tower": (1300, 9600, 3600, -9, -103), "4_nest": (16000, 1050, 3900, -52, -90), "5_low": (-13350, 23700, 330, -2, -72)}
ORDER = ["2_arc", "1_street", "5_low", "3_tower", "4_nest"]
SMALL = ["1_street", "4_nest"]                                      # also at a true 1280 x 720
NEST_TANKS = [6, 7, 8]                                              # these of UNITS wait behind the Arc and are put at the nest 2 s before the picture, or the growth has eaten them by then
WAIT_AT = [(13500, 7600, 600), (14300, 7800, 608), (13300, 12800, 24)]        # x, y, ground z
NEST_MEN = 9                                                        # this squad stands beside the tanks in the nest picture
MEN_AT = [(15350, -500), (15560, -420), (15450, -720), (15680, -650), (15230, -750), (15800, -480)]
