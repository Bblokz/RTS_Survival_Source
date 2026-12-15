"""PBR surfaces of the SK_Wrack ship kit (2026-12-12), on gh_pbr's Graph helper.

  steel   IndustrialArea plain rust (A, N, R) under battleship-grey paint     'Col' R rust / G paint: 0 grey, 0.5 red
          anti-fouling, 1 bronze / B soot, 1 = dark void (open compartments)
  wood    NordicHarbour deck wood (base, normal, roughness, AO)               'Col' R weathering (silver-grey teak)
  canvas  Crater_Decals dirt set tinted to tarp khaki or grey                  'Col' R dirt / G tone (1 grey)
  water   still brine: dark, glossy, opaque
  scorch  the ship WALLS (wall meshes only, picked 2026-12-12 from the five pitches in wr_pbr_pitch.py, option E):
          rusty grey paint with tall fire patches - blistered paint, heat-tinted bare steel (straw to blue, metallic),
          carbon soot core. Fire = Col B soot x1.25 or a vertically stretched noise plume (LocalPosition z).

UV0 is the kit's box projection, 1 UV = 4 m. Each function returns build(mat) for wr_map_build._master.
"""
import unreal

import gh_pbr

Graph = gh_pbr.Graph
CD = gh_pbr.CD
DIRT = gh_pbr.DIRT
RUST = gh_pbr.RUST
WOOD = "/Game/NordicHarbour/Textures/TileableMaterials/T_DeckWood_"

STEEL_MASKS = """
// x rust (through the paint), y red anti-fouling, z bronze
float rust = saturate((VC.r - 0.55 + (D.b - 0.46) * 1.3 + (D2.b - 0.46) * 0.9) * 3.0);
float keep = 1.0 - rust * 0.85;
float red = saturate(1.0 - abs(VC.g - 0.5) * 5.0) * keep;
float bronze = saturate((VC.g - 0.8) * 5.0);
return float3(rust, red, bronze);
"""
STEEL_COLOUR = """
float grain = lerp(0.8, 1.15, RR.r);
float3 paint = float3(0.135, 0.142, 0.150) * grain * (0.8 + 0.4 * D.b);       // faded battleship grey
float edge = saturate(1.0 - abs(M.x - 0.5) * 2.0);
paint = lerp(paint, float3(0.10, 0.085, 0.07), edge * 0.4);
float3 rustc = RA * float3(0.40, 0.27, 0.19) * lerp(0.6, 1.1, D.b);
float3 base = lerp(paint, rustc, M.x);
base = lerp(base, float3(0.20, 0.050, 0.035) * grain, M.y);                    // red anti-fouling below the waterline
base = lerp(base, float3(0.34, 0.21, 0.08) * lerp(0.7, 1.1, D.b), M.z);         // bronze screws
float voidm = saturate((VC.b - 0.85) * 7.0);
float soot = saturate(VC.b * 1.6) * (1.0 - voidm);
base *= 1.0 - 0.5 * soot;
return lerp(base, float3(0.008, 0.008, 0.009), voidm);
"""
STEEL_ROUGH = """
float r = lerp(0.55 + 0.15 * D.b, RR.r, M.x);
r = lerp(r, 0.4, M.z);
return lerp(r, 0.95, saturate((VC.b - 0.85) * 7.0));
"""


def steel():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(3.2)
        ra, rn, rr = g.tex(RUST + "A", uv), g.tex(RUST + "N", uv), g.tex(RUST + "R", uv)
        d = g.tex(DIRT[2], g.uv(1.7))
        d2 = g.tex(DIRT[2], g.uv(0.37))
        vc = g.colour()
        m = g.code(STEEL_MASKS, [("VC", vc, ""), ("D", d, "RGB"), ("D2", d2, "RGB")])
        base = g.code(STEEL_COLOUR, [("RA", ra, "RGB"), ("RR", rr, "RGB"), ("D", d, "RGB"), ("VC", vc, ""), ("M", m, "")], 3, -300)
        rough = g.code(STEEL_ROUGH, [("RR", rr, "RGB"), ("D", d, "RGB"), ("VC", vc, ""), ("M", m, "")], 1, -300)
        normal = g.code("float3 n = N; n.xy *= lerp(0.35, 1.6, M.x); return normalize(n);", [("N", rn, "RGB"), ("M", m, "")], 3, -300)
        metal = g.code("return M.z * 0.7;", [("M", m, "")], 1, -300)
        ao = g.code("return lerp(1.0, 0.7, M.x * (1.0 - D.b));", [("D", d, "RGB"), ("M", m, "")], 1, -300)
        g.done(base, rough, normal, metal=metal, ao=ao)
    return build


