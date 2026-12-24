"""The decals and the meshes without a Blueprint for DA_WorldBuilderCatalog. wb_catalog_build.py adds them; audit() here
only reads and works before the C++ side is built.

IDs are part of saved maps. Keep them stable even when renaming a label or moving an asset. What was left out and why is
in LEFT_OUT; every deferred decal of the project must be in one of the two.
"""
G = "/Game/"
RTS = G + "RTS_Survival/"
ENV = RTS + "Blueprints/Environment/"
DEC = RTS + "Materials/Decals/"
CRATER = G + "Crater_Decals/Decals/"
SCANS = G + "Megascans/Decals/"
BERLIN = ENV + "Berlin/"
ORE = ENV + "OreMountains/"
GREEN = ENV + "Greenhouse/"
ZONE = RTS + "Meshes/Industrial/Zone/Materials/Decals/MI_Decals_"
RADIXITE = RTS + "Blueprints/Resources/Crystals/RadixiteDecals/MI_RTS_Decal_"
WAR = RTS + "Blueprints/Resources/Crystals/RadixiteDecals/"
TARGETS = RTS + "Materials/AimMaterials/TargetAreas/"
SURVIVAL = RTS + "SurvivalMode/Maps/Materials/"

# How far a decal reaches up and down for the ground, from its longest side: enough for bumps, little on walls.
DEPTH_SHARE = 0.3
MIN_DEPTH_CM = 80.0
MAX_DEPTH_CM = 400.0
WHITE = (1.0, 1.0, 1.0, 1.0)


def _cell(cell):
    """The decal colour that picks one of the 16 pictures of a sheet: R the picture, G its shade, A how strong."""
    return ((cell + 0.5) / 16.0, 0.5, 0.0, 1.0)


# (id, label, category, material, width cm, height cm, flags, colour). Flags: s scatter brush, u drawn for walls and
# upside down on the ground without help. The top of the picture points forward.
DECALS = []


def _add(name, label, category, path, width, height=None, flags="", colour=WHITE):
    DECALS.append(("decal_" + name, label, category, path, float(width), float(height or width), flags, colour))


def _row(name, label, category, path, numbers, width, height=None, flags=""):
    """Numbered pictures of one kind. path holds {:02d} or {} for the number."""
    for number in numbers:
        _add(f"{name}_{number}", f"{label} {number}", category, path.format(number), width, height, flags)


def _add_craters():
    kind = "DECALS_CRATERS"
    dirt = DEC + "CraterDirt/MI_Decal_Crater_Dirt_{:02d}"
    _row("crater_dirt", "Dirt crater", kind, dirt, range(1, 7), 600)
    _row("crater_sand", "Sand crater", kind, dirt + "_Sandy", range(1, 7), 600)
    _add("crater_sand_rock", "Sand crater with rocks", kind, DEC + "CraterDirt/MI_Decal_Crater_Dirt_04_SandyRock", 600)
    _row("crater_dirt_water", "Flooded dirt crater", kind, dirt + "_Water", range(1, 7), 600)
    _row("crater_tan", "Tan crater", kind, SURVIVAL + "MI_Kessel_Crater_{:02d}", range(1, 7), 600)
    bricks = CRATER + "Concrete_Bricks/MI_Decal_Crater_Bricks_{:02d}"
    _row("crater_bricks", "Crater in bricks", kind, bricks, (2, 3, 5), 600)
    _row("crater_bricks_water", "Flooded crater in bricks", kind, bricks + "_Water", range(1, 7), 600)
    _add("crater_concrete", "Crater in concrete", kind, CRATER + "Concrete/MI_Decal_Crater_Concrete_03", 600)
    burnt = CRATER + "Scorched/MI_Decal_Crater_Scorched_Dirt_{:02d}"
    _row("crater_burnt", "Burnt crater", kind, burnt, range(1, 6), 700)
    _row("crater_burnt_water", "Flooded burnt crater", kind, burnt + "_Water", (1, 4, 5), 700)
    _add("crater_rocket_pit", "Rocket crater pit", kind, TARGETS + "MI_V2RocketCraterPit", 1200)
    shells = DEC + "LandscapeImpacts/MI_LandscapeImpactDecal"
    sizes = ((20, 40), (37, 76), (50, 110), (75, 240), (88, 330), (112, 450), (150, 600), (240, 850))
    for band, (calibre, size) in enumerate(sizes):
        for variant in range(2):
            _add(f"shell_{calibre}_{variant + 1}", f"Shell hit {calibre} mm {variant + 1}", kind, shells, size,
                 colour=_cell(band * 2 + variant))
    bombs = DEC + "LandscapeImpacts/MI_BombImpactDecal"
    shapes = ("round", "lopsided", "double", "broken rim")
    for band, (size_name, size) in enumerate((("Small", 900), ("Medium", 1200), ("Large", 1600), ("Huge", 2200))):
        for variant, shape in enumerate(shapes):
            _add(f"bomb_{size_name.lower()}_{variant + 1}", f"{size_name} bomb crater, {shape}", kind, bombs, size,
                 colour=_cell(band * 4 + variant))


