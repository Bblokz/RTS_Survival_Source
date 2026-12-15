"""Five retexture pitches for the SK_Wrack ship walls (2026-12-12). Throwaway preview materials, never saved.

Each pitch is a variant of wr_pbr.steel() and keeps the kit's vertex-colour contract:
  Col R rust / G paint (0 grey, 0.5 red anti-fouling, 1 bronze) / B soot, >0.85 = dark void (fake openings).
UV0: U runs along a wall face, 1 UV = 4 m. Heights come from LocalPosition z (cm above the piece's base), so the
vertical effects (streaks, tide lines, sand) are right whatever way V runs; they are masked to vertical faces.

  A  peel     Megascans Rusty_Metal scan: battleship grey peeling off in islands over rust
  B  plates   riveted hull strakes: plate seams, rivet rows, per-plate tone, rust bleeding down from seams
  C  tide     rust tears and dried-sea tide lines: salt bands, wet stains, crusted foot
  D  blast    sand-blasted: east-facing (sunlit, windward) and low faces stripped to bare, metallic steel; sand drifts at the foot
  E  scorch   fire-scorched: carbon soot, heat-tinted (straw to blue) bare steel, blistered paint
"""
import unreal

import gh_pbr

MEL = unreal.MaterialEditingLibrary
Graph = gh_pbr.Graph
DIRT = gh_pbr.DIRT
RUST = gh_pbr.RUST
MS = "/Game/Megascans/Surfaces/"
RM = MS + "Rusty_Metal_vmghfhro/"
SCR = MS + "Scratched_Metal_vdekfdgc/T_ScratchedMetal_vdekfdgc_4K_MR"
LEAK = "/Game/MillitaryBase/Textures/T_metal-leaking-"
HOME = "/Game/_WrackPitch"

TEXTURES = [RUST + "A", RUST + "N", RUST + "R", DIRT[0], DIRT[1], DIRT[2],
            RM + "T_Rusty_Metal_vmghfhro_4K_D", RM + "T_Rusty_Metal_vmghfhro_4K_N", RM + "T_RustyMetal_vmghfhro_4K_ORDp",
            SCR, LEAK + "d", LEAK + "n"]

WALL_MESHES = ("SM_WRK_Hull_A", "SM_WRK_Hull_B", "SM_WRK_Plating_A", "SM_WRK_Plating_B", "SM_WRK_Bulk_A",
               "SM_WRK_Bulk_B", "SM_WRK_Bulk_C", "SM_WRK_Break_A", "SM_WRK_Break_B", "SM_WRK_BulkTall_A",
               "SM_WRK_BulkTall_B", "SM_WRK_HullTall", "SM_WRK_SuperWall", "SM_WRK_FrameTall_A", "SM_WRK_FrameTall_B",
               "SM_WRK_Rib", "SM_WRK_Peeled")

HASH = "float h21(float2 p){ p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }"
from wr_pbr import TAIL, VOID_ROUGH, VOID_METAL, P  # noqa: E402,F401  (shared with the production walls)


# ============================================================================================ A  peel
A_MASK = """
// x paint (scan's blue-grey islands, grown/shrunk by Col R rust and wall-scale noise), y vertical face
float isl = (D.b - D.r) + 0.045 + (BIGA.b - 0.46) * 0.10 - (VC.r - 0.5) * 0.12 + (BIGB.b - 0.46) * 0.08;
float pm = saturate(isl * 14.0);
return float3(pm, saturate((0.6 - abs(WN.z)) * 4.0), 0);
"""
A_COLOUR = """
float lum = dot(D, float3(0.3, 0.59, 0.11));
float3 paint = float3(0.150, 0.158, 0.168) * lerp(0.78, 1.18, BIGA.b) * pow(saturate(lum / 0.085), 0.35);
float3 rust = D * float3(1.05, 0.92, 0.85) * lerp(0.75, 1.15, BIGB.b);
float3 base = lerp(rust, paint, M.x);
""" + TAIL
A_ROUGH = "float r = lerp(O.g * 1.02, 0.46 + 0.12 * BIGA.b, M.x); " + VOID_ROUGH