def wood():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(2.2)
        c, n, r, ao = (g.tex(WOOD + k, uv) for k in ("basecolor", "normal", "roughness", "ambientocclusion"))
        d = g.tex(DIRT[2], g.uv(1.1))
        vc = g.colour()
        base = g.code("""
float lum = dot(C, float3(0.33, 0.33, 0.33));
float3 silver = float3(0.30, 0.28, 0.25) * (lum / 0.3);
float w = saturate(VC.r * 0.9 + (D.b - 0.45) * 0.8);
return lerp(C * float3(0.85, 0.75, 0.62), silver, w) * lerp(0.75, 1.1, VC.g);
""", [("C", c, "RGB"), ("D", d, "RGB"), ("VC", vc, "")], 3, -300)
        rough = g.code("return saturate(R.r * 0.6 + 0.4);", [("R", r, "RGB")], 1, -300)
        aoo = g.code("return AO.r;", [("AO", ao, "RGB")], 1, -300)
        g.done(base, rough, g.normal(n, 1.4), ao=aoo)
    return build


def canvas():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(3.0)
        s, n, sr = g.tex(DIRT[0], uv), g.tex(DIRT[1], uv), g.tex(DIRT[2], uv)
        vc = g.colour()
        base = g.code("""
float lum = dot(S, float3(0.33, 0.33, 0.33));
float3 khaki = float3(0.46, 0.41, 0.30), grey = float3(0.30, 0.31, 0.30);
float3 t = lerp(khaki, grey, saturate(VC.g)) * lerp(0.75, 1.2, lum / 0.35);
return lerp(t, S * 0.6, saturate(VC.r * 0.8));
""", [("S", s, "RGB"), ("VC", vc, "")], 3, -300)
        rough = g.code("return 0.9;", [("VC", vc, "")], 1, -300)
        g.done(base, rough, g.normal(n, 0.8))
    return build


def water():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(1.0)
        d = g.tex(DIRT[2], g.uv(0.6))
        base = g.code("return float3(0.030, 0.048, 0.045) * lerp(0.8, 1.2, D.b);", [("D", d, "RGB")], 3, -300)
        rough = g.code("return lerp(0.05, 0.22, D.g);", [("D", d, "RGB")], 1, -300)
        spec = g.code("return 0.6;", [("D", d, "RGB")], 1, -300)
        g.done(base, rough, specular=spec)
    return build


# ===================================================================================== scorched walls
# shared tail: red anti-fouling / bronze from Col G, soot and dark voids from Col B. Expects base, VC.
TAIL = """
float red = saturate(1.0 - abs(VC.g - 0.5) * 5.0);
float bronze = saturate((VC.g - 0.8) * 5.0);
base = lerp(base, float3(0.20, 0.050, 0.035) * (0.8 + 0.4 * BIGA.b), red * 0.85);
base = lerp(base, float3(0.34, 0.21, 0.08), bronze);
float voidm = saturate((VC.b - 0.85) * 7.0);
base *= 1.0 - 0.5 * saturate(VC.b * 1.6) * (1.0 - voidm);
return lerp(base, float3(0.008, 0.008, 0.009), voidm);
"""
VOID_ROUGH = "r = lerp(r, 0.95, saturate((VC.b - 0.85) * 7.0)); return r;"
VOID_METAL = "m *= 1.0 - saturate((VC.b - 0.85) * 7.0); m *= 1.0 - saturate(1.0 - abs(VC.g - 0.5) * 5.0); return m;"


class P(Graph):
    """Graph plus the inputs every pitch reads."""

    def __init__(self, mat):
        super().__init__(mat)
        self.vc = self.colour()
        self.lp = self.node(unreal.MaterialExpressionLocalPosition, -1500)
        self.wn = self.node(unreal.MaterialExpressionVertexNormalWS, -1500)
        self.uv1 = self.uv(1.0)
        self.mac = self.tex(DIRT[2], self.uv(0.09))      # ~44 m: wall-scale tone variation
        self.mac2 = self.tex(DIRT[2], self.uv(0.031))

    def base_in(self):
        return [("VC", self.vc, ""), ("LP", self.lp, ""), ("WN", self.wn, ""), ("UV", self.uv1, ""),
                ("BIGA", self.mac, "RGB"), ("BIGB", self.mac2, "RGB")]

    def uv_code(self, text, inputs):
        """Custom UV: code returns float3 (u, v, 0); masked to RG for a texture sample."""
        c = self.code(text, inputs, 3, -1700)
        m = self.node(unreal.MaterialExpressionComponentMask, -1600)
        for k, v in (("r", True), ("g", True), ("b", False), ("a", False)):
            m.set_editor_property(k, v)
        self.link(c, "", m, "")
        return m