def _add_fire():
    kind = "DECALS_FIRE"
    embers = DEC + "Embers/MI_Decal_Crater_Embers_{:02d}"
    _row("embers_crater", "Glowing crater", kind, embers, range(1, 6), 600)
    _row("embers", "Scattered embers", kind, DEC + "Embers/MI_Decal_Crater_Embers_Scattered_{:02d}", range(1, 7), 500, flags="s")
    _row("scorch", "Scorch mark", kind, RADIXITE + "Scorch_{:02d}", (1, 2), 600, flags="s")
    _row("scorch", "Scorch mark", kind, CRATER + "Scorched/MI_Decal_Scorch_{:02d}", (3, 4), 600, flags="s")
    _add("scorch_5", "Scorch mark 5", kind, CRATER + "Scorched/MI_Decal_Scorch_04_b", 600, flags="s")
    _row("burnt_scatter", "Burnt scatter", kind, RADIXITE + "Crater_Scorched_Scatter_{:02d}", (1, 2), 600, flags="s")
    _row("burnt_scatter", "Burnt scatter", kind, CRATER + "Scorched/MI_Decal_Crater_Scorched_Scatter_{:02d}", (3, 4, 5), 600,
         flags="s")
    _row("burnt_debris", "Burnt debris", kind, CRATER + "Scorched/MI_Decal_Scorched_Dirt_Debris_{:02d}", (1, 2, 3), 500,
         flags="s")
    cliff = ORE + "CliffKit/Decals/MI_OreCliffDecal_"
    _add("soot_fallout", "Soot fallout", kind, cliff + "SootFallout", 700)
    _add("soot_curtain", "Soot streaks", kind, cliff + "SootCurtain", 400, 800)
    _add("blast_fan", "Blast fan", kind, cliff + "BlastFan", 1000, 500)
    ruin = BERLIN + "ReichstagRuin/Decals/MI_RT_RuinDecal_Paint"
    for cell, name, label, size in ((0, "narrow", "Soot plume, narrow", 500), (1, "wide", "Soot plume, wide", 600),
                                    (2, "burst", "Soot burst", 450), (3, "haze", "Soot haze", 600)):
        _add("soot_" + name, label, kind, ruin, size, flags="u", colour=_cell(cell))


def _add_rubble():
    kind = "DECALS_RUBBLE"
    rubble = (
        ("00_BrickSpillFan", "Spilled bricks"), ("01_BrickHeapSpread", "Spread brick heap"),
        ("02_MasonryStrip", "Strip of masonry"), ("03_CornerPile", "Rubble in a corner"), ("04_PlasterDust", "Plaster dust"),
        ("05_ConcreteRebar", "Concrete and steel bars"), ("06_RoofTiles", "Roof tiles"), ("07_SlateShards", "Slate shards"),
        ("08_CharredTimber", "Charred timber"), ("09_AshSoot", "Ash and soot"), ("10_GlassShards", "Glass shards"),
        ("11_SettsTornUp", "Torn up cobbles"), ("12_PavingSlabs", "Broken paving slabs"), ("13_SteelScrap", "Steel scrap"),
        ("14_SandstoneBlocks", "Sandstone blocks"), ("15_GritSpill", "Spilled grit"))
    for asset, label in rubble:
        _add("rubble_" + asset[:2], label, kind, BERLIN + "RubbleDecals/MI_BerlinRubbleDecal_" + asset, 400, flags="s")
    concrete = DEC + "Concrete/MI_RTS_Decal_Concrete_Debris_{:02d}"
    _row("concrete_debris", "Concrete debris", kind, concrete, (1, 2, 3, 5), 500, flags="s")
    _add("concrete_debris_4", "Concrete debris 4", kind, CRATER + "Concrete/MI_Decal_Concrete_Debris_04", 500, flags="s")
    _row("concrete_debris_sand", "Sandy concrete debris", kind, concrete + "_Sandy", (1, 2, 3, 5), 500, flags="s")
    _row("concrete_scatter", "Scattered concrete", kind, CRATER + "Concrete/MI_Decal_Concrete_Scatter_{:02d}", (1, 2), 500, flags="s")
    _add("concrete_scatter_3", "Scattered concrete 3", kind, DEC + "Concrete/MI_RTS_Decal_Concrete_Scatter_03", 500, flags="s")
    _add("bricks_area", "Field of bricks", kind, CRATER + "Concrete_Bricks/MI_Decal_Bricks_Area_01", 600, flags="s")
    _row("bricks_debris", "Brick debris", kind, CRATER + "Concrete_Bricks/MI_Decal_Crater_Bricks_Debris_{:02d}", (1, 2), 500, flags="s")
    _row("dirt_debris", "Clods and stones", kind, RADIXITE + "Dirt_Debris_{:02d}", (1, 2, 3), 500, flags="s")
    _row("dirt_scatter", "Scattered dirt", kind, CRATER + "Dirt/MI_Decal_Dirt_Scatter_{:02d}", (1, 2, 3), 500, flags="s")
    _add("dirt_scatter_4", "Scattered dirt 4", kind, RADIXITE + "Dirt_Scatter_04", 500, flags="s")
    stones = RTS + "FactionSelection/AbilityPreview/MI_AP_Decal_"
    _row("stones_orange", "Orange stones", kind, stones + "OrangeStones_{:02d}", (1, 2), 500, flags="s")
    _row("stones_red", "Red stones", kind, stones + "RedStones_{:02d}", (1, 2), 500, flags="s")
    cliff = (("BlockPair", "Two cliff blocks", 1), ("ChipScatter", "Stone chips", 1), ("FallenBlock", "Fallen cliff block", 1),
             ("FineGravel", "Fine gravel", 1), ("HalfBuriedSlab", "Half buried slab", 1), ("LipFragments", "Cliff fragments", 1),
             ("RubbleStrip", "Strip of cliff stones", 1), ("ScreeFan", "Fan of scree", 2))
    for asset, label, tall in cliff:
        _add("cliff_" + asset.lower(), label, kind, ORE + "CliffKit/Decals/CliffStones/MI_CliffStoneDecal_" + asset, 500, 500 * tall,
             flags="s")
    glass = (("00_HexPaneShatter", "Shattered pane"), ("01_HexPaneBroken", "Broken pane"), ("02_HoneycombPrint", "Honeycomb panes"),
             ("03_HexShardField", "Field of glass shards"), ("04_CrumbFan", "Fan of glass crumbs"), ("05_GlassDust", "Glass dust"),
             ("06_TwinHex", "Two broken panes"), ("07_SmallTiles", "Small broken panes"))
    for asset, label in glass:
        _add("glass_" + asset[:2], label, kind, GREEN + "Decals/MI_GH_GlassDecal_" + asset, 400, flags="s")
    pieces = ("wardrobe", "iron bed", "kitchen table", "chair", "armchair", "sofa", "bathtub", "tiled stove", "piano",
              "chest of drawers", "bookshelf", "kitchen dresser", "desk", "washstand", "clock", "radiator")
    for cell, piece in enumerate(pieces):
        _add("furniture_" + piece.replace(" ", "_"), f"Remains of a {piece}".replace("a iron", "an iron").replace("a armchair", "an armchair"),
             kind, BERLIN + "Furniture/Materials/MI_BerlinFurnitureDebris_Decal", 350, flags="s", colour=_cell(cell))
    _add("arid_debris", "Dry twigs and debris", kind, SCANS + "Arid_Debris_vbzebfrh/MI_Arid_Debris_vbzebfrh_2K", 300, flags="s")
    _add("gravel", "Gravel", kind, SCANS + "Gravel_vcedbbxh/MI_Gravel_vcedbbxh_1K", 300, flags="s")
    _add("bones_1", "Scattered bones 1", kind, SCANS + "Scattered_Bones_uk1cdj1h/MI_Scattered_Bones_uk1cdj1h_8K", 200, flags="s")
    _add("bones_2", "Scattered bones 2", kind, SCANS + "Scattered_Bones_uk1ceb1h/MI_Scattered_Bones_uk1ceb1h_4K", 200, flags="s")
    _add("bird", "Dead bird", kind, SCANS + "Bird_Carcass_slxomyd/MI_Bird_Carcass_slxomyd_4K", 80, flags="s")
    _add("ramp_spill", "Spilled earth", kind, SURVIVAL + "M_SM_RampSpill", 800)


