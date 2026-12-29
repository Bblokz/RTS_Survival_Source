"""Dimensions and controls shared by the tile painter, CPU preview and UE graph."""

TILE_M = 4.0
SIZE = 2048
# UV0 = ((D-d)/(2*D), s/PER-vbase), rd_plan.py. Atlas D = concept half + EDGE.
TIERS = {"D_A": (16.8, 40.0, "Setts"), "M_A": (28.0, 40.0, "Setts"),
         "S_A": (9.0, 40.0, "Field")}
HEIGHT_BOTTOM_M = -0.084
HEIGHT_TOP_M = 0.048
ATLAS_MIP = 3
LUMA = (0.299, 0.587, 0.114)

# Metres from the atlas centreline. S_A includes the full painted runnel blend.
GUTTERS = {"D_A": (2.90, 3.50), "M_A": (7.45, 8.00), "S_A": (0.0, 0.32)}
GUTTER_FEATHER_M = 0.075
RAIL_CLEAR_M = 0.105
RAIL_FEATHER_M = 0.065
M_A_SETT_BED_M = 3.20
NORMAL_STRENGTH = 1.0
FAR_NORMAL_BOOST = 1.13
NEAR_MIP_FILTER = 1.15
FAR_MIP_FILTER = 1.60
TIER_SET = ("Setts", "Field")
