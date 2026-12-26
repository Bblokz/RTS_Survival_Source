"""The small flat icons of the cutting room, 128 px, into Icons. Drawn as SVG by Edge without a window; needs Pillow.
Run: python wb_film_icons.py [folder for the sheet to look at]"""
import os
import subprocess
import sys
import tempfile

from PIL import Image

EDGE = "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"
HERE = os.path.dirname(os.path.abspath(__file__))
CELL = 512
SIZE = 128
COLUMNS = 6

DEFS = """<linearGradient id="st" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f6f9fa"/><stop offset="1" stop-color="#9aa6ac"/></linearGradient>
<linearGradient id="rd" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f0644a"/><stop offset="1" stop-color="#a82a18"/></linearGradient>
<linearGradient id="gn" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8be06f"/><stop offset="1" stop-color="#3f9a35"/></linearGradient>
<linearGradient id="bd" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8fa1ac"/><stop offset="1" stop-color="#4c5b65"/></linearGradient>"""

CAMERA = """<rect x="3" y="11" width="18" height="14" rx="2" fill="url(#bd)" stroke="#0c0f11"/><path d="M21 16l8-5v14l-8-5z" fill="url(#st)" stroke="#0c0f11"/>
<circle cx="8" cy="8" r="4.5" fill="url(#bd)" stroke="#0c0f11"/><circle cx="17" cy="8" r="4.5" fill="url(#bd)" stroke="#0c0f11"/>"""

# On a square of 32 by 32.
ICONS = {
    "Arrow": '<path d="M8 4l17 13-8 1 5 9-4 2-4.5-9L8 26z" fill="url(#st)" stroke="#14181b" stroke-width="1.5"/>',
    "Blade": """<path d="M3 8h26v16H3z" fill="url(#st)" stroke="#1a1f23"/><path d="M3 8h26v3H3zM3 21h26v3H3z" fill="#fff" opacity=".6"/>
<path d="M7 14.500h18v3H7z" fill="#1a1f23"/><circle cx="9" cy="16" r="2.600" fill="#1a1f23"/><circle cx="16" cy="16" r="2.600" fill="#1a1f23"/>
<circle cx="23" cy="16" r="2.600" fill="#1a1f23"/>""",
    "Magnet": """<path d="M6 5v12a10 10 0 0 0 20 0V5h-7v12a3 3 0 0 1-6 0V5z" fill="url(#rd)" stroke="#1a0d0a"/>
<path d="M6 5h7v6H6zM19 5h7v6h-7z" fill="url(#st)" stroke="#1a1f23"/>""",
    "Flag": """<path d="M8 3v26" stroke="#14181b" stroke-width="4.400"/><path d="M8 3.500v25" stroke="#c9d2d6" stroke-width="2.800"/>
<path d="M10 5h17l-5 6 5 6H10z" fill="url(#rd)" stroke="#2a0d08"/>""",
    "Start": '<path d="M27 5L12 16l15 11zM5 5h5v22H5z" fill="url(#st)" stroke="#14181b"/>',
    "Play": '<path d="M8 4l19 12L8 28z" fill="url(#gn)" stroke="#12300f" stroke-width="1.500"/>',
    "Pause": '<path d="M7 5h7v22H7zM18 5h7v22h-7z" fill="url(#st)" stroke="#14181b" stroke-width="1.200"/>',
    "End": '<path d="M5 5l15 11L5 27zM22 5h5v22h-5z" fill="url(#st)" stroke="#14181b"/>',
    "FullScreen": """<path d="M4 4h9v3.500H7.500V13H4zM28 4h-9v3.500h5.500V13H28zM4 28h9v-3.500H7.500V19H4zM28 28h-9v-3.500h5.500V19H28z" fill="url(#st)" stroke="#14181b"/>
<path d="M12 10.500l10 5.500-10 5.500z" fill="url(#gn)" stroke="#12300f"/>""",
    "ShowAll": """<path d="M3 6h3.500v20H3zM25.500 6H29v20h-3.500z" fill="url(#st)" stroke="#14181b"/>
<path d="M8 16l6-6v4h4v-4l6 6-6 6v-4h-4v4z" fill="#ffd23f" stroke="#3a2c00"/>""",
    "Camera": CAMERA,
    "AddShot": '<g transform="translate(-1 -2)">' + CAMERA + """</g><path d="M20.500 16.500h5v4.500H30v5h-4.500V30.500h-5V26H16v-5h4.500z" fill="url(#gn)" stroke="#12300f"
 stroke-width="1.300"/>""",
    "Title": '<path d="M5 5h22v7h-3l-1-3h-5v15l3 1v2h-10v-2l3-1V9H9l-1 3H5z" fill="url(#st)" stroke="#14181b"/>',
    "Voice": """<rect x="11" y="3" width="10" height="16" rx="5" fill="url(#st)" stroke="#14181b"/>
<path d="M7 14a9 9 0 0 0 18 0M16 23v5M10 29h12" stroke="#d5dde0" stroke-width="2.600" fill="none"/>""",
    "Music": """<path d="M12 24V7l14-3v17" stroke="#d5dde0" fill="none" stroke-width="3"/><path d="M12 7l14-3v5l-14 3z" fill="#cfd7db"/>
<ellipse cx="9" cy="24.500" rx="5" ry="4" fill="#e4eaec" stroke="#14181b"/><ellipse cx="23" cy="21.500" rx="5" ry="4" fill="#e4eaec" stroke="#14181b"/>""",
    "Sound": """<path d="M4 12h6l8-7v22l-8-7H4z" fill="url(#st)" stroke="#14181b"/>
<path d="M21 11q4 5 0 10M25 8q6 8 0 16" stroke="#dfe6e9" stroke-width="2.600" fill="none"/>""",
    "World": """<path d="M16 2l3 8 7-5-3 8 8 2-7 4 5 7-8-2-2 7-4-7-7 5 2-8-8-2 7-4-5-7 8 2z" fill="#f0a23a" stroke="#5a2a08"/>
<circle cx="16" cy="16" r="4.500" fill="#fff1b8"/>""",
}