def _add_ground():
    kind = "DECALS_GROUND"
    dirt = DEC + "DirtTracks/MI_Decal_"
    _row("dirt", "Dirt patch", kind, dirt + "Dirt_{:02d}", range(1, 5), 600, flags="s")
    _row("footprints", "Footprints", kind, dirt + "Dirt_Prints_{:02d}", range(1, 4), 500, flags="s")
    _row("tracks", "Vehicle tracks", kind, dirt + "Dirt_Tracks_{:02d}", range(1, 6), 800)
    _row("tracks_sand", "Vehicle tracks in sand", kind, dirt + "Dirt_TracksSandy_{:02d}", range(1, 5), 800)
    _row("tracks_large", "Large vehicle tracks", kind, dirt + "Dirt_Tracks_Large_{:02d}", range(1, 5), 1200)
    _row("tracks_prints", "Tracks and footprints", kind, dirt + "Dirt_Tracks_Prints_{:02d}", range(1, 6), 800)
    _row("track_single", "Single track", kind, dirt + "Dirt_Tracks_Single_{:02d}", (1, 2), 400, 800)
    _row("bank", "Bank of earth", kind, dirt + "Bank_{:02d}", range(1, 4), 800)
    _row("erosion", "Washed out channel", kind, dirt + "Erosion_Channel_{:02d}", range(1, 6), 800)
    path = ENV + "Splines/GroundPath/Decals/MI_PathDecal_"
    _add("path_dust", "Spilled dust", kind, path + "DustSpill", 600, flags="s")
    _add("path_mud", "Churned mud", kind, path + "MudChurn", 600, flags="s")
    _add("path_junction", "Junction of ruts", kind, path + "RutJunction", 800)
    _add("path_fade", "Fading ruts", kind, path + "RutFade", 400, 800)
    _add("path_widening", "Footpath to track", kind, path + "FootpathToTwoTrack", 400, 800)
    for index, scan in enumerate(("vlmqafzv/MI_Mud_Splash_vlmqafzv_1K", "vlmqaiov/MI_Mud_Splash_vlmqaiov_2K",
                                  "vlpgeddv/MI_Mud_Splash_vlpgeddv_2K", "vlpgeduv/MI_Mud_Splash_vlpgeduv_2K"), 1):
        _add(f"mud_splash_{index}", f"Mud splash {index}", kind, SCANS + "Mud_Splash_" + scan, 200, flags="s")
    _add("puddle", "Puddle", kind, G + "NordicHarbour/Materials/Puddles/M_Puddle_Inst", 500, flags="s")
    _add("puddle_dark", "Dark puddle", kind, BERLIN + "Dom/Ambient/MI_DOM_Puddle", 500, flags="s")
    _add("wet_patch", "Wet patch", kind, G + "Underground/Materials/Master/M_Decal_WetPatch", 400, flags="s")
    _add("grime", "Grime", kind, G + "Underground/Materials/Decals/Mi_Grunge_Floor_B", 500, flags="s")
    _add("salt_pan", "Salt crust", kind, SURVIVAL + "M_SM_SaltPanDecal", 1500)
    _add("desert_patch", "Patch of desert ground", kind, G + "Brushify/Maps/DesertMountains/MaterialOverrides/MI_NormalBlend_DesertMountains",
         1000)


