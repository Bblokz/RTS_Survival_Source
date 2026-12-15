"""PBR surfaces of the greenhouse kit (2026-12-10, owner: "make sure all the pieces look more PBR").

Until now every kit material was one tinted concrete texture with a constant roughness, and the masks the Blender kit
paints into the vertex colour 'Col' were not read at all. These builders give each slot its own scanned texture set
(base colour, normal, roughness, ambient occlusion) and blend the layers by those vertex masks, broken up by texture:

  concrete   Crater_Decals base concrete (colour, normal, RMAO)   'Col' R grime / G wear / B moss + dust
  steel      IndustrialArea plain rust (A, N, R) under a smooth   'Col' R rust / G hazard yellow / B black paint + soot
             dark paint layer, flaked by the dirt mask
  glass      procedural panes, clouding and dirt streaks from     'Col' R clouding / B dirt (more near the ground)
             the Crater_Decals dirt mask; wavy old-glass normal
  soil       Crater_Decals base dirt (colour, normal, RMAO)       'Col' R tone / G damp
  root       Greek_island tree bark (colour, normal) at two       'Col' R crevice / G tone / B moss
             scales, moss broken up by the dirt mask

UV0 is the kit's box projection, 1 UV = 4 m. Each function returns a build(mat) for gh_map_build._master, which keeps
the asset (and so every mesh slot, instance and shell-hole copy that points at it) and only replaces the graph.
The shell-hole copies (<Master>_WallHolesField) are remade from these masters by gh_r2_build.step_materials(True).

No import of gh_map_build here: that module imports this one.
"""
import unreal

MEL = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty

CD = "/Game/Crater_Decals/Textures/"
CONCRETE = (CD + "T_base_concrete_basecolor", CD + "T_base_concrete_normal", CD + "T_base_concrete_RMAO")
DIRT = (CD + "T_base_dirt_01_basecolor_alpha", CD + "T_base_dirt_01_normal", CD + "T_base_dirt_01_RMAO")
RUST = "/Game/IndustrialArea/Textures/T_Plain_Rust_"
BARK = ("/Game/Greek_island/Textures/T_treebark_01/T_treebark_D", "/Game/Greek_island/Textures/T_treebark_01/T_treebark_N")


class Graph:
    """Small helper round MaterialEditingLibrary: every failed link is counted and reported by done()."""

    def __init__(self, mat):
        self.mat, self.bad, self.y = mat, [], -600

    def link(self, src, out, dst, pin):
        if not MEL.connect_material_expressions(src, out, dst, pin):
            self.bad.append("%s.%s -> %s.%s" % (src.get_name(), out, dst.get_name(), pin))

    def prop(self, src, out, which):
        if not MEL.connect_material_property(src, out, which):
            self.bad.append("%s.%s -> %s" % (src.get_name(), out, which))

    def node(self, cls, x):
        self.y += 170
        return MEL.create_material_expression(self.mat, cls, x, self.y)

    def uv(self, u, v=None):
        n = self.node(unreal.MaterialExpressionTextureCoordinate, -1500)
        n.set_editor_property("u_tiling", float(u))
        n.set_editor_property("v_tiling", float(u if v is None else v))
        return n

    def tex(self, path, uv):
        """Texture sample on a shared wrap sampler (the shell-hole copy adds its own textures to the same shader)."""
        t = unreal.load_asset(path)
        if t is None:
            raise RuntimeError("missing texture " + path)
        n = self.node(unreal.MaterialExpressionTextureSample, -1200)
        n.set_editor_property("texture", t)
        comp, srgb = t.get_editor_property("compression_settings"), t.get_editor_property("srgb")
        tc, st = unreal.TextureCompressionSettings, unreal.MaterialSamplerType
        kind = (st.SAMPLERTYPE_NORMAL if comp == tc.TC_NORMALMAP else st.SAMPLERTYPE_MASKS if comp == tc.TC_MASKS
                else st.SAMPLERTYPE_COLOR if srgb else st.SAMPLERTYPE_LINEAR_COLOR)
        n.set_editor_property("sampler_type", kind)
        n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        self.link(uv, "", n, "UVs")
        return n

    def colour(self):
        return self.node(unreal.MaterialExpressionVertexColor, -1200)

    def code(self, text, inputs, width=3, x=-700):
        """Custom node. inputs: [(name, node, output pin)]. width: 1 or 3 floats out."""
        n = self.node(unreal.MaterialExpressionCustom, x)
        n.set_editor_property("code", text)
        n.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3 if width == 3
                              else unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        pins = []
        for name, _, _ in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        n.set_editor_property("inputs", pins)
        for name, src, out in inputs:
            self.link(src, out, n, name)
        return n

    def normal(self, sample, strength):
        return self.code("float3 n = N; n.xy *= %.3f; return normalize(n);" % strength, [("N", sample, "RGB")], 3, -300)

    def done(self, base, rough, normal=None, metal=None, ao=None, specular=None, opacity=None):
        self.prop(base, "", P.MP_BASE_COLOR)
        self.prop(rough, "", P.MP_ROUGHNESS)
        if normal is not None:
            self.prop(normal, "", P.MP_NORMAL)
        if metal is None:
            metal = self.node(unreal.MaterialExpressionConstant, -300)
            metal.set_editor_property("r", 0.0)
        self.prop(metal, "", P.MP_METALLIC)
        if ao is not None:
            self.prop(ao, "", P.MP_AMBIENT_OCCLUSION)
        if specular is not None:
            self.prop(specular, "", P.MP_SPECULAR)
        if opacity is not None:
            self.prop(opacity, "", P.MP_OPACITY)
        if self.bad:
            raise RuntimeError("%s: links failed: %s" % (self.mat.get_name(), self.bad))