def draw(folder):
    """All icons in one picture, so that Edge starts only once."""
    rows = (len(ICONS) + COLUMNS - 1) // COLUMNS
    parts = ['<svg x="%d" y="%d" width="%d" height="%d" viewBox="0 0 32 32">%s</svg>' % (index % COLUMNS * CELL, index // COLUMNS * CELL, CELL, CELL, body)
             for index, body in enumerate(ICONS.values())]
    width, height = COLUMNS * CELL, rows * CELL
    page, shot = os.path.join(folder, "film_icons.html"), os.path.join(folder, "film_icons.png")
    with open(page, "w") as file:
        file.write('<html><body style="margin:0"><svg width="%d" height="%d"><defs>%s</defs>%s</svg></body></html>' % (width, height, DEFS, "".join(parts)))
    subprocess.run([EDGE, "--headless", "--disable-gpu", "--no-first-run", "--user-data-dir=" + os.path.join(folder, "edge"), "--hide-scrollbars",
                    "--default-background-color=00000000", "--window-size=%d,%d" % (width, height), "--screenshot=" + shot, "file:///" + page.replace("\\", "/")],
                   check=True, timeout=60, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return Image.open(shot).convert("RGBA")


def main():
    # Edge may still write to its own folder when it has ended.
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        sheet = draw(folder)
    look = Image.new("RGB", (len(ICONS) * 72, 150), (28, 34, 39))
    for index, name in enumerate(ICONS):
        left, top = index % COLUMNS * CELL, index // COLUMNS * CELL
        icon = sheet.crop((left, top, left + CELL, top + CELL)).resize((SIZE, SIZE), Image.LANCZOS)
        icon.save(os.path.join(HERE, "Icons", "T_WB_Film%s.png" % name))
        for size, y in ((56, 8), (28, 80), (19, 120)):
            small = icon.resize((size, size), Image.LANCZOS)
            look.paste(small, (index * 72 + 36 - size // 2, y), small)
    if len(sys.argv) > 1:
        look.save(os.path.join(sys.argv[1], "film_icons_look.png"))
    print("%d icons" % len(ICONS))


if __name__ == "__main__":
    main()