def _add_floors():
    kind = "DECALS_FLOORS"
    foot = DEC + "Footprint/MI_RTS_FootprintDecal_"
    for asset, label in (("A0_FoundationSlab", "Foundation slab"), ("A1_KerbStrip", "Kerb strip"), ("A2_KerbCorner", "Kerb corner"),
                         ("A3_PavedYard", "Paved yard"), ("B0_WallBaseSoot", "Sooty wall base"),
                         ("B1_FloorPlanTrace", "Traces of rooms"), ("B2_BrokenBurntSlab", "Burnt broken slab"),
                         ("B3_GritApron", "Apron of grit")):
        _add("floor_" + asset[:2].lower(), label, kind, foot + asset, 1000)
    # The paving reads its width from the red channel, in units of 10 m; the box is 36 cm wider.
    _add("paving_wide", "Wide hexagon paving", kind, GREEN + "Decals/MI_GH_PathDecal_Aisle", 2000, 1036)
    _add("paving_narrow", "Narrow hexagon paving", kind, GREEN + "Decals/MI_GH_PathDecal_Foot", 1200, 396, colour=(0.36, 1.0, 1.0, 1.0))
    _row("crack", "Crack", kind, DEC + "Concrete/MI_RTS_Decal_Crack{}", range(1, 7), 300, flags="s")
    _add("crack_7", "Crack 7", kind, G + "ApocalypticCity/Decals/Decal_Cracked_M_inst", 400, flags="s")
    _add("crack_asphalt", "Crack in asphalt", kind, SCANS + "Asphalt_Crack_rmoqcqp2/MI_Asphalt_Crack_rmoqcqp2_1K", 300, flags="s")
    _add("crack_asphalt_patch", "Cracked asphalt patch", kind, SCANS + "Asphalt_Crack_Patch_sfxmang/MI_Asphalt_Crack_Patch_sfxmang_2K", 300,
         flags="s")
    _add("road_damage", "Damaged road", kind, SCANS + "Road_Damage_sfkmasg/MI_Road_Damage_sfkmasg_2K", 400, flags="s")
    for index, scan in enumerate(("ui5idbzcw", "ujbmedgn", "ukfoedrcw"), 1):
        _add(f"manhole_{index}", f"Manhole cover {index}", kind, DEC + f"Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_{scan}_1K", 110)
    for index, scan in enumerate(("Metal_Utility_Cover_uiukdigg", "Rusty_Metal_Utility_Cover_uhbnbh1n",
                                  "Rusty_Metal_Utility_Cover_uirlehpn"), 1):
        _add(f"utility_cover_{index}", f"Utility cover {index}", kind, DEC + f"Covers/RectUtility/MI_RTS_Decal_{scan}_1K", 130)
    beds = (("00_PotRows", "Rows of pots"), ("01_PotsFallen", "Fallen pots"), ("02_SoilHeap", "Spilled soil"),
            ("03_BarrowTrail", "Wheelbarrow trail"), ("04_ShardField", "Pot shards"), ("05_SackRows", "Rows of sacks"),
            ("06_PalletRows", "Rows of pallets"), ("07_StrawSpill", "Spilled straw"), ("08_FernBeds", "Beds of ferns"),
            ("09_BedRows", "Rows of beds"), ("10_BedHex", "Hexagon bed"), ("11_BedBorder", "Bed with a border"),
            ("12_BedHexPlain", "Plain hexagon bed"))
    for asset, label in beds:
        _add("garden_" + asset[:2], label, kind, GREEN + "Decals/MI_GH_TradeDecal_" + asset, 400)


def _add_stains():
    kind = "DECALS_STAINS"
    cliff = ORE + "CliffKit/Decals/MI_OreCliffDecal_"
    for asset, label, width, height in (
            ("DampPatch", "Damp patch", 500, 500), ("LichenCrust", "Lichen", 500, 500), ("OreFines", "Ore dust", 500, 500),
            ("RockFlourFan", "Fan of rock flour", 600, 600), ("RustField", "Rusty ground", 400, 800), ("RustWash", "Rust streaks", 400, 800),
            ("CalciteCurtain", "Chalk streaks", 400, 800), ("SeepCurtain_A", "Seepage 1", 400, 800),
            ("SeepCurtain_B", "Seepage 2", 600, 600), ("HalfCasts", "Drill marks", 300, 600), ("LeachBand", "Bleached band", 1200, 300),
            ("WeatherBand", "Weathered band", 1200, 300)):
        _add("stain_" + asset.lower(), label, kind, cliff + asset, width, height)
    ruin = BERLIN + "ReichstagRuin/Decals/MI_RT_RuinDecal_Paint"
    for cell, name, label, size in (
            (4, "shell_hole", "Shell hole in a wall", 300), (5, "graze", "Grazing shell hit", 300), (6, "bullet_holes", "Bullet holes", 300),
            (7, "burst", "Burst of bullet holes", 300), (8, "water_streaks", "Water streaks", 400), (9, "rust_drips", "Rust drips", 300),
            (10, "bare_bricks", "Bare bricks", 300)):
        _add("wall_" + name, label, kind, ruin, size, flags="u", colour=_cell(cell))
    _add("blood", "Blood", kind, RTS + "SpecialEffects/VehicleCrush/M_CrushBloodDecal", 200, flags="s")