# ============================================================================================ E  scorch
E_MASK = """
// x fire amount 0..1 (soot core > heat tint > blistered paint), y rust
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float plume = saturate((P.b - 0.36) * 3.6 + (BIGA.b - 0.46) * 1.2);
float fire = saturate(max(VC.b * 1.25, plume * lerp(0.6, 1.0, vert)));
float rust = saturate((VC.r - 0.55 + (D.b - 0.46) * 1.3) * 3.0) * (1.0 - smoothstep(0.35, 0.6, fire));
return float3(fire, rust, 0);
"""
E_COLOUR = """
float f = M.x;
float grain = lerp(0.82, 1.12, RR.r);
float3 paint = float3(0.140, 0.148, 0.156) * grain * lerp(0.85, 1.12, BIGA.b);
float3 rustc = RA * float3(0.42, 0.27, 0.18) * lerp(0.6, 1.1, D.b);
float3 base = lerp(paint, rustc, M.y);
float3 blister = lerp(base, float3(0.11, 0.085, 0.06), 0.6);
base = lerp(base, blister, smoothstep(0.22, 0.38, f));
// temper colours of bare heated steel, outer to inner: straw, bronze, purple, blue
float t = saturate((f - 0.38) / 0.32) + (D.b - 0.46) * 0.25;
float3 tc = lerp(float3(0.62, 0.50, 0.26), float3(0.55, 0.30, 0.14), smoothstep(0.0, 0.35, t));
tc = lerp(tc, float3(0.36, 0.18, 0.34), smoothstep(0.35, 0.65, t));
tc = lerp(tc, float3(0.17, 0.24, 0.50), smoothstep(0.65, 1.0, t));
float tint = smoothstep(0.36, 0.44, f) * (1.0 - smoothstep(0.70, 0.80, f));
base = lerp(base, tc, tint);
base = lerp(base, float3(0.018, 0.017, 0.016) * lerp(0.8, 1.4, D.b), smoothstep(0.70, 0.82, f));   // carbon
""" + TAIL.replace("base *= 1.0 - 0.5 * saturate(VC.b * 1.6) * (1.0 - voidm);\n", "")
E_ROUGH = """
float f = M.x;
float r = lerp(0.50 + 0.1 * D.b, RR.r, M.y);
r = lerp(r, 0.78, smoothstep(0.22, 0.38, f));
float tint = smoothstep(0.36, 0.44, f) * (1.0 - smoothstep(0.70, 0.80, f));
r = lerp(r, 0.30 + 0.15 * D.b, tint);
r = lerp(r, 0.92, smoothstep(0.70, 0.82, f));
""" + VOID_ROUGH
E_METAL = """
float f = M.x;
float m = 0.85 * smoothstep(0.36, 0.44, f) * (1.0 - smoothstep(0.70, 0.80, f));
""" + VOID_METAL


def _scorch_graph(mat):
    g = P(mat)
    uv = g.uv(1.2)
    ra, rn, rr = g.tex(RUST + "A", uv), g.tex(RUST + "N", uv), g.tex(RUST + "R", uv)
    d = g.tex(DIRT[2], g.uv(1.7))
    dn = g.tex(DIRT[1], g.uv(4.5))                       # fine bumps: blistered paint
    plume_uv = g.uv_code("return float3(UV.x * 0.55, LP.z / 2600.0, 0);", [("UV", g.uv1, ""), ("LP", g.lp, "")])
    pl = g.tex(DIRT[2], plume_uv)                         # tall, narrow patches: flames climbed the walls
    base_in = g.base_in()
    m = g.code(E_MASK, base_in + [("D", d, "RGB"), ("P", pl, "RGB")])
    base = g.code(E_COLOUR, base_in + [("RA", ra, "RGB"), ("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, "")], 3, -300)
    rough = g.code(E_ROUGH, base_in + [("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, "")], 1, -300)
    normal = g.code("""float bl = smoothstep(0.22, 0.38, M.x) * (1.0 - smoothstep(0.44, 0.6, M.x));
float3 v = N; v.xy *= 0.8; v.xy += DN.xy * bl * 1.4; return normalize(v);""",
                    [("N", rn, "RGB"), ("DN", dn, "RGB"), ("M", m, "")])
    metal = g.code(E_METAL, base_in + [("M", m, "")], 1, -300)
    ao = g.code("return lerp(1.0, 0.72, M.y * (1.0 - D.b));", [("D", d, "RGB"), ("M", m, "")], 1, -300)
    g.done(base, rough, normal, metal=metal, ao=ao)


def steel_scorch():
    """Wall steel, fire-scorched (option E). Same vertex-colour contract as steel()."""
    return _scorch_graph
