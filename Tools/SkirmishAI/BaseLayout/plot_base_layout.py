"""Draw a skirmish AI base layout written by -SkirmishBaseLayout (USkirmishBaseLayoutTestSubsystem) as a top-down PNG.

Usage: python plot_base_layout.py <layout.json> [--out <png>] [--radius <m>]
One panel per AI player, centred on its home, north (+X) up and +Y right like the editor's top view.
Structures are filled boxes (production blue, defenses red, unload stations grey), training exits are arrows with their
lane box and path out, trenches brown, approach roads dashed orange, resource fields yellow/cyan, issues listed below.
"""
import argparse
import json
import math
import os

from PIL import Image, ImageDraw, ImageFont

PANEL = 900
SCALE_M = 110.0  # metres from home to the panel edge
COLOURS = {
    "production": (70, 120, 200),
    "economy": (60, 160, 110),
    "defense": (200, 70, 60),
    "station": (140, 140, 140),
    "other": (150, 110, 190),
    "trench": (130, 90, 40),
    "road": (240, 150, 30),
    "exit": (20, 20, 20),
    "lane_ok": (40, 170, 70),
    "lane_bad": (230, 30, 30),
    "path": (40, 40, 220),
}
PRODUCTION = ("BTX_RusBarracks", "BTX_RusFactory", "BTX_RusAssemblyYard", "BTX_RusResearchCenter", "BTX_RusAirDropField")
ECONOMY = ("BTX_RusIndustrialRefinery", "BTX_RusConstructionCrane", "BTX_RusColdMortar", "BTX_RusLongCamoBunker")
SHORT = {
    "BTX_RusBarracks": "Barracks", "BTX_RusFactory": "Factory", "BTX_RusAssemblyYard": "Yard",
    "BTX_RusResearchCenter": "Research", "BTX_RusAirDropField": "AirDrop", "BTX_RusIndustrialRefinery": "Refinery",
    "BTX_RusConstructionCrane": "Crane", "BTX_RusColdMortar": "ColdMortar", "BTX_RusDShKPit": "DShK",
    "BTX_Rus53KPit": "53K", "BTX_Rus120MortarPit": "Mortar", "BTX_RusBS3Pit": "BS3", "BTX_RusBunkerMG": "MGBunk",
    "BTX_RusDomeBunker": "Dome", "BTX_RusLongCamoBunker": "Outpost", "UnloadStation": "Unload",
}