def _add_markings():
    kind = "DECALS_MARKINGS"
    # Sizes follow the shapes of the pictures.
    for number, name, label, width, height in (
            ("01", "runway", "Runway marking", 700, 1000), ("02", "red_curve", "Red dashed curve", 600, 1000),
            ("03", "hazard_strip", "Red and yellow strip", 110, 500), ("04", "white_dashes", "White dashed line", 2560, 40),
            ("05", "chequer_strip", "Black and white strip", 110, 500), ("06", "h08", "Number H08", 360, 200),
            ("07", "hatched_box", "Hatched box", 325, 600), ("08", "hazard_line_long", "Long hazard line", 2540, 40),
            ("09", "chequer_arrow", "Chequered arrow", 275, 300), ("10", "disc", "Black and white disc", 300, 300),
            ("11", "bay", "Bay marking", 420, 500), ("12", "j10", "Number J10", 340, 200), ("13", "g07", "Number G07", 340, 200),
            ("14", "red_corner", "Red corner line", 680, 1000), ("15", "bay_narrow", "Narrow bay marking", 345, 1000),
            ("16", "red_dashes", "Red dashed line", 20, 1860), ("16_01", "red_dashes_short", "Short red dashed line", 20, 670),
            ("16_02", "red_dashes_medium", "Medium red dashed line", 20, 930), ("17", "chevrons", "Chevrons", 144, 600),
            ("18", "a01", "Number A01", 380, 200), ("19", "c03", "Number C03", 400, 200), ("20", "09", "Number 09", 284, 200),
            ("21", "hazard_line", "Hazard line", 670, 40)):
        _add("mark_" + name, label, kind, ZONE + number, width, height)
    airport = G + "MilitaryAirport/Materials/Decals/MI_TurnDecal_"
    _row("mark_turn", "White turning line", kind, airport + "{}", (1, 2), 1000)
    _add("mark_stop_line", "White corner line", kind, G + "NordicHarbour/Materials/StreetLines/M_DecalStopLine", 600)
    _add("mark_arrow", "Painted arrow", kind, G + "Underground/Materials/Decals/Mi_Arrow_Decal", 300)
    _add("mark_yellow_line", "Yellow road line", kind, SCANS + "Yellow_Road_Line_sfrqw3g/MI_Yellow_Road_Line_sfrqw3g_1K", 300)
    for word, scan in (("One", "ukpocglfw"), ("Two", "ukpodcofw"), ("Three", "ukpodeifw"), ("Four", "ukppai3fw"), ("Five", "ukppdj2fw")):
        _add("mark_" + word.lower(), "Painted number " + word.lower(), kind, SCANS + f"Painted_{word}_{scan}/MI_Painted_{word}_{scan}_1K", 200)
    rooms = ("Schauhaus", "Topfhalle", "Versand", "Anzucht", "Farnschlucht", "Labor", "Orchideen", "Kesselhaus")
    for index, room in enumerate(rooms):
        _add("mark_" + room.lower(), f'Lettering "{room}"', kind, GREEN + f"Decals/MI_GH_FloorMark_{index:02d}_{room}", 1200, 150)
    soviet = RTS + "Blueprints/Buildings/BuildingExpansions/RusBuildings/FactoryA2/Marks/MI_RusFactoryMark_"
    _add("mark_guards", "Guards badge", kind, soviet + "GuardsBadge", 400)
    _add("mark_hammer_sickle", "Hammer and sickle", kind, soviet + "HammerSickle", 400)
    _add("mark_star", "Red star", kind, soviet + "Star15", 400)
    _add("mark_victory_stripes", "Victory stripes", kind, soviet + "VictoryStripes", 700, 200)
    oder = ENV + "OderWarthe/Clues/Decals/MI_OWClueDecal_"
    for asset, label, width, height in (
            ("Crate", "Crate stencil", 200, 100), ("Grain", "Grain sign", 400, 200), ("NoWater", "No water sign", 400, 200),
            ("Notice", "Paper notice", 60, 80), ("Quarantine", "Quarantine sign", 400, 200), ("RoofX", "Painted cross", 500, 500),
            ("Station", "Station sign", 600, 300), ("WagonNo", "Wagon number", 200, 100), ("WaterWarn", "Water warning", 400, 200)):
        _add("sign_" + asset.lower(), label, kind, oder + asset, width, height)
    cliff = ORE + "CliffKit/Decals/MI_OreCliffDecal_Mark_"
    _add("sign_strosse", "Mine level sign", kind, cliff + "Strosse", 400, 200)
    _add("sign_blasting", "Blasting danger, German", kind, cliff + "Warning_A", 400, 200)
    _add("sign_danger", "Danger, Russian", kind, cliff + "Warning_B", 400, 200)
    _add("sign_tally", "Tally marks", kind, ORE + "ClueSpots/MI_OreClueDecal_Tally", 200)
    _add("sign_shelter_words", "Words of the miners", kind, ORE + "ClueSpots/MI_OreClueDecal_Words", 400, 200)
    walls = BERLIN + "ReichstagRuin/Decals/"
    _add("sign_inscription", "Reichstag inscription", kind, walls + "MI_RT_Inscription", 1600, 200, flags="u", colour=_cell(0))
    for cell, name, label in ((11, "no_mines", "Chalk: no mines"), (12, "made_it", "Chalk: we made it"),
                              (13, "stalingrad_berlin", "Stalingrad to Berlin"), (14, "headquarters", "Soviet headquarters"),
                              (15, "air_raid", "Air raid shelter arrow")):
        _add("sign_" + name, label, kind, walls + "MI_RT_RuinDecal_Paint", 300, flags="u", colour=_cell(cell))


