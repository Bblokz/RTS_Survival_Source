"""Three TMP materials for the light designs of Coop_Paris (private, not used by any map):   bash ../atmosphere/run_cmdlet.sh <this file> light_build
  TMP_M_ParisLight_Haze    post process, drawn BEFORE the fog of war: haze that begins far away, haze in the river bed, a heavier haze round the Tower, soft glow over the nest places
  TMP_M_ParisLight_Sky     unlit sky dome: heavy cloud, a band of light where the sun is, a violet weight in the direction of the Tower
  TMP_M_ParisLight_Clouds  light function of the sun: cloud shade
No engine fog of any kind (the owner's rule)."""
import sys
import unreal as U
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/atmosphere")
import atmosphere_build as ab      # noqa: E402
FINAL = len(sys.argv) > 1 and sys.argv[1] == "final"       # final = the materials of the map, M_ParisLight_* and MI_ParisLight_*_Dusk, in Atmosphere/Light
ab.FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/Light" + ("" if FINAL else "3")
F1, F3 = U.CustomMaterialOutputType.CMOT_FLOAT1, U.CustomMaterialOutputType.CMOT_FLOAT3
MP = U.MaterialProperty


def vectors(m, c, names, y=600):
    for i, (n, v) in enumerate(names):
        p = ab.node(m, "VectorParameter", -1300, y + 120 * i, parameter_name=n, default_value=U.LinearColor(*v))
        rgba = ab.node(m, "AppendVector", -1000, y + 120 * i)           # the first output is only RGB
        ab.link(p, "", rgba, "A")
        ab.link(p, "A", rgba, "B")
        ab.link(rgba, "", c, n)


NOISE = """
struct FN {
 float H(float2 p) { p = frac(p * float2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x); }
 float V(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); return lerp(lerp(H(i), H(i + float2(1, 0)), f.x), lerp(H(i + float2(0, 1)), H(i + 1), f.x), f.y); }
 float B(float2 p, int n) { float s = 0, a = 0.5, w = 0; for (int k = 0; k < n; k++) { s += a * V(p); w += a; p = p * 2.03 + 17.1; a *= 0.5; } return s / w; }
}; FN N;
"""


