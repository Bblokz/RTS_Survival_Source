"""Draws the screens of Docs/WorldBuilder/UILayout.md with the real steel slices, Roboto and the finished icons.

  python wb_ui_mock.py <out dir>
Everything is laid out in 1920x1080 units and drawn at the scale of the wanted size, as the game does: the 1280x720 pictures are
drawn at 0.666, not shrunk. Backgrounds are pictures of the builder with its old panels painted over.
"""
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
SLICES = os.path.join(ROOT, "UISkins", "13_Frontstahl_Gunmetal", "CoopLobby", "Slice", "T9_Coop_%s.png")
SHOTS = os.path.join(ROOT, "Saved", "WorldBuilder", "shots", "editor_builder_Highlands")
PICTURES = os.path.join(ROOT, "Saved", "WorldBuilder", "icons", "T_WB_%s.png")
FONTS = os.environ.get("ROBOTO", "E:/ExtraUeBinaries/UE_5.5/Engine/Content/Slate/Fonts") + "/Roboto-%s.ttf"
MARGINS = {"Panel": (168,) * 4, "Band": (88, 46, 88, 46), "Button_n": (68, 54, 68, 54), "Confirm_n": (68, 54, 68, 54),
           "Button_o": (68, 54, 68, 54), "Combo_n": (32, 38, 80, 38), "Row": (56,) * 4, "RowOwn": (56,) * 4}

BRIGHT, MUTED, WARN, GOOD = (250, 249, 246), (207, 208, 204), (240, 170, 150), (200, 240, 175)
FILL, RIM = (38, 43, 47, 242), (124, 124, 121)
GOLD, HOVER = (255, 220, 89), (218, 218, 210)
FILL_HOVER, FILL_ACTIVE = (69, 72, 74, 242), (60, 55, 41, 242)
DIVIDER = (0x4b, 0x4b, 0x46)