def _add_special():
    kind = "DECALS_SPECIAL"
    glow = DEC + "Radixite/"
    for index, asset in enumerate(("MI_Decal_Crater_RadixiteDiffuse", "MI_Decal_Crater_RadixiteDiffuse2", "MI_Decal_Crater_RadixiteDiffuse3"), 1):
        _add(f"radixite_crater_{index}", f"Radixite crater {index}", kind, glow + asset, 600)
    _add("radixite_scatter_1", "Scattered Radixite 1", kind, glow + "MI_RTS_Decal_Crater_Scorched_Radixite_Scatter", 600, flags="s")
    _add("radixite_scatter_2", "Scattered Radixite 2", kind, glow + "MI_RTS_Decal_Crater_Scorched_Radixite_Scatter_2", 600, flags="s")
    _add("radixite_scorch_1", "Radixite scorch 1", kind, glow + "MI_RTS_Scorch_Radixite", 600, flags="s")
    _add("radixite_scorch_2", "Radixite scorch 2", kind, glow + "MI_RTS_Decal_Scorch_Radxitie2", 600, flags="s")
    _row("radixite_crack", "Radixite crack", kind, DEC + "RadixiteCracks/MI_RTS_Decal_RadixiteCrack{}", (1, 3, 4, 5, 6), 400, flags="s")
    _add("radixite_vein", "Radixite seam", kind, ORE + "CliffKit/Decals/MI_OreCliffDecal_Radixite", 400, 800)
    for asset, label in (("Siedetopf", "Radixite glaze, round"), ("Spaltquelle", "Radixite glaze, long"),
                         ("Trichterkette", "Radixite glaze, chain")):
        _add("radixite_glaze_" + asset.lower(), label, kind, ENV + "RadixitePools/Materials/MI_RadixitePool_Decal_" + asset, 4800)
    _add("nuke_scar", "Radixite bomb scar", kind, TARGETS + "M_RadixiteNukeScar", 4000)
    _add("frost", "Frost", kind, BERLIN + "GroundZeroCrystal/M_GH_FrostDecal", 1900)
    _add("light_cold", "Cold pool of light", kind,
         RTS + "Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_LampPoolDecal", 400)
    _add("light_warm", "Warm pool of light", kind, RTS + "Blueprints/Buildings/BuildingExpansions/RusBuildings/Tent/AITraining/MI_RusTent_LightPool", 400)


for _fill in (_add_craters, _add_fire, _add_rubble, _add_ground, _add_floors, _add_stains, _add_markings, _add_special):
    _fill()

# (reason, start of the package names). Checked against all decals of the project by left_out_reason().
LEFT_OUT = (
    ("selection ring, move marker or radius: drawn by the game for its own controls",
     (RTS + "Materials/Selection/", RTS + "Materials/RadiusMaterials/", RTS + "Blueprints/Buildings/ConstructionPreview/BuildRadius/",
      RTS + "Blueprints/Squads/TeamWeapons/Materials/MI_TeamWeapon_AbandonedRing", ENV + "CaptureObjects/")),
    ("takes its shape from code while the game runs; invisible or wrong without it",
     (RTS + "Blueprints/GlobalAbilitySystem/Sonnengewehr/M_SonnengewehrScorch", TARGETS + "M_FreezeStrikeIcedGround",
      RTS + "SurvivalMode/Data/SovietBases/Pads/")),
    ("demo of a smoke pack, not a ground decal", (RTS + "SpecialEffects/Smoke/SmokeVol1/DemoRoom/",)),
    ("parent material with placeholder pictures; its instances are offered",
     (G + "IndustrialZone_Buildings/Resources/MasterMaterials/M_Decals", G + "MSPresets/M_MS_Decal_Material/", WAR + "Parent/",
      RTS + "Blueprints/Buildings/BuildingExpansions/RusBuildings/FactoryA2/Marks/M_RusFactoryMark",
      BERLIN + "Furniture/Materials/M_BerlinFurnitureDebris_Decal", BERLIN + "ReichstagRuin/Decals/M_RT_", BERLIN + "RubbleDecals/M_BerlinRubbleDecal",
      GREEN + "Decals/M_GH_", ORE + "CliffKit/Decals/Materials/M_OreCliffDecal", ENV + "RadixitePools/Materials/M_RadixitePool_Decal",
      ENV + "Splines/GroundPath/Decals/M_GroundPathDecal", DEC + "Footprint/M_RTS_FootprintDecal", DEC + "LandscapeImpacts/M_LandscapeImpactDecal",
      DEC + "RadixiteCracks/M_MS_RadixiteDecal")),
    ("piece of a road with cut off ends; the Roads tool draws these",
     (ENV + "Splines/GroundPath/M_GroundPath_Dirt", ENV + "Splines/GroundPath/MI_GroundPath_", RTS + "Maps/Skirmish/SK_Wrack/MI_WR_GroundPath_",
      SURVIVAL + "MI_SM_Route", SURVIVAL + "M_SM_RouteBand")),
    ("the same picture as a flooded crater that is offered, a little darker for the roads of Berlin", (BERLIN + "Roads/Decals/MI_BerlinRoadCrater_",)),
    ("the same picture as a decal that is offered, toned down for one map",
     (RTS + "Maps/Skirmish/SK_Leitungsbruch/Decals/MI_LB_", RTS + "Maps/Skirmish/SK_Spreeinsel/MI_SPI_",
      RTS + "Maps/GerMissions/Ger_Berlin/Footprint/", RTS + "Blueprints/Missions/COOP/Coop_Berlin/Materials/MI_BER_Foot_",
      RTS + "Maps/Campaign/EnemyMapObjects/Field_BerlinKanal/Footprint/")),
    ("the same marking as Red dashed curve or Number H08, only cropped otherwise", (ZONE + "02_03", ZONE + "02_04", ZONE + "06_02")),
    ("older version of the Reichstag sheet that its own script marks as not used; the Paint version is offered",
     (BERLIN + "ReichstagRuin/Decals/MI_RT_RuinDecal",)),
    ("fills its whole square with a hard edge",
     (DEC + "Concrete/MI_RTS_Decal_Asphalt_Debris_01_Sandy1", CRATER + "Concrete/MI_Decal_Concrete_Debris_03_Tiling_01",
      CRATER + "Scorched/MI_Decal_Scorch_02_WStiling_01")),
)