def haze():
    m = ab.fresh_material(("" if FINAL else "TMP_") + "M_ParisLight_Haze")
    m.set_editor_property("material_domain", U.MaterialDomain.MD_POST_PROCESS)
    m.set_editor_property("blendable_location", U.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)
    code = NOISE + """
struct FO { float Get(float3 C, float R, float Flat, float3 Cam, float3 D, float L) {
 float3 s = float3(1, 1, Flat) / R; float3 o = (Cam - C) * s, d = D * s; float a = dot(d, d), b = dot(o, d), oo = dot(o, o), q = b * b - a * (oo - 1);
 if (q <= 0) return 0; q = sqrt(q); float t = max((-b - q) / a, 0), e = min((-b + q) / a, L); if (e <= t) return 0;
 float k = (e - t) - (oo * (e - t) + b * (e * e - t * t) + a * (e * e * e - t * t * t) / 3); return max(k, 0) / R; } }; FO O;
float3 V = P - Cam; float L = length(V); float3 D = V / max(L, 1); float3 C = Scene;
float Far = HazeColor.a * (1 - exp(-max(L - HazeShape.x, 0) / HazeShape.y)) * exp(-max(D.z, 0) * HazeShape.z);
float2 S = normalize(SunSide.xy); float Side = pow(saturate(dot(normalize(D.xy + 1e-5), S)), 6);
C = lerp(C, lerp(HazeColor.rgb, SunHaze.rgb, Side * SunHaze.a), Far);
float2 E2 = exp(-max(float2(P.z, Cam.z) - LowShape.x, 0) / LowShape.y); float Dz = Cam.z - P.z;
float Low = LowColor.a * L * (abs(Dz) > 5 ? (E2.x - E2.y) / Dz : E2.x / LowShape.y);      // LowColor.a = how thick it is seen from straight above its ground; no edge from any height
Low *= smoothstep(0.42, 0.68, N.B(P.xy / 1900 + 7.3, 2));                                 // in patches, about 20 m
C = lerp(C, LowColor.rgb, LowShape.z * (1 - exp(-Low / LowShape.z)));
C = lerp(C, TowerColor.rgb, 1 - exp(-TowerColor.a * O.Get(float3(-5200, -6500, 2500), TowerShape.x, TowerShape.y, Cam, D, L)));
float3 A = float3(-9000, -10300, 0), B = float3(16200, -2700, 150), E = float3(-16200, 1600, 0);
float Nest = O.Get(A, NestShape.x, NestShape.y, Cam, D, L) + O.Get(B, NestShape.x, NestShape.y, Cam, D, L) + O.Get(E, NestShape.x, NestShape.y, Cam, D, L);
C = lerp(C, NestColor.rgb, 1 - exp(-NestColor.a * Nest));
float Glow = O.Get(A, GlowShape.x, GlowShape.y, Cam, D, L) + O.Get(B, GlowShape.x, GlowShape.y, Cam, D, L) + O.Get(E, GlowShape.x, GlowShape.y, Cam, D, L);
return C + GlowColor.rgb * GlowColor.a * Glow * Glow;"""
    names = [("HazeColor", (.1, .09, .11, 0)), ("HazeShape", (9000, 40000, 5, 0)), ("SunHaze", (.3, .2, .1, 0)), ("SunSide", (1, 0, 0, 0)), ("LowColor", (.1, .08, .13, 0)), ("LowShape", (-480, 150, .4, 0)),
             ("TowerColor", (.1, .06, .14, 0)), ("TowerShape", (12000, 1.5, 0, 0)), ("NestColor", (.1, .06, .14, 0)), ("NestShape", (3000, 3, 0, 0)), ("GlowColor", (.3, .05, .5, 0)), ("GlowShape", (1400, 1.6, 0, 0))]
    c = ab.custom(m, -500, 0, code, ["Scene", "P", "Cam"] + [n for n, _ in names], F3, "haze of the light design")
    ab.link(ab.node(m, "SceneTexture", -1300, 0, scene_texture_id=U.SceneTextureId.PPI_POST_PROCESS_INPUT0), "Color", c, "Scene")
    ab.link(ab.node(m, "WorldPosition", -1300, 250), "", c, "P")
    ab.link(ab.node(m, "CameraPositionWS", -1300, 400), "", c, "Cam")
    vectors(m, c, names)
    ab.out(c, "", MP.MP_EMISSIVE_COLOR)
    return m


