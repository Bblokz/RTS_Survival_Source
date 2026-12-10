"""Compare the rendered PIE controls and build a review sheet from actual Unreal captures."""

import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[3] / "Saved" / "GreenhouseUnreal"
CAPTURES = ROOT / "Captures"


def load(name, state):
    with Image.open(CAPTURES / f"{name}_{state}.png") as image:
        return np.asarray(image.convert("RGB"), dtype=np.int16)


def pixels_changed(first, second, threshold=9):
    return int(np.count_nonzero(np.max(np.abs(first - second), axis=-1) >= threshold))


def measure_tree(name):
    still, control = load(name, "wind_off_0"), load(name, "wind_off_1")
    wind_a, wind_b = load(name, "wind_0"), load(name, "wind_1")
    live_a, live_b = load(name, "live_0"), load(name, "live_1")
    dark, flat = load(name, "glow_off"), load(name, "normal_off")
    still_delta = pixels_changed(still, control)
    wind_delta = pixels_changed(wind_a, wind_b)
    live_delta = pixels_changed(live_a, live_b)
    greener = np.count_nonzero((still[..., 1] - dark[..., 1] > 14)
                               & (still[..., 1] - still[..., 0] > 14))
    moderate = load(name, "glow_moderate")
    brighter = np.count_nonzero((still[..., 1] - moderate[..., 1] > 6)
                                & (still[..., 1] - still[..., 0] > 14))
    metallic_delta = pixels_changed(dark, load(name, "metal_off"), threshold=4)
    highlight_delta = pixels_changed(dark, load(name, "rough_ore"), threshold=4)
    normal_delta = pixels_changed(still, flat, threshold=4)
    # Controls bracket incidental frame differences. The shader must change actual image pixels.
    return {"wind_off_changed_pixels": still_delta, "wind_changed_pixels": wind_delta,
            "live_time_changed_pixels": live_delta, "green_emission_pixels": int(greener),
            "brighter_green_pixels": int(brighter), "metallic_changed_pixels": metallic_delta,
            "mineral_roughness_changed_pixels": highlight_delta,
            "normal_detail_changed_pixels": normal_delta,
            "pass": bool(wind_delta > max(45, still_delta * 2) and live_delta > max(30, still_delta * 2)
                         and greener > 8 and brighter > 8 and normal_delta > 45
                         and metallic_delta > 8 and highlight_delta > 8)}


def review_sheet(trees, animated):
    cell, header, label = 276, 116, 35
    columns, rows = 4, 3
    art = Image.new("RGB", (columns * cell + 56, rows * (cell + label) + header + 20), "#182420")
    draw = ImageDraw.Draw(art)
    bold = ImageFont.truetype("arialbd.ttf", 28)
    body = ImageFont.truetype("arial.ttf", 19)
    draw.text((28, 22), "Greenhouse vegetation in Unreal", font=bold, fill="#ecf1dc")
    draw.text((28, 65), "Rendered in Play-in-Editor · brighter Radixite and polished mineral deposits",
              font=body, fill="#b9cbb9")
    for row, (entries, state) in enumerate(((trees, "wind_off_0"), (animated, "rest"), (animated, "trigger"))):
        for col, name in enumerate(entries):
            x, y = 28 + col * cell, header + row * (cell + label)
            with Image.open(CAPTURES / f"{name}_{state}.png") as texture:
                pic = texture.convert("RGB")
                pic.thumbnail((cell - 8, cell - 8), Image.Resampling.LANCZOS)
                art.paste(pic, (x, y))
            label_text = name.split("_")[-1] + ("" if row == 0 else f" · {state}")
            draw.text((x + 5, y + cell - 2), label_text, font=body, fill="#ecf1dc")
    art.save(ROOT / "Unreal_Overview.jpg", quality=92, optimize=True)


if __name__ == "__main__":
    imported = json.loads((ROOT / "Import_Report.json").read_text(encoding="utf-8"))
    pie = json.loads((ROOT / "PIE_Report.json").read_text(encoding="utf-8"))
    assert pie["error"] is None, pie["error"]
    trees = [name for name in imported["meshes"] if name.startswith("SM_GreenhouseTree_")]
    animated = [name for name, result in imported["meshes"].items() if "animation" in result]
    checks = {name: measure_tree(name) for name in trees}
    for name in animated:
        pie["animations"][name]["render_changed_pixels"] = pixels_changed(load(name, "rest"), load(name, "trigger"))
    verdict = (all(result["pass"] for result in checks.values()) and
               all(result["pass"] and result["render_changed_pixels"] > 45 for result in pie["animations"].values()))
    report = {"pass": verdict, "tested_world": pie["tested_world"], "trees": checks, "animations": pie["animations"]}
    (ROOT / "Render_Verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    review_sheet(trees, animated)
    print(json.dumps(report, indent=2))
    if not verdict:
        raise SystemExit(1)
