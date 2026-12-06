"""Raw files for the landscape-shader bake-off of SK_Leitungsbruch (C&C homage skirmish map).

One swatch landscape per candidate material: a stripe per paint layer along +X (each stripe ~24 m), a 50/50 blend
band between neighbours, low noise relief so slope/breakup features show. lb_shader_bench.py builds and captures them.

    python Source/Tools/SkirmishMaps/lb_shader_bench_gen.py
"""
import json
import os

import numpy as np

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/bench/raw"
DP = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable/"
DC = "/Game/RTS_Survival/Materials/ground/Landscape/CastleGrassDesertDry/"
DCD = DC + "DATA/"
T35 = "/Game/RTS_Survival/Maps/GerMissions/Ger_DestroyT35_sharedassets/"
TR = "/Game/RTS_Survival/Maps/GerMissions/Ger_Trains_sharedassets/"
AIR = "/Game/MilitaryAirport/Landscape/LandscapeMaterial/"
CANDIDATES = {
    "DesertPaintable": (DP + "MI_RTS_Landscape_DesertPaintable", [
        ("Sand", DP), ("DesertGravel", DP), ("DesertRockDark", DP), ("ScorchSandyStone", DP), ("Weedy", DP),
        ("ScorchConcrete", DP), ("AridSoil", DP), ("Mountain", DP)]),
    "DryCastle_Inst": (DC + "MI_RTS_Landscape_DryCastle_Inst", [
        ("Desert", DCD), ("GraySand", DCD), ("RTSSand", T35), ("RockDesert", DCD), ("MountainTop", T35),
        ("Asphalt", AIR), ("DarkEarth", DCD), ("Ochre", DCD), ("IronOxide", DCD), ("SlateScree", DCD),
        ("GrassCastle", DCD)]),
    "DryCastle_Trains": (DC + "MI_RTS_Landscape_DryCastle_Trains", [
        ("Desert", DCD), ("GraySand", DCD), ("RTSSand", T35), ("RockDesert", DCD), ("MountainTop", T35),
        ("Asphalt", AIR), ("IndustrialConcrete", TR), ("IndustrialConcrete2", TR), ("DarkEarth", DCD),
        ("GrassCastle", DCD)]),
    "DryCastle_Ore": (DC + "MI_RTS_Landscape_DryCastle_OreMountains", [
        ("Desert", DCD), ("GraySand", DCD), ("RTSSand", T35), ("RockDesert", DCD), ("MountainTop", T35),
        ("Asphalt", AIR), ("DarkEarth", DCD), ("Ochre", DCD), ("IronOxide", DCD), ("SlateScree", DCD)]),
}
QUADS = 63
COMP_Y = 2
STRIPE_M = 63   # one landscape component per layer (keeps per-component layer count at <=2)


def main():
    os.makedirs(OUT, exist_ok=True)
    manifest = {}
    for name, (material, layers) in CANDIDATES.items():
        n = len(layers)
        comp_x = n
        vx, vy = comp_x * QUADS + 1, COMP_Y * QUADS + 1
        x = np.arange(vx)[None, :].repeat(vy, 0).astype(float)           # [iy, ix], 1 m per vertex
        y = np.arange(vy)[:, None].repeat(vx, 1).astype(float)
        rng = np.random.default_rng(3)
        z = np.zeros((vy, vx))
        for k in range(4):                                                # low relief, a few metres
            f = 2 ** k / 40.0
            ph = rng.uniform(0, 6.28, 2)
            z += (60.0 / 2 ** k) * np.sin(x * f + ph[0]) * np.cos(y * f * 1.3 + ph[1])
        z += 250.0 * np.exp(-((x - vx * 0.5) ** 2 + (y - vy * 0.85) ** 2) / (2 * 9.0 ** 2))  # one mound for slopes
        heights = np.clip(np.round(32768.0 + z * 128.0 / 100.0), 0, 65535).astype("<u2")
        files = {"height": "%s/%s_height.raw" % (OUT, name), "layers": {}, "infos": {}}
        heights.tofile(files["height"])
        width = vx / float(n)
        for i, (layer, root) in enumerate(layers):
            centre = (i + 0.5) * width
            # hard stripe in the north 70 %, a soft 8 m blend to the neighbours in the south band
            hard = (np.abs(x - centre) <= width / 2).astype(float)
            soft = np.clip(1.0 - (np.abs(x - centre) - width / 2 + 4.0) / 8.0, 0, 1)
            w = np.where(y < vy * 0.2, soft, hard)
            files["layers"][layer] = "%s/%s_layer_%s.raw" % (OUT, name, layer)
            files["infos"][layer] = root + layer + "_LayerInfo"
            np.round(w * 255).astype(np.uint8).tofile(files["layers"][layer])
        # normalise blend band
        stack = np.stack([np.fromfile(files["layers"][l], np.uint8).reshape(vy, vx).astype(float) for l, _ in layers])
        total = np.maximum(stack.sum(0), 1.0)
        for (layer, _), s in zip(layers, stack):
            np.round(s / total * 255).astype(np.uint8).tofile(files["layers"][layer])
        manifest[name] = {"material": material, "components_x": comp_x, "components_y": COMP_Y, "quads": QUADS,
                          "layers": [l for l, _ in layers], "files": files, "size_x": (vx - 1) * 100.0,
                          "size_y": (vy - 1) * 100.0}
    with open(OUT + "/manifest.json", "w") as handle:
        json.dump(manifest, handle, indent=1)
    print(json.dumps({k: (v["components_x"], v["layers"]) for k, v in manifest.items()}, indent=0))


if __name__ == "__main__":
    main()