def sky():
    m = ab.fresh_material(("" if FINAL else "TMP_") + "M_ParisLight_Sky")
    m.set_editor_property("shading_model", U.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    code = NOISE + """
float3 D = normalize(P - Cam); float Up = max(D.z, 0); float2 q = D.xy / (Up + 0.16);
float n = N.B(q * Cloud.x + T * 0.004, 5); n = saturate((n - 0.5) * Cloud.y + 0.5);
float3 C = lerp(Horizon.rgb, High.rgb, pow(saturate(Up * Horizon.a), 0.6)) * lerp(1 - Cloud.z, 1 + Cloud.z, n);
float Az = saturate(dot(normalize(D.xy + 1e-5), normalize(SunSide.xy)));
C += Glow.rgb * pow(Az, SunSide.z) * exp(-pow(max(Up - SunSide.w, 0) / Glow.a, 1.3)) * lerp(0.45, 1.25, n);
float2 W = normalize(float2(-5200, -6500) - Cam.xy); float O = pow(saturate(dot(normalize(D.xy + 1e-5), W)), 5) * exp(-Up * 2.2);
return lerp(C, Omen.rgb * lerp(0.6, 1.4, n), saturate(Omen.a * O));"""
    names = [("Horizon", (.115, .108, .098, 2)), ("High", (.06, .066, .078, 1)), ("Cloud", (1.2, 2.2, .3, 0)), ("SunSide", (1, 0, 6, .03)), ("Glow", (0, 0, 0, .1)), ("Omen", (.1, .06, .13, 0))]
    c = ab.custom(m, -500, 0, code, ["P", "Cam", "T"] + [n for n, _ in names], F3, "sky of the light design")
    ab.link(ab.node(m, "WorldPosition", -1300, 0), "", c, "P")
    ab.link(ab.node(m, "CameraPositionWS", -1300, 150), "", c, "Cam")
    ab.link(ab.node(m, "Time", -1300, 300), "", c, "T")
    vectors(m, c, names)
    ab.out(c, "", MP.MP_EMISSIVE_COLOR)
    return m


def clouds():
    m = ab.fresh_material(("" if FINAL else "TMP_") + "M_ParisLight_Clouds")
    m.set_editor_property("material_domain", U.MaterialDomain.MD_LIGHT_FUNCTION)
    code = NOISE + """
float n = N.B(UV * Pattern.x + float2(0.22, 1.0) * T * Pattern.y, 3);
return lerp(Pattern.w, 1.0, smoothstep(Pattern.z - 0.10, Pattern.z + 0.10, n));"""
    c = ab.custom(m, -500, 0, code, ["UV", "T", "Pattern"], F1, "cloud shade")
    ab.link(ab.node(m, "TextureCoordinate", -1300, 0), "", c, "UV")
    ab.link(ab.node(m, "Time", -1300, 150), "", c, "T")
    vectors(m, c, [("Pattern", (3.0, .01, .5, .4))], 300)               # shapes per 200 m, speed, cover (0.35 little, 0.65 much), what is left of the sun in the shade
    ab.out(c, "", MP.MP_EMISSIVE_COLOR)
    return m


for make in (haze, sky, clouds):
    m = make()
    ab.MEL.recompile_material(m)
    U.log_warning("PARATMO LIGHT %s saved %s, %d nodes" % (m.get_name(), U.EditorAssetLibrary.save_loaded_asset(m, False), ab.MEL.get_num_material_expressions(m)))
if FINAL:
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3")
    import light_plan
    B = light_plan.DESIGNS["B"]
    for name, values in (("Haze", B["haze"]), ("Sky", B["sky"]), ("Clouds", {"Pattern": B["clouds"]})):
        path = ab.FOLDER + "/MI_ParisLight_%s_Dusk" % name
        mi = U.load_asset(path) if ab.ASSETS.does_asset_exist(path) else ab.TOOLS.create_asset("MI_ParisLight_%s_Dusk" % name, ab.FOLDER, U.MaterialInstanceConstant, U.MaterialInstanceConstantFactoryNew())
        ab.MEL.set_material_instance_parent(mi, U.load_asset(ab.FOLDER + "/M_ParisLight_" + name))
        for key, value in values.items():
            ab.MEL.set_material_instance_vector_parameter_value(mi, key, U.LinearColor(*(tuple(value) + (1.0,))[:4]))
        ab.MEL.update_material_instance(mi)
        U.log_warning("PARATMO LIGHT %s saved %s" % (path, U.EditorAssetLibrary.save_loaded_asset(mi, False)))
    raise SystemExit
old = U.load_asset("/Game/RTS_Survival/Materials/Sky/M_Clouds_Default")
for e in U.ObjectIterator(U.MaterialExpression):
    if e.get_path_name().startswith(old.get_path_name() + ":"):
        U.log_warning("PARATMO OLDCLOUDS " + e.get_name() + " " + " ".join("%s=%s" % (k, e.get_editor_property(k)) for k in ("r", "speed_x", "speed_y", "u_tiling", "v_tiling", "texture", "const_a", "const_b", "code", "constant") if hasattr(e, k)))