# ====================================================================================================== concrete
CONCRETE_MASKS = """
// x grime (damp, dark; strong low on the wall and inside), y wear (pale, exposed), z moss and dust on top faces
float g = saturate((VC.r - 0.38 + (0.5 - D.b) * 0.9) * 2.4);
float m = saturate((VC.b - 0.34 + (D.b - 0.45) * 1.3) * 3.5);
float w = saturate((VC.g - 0.60 + (RM.b - 0.93) * 3.0) * 3.0) * (1.0 - g) * (1.0 - m);
return float3(g, w, m);
"""
CONCRETE_COLOUR = """
float3 base = C * lerp(1.0, CB / 0.205, 0.5) * float3(0.88, 0.86, 0.79);
base = lerp(base, base * float3(0.36, 0.34, 0.30), M.x * 0.8);
base = lerp(base, base * 1.30 + 0.015, M.y * 0.6);
float3 moss = float3(0.045, 0.062, 0.022) * (0.6 + D.b);
base = lerp(base, moss, M.z * 0.85);
return base * lerp(1.0, RM.b, 0.6);          // cavities of the scan stay dark under any light
"""
CONCRETE_ROUGH = """
float r = RM.r * 0.94;
r = lerp(r, 0.68, M.x * 0.45);               // damp grime has a dull sheen
return lerp(r, 0.97, M.z);
"""


def concrete():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(1.6)
        c, n, rm = g.tex(CONCRETE[0], uv), g.tex(CONCRETE[1], uv), g.tex(CONCRETE[2], uv)
        cb = g.tex(CONCRETE[0], g.uv(0.5))
        d = g.tex(DIRT[2], g.uv(0.9))
        vc = g.colour()
        m = g.code(CONCRETE_MASKS, [("VC", vc, ""), ("D", d, "RGB"), ("RM", rm, "RGB")])
        base = g.code(CONCRETE_COLOUR, [("C", c, "RGB"), ("CB", cb, "RGB"), ("RM", rm, "RGB"), ("D", d, "RGB"), ("M", m, "")], 3, -300)
        rough = g.code(CONCRETE_ROUGH, [("RM", rm, "RGB"), ("M", m, "")], 1, -300)
        ao = g.code("return RM.b * lerp(1.0, 0.8, M.x);", [("RM", rm, "RGB"), ("M", m, "")], 1, -300)
        g.done(base, rough, g.normal(n, 1.6), ao=ao)
    return build


# ========================================================================================================= steel
# Old dark paint flaking off rusted iron. The Megascans painted sheet was tried first: its embossed creases read as
# crumpled board on beams this thin, so the surface is the plain rust set and the paint is a smooth layer over it.
STEEL_MASKS = """
// x rust (through the paint), y hazard yellow, z black paint
float rust = saturate((VC.r - 0.75 + (D.b - 0.46) * 1.3 + (D2.b - 0.46) * 0.9) * 3.4);
float keep = 1.0 - rust * 0.9;
float yel = saturate((VC.g - 0.5) * 4.0) * keep;
float blk = saturate((VC.b - 0.6) * 4.0) * keep;
return float3(rust, yel, blk);
"""
STEEL_COLOUR = """
float grain = lerp(0.75, 1.2, RR.r);
float3 paint = float3(0.036, 0.050, 0.043) * grain * (0.75 + 0.6 * D.b);      // weathered bottle-green ironwork paint
float edge = saturate(1.0 - abs(M.x - 0.5) * 2.0);                            // the lifting rim of a paint flake
paint = lerp(paint, float3(0.11, 0.10, 0.075), edge * 0.5);
float3 rustc = RA * float3(0.34, 0.25, 0.19) * lerp(0.6, 1.1, D.b);
float3 base = lerp(paint, rustc, M.x);
base = lerp(base, float3(0.50, 0.32, 0.03) * grain, M.y);
base = lerp(base, float3(0.018, 0.018, 0.020) * grain, M.z);
float soot = saturate(VC.b * 2.5) * (1.0 - saturate((VC.b - 0.6) * 4.0));
return base * (1.0 - 0.35 * soot);
"""
STEEL_ROUGH = """
float r = lerp(0.38 + 0.2 * D.b, RR.r, M.x);          // paint keeps a dull sheen, rust has none
return lerp(r, 0.5, (M.y + M.z) * 0.6);
"""
STEEL_NORMAL = "float3 n = N; n.xy *= lerp(0.3, 1.6, M.x); return normalize(n);"


