"""Atlas layout shared by the texture generator, the Blender generator and the docs (pure Python, no imports).

One Paris wall texture tile is 8 m x 8 m (RuinWallTile 0.5; UV0 stays 1 unit = 4 m). It repeats freely in U; in V it is
split into bands, so stone, zinc, papered rooms, painted shop wood and wrought iron share ONE material slot:
the same two draw calls per ruin as the Berlin kit. A face must stay inside its band: walls are cut at every storey.

band: (v0, v1) metres of texture from the bottom, (content metres of texture, metres of wall it covers)
"""
TILE = 8.0
PAD = 0.05
BANDS = {
    'iron': (0.00, 0.50),
    'wood': (0.50, 1.10),
    'room': (1.10, 3.10),
    'zinc': (3.10, 4.60),
    'ashlar': (4.60, 8.00),
}
ASHLAR_PAD = 0.10
STOREY = 3.2          # wall metres of one ashlar / room period
GROUND = 4.0          # height of the ground floor; storey lines at 0.8 + 3.2 k, so 4.0, 7.2, 10.4, 13.6, 16.8
LINE0 = 0.8
COURSE = 0.4          # ashlar course height
ZINC_SHEET = 1.4      # height of one row of zinc sheets
ROOMS = (0.0, 2.4, 5.3, 8.0)    # room borders along U in the 'room' band


def band_v(band, f):
    """UV0 v (1 unit = 4 m) for a fraction f 0..1 up the content of a band."""
    v0, v1 = BANDS[band]
    pad = ASHLAR_PAD if band == 'ashlar' else PAD
    return (v0 + pad + (v1 - v0 - 2 * pad) * f) / 4.0