def font(size):
    for name in ("arial.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def is_plateau_part(part):
    """A concrete plateau (FootprintMesh) or one of its props (Plateau_*) of a _Concrete building."""
    return part.startswith("FootprintMesh") or part.startswith("Plateau_")


def kind_of(structure):
    name = structure["name"]
    if name == "UnloadStation":
        return "station"
    if structure.get("defense"):
        return "defense"
    if name in PRODUCTION:
        return "production"
    if name in ECONOMY:
        return "economy"
    return "other"


class Panel:
    def __init__(self, home, radius_m):
        self.home = home
        self.scale = (PANEL / 2) / (radius_m * 100.0)

    def px(self, point):
        # Editor top view: +X up, +Y right.
        dx = point[0] - self.home[0]
        dy = point[1] - self.home[1]
        return (PANEL / 2 + dy * self.scale, PANEL / 2 - dx * self.scale)


def draw_arrow(draw, start, yaw_deg, length_cm, panel, colour, width=3):
    end = (start[0] + math.cos(math.radians(yaw_deg)) * length_cm, start[1] + math.sin(math.radians(yaw_deg)) * length_cm)
    a, b = panel.px(start), panel.px(end)
    draw.line([a, b], fill=colour, width=width)
    angle = math.atan2(b[1] - a[1], b[0] - a[0])
    for side in (2.6, -2.6):
        draw.line([b, (b[0] - 12 * math.cos(angle + side / 2), b[1] - 12 * math.sin(angle + side / 2))], fill=colour, width=width)


def lane_corners(exit_item):
    vehicle = exit_item.get("vehicle", True)
    length = 1500.0 if vehicle else 900.0
    half = 380.0 if vehicle else 250.0
    yaw = math.radians(exit_item["yaw"])
    fx, fy = math.cos(yaw), math.sin(yaw)
    rx, ry = -fy, fx
    ox, oy = exit_item["at"]
    start = 100.0
    pts = []
    for along, side in ((start, -half), (start + length, -half), (start + length, half), (start, half)):
        pts.append((ox + fx * along + rx * side, oy + fy * along + ry * side))
    return pts


def draw_player(data, player, radius_m):
    image = Image.new("RGB", (PANEL, PANEL + 260), (236, 232, 222))
    draw = ImageDraw.Draw(image, "RGBA")
    panel = Panel(player["home"], radius_m)
    small, mid = font(13), font(16)
    # 10 m grid.
    for metres in range(-int(radius_m), int(radius_m) + 1, 10):
        x = PANEL / 2 + metres * 100 * panel.scale
        shade = (205, 200, 190) if metres % 50 else (180, 175, 165)
        draw.line([(x, 0), (x, PANEL)], fill=shade)
        draw.line([(0, x), (PANEL, x)], fill=shade)
    for road in player.get("approach_roads", []):
        pts = [panel.px(p) for p in road]
        for index in range(0, len(pts) - 1, 2):
            draw.line([pts[index], pts[index + 1]], fill=COLOURS["road"], width=4)
    for field in data.get("fields", []):
        x, y = panel.px(field["at"])
        colour = (230, 200, 40) if "Metal" in field["type"] else (60, 220, 200)
        draw.ellipse([x - 9, y - 9, x + 9, y + 9], fill=colour, outline=(60, 60, 60))
    # Attack routes (medium tank navmesh, hostile start to home): purple; probe tank tracks: thin black.
    for probe in data.get("probes", []):
        if probe.get("target_player") != player["player"]:
            continue
        track = [panel.px(p) for p in probe.get("track", [])]
        if len(track) > 1:
            draw.line(track, fill=(0, 0, 0, 170), width=1)
    for route in player.get("routes", []):
        pts = [panel.px(p) for p in route.get("points", [])]
        if len(pts) > 1:
            draw.line(pts, fill=(130, 40, 170, 200), width=3)
        ex, ey = panel.px(route["entry"])
        ok = route.get("first_contact_defense") and len(route.get("covering", [])) >= 2
        draw.ellipse([ex - 7, ey - 7, ex + 7, ey + 7], outline=(130, 40, 170), width=3)
        draw.text((ex + 9, ey - 7), f"{route['label']}: {len(route.get('covering', []))} cover, first {SHORT.get(route.get('first_contact', ''), route.get('first_contact', '')[:10]) or '-'}",
                  fill=(0, 110, 0) if ok else (150, 0, 120), font=small)
    for origin in data.get("route_origins", []):
        if origin.get("label") == "human_hq" or origin.get("player") == player["player"]:
            continue
        ox, oy = panel.px(origin["at"])
        ox, oy = min(max(ox, 10), PANEL - 10), min(max(oy, 10), PANEL - 10)
        draw.rectangle([ox - 8, oy - 8, ox + 8, oy + 8], fill=(130, 40, 170))
        draw.text((ox + 10, oy - 8), origin["label"], fill=(130, 40, 170), font=small)
    if data.get("hostile_hq"):
        hx, hy = panel.px(data["hostile_hq"])
        hx, hy = min(max(hx, 10), PANEL - 10), min(max(hy, 10), PANEL - 10)
        draw.rectangle([hx - 8, hy - 8, hx + 8, hy + 8], fill=(200, 0, 0))
        draw.text((hx + 10, hy - 8), "hostile HQ", fill=(200, 0, 0), font=small)
    for trench in player.get("trenches", []):
        for piece in trench:
            x, y = panel.px(piece)
            draw.ellipse([x - 3, y - 3, x + 3, y + 3], fill=COLOURS["trench"])
    for structure in player.get("structures", []):
        colour = COLOURS[kind_of(structure)]
        parts = structure.get("box_parts", [])
        # Plateau slabs and their props (no collision) first and pale, the building meshes over them.
        order = sorted(range(len(structure.get("boxes", []))),
                       key=lambda i: 0 if i < len(parts) and is_plateau_part(parts[i]) else 1)
        for i in order:
            box = structure["boxes"][i]
            if i < len(parts) and is_plateau_part(parts[i]):
                draw.polygon([panel.px(c) for c in box], fill=(185, 178, 165, 170), outline=colour + (200,))
            else:
                draw.polygon([panel.px(c) for c in box], fill=colour + (150,), outline=colour + (255,))
        x, y = panel.px(structure["at"])
        label = SHORT.get(structure["name"], structure["name"][:10])
        if structure.get("defense"):
            draw_arrow(draw, structure["at"], structure["yaw"], 500, panel, (120, 20, 20), 2)
        draw.text((x - 20, y - 7), label, fill=(0, 0, 0), font=small)
    for exit_item in player.get("exits", []):
        bad = bool(exit_item.get("lane_blockers")) or not exit_item.get("path_found")
        draw.polygon([panel.px(c) for c in lane_corners(exit_item)],
                     outline=COLOURS["lane_bad"] if bad else COLOURS["lane_ok"])
        path = [panel.px(p) for p in exit_item.get("path", [])]
        if len(path) > 1:
            draw.line(path, fill=COLOURS["path"] + (160,), width=2)
        draw_arrow(draw, exit_item["at"], exit_item["yaw"], 700, panel, COLOURS["exit"], 3)
    hx, hy = panel.px(player["home"])
    draw.line([(hx - 10, hy), (hx + 10, hy)], fill=(0, 0, 0), width=2)
    draw.line([(hx, hy - 10), (hx, hy + 10)], fill=(0, 0, 0), width=2)
    # Legend and metrics.
    top = PANEL + 8
    fill = player["core_footprint_m2"] / player["core_hull_m2"] if player.get("core_hull_m2") else 0
    draw.text((10, top), f"{data['map']}  {data['label']}  P{player['player']} {player['faction']} {player['profile']}  "
                         f"t={data['game_seconds']}s ({data['reason']})", fill=(0, 0, 0), font=mid)
    draw.text((10, top + 22), f"core max {player['core_max_radius'] / 100:.0f} m, mean {player['core_mean_radius'] / 100:.0f} m, "
                              f"footprint {player['core_footprint_m2']} m2 / hull {player['core_hull_m2']} m2 (fill {fill:.2f}), "
                              f"grid 10 m, +X up", fill=(0, 0, 0), font=small)
    routes = player.get("routes", [])
    if routes:
        draw.text((700, top + 22), f"routes {len(routes)}, defenses in range of a route to their base or outpost {player.get('defenses_on_own_routes', player.get('defenses_on_routes', 0))}/{player.get('defense_count', 0)}",
                  fill=(130, 40, 170), font=small)
    issues = player.get("issues", [])
    draw.text((10, top + 42), f"issues: {len(issues)}", fill=(180, 0, 0) if issues else (0, 120, 0), font=mid)
    for index, issue in enumerate(issues[:10]):
        draw.text((10 + (index // 5) * 450, top + 64 + (index % 5) * 17), issue[:70], fill=(120, 0, 0), font=small)
    for index, exit_item in enumerate(player.get("exits", [])):
        ratio = exit_item["path_length"] / exit_item["straight"] if exit_item.get("straight") else 0
        local = exit_item.get("local", [0, 0])
        text = (f"exit {SHORT.get(exit_item['building'], exit_item['building'])}: local ({local[0]:.0f},{local[1]:.0f}) "
                f"yaw {exit_item.get('local_yaw', 0):.0f}, detour {ratio:.2f}")
        draw.text((10 + (index // 4) * 450, top + 160 + (index % 4) * 17), text, fill=(0, 0, 0), font=small)
    return image


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("layout")
    parser.add_argument("--out")
    parser.add_argument("--radius", type=float, default=SCALE_M)
    args = parser.parse_args()
    with open(args.layout, encoding="utf-8") as handle:
        data = json.load(handle)
    panels = [draw_player(data, player, args.radius) for player in data.get("players", [])]
    if not panels:
        print("no players in", args.layout)
        return
    sheet = Image.new("RGB", (PANEL * len(panels), panels[0].height), (255, 255, 255))
    for index, panel in enumerate(panels):
        sheet.paste(panel, (index * PANEL, 0))
    out = args.out or os.path.splitext(args.layout)[0] + ".png"
    sheet.save(out)
    print(out)


if __name__ == "__main__":
    main()
