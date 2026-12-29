"""The cells of T_VEL_LIV_Atlas (4 x 4) and the named parts inside some of them; read by textures.py and by the mesh generator."""
CELLS = ["iron", "steel", "boards", "newboards",
         "felt", "canvas", "tarp", "timber",
         "slate", "enamel", "leather", "strips",
         "shutter", "skins", "lights", "cards"]
# parts of a cell: name -> (cell, x0, y0, x1, y1) in shares of the cell
SUB = {"rope": ("strips", 0, 0, .25, 1), "chain": ("strips", .25, 0, .5, 1), "wire": ("strips", .5, 0, .75, 1), "belt": ("strips", .75, 0, 1, 1),
       "owl": ("skins", 0, 0, .5, .5), "bat": ("skins", .5, 0, 1, .5), "moth": ("skins", 0, .5, .5, 1), "straw": ("skins", .5, .5, 1, 1),
       "lens": ("lights", 0, 0, .5, .5), "hot": ("lights", .5, 0, 1, .5), "coal": ("lights", 0, .5, .5, 1), "bulb": ("lights", .5, .5, 1, 1),
       "leaf": ("cards", 0, 0, .5, .5), "fluff": ("cards", .5, 0, 1, .5), "ash": ("cards", 0, .5, .5, 1), "stone": ("cards", .5, .5, 1, 1),
       "leather": ("leather", 0, 0, 1, .5), "silk": ("leather", 0, .5, .5, 1), "foil": ("leather", .5, .5, 1, 1),
       "shade": ("enamel", 0, 0, 1, .46), "white": ("enamel", 0, .54, 1, 1)}
# T_VEL_LIV_Light (512): soft shapes for everything that only adds light
LIGHTS = {"flame": (0, 0, .5, .5), "star": (.5, 0, 1, .5), "beam": (0, .5, .5, 1), "spark": (.5, .5, 1, 1)}