def pitch_a(mat):
    g = P(mat)
    uv = g.uv(1.45)                                       # 2.75 m scan repeat
    d, n, o = g.tex(RM + "T_Rusty_Metal_vmghfhro_4K_D", uv), g.tex(RM + "T_Rusty_Metal_vmghfhro_4K_N", uv), \
        g.tex(RM + "T_RustyMetal_vmghfhro_4K_ORDp", uv)
    base_in = g.base_in()
    m = g.code(A_MASK, base_in + [("D", d, "RGB")])
    base = g.code(A_COLOUR, base_in + [("D", d, "RGB"), ("M", m, "")], 3, -300)
    rough = g.code(A_ROUGH, base_in + [("O", o, "RGB"), ("M", m, "")], 1, -300)
    normal = g.code("float3 v = N; v.xy *= lerp(1.6, 1.1, M.x); return normalize(v);", [("N", n, "RGB"), ("M", m, "")])
    metal = g.code("float m = 0.0; " + VOID_METAL, base_in, 1, -300)
    ao = g.code("return lerp(O.r, 1.0, 0.25);", [("O", o, "RGB")], 1, -300)
    g.done(base, rough, normal, metal=metal, ao=ao)


# ============================================================================================ B  plates
B_FIELD = HASH + """
// strakes 150 cm tall, plates 600 cm long, rows offset half a plate; u, z in cm
float hgt(float u, float z){
    float row = floor(z / 150.0);
    float uu = u + row * 300.0;
    float dz = min(frac(z / 150.0), 1.0 - frac(z / 150.0)) * 150.0;
    float du = min(frac(uu / 600.0), 1.0 - frac(uu / 600.0)) * 600.0;
    float seam = 1.0 - smoothstep(0.6, 2.4, min(dz, du));
    float bead = (1.0 - smoothstep(0.0, 1.2, abs(min(dz, du) - 2.6))) * 0.35;
    // rivet rows 7 cm off each horizontal seam, 11 cm pitch; and down each butt seam
    float fz = frac(z / 150.0) * 150.0;
    float rz = min(abs(fz - 7.0), abs(fz - 143.0));
    float ru = abs(frac(uu / 11.0) - 0.5) * 11.0;
    float rivh = 1.0 - saturate((ru * ru + rz * rz) / 6.0);
    float fu = frac(uu / 600.0) * 600.0;
    float ru2 = min(abs(fu - 7.0), abs(fu - 593.0));
    float rz2 = abs(frac(z / 11.0) - 0.5) * 11.0;
    float rivv = 1.0 - saturate((ru2 * ru2 + rz2 * rz2) / 6.0);
    // each strake laps over the one below: plate surface tilts out toward its lower edge
    float lap = (1.0 - frac(z / 150.0)) * 0.6;
    return lap - seam * 1.4 + bead + max(rivh, rivv) * 1.1;
}
"""
B_NORMAL = """
struct F { """ + B_FIELD + """ };
F f;
float u = UV.x * 400.0, z = LP.z;
float e = 0.6;
float h0 = f.hgt(u, z), hu = f.hgt(u + e, z), hz = f.hgt(u, z + e);
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float2 grad = float2(hu - h0, hz - h0) / e * vert;
float3 v = N; v.xy *= 0.9;
v.xy += float2(-grad.x, grad.y) * 0.55;
return normalize(v);
"""
B_PLATE = """
struct F { """ + HASH + """ };
F f;
float u = UV.x * 400.0, z = LP.z;
float row = floor(z / 150.0);
float uu = u + row * 300.0;
float2 id = float2(floor(uu / 600.0), row);
float t = f.h21(id), t2 = f.h21(id + 17.3);
// rust bleeding down from the seam above: distance below the next horizontal seam, cm
float below = (1.0 - frac(z / 150.0)) * 150.0;
float streak = saturate(R.r * 1.6 - 0.35);
float bleed = exp(-below / (25.0 + 45.0 * t2)) * streak;
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float dz = min(frac(z / 150.0), 1.0 - frac(z / 150.0)) * 150.0;
float du = min(frac(uu / 600.0), 1.0 - frac(uu / 600.0)) * 600.0;
float seam = (1.0 - smoothstep(1.0, 4.0, min(dz, du))) * vert;
return float3(t + floor(seam * 8.0 + 0.5) * 10.0, t2, bleed * vert);
"""
B_MASK = """
float rust = saturate((VC.r - 0.55 + (D.b - 0.46) * 1.3 + (BIGA.b - 0.46) * 0.9 + (PL.y - 0.5) * 0.35) * 3.0);
return float3(saturate(rust + PL.z * 0.8), 0, 0);
"""
B_COLOUR = """
float grain = lerp(0.82, 1.12, RR.r);
float3 paint = float3(0.140, 0.148, 0.156) * grain * lerp(0.80, 1.20, PL.x - floor(PL.x / 10.0) * 10.0) * lerp(0.85, 1.12, BIGA.b);
float3 rustc = RA * float3(0.42, 0.27, 0.18) * lerp(0.6, 1.1, D.b);
float3 base = lerp(paint, rustc, M.x);
base *= 1.0 - 0.55 * floor(PL.x / 10.0) / 8.0;                 // seam line reads from range
""" + TAIL
B_ROUGH = "float r = lerp(0.46 + 0.16 * (PL.x - floor(PL.x / 10.0) * 10.0) + 0.1 * D.b, RR.r, M.x); " + VOID_ROUGH