class Screen:
    def __init__(self, background, scale):
        self.scale = scale
        size = (round(1920 * scale), round(1080 * scale))
        self.image = background.resize(size, Image.LANCZOS).convert("RGBA")

    def at(self, value):
        return int(round(value * self.scale))

    def paste(self, picture, x, y):
        self.image.alpha_composite(picture, (max(self.at(x), 0), max(self.at(y), 0)))

    def text(self, x, y, words, size=14, color=MUTED, bold=False, align="left", width=None, spacing=0.0, wrap=False, middle=False):
        """y is the top of the line; middle=True centres the line on y. Returns the height in units."""
        font = ImageFont.truetype(FONTS % ("Bold" if bold else "Regular"), max(1, round(size * 96 / 72 * self.scale)))
        draw = ImageDraw.Draw(self.image)
        rows, limit = [words], None if width is None else width * self.scale
        if wrap:
            rows, line = [], ""
            for word in words.split(" "):
                longer = (line + " " + word).strip()
                if font.getlength(longer) > limit and line:
                    rows.append(line)
                    longer = word
                line = longer
            rows.append(line)
        elif limit is not None:
            while font.getlength(rows[0]) > limit and len(rows[0]) > 2:
                rows[0] = rows[0].rstrip("…")[:-1] + "…"
        high = size * 96 / 72 * 1.2
        for number, row in enumerate(rows):
            extra = spacing * size / 1000 * 96 / 72 * self.scale
            long = font.getlength(row) + extra * len(row)
            left = x * self.scale
            if align == "center":
                left = x * self.scale + ((width or 0) * self.scale - long) / 2
            if align == "right":
                left = x * self.scale + (width or 0) * self.scale - long
            top = (y + number * high) * self.scale if not middle else y * self.scale
            anchor = "lm" if middle else "la"
            spots = [(left, row)]
            if extra:
                spots, run = [], left
                for letter in row:
                    spots.append((run, letter))
                    run += font.getlength(letter) + extra
            for place, part in spots:
                draw.text((round(place), round(top)), part, font=font, fill=color, anchor=anchor)
        return high * len(rows)

    def box(self, x, y, w, h, fill=FILL, rim=RIM, thick=1.0, radius=3):
        layer = Image.new("RGBA", (max(1, self.at(x + w) - self.at(x)), max(1, self.at(y + h) - self.at(y))))
        edge = 0 if rim is None else max(1, round(thick * self.scale))
        ImageDraw.Draw(layer).rounded_rectangle((0, 0, layer.width - 1, layer.height - 1), radius * self.scale, fill, rim, edge)
        self.paste(layer, x, y)

    def slice(self, name, x, y, w, h):
        source = Image.open(SLICES % name).convert("RGBA")
        left, top, right, bottom = MARGINS[name]
        half = self.scale / 2
        size = (self.at(x + w) - self.at(x), self.at(y + h) - self.at(y))
        out = Image.new("RGBA", size)
        if top + bottom >= source.height:
            top = bottom = source.height // 2 - 1
        cut = min(1.0, h * 2 / (top + bottom + 2))
        xs, ys = (0, left, source.width - right, source.width), (0, top, source.height - bottom, source.height)
        tx = (0, round(left * half * cut), size[0] - round(right * half * cut), size[0])
        ty = (0, round(top * half * cut), size[1] - round(bottom * half * cut), size[1])
        for row in range(3):
            for column in range(3):
                area = (xs[column], ys[row], xs[column + 1], ys[row + 1])
                want = (tx[column + 1] - tx[column], ty[row + 1] - ty[row])
                if min(want) > 0 and area[2] > area[0] and area[3] > area[1]:
                    piece = source.crop(area)
                    # Long rails repeat their rivets and rope; the game's shader does the same.
                    repeat_x = max(1, round(want[0] / max(1, piece.width * half))) if column == 1 else 1
                    repeat_y = max(1, round(want[1] / max(1, piece.height * half))) if row == 1 else 1
                    if repeat_x * repeat_y > 1:
                        tiled = Image.new("RGBA", (piece.width * repeat_x, piece.height * repeat_y))
                        for a in range(repeat_x):
                            for b in range(repeat_y):
                                tiled.paste(piece, (a * piece.width, b * piece.height))
                        piece = tiled
                    out.paste(piece.resize(want, Image.LANCZOS), (tx[column], ty[row]))
        self.paste(out, x, y)

    def icon(self, name, x, y, size, state="normal"):
        picture = Image.open(os.path.join(HERE, "Icons", "T_WB_%s.png" % name)).convert("RGBA")
        want = max(1, round(size * self.scale))
        # As the card does with mips: the next larger mip, then bilinear.
        while picture.width // 2 >= want:
            picture = picture.resize((picture.width // 2,) * 2, Image.BOX)
        picture = picture.resize((want, want), Image.BILINEAR)
        tint, see = {"normal": (0.96, 1.0), "off": (0.70, 0.35)}.get(state, (1.0, 1.0))
        r, g, b, a = picture.split()
        r, g, b = (c.point(lambda v: int(v * tint)) for c in (r, g, b))
        self.paste(Image.merge("RGBA", (r, g, b, a.point(lambda v: int(v * see)))), x, y)

    def picture(self, path, x, y, size):
        picture = Image.open(path).convert("RGBA").resize((round(size * self.scale),) * 2, Image.LANCZOS)
        self.paste(picture, x, y)

    def frame(self, x, y, w, h, state, toolbar=False):
        if state == "active":
            self.box(x, y, w, h, FILL_ACTIVE, GOLD, 2)
        elif state == "hover":
            self.box(x, y, w, h, FILL_HOVER, HOVER)
        elif not toolbar and state == "normal":
            self.box(x, y, w, h)

    def button(self, x, y, w, words, active=False, enabled=True, h=40, icon=None):
        self.slice("Confirm_n" if active else "Button_n" if enabled else "Button_o", x, y, w, h)
        color = BRIGHT if enabled else (120, 122, 120)
        if icon is None:
            self.text(x, y + h / 2, words, 14, color, True, "center", w, middle=True)
            return
        font = ImageFont.truetype(FONTS % "Bold", round(14 * 96 / 72 * self.scale))
        whole = 28 + 8 + font.getlength(words) / self.scale
        self.icon(icon, x + (w - whole) / 2, y + (h - 28) / 2, 28)
        self.text(x + (w - whole) / 2 + 36, y + h / 2, words, 14, color, True, middle=True)

    def heading(self, y, words, x=42):
        self.text(x, y + 10, words, 15, BRIGHT, True)
        return y + 36

    def note(self, y, words, x=42, width=408):
        return y + 5 + self.text(x, y + 5, words, 14, MUTED, width=width, wrap=True)

    def slider(self, y, words, value, share, x=42, width=408):
        self.text(x, y + 5, words, 14)
        self.text(x, y + 5, value, 14, BRIGHT, True, "right", width)
        self.box(x + 4, y + 38, width - 8, 6)
        self.box(x + 4 + (width - 20) * share, y + 32, 11, 18, (192, 189, 178, 255), (80, 80, 76))
        return y + 55

    def tool_tile(self, x, y, w, icon, words, active=False, h=82, size=48, label=12):
        self.frame(x, y, w, h, "active" if active else "normal")
        self.icon(icon, x + (w - size) / 2, y + 5, size)
        self.text(x, y + 5 + size + 13, words, label, BRIGHT if active else MUTED, active, "center", w, middle=True)

    def palette_tile(self, x, y, path, words, active=False, size=84, lines=48):
        self.box(x, y, size + 12, size + 12 + lines, FILL, GOLD if active else RIM, 2 if active else 1)
        self.picture(path, x + 6, y + 6, size)
        self.text(x + 4, y + 6 + size, words, 11, BRIGHT if active else MUTED, False, "center", size + 4, wrap=True)

    def tooltip(self, x, y, words):
        font = ImageFont.truetype(FONTS % "Regular", round(14 * 96 / 72 * self.scale))
        self.box(x, y, font.getlength(words) / self.scale + 24, 36, (20, 23, 26, 255), HOVER)
        self.text(x + 12, y + 18, words, 14, BRIGHT, middle=True)


# ---------------------------------------------------------------------------------------------------------------- parts
FILE = [("New", 34), ("Open", 88), ("Save", 142), ("Undo", 210), ("Redo", 264), ("Copy", 332), ("Delete", 386)]
TOOLS = [("Terrain", 454), ("Paint", 508), ("Objects", 562), ("Starts", 616), ("Light", 670), ("Map", 724)]
ENEMY = [("Enemy", 792), ("Objectives", 846), ("EnemyAI", 900)]
RIGHT = [("Check", 1712), ("Play", 1766), ("Exit", 1834)]


def toolbar(s, tool, name, kind, off=(), hover=None):
    s.slice("Band", 0, 0, 1920, 74)
    enemy = ENEMY if kind != "Skirmish" else []
    for icon, x in FILE + TOOLS + enemy + RIGHT:
        state = "off" if icon in off else "active" if icon == tool else "hover" if icon == hover else "normal"
        s.frame(x, 10, 52, 52, state, True)
        s.icon(icon, x + 2, 12, 48, state)
    for x in [201, 323, 445, 1825] + ([783] if enemy else []):
        s.box(x, 18, 2, 36, DIVIDER, None, radius=0)
    s.text(970, 36, name, 16, BRIGHT, True, "center", 724, middle=True)


def column(s, title, note, kind, facts, selection, minimap, view, starts):
    s.slice("Panel", 8, 78, 498, 938)
    s.slice("Band", 70, 104, 374, 46)
    s.text(102, 127, title, 15, BRIGHT, True, spacing=160, middle=True)
    s.text(102, 127, note, 14, MUTED, False, "right", 310, middle=True)
    s.box(42, 158, 200, 200, (10, 12, 13, 255), RIM, 1, 0)
    picture = minimap.resize((s.at(196), s.at(196)), Image.LANCZOS).convert("RGBA")
    s.paste(picture, 44, 160)
    draw = ImageDraw.Draw(s.image)
    draw.polygon([(s.at(44 + 196 * a), s.at(160 + 196 * b)) for a, b in view], outline=(255, 237, 160), width=max(1, round(1.5 * s.scale)))
    for (a, b), color in zip(starts, ((70, 160, 255), (240, 80, 50), (250, 200, 60))):
        x, y, r = 44 + 196 * a, 160 + 196 * b, 5.5
        draw.rectangle((s.at(x - r), s.at(y - r), s.at(x + r), s.at(y + r)), fill=color, outline=(10, 10, 10))
    s.icon("Kind" + kind.replace("-op", "op"), 254, 158, 40)
    s.text(302, 178, kind, 15, BRIGHT, True, middle=True)
    for number, (line, color) in enumerate(facts):
        s.text(256, 206 + 24 * number, line, 14, color, width=214)
    s.text(256, 300, "Selection", 14)
    s.text(256, 324, selection, 14, BRIGHT, True, width=214)


def status(s, fields, hint):
    s.box(0, 1048, 1920, 32, (30, 34, 38, 250), None, radius=0)
    s.box(0, 1048, 1920, 1, DIVIDER, None, radius=0)
    for x, width, words in fields:
        s.text(x, 1064, words, 14, BRIGHT, width=width, middle=True)
        s.box(x + width + 4, 1055, 1, 18, DIVIDER, None, radius=0)
    s.text(920, 1064, hint, 14, MUTED, align="right", width=984, middle=True)


def message(s, words):
    font = ImageFont.truetype(FONTS % "Bold", round(16 * 96 / 72 * s.scale))
    wide = font.getlength(words) / s.scale + 40
    s.box(1190 - wide / 2, 998, wide, 38)
    s.text(1190 - wide / 2, 1017, words, 16, GOOD, True, "center", wide, middle=True)


def scrollbar(s, top, bottom):
    s.box(462, top, 7, bottom - top, (235, 235, 232, 255), None, radius=0)


# ------------------------------------------------------------------------------------------------------------- pictures
def clean(name):
    """The map without the old key hints; the toolbar and the column cover the rest."""
    shot = cv2.imread(os.path.join(SHOTS, name))
    # Copy the ground just above it, fading in at the edges.
    mask = np.zeros(shot.shape[:2], np.float32)
    mask[996:1080, 776:1604] = 1
    soft = np.maximum(cv2.GaussianBlur(mask, (0, 0), 14), mask)[..., None]
    lift = np.roll(shot, 110, axis=0)
    shot = (shot * (1 - soft) + lift * soft).astype(np.uint8)
    return Image.fromarray(cv2.cvtColor(shot, cv2.COLOR_BGR2RGB))


def fake_minimap(shot):
    """Stands in for the picture that the game takes from above."""
    part = shot.crop((520, 90, 1420, 990)).resize((512, 512), Image.LANCZOS)
    canvas = part.resize((8, 8), Image.BOX).resize((512, 512), Image.BICUBIC)
    canvas.paste(part.resize((230, 230), Image.LANCZOS), (150, 150))
    mask = Image.new("L", (230, 230), 0)
    ImageDraw.Draw(mask).ellipse((8, 8, 222, 222), fill=255)
    blurred = part.resize((8, 8), Image.BOX).resize((512, 512), Image.BICUBIC)
    from PIL import ImageFilter
    blurred.paste(part.resize((230, 230), Image.LANCZOS), (150, 150), mask.filter(ImageFilter.GaussianBlur(14)))
    return blurred


def terrain(scale):
    shot = clean("02_sculpt.png")
    s = Screen(shot, scale)
    toolbar(s, "Terrain", "New map *", "Skirmish", ("Redo", "Copy", "Delete"))
    column(s, "Terrain", "", "Skirmish", [("Highlands", MUTED), ("756 x 756 m", MUTED), ("Starts: 0, needs 2", WARN)], "None",
           fake_minimap(shot), ((0.34, 0.36), (0.66, 0.36), (0.60, 0.62), (0.40, 0.62)), ())
    y = 372
    for i, (icon, words) in enumerate((("Raise",) * 2, ("Lower",) * 2, ("Smooth",) * 2, ("Flatten",) * 2, ("Roughen",) * 2, ("Ramp",) * 2)):
        s.tool_tile(42 + 68.4 * i, y, 66, icon, words, i == 0)
    y = s.heading(y + 84, "Brush")
    y = s.slider(y, "Brush size", "8 m", 0.07)
    y = s.slider(y, "Strength", "100%", 0.97)
    y = s.slider(y, "Soft edge", "60%", 0.6)
    s.button(42, y + 4, 202, "Round", True, h=44, icon="RoundBrush")
    s.button(248, y + 4, 202, "Square", h=44, icon="SquareBrush")
    y = s.heading(y + 50, "Whole map")
    s.button(42, y + 4, 202, "Flatten the map", h=44, icon="FlattenAll")
    s.button(248, y + 4, 202, "Mirror the map", h=44, icon="Mirror")
    s.note(y + 50, "Mirror copies the lower half of the map onto the upper half, turned around, so both sides are equal.")
    status(s, [(16, 200, "Point: 12, -48 m"), (232, 180, "Tool: Terrain"), (428, 230, "Objects: 0 / 6,000"), (674, 230, "Placing: nothing")],
           "Left mouse: shape the ground   Shift: reverse   Ctrl: smooth   Ctrl + wheel: brush size")
    return s.image


def objects(scale):
    shot = clean("04_objects.png")
    s = Screen(shot, scale)
    toolbar(s, "Objects", "New map *", "Skirmish", ("Redo",), "Copy")
    column(s, "Objects", "361 / 6,000", "Skirmish", [("Highlands", MUTED), ("756 x 756 m", MUTED), ("Starts: 2", MUTED)],
           "Hedgehog", fake_minimap(shot), ((0.34, 0.36), (0.66, 0.36), (0.60, 0.62), (0.40, 0.62)), ((0.2, 0.8), (0.8, 0.2)))
    y = 372
    for i, icon in enumerate(("TurnLeft", "TurnRight", "Bigger", "Smaller", "Lift", "Sink", "Deselect")):
        s.frame(42 + 59 * i, y, 54, 54, "normal")
        s.icon(icon, 45 + 59 * i, y + 3, 48)
    s.slice("Combo_n", 42, y + 64, 408, 38)
    s.text(54, y + 83, "Category: Trees", 15, BRIGHT, middle=True)
    y += 112
    trees = ["fir", "fir_small", "spruce", "spruce_small", "spruce_dark", "birch", "apple_tree", "cherry_tree", "orange_tree", "pear_tree",
             "rust_spruce", "dead_tree", "dead_spruce", "dead_spruce_leaning", "dead_spruce_snapped", "dead_spruce_uprooted"]
    for i, name in enumerate(trees):
        x, top = 42 + 102 * (i % 4), y + 150 * (i // 4)
        if top + 144 > 990:
            continue
        s.palette_tile(x, top, PICTURES % name, name.replace("_", " ").capitalize())
    scrollbar(s, 372, 700)
    status(s, [(16, 200, "Point: -23, 14 m"), (232, 180, "Tool: Objects"), (428, 230, "Objects: 361 / 6,000"), (674, 230, "Placing: nothing")],
           "Click: select   Shift: add   Drag: move   R / F: rotate   T / G: scale   Ctrl + D: copy   Del: delete")
    s.tooltip(332, 80, "Copy the selected objects (Ctrl + D)")
    return s.image


def coop(scale):
    shot = clean("17_coop.png")
    s = Screen(shot, scale)
    toolbar(s, "Enemy", "WBCoopTest", "Co-op", ("Redo", "Copy"))
    column(s, "Enemy forces", "4 / 40", "Co-op", [("Highlands", MUTED), ("756 x 756 m", MUTED), ("Starts: 3", MUTED)], "Guard 1",
           fake_minimap(shot), ((0.34, 0.36), (0.66, 0.36), (0.60, 0.62), (0.40, 0.62)), ((0.2, 0.85), (0.38, 0.9), (0.75, 0.14)))
    y = 372
    for i, (icon, words) in enumerate((("Guard", "Guard"), ("Patrol", "Patrol"), ("AttackWave", "Attack wave"), ("AirDrop", "Air drop"))):
        s.tool_tile(42 + 103 * i, y, 98, icon, words)
    y = s.heading(y + 84, "Guard 1")
    y = s.note(y - 5, "Stands here from the start and fights what comes near.")
    y = s.heading(y, "Units: 3 of 20")
    for words in ("2 x T-34/85", "1 x IS-6"):
        s.text(42, y + 19, words, 14, BRIGHT, middle=True)
        s.frame(366, y + 2, 40, 34, "normal")
        s.text(366, y + 19, "-", 14, BRIGHT, True, "center", 40, middle=True)
        s.frame(410, y + 2, 40, 34, "normal")
        s.text(410, y + 19, "+", 14, BRIGHT, True, "center", 40, middle=True)
        y += 38
    y = s.note(y, "Click a unit to add it.") + 6
    units = (("t34_85", "T-34/85"), ("is6", "IS-6"), ("t26", "T-26"), ("bt7", "BT-7"), ("t70", "T-70"), ("su76", "SU-76"),
             ("su85", "SU-85"), ("ba12", "BA-12"))
    for i, (unit, words) in enumerate(units):
        s.palette_tile(42 + 102 * (i % 4), y + 150 * (i // 4), PICTURES % ("unit_" + unit), words, i < 2)
    # Cover what runs over the lower frame.
    bottom = Screen(shot, scale)
    bottom.slice("Panel", 8, 78, 498, 938)
    cut = (s.at(8), s.at(982), s.at(506), s.at(1020))
    s.image.paste(bottom.image.crop(cut), cut[:2])
    scrollbar(s, 372, 560)
    status(s, [(16, 200, "Point: 41, 96 m"), (232, 180, "Tool: Enemy"), (428, 230, "Forces: 4 / 40"), (674, 230, "Placing: nothing")],
           "Click: select or place   Drag: move   R / F: rotate   Del: delete   Right mouse: stop")
    message(s, "Map saved")
    return s.image


def shade(s):
    s.image.alpha_composite(Image.new("RGBA", s.image.size, (0, 0, 0, 140)))


def dialog(s, title):
    s.slice("Panel", 601, 274, 718, 531)
    s.slice("Band", 663, 300, 594, 46)
    s.text(695, 323, title, 15, BRIGHT, True, spacing=160, middle=True)


def new_kind(scale):
    s = Screen(terrain(scale).resize((1920, 1080)) if scale == 1 else terrain(1), scale)
    shade(s)
    dialog(s, "New map")
    y = s.heading(346, "What kind of map do you want to make?", 635) + 4
    for i, (icon, name, about) in enumerate((
            ("KindSkirmish", "Skirmish", "One player against AI commanders. Every side builds its own base."),
            ("KindCoop", "Co-op", "Two players together against an enemy base. You decide how the enemy AI behaves."),
            ("KindMission", "Mission", "One player against enemy forces that you place, with your own objectives."))):
        s.frame(635, y, 650, 100, "active" if i == 1 else "normal")
        s.icon(icon, 685, y + 10, 80)
        draw = ImageDraw.Draw(s.image)
        for radius, color in ((10, HOVER), (8, (30, 34, 38))) + (((5, GOLD),) if i == 1 else ()):
            draw.ellipse((s.at(660 - radius), s.at(y + 50 - radius), s.at(660 + radius), s.at(y + 50 + radius)), fill=color)
        s.text(785, y + 14, name, 16, BRIGHT, True)
        s.text(785, y + 44, about, 14, MUTED, width=490, wrap=True)
        y += 108
    s.button(635, 728, 214, "Back", enabled=False)
    s.button(853, 728, 214, "Next", True)
    s.button(1071, 728, 214, "Cancel")
    return s.image


def new_details(scale):
    s = Screen(terrain(1), scale)
    shade(s)
    dialog(s, "New co-op map")
    y = s.heading(346, "Name", 635)
    s.box(635, y + 4, 650, 39)
    s.text(649, y + 23, "New map", 15, BRIGHT, middle=True)
    y = s.heading(y + 45, "Size", 635)
    for i, words in enumerate(("Small, 504 m", "Medium, 756 m", "Large, 1008 m")):
        s.button(635 + 218 * i, y + 2, 214, words, i == 1)
    y = s.heading(y + 38, "Landscape", 635) + 4
    for i, (name, words) in enumerate((("Desert",) * 2, ("Highlands",) * 2, ("RuinedCity", "Ruined city"), ("Winter",) * 2, ("Marshland",) * 2)):
        s.palette_tile(635 + 132 * i, y, PICTURES % ("Landscape_" + name), words, i == 1, 110, 24)
    s.button(635, 728, 214, "Back")
    s.button(853, 728, 214, "Create map", True)
    s.button(1071, 728, 214, "Cancel")
    return s.image


def icon_sheet():
    names = sorted(os.listdir(os.path.join(HERE, "Icons")))
    columns, wide, high = 5, 372, 166
    s = Screen(Image.new("RGB", (1920, 1080)), 1)
    s.image = Image.new("RGBA", (columns * wide + 20, (len(names) + columns - 1) // columns * high + 20), (32, 36, 40, 255))
    for i, name in enumerate(names):
        x, y = 14 + i % columns * wide, 12 + i // columns * high
        s.icon(name[5:-4], x, y, 128, "full")
        s.icon(name[5:-4], x + 142, y + 8, 48, "full")
        s.icon(name[5:-4], x + 202, y + 16, 32, "full")
        s.frame(x + 142, y + 72, 52, 52, "active")
        s.icon(name[5:-4], x + 144, y + 74, 48, "active")
        s.icon(name[5:-4], x + 208, y + 82, 32, "off")
        s.text(x + 246, y + 12, name[5:-4], 11, BRIGHT)
    return s.image


if __name__ == "__main__":
    out = sys.argv[1]
    for name, draw_screen in (("terrain", terrain), ("objects", objects), ("coop_enemy", coop), ("new_map_1_kind", new_kind),
                              ("new_map_2_details", new_details)):
        for label, scale in (("1080", 1.0), ("720", 2 / 3)):
            draw_screen(scale).convert("RGB").save(os.path.join(out, "%s_%s.png" % (name, label)))
    icon_sheet().convert("RGB").save(os.path.join(out, "icon_sheet.png"))
