"""Resource nodes of SK_Leitungsbruch, shared by the editor build (lb_map_build.py) and the offline dressing generator
(MapDesigner/Skirmish/Leitungsbruch/lb_dress_gen.py), so the dressing keeps clear of exactly the nodes that get built.
r10 (tech): the dressing used a hand copy of these tables and keyed "centre_metal" to the radixite "centre" field.
Offsets are south-half (x mirrors with the half), cm."""

# radixite per field size: node offsets (cm) and Blueprints
RADIXITE = {
    "small": [((0, 0), "Resource_Radixite_Crystal_Large"), ((650, 520), "Resource_Radixite_Crystal")],
    "normal": [((0, 0), "Resource_Radixite_Crystal_Large"), ((700, 450), "Resource_Radixite_Crystal_LargePoint"),
               ((-520, 640), "Resource_Radixite_Crystal")],
    # smoke run 1: 4 rich nodes out-scored the home pair and the AI's first refinery went to the exposed flank; the rich
    # field now holds 3 regrowing nodes (rich over time, not at minute one) and home is a full 3-node field
    # r9 (tech): the AI tries its refinery 18 m from a node toward its HQ (box 11 x 12.5 m half) and its site test
    # ignores resources: nodes stood in depth, so the refinery landed on its own crystals. Now side by side along y,
    # 14.5 m apart. r9 (fan + balance): home was richer than the "rich" field; one Large moves to rich
    "home": [((0, 0), "Resource_Radixite_Crystal_Large"), ((0, 1450), "Resource_Radixite_Crystal"),
             ((0, -1450), "Resource_Radixite_Crystal")],
    # round 1 (balance critic): one regrowing node per field, so "rich" means rich over time, not a turtle bank
    # round 3 (balance): the safe home economy was 57 % of the map's radixite; the rich field loses its regrowing node
    # and one Large, both regrowing nodes now sit at the contested mid field outside the pipe
    # round 4 (balance): with every regrowing node in the middle, the winner of the first mid fight snowballed; the
    # rich field gets one regrowing node back and the mid field keeps one
    # round 6 (balance): 59 % of own-side radixite behind your own wall rewarded turtling: the rich field stops
    # regrowing and the contested Pumpwerk node regrows instead
    "rich": [((0, 0), "Resource_Radixite_Crystal_Large"), ((0, 1450), "Resource_Radixite_Crystal_Large")],
    "mid": [((0, 0), "Resource_Radixite_Crystal_Large"), ((760, -420), "Resource_Radixite_Crystal_Large"),
            ((-560, -700), "Resource_Radixite_Crystal_LargeWithGrowth")],
    # round 3 (balance): the centre field was not mirrored (a north-side regrowing node); symmetric about x = 0 now
    "centre": [((0, 0), "Resource_Radixite_Crystal_LargeWithGrowth"), ((-700, 600), "Resource_Radixite_Crystal_Large"),
               ((700, 600), "Resource_Radixite_Crystal_Large")],
    "single": [((0, 0), "Resource_Radixite_Crystal_Large")],
    "pump": [((0, 0), "Resource_Radixite_Crystal_LargeWithGrowth")],
}
METAL = {          # metal feature id stem -> Blueprint(s)
    # smoke run 2: the metal tower (75 metal) gave home no balanced-supply bonus and the flank won again
    # round 1 smoke: home (rdx + 2 barrels) lost to the rich field + water tank; home now holds a tank too
    "home_metal": ["Resource_Metal_BrokenWaterTank", "Resource_Metal_Barrels"],
    "rich_metal": ["Resource_Metal_BrokenWaterTank", "Resource_Metal_Barrels"],
    "tank_metal": ["Resource_Metal_Barrels"],          # r8 (balance): the second pile moved to the west lane
    # round 2 (balance): the 3,800 Ruin1 in the Hufeisen pulled the AI's refinery into no-man's land (2*min term);
    # the jackpot moves to the Pumpwerk strip (score ~1,800: the AI never walks there), mid gets a water tank
    # round 4 (balance): the water tank made the exposed mid field the AI's second refinery in ~31 % of simulated rolls
    "mid_metal": ["Resource_Metal_BrokenWaterTank"],   # round 6 (balance): settles the AI's third site
    "west_metal": ["Resource_Metal_BrokenWaterTank", "Resource_Metal_Barrels"],   # r9 (balance): the lane was dead
    "centre_metal": ["Resource_Metal_BrokenWaterTank"],
    "pump_metal": ["Resource_Metal_BrokenWaterTank"],  # r10 (balance): Ruin1 on the centre line was asymmetric; a pair
}

# second (and later) metal node of a field, offset from its first; the default for any other two-pile field
METAL_SECOND = {"west_metal": (600.0, -900.0), "home_metal": (0.0, 1100.0)}
METAL_SECOND_DEFAULT = (500.0, 900.0)


def metal_stem(fid):
    return fid.rsplit("_", 1)[0] if fid.endswith(("_s", "_n")) else fid


def metal_offset(stem, index):
    return (0.0, 0.0) if index == 0 else METAL_SECOND.get(stem, METAL_SECOND_DEFAULT)


def node_offsets(feature):
    """Every node offset (south-half) of a layout resource feature: radixite by its size, metal by its id stem."""
    raw = feature["raw"]
    if raw.get("resource") == "radixite":
        return [off for off, _bp in RADIXITE[raw.get("size", "normal")]]
    stem = metal_stem(feature["id"])
    return [metal_offset(stem, i) for i in range(len(METAL[stem]))]