def pitch_b(mat):
    g = P(mat)
    uv = g.uv(1.2)
    ra, rn, rr = g.tex(RUST + "A", uv), g.tex(RUST + "N", uv), g.tex(RUST + "R", uv)
    d = g.tex(DIRT[2], g.uv(1.7))
    streak_uv = g.uv_code("return float3(UV.x * 9.0, LP.z / 900.0, 0);", [("UV", g.uv1, ""), ("LP", g.lp, "")])
    st = g.tex(DIRT[2], streak_uv)                       # vertically stretched noise: bleed streaks
    base_in = g.base_in()
    pl = g.code(B_PLATE, base_in + [("R", st, "RGB")])
    m = g.code(B_MASK, base_in + [("D", d, "RGB"), ("PL", pl, "")])
    base = g.code(B_COLOUR, base_in + [("RA", ra, "RGB"), ("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, ""),
                                       ("PL", pl, "")], 3, -300)
    rough = g.code(B_ROUGH, base_in + [("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, ""), ("PL", pl, "")], 1, -300)
    normal = g.code(B_NORMAL, base_in + [("N", rn, "RGB")])
    metal = g.code("float m = 0.0; " + VOID_METAL, base_in, 1, -300)
    ao = g.code("return lerp(1.0, 0.72, M.x * (1.0 - D.b));", [("D", d, "RGB"), ("M", m, "")], 1, -300)
    g.done(base, rough, normal, metal=metal, ao=ao)


# ============================================================================================ C  tide
C_MASK = """
// x rust (incl. leak streaks), y salt line, z crust/wet below the lowest line
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float z = LP.z + (BIGA.b - 0.46) * 40.0;
float lines[4] = {120.0, 290.0, 470.0, 700.0};
float salt = 0.0, wet = 0.0;
[unroll] for (int i = 0; i < 4; i++) {
    float d = z - lines[i];
    salt = max(salt, (1.0 - smoothstep(2.0, 7.0, abs(d - 2.0))) * (1.0 - 0.18 * i));
    wet = max(wet, (d < 0.0 ? exp(d / 35.0) : 0.0) * (0.9 - 0.15 * i));
}
float sea = 1.0 - smoothstep(0.0, 760.0, z);                     // longer under water lower down
float leak = saturate(((L.r - L.b) - 0.02) * 9.0) * saturate(L.r * 3.0);
float rust = saturate((VC.r - 0.55 + (D.b - 0.46) * 1.3 + sea * 0.35) * 3.0);
rust = saturate(rust + leak * 1.1 * vert);
float crust = (1.0 - smoothstep(60.0, 125.0, z + (D.b - 0.46) * 60.0)) * vert;
return float3(rust, salt * vert, saturate(max(crust, wet * 0.6 * vert)));
"""
C_COLOUR = """
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float high = smoothstep(500.0, 900.0, LP.z) * vert;                 // sun-bleached chalky paint up high
float grain = lerp(0.82, 1.12, RR.r);
float3 paint = float3(0.140, 0.148, 0.156) * grain * lerp(0.85, 1.12, BIGA.b);
paint = lerp(paint, paint * 1.45 + float3(0.012, 0.010, 0.006), high);
float3 rustc = RA * float3(0.44, 0.27, 0.17) * lerp(0.55, 1.1, D.b);
float3 base = lerp(paint, rustc, M.x);
float below = 1.0 - smoothstep(60.0, 125.0, LP.z + (D.b - 0.46) * 60.0);
base = lerp(base, base * 0.62, saturate(M.z - below) * 0.9);                       // wet stain under a line
base = lerp(base, float3(0.40, 0.355, 0.30) * lerp(0.8, 1.1, D.b), below * vert * 0.85);  // salt + sand crust
base = lerp(base, float3(0.58, 0.56, 0.52), M.y * 0.85);                           // salt line
""" + TAIL
C_ROUGH = """
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float high = smoothstep(500.0, 900.0, LP.z) * vert;
float r = lerp(lerp(0.50, 0.78, high) + 0.1 * D.b, RR.r, M.x);
r = lerp(r, 0.95, max(M.y, M.z * 0.8));
""" + VOID_ROUGH


def pitch_c(mat):
    g = P(mat)
    uv = g.uv(1.6)
    ra, rn, rr = g.tex(RUST + "A", uv), g.tex(RUST + "N", uv), g.tex(RUST + "R", uv)
    d = g.tex(DIRT[2], g.uv(1.7))
    leak_uv = g.uv_code("return float3(UV.x * 1.33 + floor(UV.x * 0.8) * 0.37, -LP.z / 320.0, 0);",
                        [("UV", g.uv1, ""), ("LP", g.lp, "")])
    leak = g.tex(LEAK + "d", leak_uv)
    leakn = g.tex(LEAK + "n", leak_uv)
    base_in = g.base_in()
    m = g.code(C_MASK, base_in + [("D", d, "RGB"), ("L", leak, "RGB")])
    base = g.code(C_COLOUR, base_in + [("RA", ra, "RGB"), ("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, "")], 3, -300)
    rough = g.code(C_ROUGH, base_in + [("RR", rr, "RGB"), ("D", d, "RGB"), ("M", m, "")], 1, -300)
    normal = g.code("float3 v = N; v.xy *= lerp(0.6, 1.5, M.x); v.xy += LN.xy * 0.6; return normalize(v);",
                    [("N", rn, "RGB"), ("LN", leakn, "RGB"), ("M", m, "")])
    metal = g.code("float m = 0.0; " + VOID_METAL, base_in, 1, -300)
    ao = g.code("return lerp(1.0, 0.7, M.x * (1.0 - D.b));", [("D", d, "RGB"), ("M", m, "")], 1, -300)
    g.done(base, rough, normal, metal=metal, ao=ao)


# ============================================================================================ D  blast
D_MASK = """
// x bare steel, y primer at the blast edge, z sand (foot drift + dust on up faces)
float vert = saturate((0.6 - abs(WN.z)) * 4.0);
float wind = saturate(WN.y * 1.3 - 0.15);                            // wind from the east: the sunlit faces are scoured
float low = 1.0 - smoothstep(40.0, 420.0, LP.z);
float blast = saturate(wind * 0.85 + low * 0.55 + (BIGA.b - 0.46) * 0.8) * vert;
float keep = D.b * 0.55 + S.g * 0.45 + (VC.r - 0.5) * 0.2;           // where paint holds on
float bare = saturate((blast - keep) * 7.0);
float primer = saturate((blast - keep + 0.12) * 7.0) * (1.0 - bare);
float drift = (1.0 - smoothstep(0.0, 35.0 + 70.0 * D.b, LP.z)) * vert * (1.0 - wind * 0.7);
float dust = saturate((WN.z - 0.55) * 4.0) * (0.45 + 0.4 * D.b);
return float3(bare, primer, saturate(max(drift, dust)));
"""
D_COLOUR = """
float3 paint = float3(0.150, 0.157, 0.165) * lerp(0.85, 1.25, BIGA.b) * lerp(0.85, 1.1, D.b);
paint = lerp(paint, float3(0.075, 0.062, 0.050), saturate(VC.r - 0.55) * 1.5);   // old rust under paint
float3 steel = float3(0.56, 0.56, 0.57) * lerp(0.72, 1.05, S.g);
float3 primerc = float3(0.26, 0.085, 0.05) * lerp(0.8, 1.1, D.b);
float3 base = lerp(paint, primerc, M.y);
base = lerp(base, steel, M.x);
base = lerp(base, float3(0.43, 0.31, 0.20) * lerp(0.85, 1.1, D.b), M.z);
""" + TAIL
D_ROUGH = """
float r = lerp(0.68 + 0.1 * D.b, 0.62, M.y);
r = lerp(r, 0.22 + 0.42 * S.g, M.x);
r = lerp(r, 0.95, M.z);
""" + VOID_ROUGH
D_METAL = "float m = M.x * (1.0 - M.z); " + VOID_METAL


def pitch_d(mat):
    g = P(mat)
    d = g.tex(DIRT[2], g.uv(1.7))
    dn = g.tex(DIRT[1], g.uv(1.7))
    s = g.tex(SCR, g.uv(0.9, 3.6))                        # squashed scratch scan: horizontal wind scour
    rn = g.tex(RUST + "N", g.uv(1.6))
    base_in = g.base_in()
    m = g.code(D_MASK, base_in + [("D", d, "RGB"), ("S", s, "RGB")])
    base = g.code(D_COLOUR, base_in + [("D", d, "RGB"), ("S", s, "RGB"), ("M", m, "")], 3, -300)
    rough = g.code(D_ROUGH, base_in + [("D", d, "RGB"), ("S", s, "RGB"), ("M", m, "")], 1, -300)
    normal = g.code("float3 v = lerp(N, DN, M.z); v.xy *= lerp(0.7, 0.35, M.x); return normalize(v);",
                    [("N", rn, "RGB"), ("DN", dn, "RGB"), ("M", m, "")])
    metal = g.code(D_METAL, base_in + [("M", m, "")], 1, -300)
    ao = g.code("return lerp(1.0, 0.8, M.z * (1.0 - D.b));", [("D", d, "RGB"), ("M", m, "")], 1, -300)
    g.done(base, rough, normal, metal=metal, ao=ao)


# ============================================================================================ E  scorch (picked; lives in wr_pbr)
from wr_pbr import _scorch_graph as pitch_e  # noqa: E402


PITCHES = {"A_peel": pitch_a, "B_plates": pitch_b, "C_tide": pitch_c, "D_blast": pitch_d, "E_scorch": pitch_e}


def build(names=None):
    """Create the pitch materials in memory (transient package path, never saved). Returns name -> material."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    out = {}
    for name, fn in PITCHES.items():
        if names and name not in names:
            continue
        path = HOME + "/M_WRK_Pitch_" + name
        mat = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        if mat is None:
            mat = tools.create_asset("M_WRK_Pitch_" + name, HOME, unreal.Material, unreal.MaterialFactoryNew())
        else:
            MEL.delete_all_material_expressions(mat)
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        fn(mat)
        MEL.recompile_material(mat)
        out[name] = mat
    return out


def force_textures():
    for p in TEXTURES:
        t = unreal.load_asset(p)
        if t is None:
            raise RuntimeError("missing texture " + p)
        t.set_force_mip_levels_to_be_resident(600.0)


def wall_components():
    """ISM / HISM components (and static mesh components) in the level whose mesh is a ship wall piece."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    comps = []
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            sm = c.get_editor_property("static_mesh")
            if sm is not None and sm.get_name() in WALL_MESHES:
                comps.append(c)
    return comps


def apply(comps, mat):
    """mat None: drop the overrides (back to M_WRK_SteelSolid)."""
    for c in comps:
        if mat is None:
            c.set_editor_property("override_materials", [])
        else:
            c.set_material(0, mat)