def left_out_reason(path):
    """The reason for a decal material that is not offered, or None."""
    if any(row[3] == path for row in DECALS):
        return None
    return next((reason for reason, starts in LEFT_OUT if path.startswith(starts)), None)


OREP = ORE + "DeadForest/Meshes/SM_OreDead_"
MILL = RTS + "Maps/GerMissions/LumberMill/Props/SM_Mill"
CROPS = ENV + "CrushableInstancedActor/FarmCrops/Meshes/SM_Hay"
CHURCH = BERLIN + "Church/SM_Church_Gravestone_"
RITUAL = BERLIN + "Dom/Ritual/SM_Dom_"
WRACK = ENV + "Wrack/Kit/SM_WRK_"
PROPS = RTS + "Meshes/Props/"
ODER = ENV + "OderWarthe/Kit/Meshes/SM_OW_"
PLANES = RTS + "Meshes/Wrecks/PlaneParts/SM_RTS_PlaneWreck_"
SCORCH = RTS + "Meshes/Debris/ScorchMisc/"

# (id, label, mesh, flags, sink cm). Flags: s scatter brush, a tilt with the ground, b units go around it (needs simple
# collision). sink None keeps the height of the mesh; a number puts its lowest point that far under the ground.
DOODADS = [
    ("pipe_long", "Long pipe", SCORCH + "Pipes/SM_Scorch_PipeLong", "sa", 3),
    ("pipe_stack", "Stack of pipes", SCORCH + "Pipes/SM_Scorch_PipeStack", "ab", None),
    ("scaffolding", "Scaffolding", SCORCH + "SM_Scorch_Scaffolding", "b", None),
    ("scrap_heap", "Scrap heap", RTS + "Meshes/Debris/Scrap/SM_Scrap2", "ab", None),
    ("metal_dump", "Metal dump", ENV + "ScavengeObjects/Misc/SM_ScavObj_MetalDump", "ab", None),
    ("big_generator", "Large generator", PROPS + "Generators/SM_BigGenerator", "b", None),
    ("crate_pile", "Pile of crates", PROPS + "Crates/CrateCollection/SM_CrateCollection1", "sa", None),
    ("ammo_boxes", "Ammunition boxes", PROPS + "Ammo/SM_Ger_Ammobox", "sa", 1),
    ("army_supplies", "Army supplies", RTS + "Meshes/Military/Doodads/SM_Military_Doodads1", "sa", None),
    ("board_stack", "Stack of boards", MILL + "BoardLoad", "ab", None),
    ("drying_bay", "Drying shed for boards", MILL + "DryingBay", "b", None),
    ("log_bunk", "Log rack", MILL + "LogBunk", "b", None),
    ("head_saw", "Sawmill saw", MILL + "HeadSaw", "b", None),
    ("jib_crane", "Small crane", ORE + "AditPortals/Meshes/SM_OreAdit_JibCrane", "b", None),
    ("brushwood", "Pile of brushwood", OREP + "BrashPile", "sa", None),
    ("fallen_trunk", "Fallen trunk", OREP + "FallenTrunk_9m", "ab", None),
    ("shattered_stump", "Shattered stump", OREP + "Stump_Shattered", "sa", None),
    ("gravestone", "Gravestone", CHURCH + "A", "sa", None),
    ("gravestone_fallen", "Fallen gravestone", CHURCH + "C", "sa", None),
    ("hay_bale", "Hay bale", CROPS + "Bale_Round_A", "sa", None),
    ("hay_bales", "Stacked hay bales", CROPS + "Bale_Round_Stack", "ab", None),
    ("haystack", "Haystack", CROPS + "Stack_A", "ab", None),
    ("dragon_tooth", "Dragon tooth", ODER + "DragonTooth_A", "ab", None),
    ("boulder", "Boulder", ODER + "Erratic_03", "ab", None),
    ("steel_cupola", "Steel cupola", ODER + "SteelCupola", "b", None),
    ("anchor", "Ship's anchor", WRACK + "Anchor", "ab", 5),
    ("boat", "Wrecked boat", WRACK + "Boat", "ab", None),
    ("buoy", "Stranded buoy", WRACK + "Buoy", "ab", None),
    ("storch_wreck", "Wrecked scout plane", BERLIN + "Boulevard/SM_BLV_StorchWreck", "ab", None),
    ("ju87_wreck", "Downed Ju 87", ENV + "Prypyat/Wrecks/SM_PrypyatDownedJU87", "ab", None),
    ("plane_part", "Wrecked plane part", PLANES + "1", "ab", 25),
    ("lamp_stump", "Broken street lamp", BERLIN + "Boulevard/SM_BLV_LampStump", "", None),
    ("wind_sock", "Windsock", BERLIN + "Boulevard/SM_BLV_WindSock", "", None),
    ("tent", "Army tent", PROPS + "Tents/SM_Tente_2", "b", None),
    ("fallen_bell", "Fallen church bell", BERLIN + "Dom/SM_Dom_Bell", "ab", None),
    ("bone_pile", "Pile of bones", RITUAL + "BonePile_A", "sa", None),
    ("brazier", "Brazier", RITUAL + "Brazier", "", None),
    ("toxic_barrel", "Toxic waste barrel", PROPS + "Barrels/SM_Barrel_Toxic", "sa", None),
    ("tyre", "Tyre", PROPS + "Construction/Tires/SM_Tire", "sa", None),
    ("howitzer_wreck", "Wrecked howitzer", RTS + "Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/Mesh/SM_Destroyed_Howitzer", "ab", None),
]