def steel():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(3.2)
        ra, rn, rr = g.tex(RUST + "A", uv), g.tex(RUST + "N", uv), g.tex(RUST + "R", uv)
        d = g.tex(DIRT[2], g.uv(1.7))
        d2 = g.tex(DIRT[2], g.uv(0.37))                  # metre-sized patches: whole lengths of a beam gone to rust
        vc = g.colour()
        m = g.code(STEEL_MASKS, [("VC", vc, ""), ("D", d, "RGB"), ("D2", d2, "RGB")])
        base = g.code(STEEL_COLOUR, [("RA", ra, "RGB"), ("RR", rr, "RGB"), ("D", d, "RGB"), ("VC", vc, ""), ("M", m, "")], 3, -300)
        rough = g.code(STEEL_ROUGH, [("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, "")], 1, -300)
        normal = g.code(STEEL_NORMAL, [("N", rn, "RGB"), ("M", m, "")], 3, -300)
        ao = g.code("return lerp(1.0, 0.7, M.x * (1.0 - D.b));", [("D", d, "RGB"), ("M", m, "")], 1, -300)
        g.done(base, rough, normal, ao=ao)             # no metal: paint and rust are both dielectric
    return build


# ========================================================================================================= glass
GLASS_MASKS = """
// x clouding (etched, milky), y dirt: run-off streaks, heavier near the ground
float cloud = saturate((VC.r - %(cloud).2f + (D1.b - 0.45) * 1.1) * 2.6);
float dirt = saturate((VC.b - %(dirt).2f + (D2.b - 0.45) * 1.4) * 2.8);
return float3(cloud, dirt, D1.b);
"""
GLASS_ROUGH = "return lerp(lerp(0.12, 0.50, M.x), 0.92, M.y);"


def _glass_graph(mat, clear, milky, translucent, dirt=0.30, see=(0.30, 0.70), cloud=0.62):
    """dirt, cloud: how much painted dirt / clouding a pane needs before the film or the milky etching shows (higher =
    cleaner, clearer glass). see: opacity of a clear and of a clouded pane."""
    g = Graph(mat)
    d1 = g.tex(DIRT[2], g.uv(1.1))
    d2 = g.tex(DIRT[2], g.uv(2.6, 0.22))                 # stretched along V: streaks that run down the pane
    wave = g.tex(CONCRETE[1], g.uv(0.35))
    vc = g.colour()
    m = g.code(GLASS_MASKS % {"dirt": dirt, "cloud": cloud}, [("VC", vc, ""), ("D1", d1, "RGB"), ("D2", d2, "RGB")])
    base = g.code("float3 c = lerp(float3%s, float3%s, M.x);\nreturn lerp(c, float3(0.07, 0.058, 0.04) * (0.5 + 1.2 * M.z), M.y * 0.85);"
                  % (clear, milky), [("M", m, "")], 3, -300)
    rough = g.code(GLASS_ROUGH, [("M", m, "")], 1, -300)
    opacity = None
    if translucent:
        fres = g.node(unreal.MaterialExpressionFresnel, -700)
        fres.set_editor_property("exponent", 3.0)
        fres.set_editor_property("base_reflect_fraction", 0.04)
        opacity = g.code("return saturate(lerp(lerp(%.2f, %.2f, M.x), 0.95, M.y) + F * 0.25);" % see,
                         [("M", m, ""), ("F", fres, "")], 1, -300)
    spec = g.node(unreal.MaterialExpressionConstant, -300)
    spec.set_editor_property("r", 0.5)
    g.done(base, rough, g.normal(wave, 0.35), specular=spec, opacity=opacity)


def glass_solid():
    """Opaque glass for the pieces that take shell holes (their hole material is masked, not translucent): dark and
    glossy where it is clear, so it mirrors the light like a pane, milky where it is etched, matte where it is dirty."""
    return lambda mat: _glass_graph(mat, "(0.045, 0.085, 0.07)", "(0.30, 0.40, 0.35)", False)


def glass():
    """The static kit's translucent glass (before depth of field, so the fog of war post process covers it)."""
    def build(mat):
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
        _glass_graph(mat, "(0.30, 0.42, 0.36)", "(0.55, 0.66, 0.60)", True)
    return build


def glass_pane():
    """Translucent glass for the pieces that break: fallen roof glass, the panes of the cover walls, loose and thrown
    shards (2026-12-10; they drew the opaque glass_solid before and read as dark boards). Same surface as glass(),
    one-sided (their panes are modelled with two faces), cleaner than the wall glass because these panes lie at ground
    level where the painted dirt is strongest, and a little denser so a sheet on the ground still shows."""
    def build(mat):
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
        mat.set_editor_property("used_with_niagara_mesh_particles", True)       # thrown shards
        _glass_graph(mat, "(0.24, 0.40, 0.33)", "(0.55, 0.66, 0.60)", True, dirt=0.52, see=(0.32, 0.68), cloud=0.80)
    return build


# ========================================================================================================== soil
SOIL_COLOUR = """
float damp = saturate((VC.g - 0.62) * 4.0);
float3 base = S * float3(0.36, 0.28, 0.20) * lerp(0.65, 1.25, VC.r) * lerp(1.0, 0.6, damp);
return base * lerp(1.0, saturate(SR.b * 1.6 + 0.1), 0.7);
"""


def soil():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(2.4)
        s, n, sr = g.tex(DIRT[0], uv), g.tex(DIRT[1], uv), g.tex(DIRT[2], uv)
        vc = g.colour()
        base = g.code(SOIL_COLOUR, [("S", s, "RGB"), ("SR", sr, "RGB"), ("VC", vc, "")], 3, -300)
        rough = g.code("return lerp(0.95, 0.62, saturate((VC.g - 0.62) * 4.0) * 0.7);", [("VC", vc, "")], 1, -300)
        ao = g.code("return saturate(SR.b * 1.6 + 0.1);", [("SR", sr, "RGB")], 1, -300)
        g.done(base, rough, g.normal(n, 2.2), ao=ao)
    return build


# ========================================================================================================== root
ROOT_MASKS = """
// x crevice (painted, deepened by the bark's own dark grooves), y moss on the upper sides
float lum = dot(B, float3(0.333, 0.333, 0.333));
float lumBig = dot(BM, float3(0.333, 0.333, 0.333));
float crev = saturate((VC.r - 0.30) * 2.0 + (lumBig - lum) * 3.0);
float moss = saturate((VC.b - 0.22 + (D.b - 0.46) * 1.2) * 3.0);
return float3(crev, moss, lum / max(lumBig, 0.02));
"""
ROOT_COLOUR = """
float3 base = B * float3(0.60, 0.52, 0.40) * lerp(1.25, 0.42, M.x) * lerp(0.8, 1.2, VC.g);
return lerp(base, float3(0.05, 0.07, 0.024) * (0.6 + D.b), M.y * 0.85);
"""


def root():
    def build(mat):
        g = Graph(mat)
        uv = g.uv(2.2)                                 # 1.8 m of bark per repeat: the grooves show at game distance
        b, n = g.tex(BARK[0], uv), g.tex(BARK[1], uv)
        bm = g.tex(BARK[0], g.uv(0.55))
        d = g.tex(DIRT[2], g.uv(1.3))
        vc = g.colour()
        m = g.code(ROOT_MASKS, [("B", b, "RGB"), ("BM", bm, "RGB"), ("D", d, "RGB"), ("VC", vc, "")])
        base = g.code(ROOT_COLOUR, [("B", b, "RGB"), ("D", d, "RGB"), ("VC", vc, ""), ("M", m, "")], 3, -300)
        rough = g.code("return lerp(lerp(0.62, 0.93, M.x), 0.96, M.y);", [("M", m, "")], 1, -300)
        ao = g.code("return lerp(1.0, 0.55, M.x);", [("M", m, "")], 1, -300)
        g.done(base, rough, g.normal(n, 2.4), ao=ao)
    return build


def report(names, home):
    """Compile state of the rebuilt masters: (name, pixel shader instructions, samplers)."""
    out = []
    for name in names:
        mat = unreal.load_asset(home + "/" + name)
        st = MEL.get_statistics(mat)
        out.append((name, st.num_pixel_shader_instructions, st.num_samplers))
    return out
