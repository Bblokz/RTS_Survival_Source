"""Atlas of the landmark textures, shared by lmk_textures_gen.py and the Blender kit (pure Python).

One picture covers 16 m x 32 m (2048 x 4096); UV0 u is 1 unit = 4 m, v is 1 unit = 8 m, both times RuinWallTile 0.25. It repeats in U. In V it is
split into bands: every surface of the seven landmarks lies in one picture, so a whole section is one material slot. A face must stay inside its band.
BANDS: name -> (metres of picture, scale); scale s = one metre of picture covers s metres of building (floors and roofs need less detail).
"""
U_TILE, V_TILE = 16.0, 32.0
PAD = 0.05
_ORDER = [('brickwall', 6.2, 1.0),      # Royal Castle: lime plaster remains on warm red brick
          ('ashlar', 6.2, 1.0),         # Grand Theatre, column shafts: sandstone blocks
          ('concrete', 5.6, 1.0),       # station: shuttered concrete; broken = gravel and rusty bars
          ('fill', 3.0, 1.0),           # Prudential: grey render on grey-red brick, one storey
          ('trim', 1.4, 1.0),           # sandstone mouldings, corners, frames
          ('top', 1.3, 1.0),            # broken brick wall seen from above
          ('ctop', 0.9, 1.0),           # broken concrete with bars
          ('iron', 0.7, 1.0), ('bronze', 0.5, 1.0), ('wood', 0.7, 1.0),
          ('sheet', 1.1, 2.0),          # roof sheets, car bodies
          ('glass', 0.5, 2.0),
          ('tar', 1.7, 2.8),            # flat roofs: tar felt, puddle marks
          ('slab', 1.1, 3.0),           # floors: screed, ash, dust
          ('paving', 1.1, 3.2)]         # court: stone setts
BANDS, _v = {}, 0.0
for _n, _h, _s in _ORDER:
    BANDS[_n] = (_v, _v + _h, _s)
    _v += _h
assert _v <= V_TILE + 1e-6, _v


def period(name):
    """Metres of building from the lower to the upper border of a band."""
    v0, v1, s = BANDS[name]
    return (v1 - v0 - 2 * PAD) * s


def uv(name, u_m, v_m):
    """u_m along the face (any), v_m 0..period above the lower border -> UV0."""
    v0, _, s = BANDS[name]
    return u_m / s / 4.0, (v0 + PAD + v_m / s) / 8.0