def _find(path):
    """@return the asset, or None; load_asset alone would log an error."""
    import unreal
    return unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None


def _decal_problems(row):
    import unreal
    material = _find(row[3])
    if not isinstance(material, unreal.MaterialInterface):
        return ["missing material"]
    if material.get_base_material().get_editor_property("material_domain") != unreal.MaterialDomain.MD_DEFERRED_DECAL:
        return ["not a decal material"]
    return []


def _mesh_problems(row):
    import unreal
    mesh = _find(row[2])
    if not isinstance(mesh, unreal.StaticMesh):
        return ["missing mesh"]
    shapes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if "b" in row[3] and shapes.get_simple_collision_count(mesh) + shapes.get_convex_collision_count(mesh) == 0:
        return ["blocks units without simple collision"]
    return []


def _inspect(other_ids=()):
    """Yields (row, is decal, problems) of every row."""
    seen = {entry_id.casefold() for entry_id in other_ids}
    rows = [(row, True) for row in DECALS] + [(("doodad_" + row[0], *row[1:]), False) for row in DOODADS]
    for row, is_decal in rows:
        problems = _decal_problems(row) if is_decal else _mesh_problems(row)
        if row[0].casefold() in seen:
            problems.append("duplicate id")
        seen.add(row[0].casefold())
        yield row, is_decal, [f"{row[0]}: {problem}" for problem in problems]


def audit(other_ids=()):
    """All problems of all rows; other_ids are the ids of the other parts of the catalog. Changes nothing."""
    return [problem for _, _, problems in _inspect(other_ids) for problem in problems]


def _mesh_offset(mesh, sink):
    """Moves the middle of the mesh over its place, and its lowest point into the ground where a sink is given."""
    import unreal
    box = mesh.get_bounding_box()
    height = 0.0 if sink is None else -box.min.z - sink
    return unreal.Vector(-(box.min.x + box.max.x) / 2, -(box.min.y + box.max.y) / 2, height)


def _make_decal(row):
    import unreal
    _, _, _, path, width, height, flags, colour = row
    look = unreal.WorldBuilderDoodadLook()
    look.set_editor_property("decal_material", unreal.load_asset(path))
    look.set_editor_property("decal_size_cm", unreal.Vector2D(width, height))
    look.set_editor_property("decal_depth_cm", min(max(max(width, height) * DEPTH_SHARE, MIN_DEPTH_CM), MAX_DEPTH_CM))
    look.set_editor_property("decal_color", unreal.LinearColor(*colour))
    look.set_editor_property("decal_looks_out", "u" in flags)
    return look


def _make_mesh(row):
    import unreal
    mesh = unreal.load_asset(row[2])
    look = unreal.WorldBuilderDoodadLook()
    look.set_editor_property("mesh", mesh)
    look.set_editor_property("mesh_offset_cm", _mesh_offset(mesh, row[4]))
    look.set_editor_property("blocks_units", "b" in row[3])
    return look


def make_entries(get_icon, other_ids=()):
    """The catalog entries of all rows without problems. get_icon gives the picture of an id."""
    import unreal
    entries = []
    for row, is_decal, problems in _inspect(other_ids):
        if problems:
            unreal.log_warning("; ".join(problems))
            continue
        flags = row[6] if is_decal else row[3]
        entry = unreal.WorldBuilderCatalogEntry()
        entry.set_editor_property("id", row[0])
        entry.set_editor_property("display_name", row[1])
        entry.set_editor_property("category", getattr(unreal.WorldBuilderCategory, row[2] if is_decal else "DOODADS"))
        entry.set_editor_property("doodad", _make_decal(row) if is_decal else _make_mesh(row))
        entry.set_editor_property("icon", get_icon(row[0]))
        entry.set_editor_property("align_to_slope", is_decal or "a" in flags)
        entry.set_editor_property("can_scatter", "s" in flags)
        entries.append(entry)
    print(f"  decals and doodads: {len(entries)} of {len(DECALS) + len(DOODADS)}")
    return entries
