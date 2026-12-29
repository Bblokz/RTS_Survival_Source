"""Builds the wet look of the Purple Death (Coop_Paris): textures, cover, bodies, coat for walls and vehicles.
Headless: run_assets.sh. PD_ONLY=textures,ground,detail,skin,organism,coat,vehicle picks steps. Never writes M_PD_Ground / M_PD_Detail / M_PD_Organism (Warsaw)."""
import json, os, traceback
import unreal as E

HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
MATS, TEX, ORG = HOME + "/Materials", HOME + "/Textures", HOME + "/Materials/Organisms"
# The Paris mission wears the wet materials, so a trial is written to a folder of its own. Only PD_LIVE=1 writes the real ones.
LIVE = os.environ.get("PD_LIVE") == "1"
TRIAL = HOME + "/Tests/" + os.environ.get("PD_TRIAL", "Look")      # a second trial folder lets two versions stand side by side
TO_MATS, TO_FUN, TO_ORG = (MATS, MATS + "/Functions", ORG) if LIVE else (TRIAL, TRIAL, TRIAL)
SRC = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/tex/"
REPORT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/assets_report.json"
ONLY = [s for s in os.environ.get("PD_ONLY", "ground,skin,detail,organism,coat,vehicle,coattest").split(",") if s]
A, MEL = E.EditorAssetLibrary, E.MaterialEditingLibrary
TOOLS = E.AssetToolsHelpers.get_asset_tools()
MP, CT = E.MaterialProperty, E.CustomMaterialOutputType
F1, F2, F3, F4 = CT.CMOT_FLOAT1, CT.CMOT_FLOAT2, CT.CMOT_FLOAT3, CT.CMOT_FLOAT4
LINEAR = E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
IN = E.FunctionInputType
out = {"errors": [], "saved": []}


to_save = []


def save(path):
    if path not in to_save:
        to_save.append(path)


def save_all():
    """Everything or nothing: no file is written when a step went wrong."""
    if out["errors"]:
        return
    if not LIVE and any(not p.startswith(TRIAL + "/") for p in to_save):
        out["errors"].append("a trial must not write " + str(to_save)); return
    for path in to_save:
        out["saved" if A.save_asset(path, only_if_is_dirty=False) else "errors"].append(path)


def textures():
    for name in ("T_PD_Wet_Flow", "T_PD_Wet_Trunk", "T_PD_Wet_Fold", "T_PD_Wet_Film"):
        task = E.AssetImportTask()
        for k, v in dict(filename=SRC + name + ".png", destination_path=TEX, destination_name=name, automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(k, v)
        TOOLS.import_asset_tasks([task])
        t = E.load_asset(TEX + "/" + name)
        t.set_editor_property("srgb", False)
        t.set_editor_property("compression_settings", E.TextureCompressionSettings.TC_BC7)
        t.set_editor_property("lod_group", E.TextureGroup.TEXTUREGROUP_WORLD)
        save(TEX + "/" + name)


# ------------------------------------------------------------------------------------------------------ shader code
FIELD = """
struct FPurpleDeathField
{
	Texture2D Tex; float4 Grid; float T;
	float4 Cell(int2 C) { return Tex.Load(int3(clamp(C, int2(0, 0), int2(Grid.zw) - 1), 0)) * 65535.0; }
	// Grows in 2.5 s; a hole snaps shut to nothing in 0.35 s; dry cover sinks in 1.8 s.
	float Cover(float4 P)
	{
		float A = P.x * 0.1, L = P.y * 0.1;
		bool bLeaves = P.y < 65534.5;
		if (P.x < 65534.5 && A <= T)
		{
			float G = saturate((T - A) / 2.5);
			return (bLeaves && L > A) ? G * (1 - saturate((T - L) / 1.8)) : G;
		}
		return (bLeaves && L <= T) ? 1 - saturate((T - L) / 0.35) : 0;
	}
	float Dry(float4 P)
	{
		bool bDries = P.x < 65534.5 && P.y < 65534.5 && P.y > P.x;
		return bDries ? saturate((T - P.y * 0.1 + 3.5) / 3.5) : 0;
	}
};
FPurpleDeathField F; F.Tex = Field; F.Grid = Grid; F.T = Time;
"""
# The three wet textures keep normal.xy in RG. Everything is added up as slopes, so layers can be scaled and turned.
WET = """
struct FPurpleDeathWet
{
	float2 Slope(float4 T) { float2 N = T.xy * 2 - 1; return -N / sqrt(max(1 - dot(N, N), 0.05)); }
	float2 Turn(float2 V, float2 CS) { return float2(CS.x * V.x - CS.y * V.y, CS.y * V.x + CS.x * V.y); }
	float2 Hash(float2 P) { float3 Q = frac(P.xyx * float3(0.1031, 0.1030, 0.0973)); Q += dot(Q, Q.yzx + 33.33); return frac((Q.xx + Q.yz) * Q.zy); }
	// More than one normal inside a pixel makes the shine crawl: spread it instead.
	float Calm(float Rough, float3 N)
	{
		float3 X = ddx(N), Y = ddy(N);
		return sqrt(sqrt(saturate(pow(Rough, 4) + min(0.35 * (dot(X, X) + dot(Y, Y)), 0.10))));
	}
	// A sun of dusk shines flat. Every wet crest mirrors it, and at a flat angle any surface mirrors it white (Fresnel): seen from high up the whole cover turned pale gold.
	// All of this is 0 for a sun above 30 degrees.
	float LowSun() { return smoothstep(0.50, 0.25, View.AtmosphereLightDirection[0].z); }
	// 1 = this point would mirror the low sun.
	float Dusk(float3 N, float3 V) { return LowSun() * smoothstep(0.74, 0.94, dot(N, normalize(V + View.AtmosphereLightDirection[0].xyz))); }
	// On every side that the low sun reaches, the purple leans to blue against the orange light, so what comes back is purple again.
	float3 Lean(float3 N) { return lerp(1.0, float3(0.85, 0.65, 1.6), LowSun() * saturate(2 * dot(N, View.AtmosphereLightDirection[0].xyz))); }
	// For skins without metal: nearly no mirror there. Unreal takes the white of a flat angle away with it, below a specular of 0.25.
	void Tame(float D, inout float Rough, inout float Spec) { Rough = lerp(Rough, max(Rough, 0.50), D); Spec *= lerp(1.0, 0.12, D); }
};
FPurpleDeathWet W;
"""
SURFACE = FIELD + """
float Edges[3]; float Rise[3]; float Low[3]; float Fold0 = 0; float2 Extra = 0; float Dry0 = 0;
for (int S = 0; S < 3; ++S)
{
	float2 XY = Pos.xy + (S == 1 ? float2(50, 0) : S == 2 ? float2(0, 50) : float2(0, 0));
	float2 G = XY / 200.0 - Grid.xy - 0.5;
	int2 I = int2(floor(G)); float2 R = G - I; R = R * R * (3 - 2 * R);
	float C = 0, H = 0, K = 0, D = 0, Ph = 0, W2 = 0;
	for (int N = 0; N < 4; ++N)
	{
		int2 O = int2(N & 1, N >> 1);
		float4 P = F.Cell(I + O);
		float W = (O.x ? R.x : 1 - R.x) * (O.y ? R.y : 1 - R.y) + 0.0001;
		bool bKnown = fmod(P.w, 2.0) > 0.5;
		C += W * F.Cover(P); H += bKnown ? W * (P.z - 32768.0) : 0; K += bKnown ? W : 0;
		if (P.x < 65534.5) { D += W * F.Dry(P); Ph += W * P.x * 0.1; W2 += W; }
	}
	Low[S] = K > 0.001 ? H / K : Pos.z;
	// The same two folds as in the pixel shader, at the detail the half metre quads can carry.
	float2 V = float2(0.7961 * XY.x + 0.6052 * XY.y, -0.6052 * XY.x + 0.7961 * XY.y);
	float Fo = 0.72 * Fold.SampleLevel(FoldSampler, XY / 3200.0, 3.5).z + 0.28 * Fold.SampleLevel(FoldSampler, V / 1930.0 + float2(0.31, 0.17), 4).z;
	// High folds run ahead of the low ones: the front is a row of lobes.
	Edges[S] = C + (Fo - 0.5) * 0.9 * saturate(C * 4);
	if (S == 0) { Fold0 = Fo; Extra = W2 > 0.001 ? float2(D, Ph) / W2 : 0; }
}
float Alive = 1 - 0.6 * Extra.x;
for (int Q = 0; Q < 3; ++Q)
{
	float M = smoothstep(0.18, 0.62, Edges[Q]);
	float Lip = exp(-pow((Edges[Q] - 0.62) / 0.22, 2)) * M;
	Rise[Q] = Low[Q] - 32 + M * (38 + Fold0 * FoldCm * Alive) + Lip * LipCm * (0.5 + Fold0) * Alive;
}
// Regions of 50 to 90 m change so slowly that the corners of the half metre quads carry them.
Extra0 = float3(Extra, Fold.SampleLevel(FoldSampler, float2(0.42 * Pos.x - 0.9075 * Pos.y, 0.9075 * Pos.x + 0.42 * Pos.y) / 8700.0 + 0.4, 3.5).z);
// The lip hangs over its foot: its upper part is pushed out, away from the growth.
float2 Out = float2(Edges[0] - Edges[1], Edges[0] - Edges[2]); Out /= max(length(Out), 0.02);
float Hang = smoothstep(0.30, 0.52, Edges[0]) * smoothstep(1.0, 0.62, Edges[0]) * Alive;
Lift = float3(Pos.xy + Out * Hang * HangCm * (0.4 + Fold0), Rise[0]);
return float4((Rise[1] - Rise[0]) / 50.0, (Rise[2] - Rise[0]) / 50.0, Edges[0], Fold0);
"""
COLOUR = """
// Skin close to black; a vessel is darker still and shows by its shape and shine. Purple only where light comes through thin skin.
float3 FleshColour = float3(0.0110, 0.0032, 0.0135), VesselColour = float3(0.0055, 0.0024, 0.0070), ThinColour = float3(0.0330, 0.0070, 0.0360);
float3 DeepColour = float3(0.17, 0.018, 0.24);          // the light in the depth between the vessels
"""
SKIN = FIELD + WET + COLOUR + """
struct FPurpleDeathVessels
{
	// The vessel texture on a triangle grid. Each patch lies along the growth of its own cell, so vessels lead away from
	// the nest and nothing repeats. xy slope, z height, w vessel.
	float4 Read(FPurpleDeathField F, FPurpleDeathWet W, Texture2D Flow, SamplerState FlowSampler, float2 XY, float2 DX, float2 DY, float Patch, float Size, float Cut)
	{
		float2 P = XY / Patch, S = float2(P.x - 0.57735 * P.y, 1.1547 * P.y);
		float2 B = floor(S), R = S - B; float Z = 1 - R.x - R.y; bool bUp = Z > 0;
		float4 Sum = 0; float Total = 0;
		for (int N = 0; N < 3; ++N)
		{
			float2 Id = B + (N == 0 ? (bUp ? float2(0, 0) : float2(1, 1)) : N == 1 ? (bUp ? float2(0, 1) : float2(1, 0)) : (bUp ? float2(1, 0) : float2(0, 1)));
			float Near = N == 0 ? abs(Z) : N == 1 ? (bUp ? R.y : 1 - R.y) : (bUp ? R.x : 1 - R.x);
			[branch] if (Near <= Cut) { continue; }
			float2 Middle = float2(Id.x + 0.5 * Id.y, 0.866025 * Id.y) * Patch;
			float4 Cell = F.Cell(int2(floor(Middle / 200.0 - F.Grid.xy)));
			float2 Dice = W.Hash(Id + 517.0);
			float Angle = floor(Cell.w / 256.0) / 256.0 * 6.2831853 + (Dice.x - 0.5) * 0.7;
			float2 CS = float2(cos(Angle), sin(Angle)), Back = float2(CS.x, -CS.y);
			float4 T = Flow.SampleGrad(FlowSampler, W.Turn(XY - Middle, Back) / Size + Dice, W.Turn(DX, Back) / Size, W.Turn(DY, Back) / Size);
			float Wt = pow(Near - Cut, 2.2) * pow(0.25 + T.z + T.w, 2) * (Cell.x < 65534.5 ? 1 : 0.02) + 0.00001;
			Sum += float4(W.Turn(W.Slope(T), CS), T.zw) * Wt; Total += Wt;
		}
		return Sum / Total;
	}
};
FPurpleDeathVessels Vs;
float Dry = Extra.x, Phase = Extra.y, Edge = S.z;
float2 XY = Pos.xy, DX = ddx(XY) * View.MaterialTextureDerivativeMultiply, DY = ddy(XY) * View.MaterialTextureDerivativeMultiply;
// ---- metres: swellings and folds, the same as the shape of the mesh
float2 CS = float2(0.7961, 0.6052), Back = float2(CS.x, -CS.y);
float4 FA = Fold.SampleGrad(FoldSampler, XY / 3200.0, DX / 3200.0, DY / 3200.0);
float4 FB = Fold.SampleGrad(FoldSampler, W.Turn(XY, Back) / 1930.0 + float2(0.31, 0.17), W.Turn(DX, Back) / 1930.0, W.Turn(DY, Back) / 1930.0);
float High = 0.72 * FA.z + 0.28 * FB.z, Open = FA.w * lerp(0.45, 1.0, FB.w);
float2 FoldSlope = 0.72 * W.Slope(FA) + 0.28 * W.Turn(W.Slope(FB), CS);
// ---- regions of 50 to 90 m: knots of thick vessels here, calm wet skin there
float Knot = smoothstep(0.38, 0.62, Extra.z);
// ---- decimetres: few great vessels, then the fine ones between them
float4 Big = 0, Fine = 0;
[branch] if (Test != 1) { Big = Vs.Read(F, W, Trunks, TrunksSampler, XY, DX, DY, 1700.0, 2800.0, Cut); }
[branch] if (Test != 2) { Fine = Vs.Read(F, W, Flow, FlowSampler, XY, DX, DY, 430.0, 640.0, Cut); }
// Thin vessels are as solid as thick ones; in the calm regions only the great ones stay.
float Trunk = smoothstep(0.08, 0.26, Big.w) * lerp(smoothstep(0.50, 0.75, Big.w), 1.0, Knot);
float Foot = smoothstep(0.0, 0.14, Big.z) * (1 - Trunk);
float Vessel = max(Fine.w * (1 - Trunk), Trunk);
float2 Detail = Fine.xy * FineRelief * lerp(0.55, 1.0, Knot) * lerp(1.0, 0.12, Trunk) + Big.xy * TrunkRelief * max(Trunk, 0.6 * Foot);
float Crease = saturate(0.30 + Fine.z * 1.6) * (1 - 0.75 * Foot);
Crease = lerp(Crease, saturate(0.25 + Big.z * 1.4), Trunk);
Open = max(Open, 0.8 * Trunk);
// ---- slime: a film over the swellings, pools in the creases, strings from fold to fold; it creeps and hides what is under it
float2 Run = Time * float2(0.0045, 0.0028);
// The fine film is smaller than the picture's points from 45 m on: not read there.
float FilmOn = saturate((4.5 - min(length(DX), length(DY))) / 1.5);
float4 Fm = float4(0.5, 0.5, 0.048, 0.5);
[branch] if (FilmOn > 0) { Fm = lerp(Fm, Film.SampleGrad(FilmSampler, XY / 200.0 + FoldSlope * 0.06 - Run, DX / 200.0, DY / 200.0), FilmOn); }
float4 Fw = Film.SampleGrad(FilmSampler, W.Turn(XY, CS) / 1050.0 + FoldSlope * 0.02 - Run * 0.19, DX / 1050.0, DY / 1050.0);
float LipBand = exp(-pow((Edge - 0.70) / 0.28, 2));
float Sheet = smoothstep(0.38, 0.62, Fw.w + 0.35 * (High - 0.5) + 0.25 * (0.5 - Knot) + 0.4 * LipBand);
float Pool = smoothstep(0.60, 0.25, Open);
float String = saturate(Fw.z * 1.5) * (1 - 0.5 * Trunk);
float Alive1 = (1 - Dry) * Slime;
Pool *= (1 - Trunk) * Alive1; Sheet *= (1 - 0.6 * Trunk) * Alive1; String *= Alive1;
float Crest = saturate(Trunk * smoothstep(0.25, 0.75, Big.z) + (1 - Trunk) * smoothstep(0.45, 0.85, Fine.w) * smoothstep(0.25, 0.55, Fine.z) * lerp(0.35, 0.8, Knot)) * Alive1;
float Wet = saturate(max(max(Pool * 0.55, Sheet * 0.35), String * 0.6) + Crest);
float Smooth = saturate(max(Pool, Sheet * 0.75));
// ---- normal: the film rounds off the small relief, so a reflection stays in one piece
float In = smoothstep(0.62, 1.0, Edge);
// Under a low sun the small relief far away only glitters, until it is one pale surface: calmer there.
float Far = W.LowSun() * smoothstep(5.0, 14.0, min(length(DX), length(DY))) * DuskTame;
Detail *= 1 - 0.55 * Far;
float2 Sum = S.xy + FoldSlope * In * FoldRelief * lerp(0.6, 1.15, Knot) * FoldCm / 61.45 + Detail * (1 - 0.72 * Smooth * (1 - Trunk)) + W.Slope(Fm) * lerp(0.04, 0.13, Wet) * Alive1 + W.Slope(Fw) * 0.55 * String;
float3 N = normalize(float3(-Sum, 1));
// ---- colour
float Occ = saturate(Open * 1.15) * Crease;
// Skin is thin where it is stretched over a swelling and beside a vessel.
float Thin = saturate(smoothstep(0.45, 0.85, High) * (1 - Fine.w) * smoothstep(0.10, 0.35, Fine.z) + 0.6 * Foot * Knot) * (1 - Trunk);
float3 Alive = lerp(lerp(FleshColour, VesselColour, Vessel), ThinColour, Thin * 0.42 * ThinLight) * lerp(0.25, 1.35, Occ) * Lift;
Alive *= lerp(1.0, 0.6, Smooth);
float3 Ash = lerp(float3(0.030, 0.026, 0.027), float3(0.064, 0.054, 0.051), saturate(Fine.z * 1.4)) * lerp(0.35, 1.25, Occ);
// The film shines wide but stays above 0.4; only a crest is smooth enough for a mirror.
Rough = lerp(lerp(lerp(RoughDull, 0.42, saturate(Wet * 2)), RoughWet, Crest), 0.93, Dry);
Rough = W.Calm(Rough, N);
Spec = lerp(lerp(SpecAlive, SpecWet, Wet), 0.08, Dry) * lerp(0.30, 1.0, saturate(Open * 1.8));
float Beat = pow(0.5 + 0.5 * sin(6.2831853 * (Time / 2.4 - Phase / 13.0)), 5);
float Slow = 0.75 + 0.25 * sin(6.2831853 * (Time / 7.0 - Phase / 31.0) + Extra.z * 9.0);
// The light sits in the depth between the vessels and in the lip, never on a vessel: in the shade it says what this is.
float Deep = (1 - Vessel) * smoothstep(0.50, 0.12, Fine.z) * lerp(0.6, 1.0, Knot);
Glow = DeepColour * GlowStrength * ((Deep * DeepGlow + 0.10 * LipBand * (1 - Vessel)) * Slow + Foot * Knot * (0.05 + Beat)) * (1 - Dry);
Glow += Alive * ShadeLift * (1 - Dry);
// The skin is so dark that a white shine of 1 % already covers its colour: against the sun it looked like leather and foil.
// As a part metal it throws back its own purple, and hardly any green, which also takes away the white rim (Fresnel).
// Only crests and pools keep a clear, white, small shine.
Metal = Tint * (1 - Dry) * (1 - saturate(Crest + 0.6 * Pool));
float Dusk = W.Dusk(N, Parameters.CameraVector) * DuskTame * (1 - Dry);
// The sky mirrors less there and the skin's own purple more, or the shade of these points would turn blue.
Glow += Alive * float3(0.30, 0.18, 0.27) * Dusk; float DuskAo = lerp(1.0, 0.65, Dusk);
Alive /= 1 - 0.9 * max(Metal, Tint * 0.9 * Dusk);
// The mirror of the low sun is violet. Its white part at a flat angle grows with the green of the metal: this little is enough to take the neon out of the colour, more turns it copper.
// Little red, because the sun brings enough of it: with 0.5 the sunlit cover was a hot magenta, with 0.16 the shade was indigo. Only the crests near by keep a thin warm line.
Rough = lerp(Rough, max(Rough, lerp(DuskRough, 0.64, Far)), Dusk);
Spec *= lerp(1.0, DuskSpec * Crest * (1 - Far), Dusk);
Metal = lerp(Metal, lerp(0.95, 0.75, Crest * (1 - Far)), Dusk);
Alive *= lerp(lerp(1.0, W.Lean(N), DuskTame), float3(DuskRed, 0.18, 1.40) * DuskShine, Dusk);
// Near by the crests stay wet: thin, sharp lights of a pale lilac, in the sun, in the shade and beside a fire. Brighter or purer, they look like neon tubes.
float Glint = Dusk * smoothstep(0.35, 0.95, Crest) * (1 - Far) * saturate(DuskGlint);
Alive = lerp(Alive, float3(0.036, 0.009, 0.085) * DuskGlint, Glint);
Rough = lerp(Rough, W.Calm(0.28, N), Glint); Metal = lerp(Metal, 0.95, Glint);
Ao = lerp(0.25, 1.0, Occ) * DuskAo;
Normal = N;
return lerp(Alive, Ash, Dry);
"""
BODY = WET + COLOUR + """
// Skin of a modelled body: its own baked relief, with a running film of slime over it. Masks: occlusion, vessel, glow, bone.
float2 DX = ddx(Uv) * FilmTiling, DY = ddy(Uv) * FilmTiling;
float4 Fm = Film.SampleGrad(FilmSampler, Uv * FilmTiling + float2(0.0, Time * 0.006), DX, DY);
float4 Fl = Flow.SampleGrad(FlowSampler, Uv * FilmTiling * 0.37, DX * 0.37, DY * 0.37);
float Dry = saturate(Wither), Bone = Masks.a * BoneFromAlpha, Open = Masks.r;
// Under the bone mask also lies dusty paving (HornRough above 0.8): no slime there.
float Dust = Bone * smoothstep(0.70, 0.85, HornRough), Alive1 = (1 - Dry) * (1 - Dust);
float Pool = saturate(smoothstep(0.62, 0.25, Open) * 0.8 + smoothstep(0.46, 0.68, Fm.w) * 0.8) * Alive1 * (1 - 0.75 * Bone);
float Wet = saturate(max(max(Pool, Fm.z), 0.55) + 0.70 * Masks.g) * Alive1;
float2 Own = W.Slope(float4(NormalMap.xy * 0.5 + 0.5, 0, 0)) * Relief;
float2 Sum = Own * (1 - 0.35 * Pool) + W.Slope(Fl) * 0.45 * (1 - Pool) * (1 - Bone) + W.Slope(Fm) * lerp(0.05, 0.32, Wet) * Alive1;
Normal = normalize(float3(-Sum, 1));
float Occ = saturate(Open * lerp(0.7, 1.15, Fl.z));
float3 Flesh = lerp(FleshColour * 0.75, VesselColour, Masks.g) * lerp(0.28, 1.2, Occ) * lerp(1.0, 0.6, Pool) * Lift;
// Horn: black at the root and in the grooves, pale where it is worn.
float3 Horn = lerp(HornDark, HornPale, pow(saturate(Open), 3));
float3 Col = lerp(Flesh, Horn, Bone);
float3 Ash = lerp(lerp(float3(0.050, 0.042, 0.041), float3(0.034, 0.028, 0.029), Masks.g), float3(0.16, 0.14, 0.125), Bone) * lerp(0.35, 1.2, Occ);
Rough = lerp(lerp(lerp(RoughDull, RoughWet, Wet), lerp(HornRough, HornRough * lerp(0.45, 1.0, Dust), Fm.w), Bone), 0.90, Dry);
Rough = W.Calm(Rough, Normal);
Spec = lerp(lerp(lerp(SpecAlive, SpecWet, Wet), lerp(0.35, 0.15, Dust), Bone), 0.08, Dry) * lerp(0.35, 1.0, saturate(Open * 1.6));
float3 Wn = normalize(mul(Normal, Parameters.TangentToWorld));
W.Tame(W.Dusk(Wn, Parameters.CameraVector) * Alive1 * (1 - Bone), Rough, Spec);
Col *= lerp(1.0, W.Lean(Wn), Alive1 * (1 - Bone));
Ao = lerp(0.2, 1.0, Occ);
// A surge (strength above 1, set by the game) also shines out of the grooves, so that it is seen from the player's height.
Glow = GlowColor * ((Masks.b * GlowStrength + 0.15 * max(GlowStrength - 1, 0) * smoothstep(0.75, 0.30, Open) * (1 - Bone)) * (0.30 + 0.70 * Beat) * (1 - Dry)) + Col * ShadeLift * 0.4 * Alive1;
// A root cord feeds its nest: the beat runs along it as light. Only while it shields (strength 1.6 and more), so a cut root ends it at once.
// Thin veins along the cord, made from its Uv (U = along one piece, V = 0.6 on top), so they meet at the joints. Only for bodies with that layout.
[branch] if (BeatGlow > 0)
{
	float3 At = float3(0.600, 0.435, 0.775) + float3(0.045, 0.030, 0.030) * sin(6.2831853 * Uv.x + float3(0, 2.1, 4.0)) + float3(0.014, 0.012, 0.012) * sin(18.849556 * Uv.x + float3(1, 3, 5));
	float3 Thin = float3(0.021, 0.013, 0.013); float Pix = fwidth(Uv.y) * 0.7;
	float3 Line = saturate(1 - abs(Uv.y - At) / (Thin + Pix)) * float3(1, 0.6, 0.6) * Thin / (Thin + 0.5 * Pix);
	Glow += GlowColor * (BeatGlow * Beat * Beat * Beat * saturate((GlowStrength - 1.0) / 0.6) * max(Line.x, max(Line.y, Line.z)) * (1 - Bone) * (1 - Dry));
}
return lerp(Col, Ash, Dry);
"""
# Shared by walls (world space) and vehicles (space of the part). P in cm, N0 the surface normal, Up = +Z.
COAT = WET + COLOUR + """
struct FPurpleDeathCoat
{
	float Noise(FPurpleDeathWet W, float2 P)
	{
		float2 I = floor(P), R = P - I; R = R * R * (3 - 2 * R);
		return lerp(lerp(W.Hash(I).x, W.Hash(I + float2(1, 0)).x, R.x), lerp(W.Hash(I + float2(0, 1)).x, W.Hash(I + 1).x, R.x), R.y);
	}
	// Tongues that creep up ahead of the front, one in each column; the result is cm inside the edge.
	float Tongue(FPurpleDeathWet W, float Along, float Up, float Wide, float Tall, float Seed)
	{
		float C = floor(Along / Wide); float2 H = W.Hash(float2(C, 0) + Seed);
		float Top = Tall * (0.12 + 0.88 * H.x * H.x), X = abs(Along - (C + 0.5) * Wide - (H.y - 0.5) * Wide * 0.35);
		float Half = Wide * (0.16 + 0.16 * H.y) * sqrt(saturate(1 - Up / Top)) * (1 + 0.8 * exp(-max(Up, 0) / (0.18 * Top)));
		return min(Half - X, (Top - Up) * 0.5);
	}
	// Cm inside the ragged edge, for a front that lies Up cm lower.
	float Edge(FPurpleDeathWet W, float2 A, float Up)
	{
		float Q = A.x + (Noise(W, A / float2(120, 170)) - 0.5) * 110 + (Noise(W, A / float2(34, 60) + float2(7, 0)) - 0.5) * 26;
		float U = Up - (Noise(W, A / float2(260, 2000) + float2(0, 3)) - 0.5) * 230 - (Noise(W, A / float2(80, 700) + float2(19, 0)) - 0.5) * 70;
		return max(-U, max(Tongue(W, Q, U, 150, 330, 11), Tongue(W, Q + 37, U, 58, 190, 47)));
	}
};
FPurpleDeathCoat K;
float3 DX = ddx(P) * View.MaterialTextureDerivativeMultiply, DY = ddy(P) * View.MaterialTextureDerivativeMultiply;
Cover = 0; Ao = 1; Rough = 0.8; Spec = 0.2; Glow = 0; Wash = 1; NewNormal = N0;
float3 Colour = 0;
// Amount says three things, because the walls have no free number left: 0..1 the coat closes, 1..2 how weak the wrapped house is, 3..4 = 0..1 of a rubble heap.
float Heap = Stone, Weak = saturate(Amount - 1) * (1 - Heap), Amt = Heap > 0 ? Amount - 3 : min(Amount, 1);
// Cm of the pattern in one pixel, about distance / 960. The slime film is finer than the picture from 45 m on: not read there.
float Pix = min(length(DX), length(DY)) / Scale, FilmOn = saturate((4.5 - Pix) / 1.5);
[branch] if (Amt > 0.001 && Below > -430.0 * Scale)
{
	float3 Wt = pow(abs(N0), 4); Wt /= Wt.x + Wt.y + Wt.z;
	Wt *= step(0.20, Wt); Wt /= Wt.x + Wt.y + Wt.z;
	// Stones have flat faces: one projection is enough.
	if (Heap > 0) { Wt = Wt.x > max(Wt.y, Wt.z) ? float3(1, 0, 0) : Wt.y > Wt.z ? float3(0, 1, 0) : float3(0, 0, 1); }
	float3 Lean = 0; float4 Big = 0, Fine = 0, Fm = 0;
	for (int A = 0; A < 3; ++A)
	{
		[branch] if (Wt[A] > 0)
		{
			// U runs up the wall, so the vessels climb.
			float2 Uv = A == 0 ? P.zy : A == 1 ? P.zx + 913.0 : P.xy;
			float2 Ux = A == 0 ? DX.zy : A == 1 ? DX.zx : DX.xy, Uy = A == 0 ? DY.zy : A == 1 ? DY.zx : DY.xy;
			// On a wall everything is drawn out from top to bottom: folds that run down.
			float Tall = A < 2 && Heap < 1 ? Stretch : 1;
			float2 Sb = 1000.0 * Scale * float2(Tall, 1), Sf = 520.0 * Scale * float2(Tall, 1); float Sm = 190.0 * Scale;
			float4 B = float4(0.5, 0.5, 0, 0);
			if (Heap < 1) { B = Trunks.SampleGrad(TrunksSampler, Uv / Sb, Ux / Sb, Uy / Sb); }
			float4 T = Flow.SampleGrad(FlowSampler, Uv / Sf + 0.37, Ux / Sf, Uy / Sf);
			float4 M = float4(0.5, 0.5, 0.048, 0.500);
			[branch] if (FilmOn > 0) { M = lerp(M, Film.SampleGrad(FilmSampler, Uv.yx / Sm + float2(0, Time * 0.012), Ux.yx / Sm, Uy.yx / Sm), FilmOn); }
			float Tr = smoothstep(0.08, 0.45, B.w);
			float2 S = lerp(W.Slope(T), W.Slope(B) * 1.2, Tr) / float2(Tall, 1);
			float2 Sm2 = W.Slope(M).yx * 0.22;
			S += Sm2;
			Lean += Wt[A] * (A == 0 ? float3(0, S.y, S.x) : A == 1 ? float3(S.y, 0, S.x) : float3(S, 0));
			Big += Wt[A] * B; Fine += Wt[A] * T; Fm += Wt[A] * M;
		}
	}
	float Trunk = smoothstep(0.08, 0.45, Big.w), Vessel = max(Fine.w * (1 - Trunk), Trunk);
	// Fingers first, and the vessels in them a little ahead of the skin.
	float2 Along = float2(abs(N0.x) > abs(N0.y) ? P.y : P.x, P.z) / Scale;
	float Ragged = (Vessel * 0.6 + Fine.z * 0.5 - 0.3) * 22, Ahead = Below / Scale - 200 * (1 - saturate(Amt * 2)), Near = 1000 * Scale;
	// A heap is lower than the fingers are long: a front of its own, and near its top some stones stay bare.
	if (Heap > 0)
	{
		Near = Below + (K.Noise(W, P.xy / 55) - 0.5) * 70 + Ragged;
		Near = min(Near, (0.68 - K.Noise(W, P.xy / 38 + 5)) * 160 + max(Below - 60, 0) * 2);
	}
	// More than 7 m under the front nothing of the edge is left to see (it moves by at most 2.2 m, and the skin is at its thickest from 4.5 m on).
	else
	{
		[branch] if (Ahead < 700) { Near = (K.Edge(W, Along, 70 - Ahead) + Ragged) * Scale; }
	}
	float Skin = saturate(Amt * 1.9 - 0.9 + (Vessel * 0.9 + Fine.z * 0.7) * saturate(Amt * 4));
	Cover = smoothstep(0, 9 * Scale, Near) * smoothstep(0.42, 0.55, Skin);
	float Lip = saturate(Near / (10 * Scale)) * exp(-max(Near, 0) / (22 * Scale));
	// Wet stain and shadow just ahead of the front.
	Wash = 1 - 0.65 * smoothstep(-24 * Scale, 0, Near) * saturate(Amt * 2);
	// Thick at the foot, thin at the front.
	float Thick = lerp(0.8, 1.7, saturate(Near / (450 * Scale)));
	float Pool = saturate(smoothstep(0.30, 0.10, Fine.z) * 0.6 + smoothstep(0.48, 0.7, Fm.w) * 0.8) * (1 - 0.7 * Trunk) * (1 - Dry);
	float Crest = max(Trunk * smoothstep(0.25, 0.7, Big.z), (1 - Trunk) * smoothstep(0.45, 0.85, Fine.w));
	float Wet = saturate(max(Pool * 0.6, Fm.z * 0.6) + Crest + 0.5 * Lip) * (1 - Dry);
	float Occ = lerp(saturate(0.28 + Fine.z * 1.7) * (1 - 0.6 * saturate(Big.w * 8) * (1 - Trunk)), saturate(0.5 + Big.z), Trunk);
	float3 Alive = lerp(lerp(FleshColour, ThinColour, (Stretch > 1 ? 0.32 : 0.14) * smoothstep(0.2, 0.5, Fine.z)), VesselColour, Vessel) * lerp(0.28, 1.35, Occ) * lerp(1.0, 0.6, Pool) * Lift * lerp(Dark, 0.8, Heap);
	// A house that is being eaten: some vessels swell and carry light, one breath in 4.5 s that climbs. Fine.w is round across a vessel (0 at its edge, 1 on the
	// crest), so a vein is a dark violet body with a narrow bright line. Only stretches of it are lit, more the weaker the house, and a vein tapers off at its ends.
	// Half of the wall pieces are smaller than 3.3 m (radius, 786 meshes): the smaller, the fewer veins; fragments under 1.5 m have none. From 60 to 75 m on a vein is thinner than a pixel.
	float Vein = 0;
	float Veins = Heap > 0 ? 0 : VeinGlow * Weak * (1 - Dry) * (1 - Trunk) * saturate((7.8 - Pix) / 1.5) * step(150.0, Size);
	float3 VeinLight = 0;
	[branch] if (Veins > 0)
	{
		float From = 0.62 - 0.34 * Weak + 0.25 * saturate((350.0 - Size) / 200.0), Here = smoothstep(From, From + 0.22, K.Noise(W, Along / float2(170, 430)));
		float V = Fine.w - 0.75 * (1 - Here), Climb = 0.5 + 0.5 * sin(Time * 1.396 - P.z * 0.006), Line = smoothstep(0.55, 0.98, V);
		Vein = smoothstep(0.15, 0.85, V) * saturate(Veins);
		VeinLight = float3(0.030, 0.0035, 0.045) * (Vein * (0.45 + 0.55 * Climb)) + float3(0.115, 0.011, 0.118) * (Veins * Line * Line * Climb * Climb);
		Alive *= 1 - 0.45 * Vein;
	}
	float3 Ash = lerp(float3(0.036, 0.031, 0.032), float3(0.070, 0.060, 0.056), saturate(Fine.z * 1.4)) * lerp(0.4, 1.2, Occ);
	Colour = lerp(Alive, Ash, Dry);
	NewNormal = normalize(N0 - (Lean - N0 * dot(Lean, N0)) * Relief * Thick * (1 + 1.6 * Vein) + float3(0, 0, 1) * Lip * 1.1);
	// The swollen vein is wet all along, so the shine runs with it.
	Wet = max(Wet, Vein);
	Rough = W.Calm(lerp(lerp(RoughDull, RoughWet, Wet), 0.93, Dry), NewNormal);
	Spec = lerp(lerp(SpecAlive, SpecWet, Wet), 0.08, Dry);
	float3 Wn = Local > 0 ? normalize(TransformLocalVectorToWorld(Parameters, NewNormal)) : NewNormal;
	W.Tame(W.Dusk(Wn, Parameters.CameraVector) * (1 - Dry), Rough, Spec);
	Colour *= lerp(W.Lean(Wn), 1.0, Dry);
	Ao = lerp(0.3, 1.0, Occ);
	Glow = (Alive * ShadeLift + DeepColour * GlowStrength * 0.14 * (1 - Vessel) * smoothstep(0.50, 0.12, Fine.z) * (0.75 + 0.25 * sin(Time * 0.9 + P.z * 0.004 / Scale))) * (1 - Dry);
	Glow += VeinLight;
}
"""


# ------------------------------------------------------------------------------------------------------ graph helper
class Graph:
    """A material or a material function."""
    def __init__(self, folder, name, props=None, function=False):
        self.path, self.y, self.function = folder + "/" + name, 0, function
        if A.does_asset_exist(self.path):
            self.m = E.load_asset(self.path)
        elif function:
            self.m = TOOLS.create_asset(name, folder, E.MaterialFunction, E.MaterialFunctionFactoryNew())
        else:
            self.m = TOOLS.create_asset(name, folder, E.Material, E.MaterialFactoryNew())
        # A calling material finds the pins of a function by the id of these nodes: new nodes would cut its wires at the next load.
        self.pins = {}
        for _ in range(60):
            if function:
                nodes = [n for n in E.ObjectIterator(E.MaterialExpression) if n.get_outer() == self.m]
                self.pins = {(kind, str(n.get_editor_property(kind))): n for n in nodes
                             for kind, cls in (("input_name", E.MaterialExpressionFunctionInput), ("output_name", E.MaterialExpressionFunctionOutput)) if isinstance(n, cls)}
                for n in nodes:
                    if n not in self.pins.values():
                        MEL.delete_material_expression_in_function(self.m, n)
                if MEL.get_num_material_expressions_in_function(self.m) == len(self.pins):
                    break
            else:
                MEL.delete_all_material_expressions(self.m)
                if MEL.get_num_material_expressions(self.m) == 0:
                    break
        else:
            out["errors"].append(self.path + ": old nodes stay")
        for k, v in (props or {}).items():
            self.m.set_editor_property(k, v)

    def node(self, cls, x=0, **props):
        cls = getattr(E, "MaterialExpression" + cls)
        n = (MEL.create_material_expression_in_function if self.function else MEL.create_material_expression)(self.m, cls, x, self.y)
        self.y += 90
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def wire(self, a, pin_a, b, pin_b):
        if not MEL.connect_material_expressions(a, pin_a, b, pin_b):
            out["errors"].append("%s: %s.%s -> %s.%s" % (self.path, a.get_name(), pin_a, b.get_name(), pin_b))

    def custom(self, code, kind, inputs, x=0, outputs=(), text=""):
        n = self.node("Custom", x, code=code, output_type=kind, description=text)
        pins = []
        for name, _ in inputs:
            p = E.CustomInput(); p.set_editor_property("input_name", name); pins.append(p)
        n.set_editor_property("inputs", pins)
        extra = []
        for name, k in outputs:
            o = E.CustomOutput(); o.set_editor_property("output_name", name); o.set_editor_property("output_type", k); extra.append(o)
        if extra:
            n.set_editor_property("additional_outputs", extra)
        for name, src in inputs:
            src, pin = src if isinstance(src, tuple) else (src, "")
            self.wire(src, pin, n, name)
        return n

    def scalar(self, name, value, group="1 Look", low=0.0, high=1.0):
        return self.node("ScalarParameter", -1500, parameter_name=name, default_value=value, group=group, slider_min=low, slider_max=high)

    def tex(self, name):
        return self.node("TextureObject", -1500, texture=E.load_asset(TEX + "/" + name), sampler_type=LINEAR)

    def interp(self, src, pin=""):
        v = self.node("VertexInterpolator", -600); self.wire(src, pin, v, ""); return v

    def pos(self, before_offset):
        t = E.WorldPositionIncludedOffsets
        w = self.node("WorldPosition", -1500, world_position_shader_offset=t.WPT_EXCLUDE_ALL_SHADER_OFFSETS if before_offset else t.WPT_DEFAULT)
        s = self.node("TruncateLWC", -1300); self.wire(w, "", s, ""); return s

    def prop(self, n, pin, p):
        if not MEL.connect_material_property(n, pin, p):
            out["errors"].append("%s: property %s" % (self.path, p))

    def offset(self, n, pin=""):
        if not E.NomadicDeployEditorLibrary.connect_world_position_offset(n, pin):       # not in the Python API
            out["errors"].append(self.path + ": world position offset")

    def input(self, name, kind, order, value=None):      # None: may stay open and is then 0 (Python cannot set another default)
        props = dict(input_name=name, input_type=kind, sort_priority=order, use_preview_value_as_default=value is None)
        return self.keep(("input_name", name), props) or self.node("FunctionInput", -1500, **props)

    def keep(self, key, props):
        n = self.pins.pop(key, None)
        for k, v in props.items() if n else ():
            n.set_editor_property(k, v)
        return n

    def output(self, name, src, pin, order):
        props = dict(output_name=name, sort_priority=order)
        o = self.keep(("output_name", name), props) or self.node("FunctionOutput", 400, **props)
        self.wire(src, pin, o, "")

    def finish(self):
        if self.function:
            if self.pins:
                out["errors"].append("%s: pins without use %s" % (self.path, list(self.pins)))
            MEL.layout_material_function_expressions(self.m); MEL.update_material_function(self.m)
        else:
            MEL.layout_material_expressions(self.m); MEL.recompile_material(self.m)
            s = MEL.get_statistics(self.m)
            out[self.m.get_name()] = [s.num_vertex_shader_instructions, s.num_pixel_shader_instructions, s.num_samplers]
        save(self.path)


# At or above roughness 0.4 Lumen traces no reflection, and that was 1.5 ms: only the crests of vessels may go below.
LOOK = dict(RoughDull=0.50, RoughWet=0.22, SpecAlive=0.05, SpecWet=0.42, Lift=1.6, ShadeLift=0.22, GlowStrength=0.20)


def looks(g, names, **other):
    return [(n, g.scalar(n, other.get(n, LOOK[n]), high=4.0 if n == "Lift" else 1.0)) for n in names]


def field_nodes(g):
    field = g.node("TextureObjectParameter", -1500, parameter_name="Field", texture=E.load_asset(TEX + "/T_PD_Field_Default"), sampler_type=LINEAR)
    b = g.node("VectorParameter", -1500, parameter_name="FieldMin", default_value=E.LinearColor(0, 0, 4, 4))
    grid = g.node("AppendVector", -1300); g.wire(b, "", grid, "A"); g.wire(b, "A", grid, "B")       # the first output is only RGB
    add = g.node("Add", -1300); g.wire(g.node("Time", -1500), "", add, "A"); g.wire(g.scalar("TimeOffset", 0.0, "3 State"), "", add, "B")
    return field, grid, add


def ground():
    g = Graph(TO_MATS, "M_PD_GroundWet", dict(blend_mode=E.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.33, two_sided=False,
                                           used_with_instanced_static_meshes=True, tangent_space_normal=False))
    field, grid, time = field_nodes(g)
    flow, fold, film = g.tex("T_PD_Wet_Flow"), g.tex("T_PD_Wet_Fold"), g.tex("T_PD_Wet_Film")
    fold_cm, lip = g.scalar("FoldCm", 46.0, "2 Shape", 0, 100), g.scalar("LipCm", 48.0, "2 Shape", 0, 100)
    pos = g.pos(True)
    s = g.custom(SURFACE, F4, [("Field", field), ("Grid", grid), ("Time", time), ("Fold", fold), ("Pos", pos), ("FoldCm", fold_cm), ("LipCm", lip), ("HangCm", g.scalar("HangCm", 34.0, "2 Shape", 0, 60))],
                 -900, [("Extra0", F3), ("Lift", F3)], "Shape of the cover")
    g.offset(g.custom("return Lift - Pos;", F3, [("Lift", (s, "Lift")), ("Pos", pos)], -600, text="Offset"))
    a, b = g.interp(s, "return"), g.interp(s, "Extra0")
    k = g.custom(SKIN, F3, [("Field", field), ("Grid", grid), ("Time", time), ("Flow", flow), ("Trunks", g.tex("T_PD_Wet_Trunk")), ("Fold", fold), ("Film", film), ("Pos", g.pos(False)), ("S", a), ("Extra", b),
                            ("FoldCm", fold_cm), ("FoldRelief", g.scalar("FoldRelief", 1.9, "2 Shape", 0, 3)), ("TrunkRelief", g.scalar("TrunkRelief", 1.8, "2 Shape", 0, 3)),
                            ("FineRelief", g.scalar("FineRelief", 0.65, "2 Shape", 0, 3)), ("Slime", g.scalar("Slime", 1.0, "2 Shape")), ("ThinLight", g.scalar("ThinLight", 1.0, high=3.0)),
                            ("DeepGlow", g.scalar("DeepGlow", 0.28)), ("Tint", g.scalar("Tint", 0.65)), ("Cut", g.scalar("Cut", 0.30, "4 Cost", 0, 0.3)),
                            ("DuskTame", g.scalar("DuskTame", 1.0)), ("DuskRough", g.scalar("DuskRough", 0.44)), ("DuskSpec", g.scalar("DuskSpec", 0.35)), ("DuskShine", g.scalar("DuskShine", 0.8, high=4.0)), ("DuskGlint", g.scalar("DuskGlint", 1.0, high=4.0)), ("DuskRed", g.scalar("DuskRed", 0.29, high=2.0)), ("Test", g.scalar("Test", 0.0, "4 Cost", 0, 9))]
                 + looks(g, ["RoughDull", "RoughWet", "SpecAlive", "SpecWet", "Lift", "ShadeLift", "GlowStrength"]), -200,
                 [("Rough", F1), ("Spec", F1), ("Glow", F3), ("Ao", F1), ("Normal", F3), ("Metal", F1)], "Wet skin")
    # The depth pass runs whatever the mask needs, so the mask reads no texture. The edge is where the thick lip dips into the ground.
    mask = g.custom("return S.z + (S.w - 0.5) * 0.2 * smoothstep(0.0, 0.15, S.z);", F1, [("S", a)], -200, text="Edge")
    g.prop(mask, "", MP.MP_OPACITY_MASK)
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Rough", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR), ("Ao", MP.MP_AMBIENT_OCCLUSION),
                   ("Normal", MP.MP_NORMAL), ("Metal", MP.MP_METALLIC)):
        g.prop(k, pin, p)
    g.finish()


SKIN_OUT = [("BaseColor", "return"), ("Normal", "Normal"), ("Roughness", "Rough"), ("Specular", "Spec"), ("AO", "Ao"), ("Emissive", "Glow")]
SKIN_PROP = {"BaseColor": MP.MP_BASE_COLOR, "Normal": MP.MP_NORMAL, "Roughness": MP.MP_ROUGHNESS, "Specular": MP.MP_SPECULAR, "AO": MP.MP_AMBIENT_OCCLUSION,
             "Emissive": MP.MP_EMISSIVE_COLOR}


def skin():
    g = Graph(TO_FUN, "MF_PD_Skin", dict(description="Wet Purple Death skin of a modelled body (Masks: occlusion, vessel, glow, bone)", expose_to_library=True), True)
    masks = g.input("Masks", IN.FUNCTION_INPUT_VECTOR4, 0, (1, 0, 0, 0))
    normal = g.input("NormalMap", IN.FUNCTION_INPUT_VECTOR3, 1, (0, 0, 1, 0))
    wither, beat = g.input("Wither", IN.FUNCTION_INPUT_SCALAR, 2), g.input("Beat", IN.FUNCTION_INPUT_SCALAR, 3)
    glow_colour = g.node("VectorParameter", -1500, parameter_name="GlowColor", default_value=E.LinearColor(0.25, 0.019, 0.225, 1), group="1 Look")
    k = g.custom(BODY, F3, [("Masks", masks), ("NormalMap", normal), ("Wither", wither), ("Beat", beat), ("Uv", g.node("TextureCoordinate", -1500)), ("Time", g.node("Time", -1500)),
                            ("Flow", g.tex("T_PD_Wet_Flow")), ("Film", g.tex("T_PD_Wet_Film")), ("GlowColor", glow_colour),
                            ("FilmTiling", g.scalar("FilmTiling", 5.0, high=40.0)), ("Relief", g.scalar("Relief", 1.25, high=3.0)), ("HornRough", g.scalar("HornRough", 0.48)),
                            # A mask texture without alpha reads as 1, so bone must be asked for by the instance.
                            ("BoneFromAlpha", g.scalar("BoneFromAlpha", 0.0)), ("BeatGlow", g.scalar("BeatGlow", 0.0, high=10.0))]
                 + [(n, g.node("VectorParameter", -1500, parameter_name=n, default_value=E.LinearColor(*v), group="1 Look")) for n, v in (("HornDark", (0.020, 0.015, 0.018, 1)), ("HornPale", (0.33, 0.27, 0.20, 1)))]
                 + looks(g, ["RoughDull", "RoughWet", "SpecAlive", "SpecWet", "ShadeLift"], RoughDull=0.43, RoughWet=0.20, SpecAlive=0.14, SpecWet=0.34) + [("Lift", g.scalar("SkinLift", LOOK["Lift"], high=4.0)), ("GlowStrength", g.scalar("GlowStrength", 1.0, high=10.0))],
                 -200, [("Rough", F1), ("Spec", F1), ("Glow", F3), ("Ao", F1), ("Normal", F3)], "Wet body")
    for i, (name, pin) in enumerate(SKIN_OUT):
        g.output(name, k, pin, i)
    g.finish()


def call_skin(g, masks, normal, wither, beat):
    c = g.node("MaterialFunctionCall", -300)
    c.set_material_function(E.load_asset(TO_FUN + "/MF_PD_Skin"))
    for name, src in (("Masks", masks), ("NormalMap", normal), ("Wither", wither), ("Beat", beat)):
        src, pin = src if isinstance(src, tuple) else (src, "")
        g.wire(src, pin, c, name)
    return c


def small_textures(g, name="Small"):
    n = g.node("TextureSample", -900, texture=E.load_asset(ORG + "/Textures/T_PD_%s_N" % name), sampler_type=E.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    m = g.node("TextureSample", -900, texture=E.load_asset(ORG + "/Textures/T_PD_%s_M" % name), sampler_type=E.MaterialSamplerType.SAMPLERTYPE_MASKS)
    v = g.custom("return float4(M, 0);", F4, [("M", (m, "RGB"))], -700, text="No bone")
    return n, v


def detail():
    """Organisms that stand in the cover: each scales with the cover of its own cell, as in M_PD_Detail."""
    g = Graph(TO_MATS, "M_PD_DetailWet", dict(blend_mode=E.BlendMode.BLEND_OPAQUE, used_with_instanced_static_meshes=True, two_sided=False))
    field, grid, time = field_nodes(g)
    cx, cy = (g.node("PerInstanceCustomData", -1300, data_index=i) for i in (0, 1))
    S = E.MaterialPositionTransformSource
    pivot = g.node("TransformPosition", -1300, transform_source_type=S.TRANSFORMPOSSOURCE_INSTANCE, transform_type=S.TRANSFORMPOSSOURCE_WORLD)
    g.wire(g.node("Constant3Vector", -1500), "", pivot, "")
    flat = g.node("TruncateLWC", -1100); g.wire(pivot, "", flat, "")
    c = g.custom(FIELD + """
float4 P = F.Cell(int2(round(float2(X, Y) - Grid.xy)));
Info = float2(F.Dry(P), P.x < 65534.5 ? P.x * 0.1 : 0);
float C = smoothstep(0.35, 1.0, F.Cover(P));
// The wet cover is thicker than the old one: lift the piece with it.
return (Pivot - Pos) * (1 - C) + float3(0, 0, Raise * C * (1 - Info.x) - 25 * (1 - C));
""", F3, [("Field", field), ("Grid", grid), ("Time", time), ("X", cx), ("Y", cy), ("Pivot", flat), ("Pos", g.pos(True)), ("Raise", g.scalar("Raise", 12.0, "2 Shape", 0, 60))],
                 -900, [("Info", F2)], "Grows with its cell")
    g.offset(c, "return")
    b = g.interp(c, "Info")
    dry = g.custom("return I.x;", F1, [("I", b)], -450, text="Dry")
    beat = g.custom("return pow(0.5 + 0.5 * sin(6.2831853 * (Time / 2.4 - I.y / 13.0)), 5);", F1, [("I", b), ("Time", time)], -450, text="Beat")
    n, m = small_textures(g)
    k = call_skin(g, m, (n, "RGB"), dry, beat)
    for name, p in SKIN_PROP.items():
        g.prop(k, name, p)
    g.finish()


def organism():
    """M_PD_OrganismWet and MI_PD_<body>Wet are copies. M_PD_Organism and its instances belong to every map and are never written here."""
    path = TO_ORG + "/M_PD_OrganismWet"
    if not A.does_asset_exist(path):
        m = A.duplicate_asset(ORG + "/M_PD_Organism", path)
        g = Graph.__new__(Graph); g.path, g.y, g.function, g.m = path, 3000, False, m
        masks, normal = (MEL.get_material_property_input_node(m, p) for p in (MP.MP_AMBIENT_OCCLUSION, MP.MP_NORMAL))
        state = MEL.get_inputs_for_material_expression(m, MEL.get_material_property_input_node(m, MP.MP_EMISSIVE_COLOR))      # masks, colour, strength, beat, wither
        out["organism_glow_inputs"] = [str(s and s.get_name()) for s in state]
        k = call_skin(g, (masks, "RGBA"), (normal, "RGB"), state[4], state[3])
        for name, p in SKIN_PROP.items():
            g.prop(k, name, p)
    else:
        m = E.load_asset(path)
    MEL.recompile_material(m)
    save(path)
    for name, values in json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet_bodies.json")).items():
        target = TO_ORG + "/MI_PD_%sWet" % name
        if not A.does_asset_exist(target):
            A.duplicate_asset(ORG + "/MI_PD_" + name, target)
        i = E.load_asset(target)
        MEL.set_material_instance_parent(i, m)
        for key, value in values.items():
            MEL.set_material_instance_scalar_parameter_value(i, key, value)
        MEL.update_material_instance(i)
        save(target)
    # The cords belong to pd-models (sp_import.py); a trial needs copies to judge them.
    for name in () if LIVE else ("RootCord", "RootCord_B", "RootKnot"):
        target = TO_ORG + "/MI_PD_%sWet" % name
        if not A.does_asset_exist(target):
            A.duplicate_asset(ORG + "/MI_PD_" + name, target)
        i = E.load_asset(target)
        MEL.set_material_instance_parent(i, m)
        MEL.set_material_instance_scalar_parameter_value(i, "BeatGlow", 0.0 if name == "RootKnot" else 0.6)
        MEL.update_material_instance(i)
        save(target)


def coat_node(g, tail, kind, P, N0, below, amount, dry, more, outputs, scale, relief, wall=False, stone=False, local=False):
    return g.custom(COAT + tail, kind, [("P", P), ("N0", N0), ("Below", below), ("Amount", amount), ("Dry", dry), ("Time", g.node("Time", -1500)), ("Flow", g.tex("T_PD_Wet_Flow")), ("Trunks", g.tex("T_PD_Wet_Trunk")),
                                        ("Film", g.tex("T_PD_Wet_Film")), ("Scale", scale), ("Relief", relief),
                                        # walls are darker and wetter than the ground and hang in long folds, so that a wrapped house stands out from it
                                        ("Local", g.node("Constant", -1500, r=1.0 if local else 0.0)), ("Stone", g.node("Constant", -1500, r=1.0 if stone else 0.0)), ("Stretch", g.node("Constant", -1500, r=2.6 if wall else 1.0)), ("Dark", g.node("Constant", -1500, r=0.52 if wall else 1.0)),
                                        ("VeinGlow", g.scalar("VeinGlow", 1.0, high=3.0) if wall else g.node("Constant", -1500, r=0.0)),
                                        ("Size", g.node("ObjectRadius", -1500) if wall else g.node("Constant", -1500, r=0.0))] + more, -200,
                    [("NewNormal", F3), ("Rough", F1), ("Spec", F1), ("Ao", F1), ("Glow", F3), ("Cover", F1), ("Wash", F1)] + outputs, "Coat")


def coat():
    g = Graph(TO_FUN, "MF_PurpleDeathCoat", dict(description="Purple Death climbing a wall. CoatHeightCm > 0 = under the front; no coat = -100000", expose_to_library=True), True)
    base, normal = g.input("BaseColor", IN.FUNCTION_INPUT_VECTOR3, 0, (.3, .3, .3, 0)), g.input("Normal", IN.FUNCTION_INPUT_VECTOR3, 1, (0, 0, 1, 0))
    rough, ao = g.input("Roughness", IN.FUNCTION_INPUT_SCALAR, 2, (.9, 0, 0, 0)), g.input("AO", IN.FUNCTION_INPUT_SCALAR, 3, (1, 0, 0, 0))
    below, amount, dry = (g.input(n, IN.FUNCTION_INPUT_SCALAR, 4 + i, v) for i, (n, v) in enumerate((("CoatHeightCm", 1), ("Amount", None), ("Dryness", None))))
    T = E.MaterialVectorCoordTransformSource, E.MaterialVectorCoordTransform
    c = coat_node(g, """
OutRough = lerp(BaseRough * lerp(1, Wash, 0.6), Rough, Cover); OutSpec = lerp(0.35, Spec, Cover); OutAo = lerp(BaseAo * lerp(1, Wash, 0.5), Ao, Cover); OutGlow = Glow * Cover;
return lerp(Base * Wash, Colour, Cover);
""", F3, g.pos(False), g.node("VertexNormalWS", -1500), below, amount, dry, [("Base", base), ("BaseRough", rough), ("BaseAo", ao)]
                  + [(n, g.node("Constant", -1500, r=dict(LOOK, RoughDull=.46, RoughWet=.17, SpecWet=.75, ShadeLift=.42)[n])) for n in ("RoughDull", "RoughWet", "SpecAlive", "SpecWet", "Lift", "ShadeLift", "GlowStrength")],
                  [("OutRough", F1), ("OutSpec", F1), ("OutAo", F1), ("OutGlow", F3)], g.node("Constant", -1500, r=1.0), g.node("Constant", -1500, r=1.35), True)
    tangent = g.node("Transform", 0, transform_source_type=T[0].TRANSFORMSOURCE_WORLD, transform_type=T[1].TRANSFORM_TANGENT)
    g.wire(c, "NewNormal", tangent, "")
    n = g.custom("return normalize(lerp(N, C, Cover));", F3, [("N", normal), ("C", tangent), ("Cover", (c, "Cover"))], 200, text="Normal")
    for i, (name, src, pin) in enumerate((("BaseColor", c, "return"), ("Normal", n, ""), ("Roughness", c, "OutRough"), ("Specular", c, "OutSpec"), ("AO", c, "OutAo"),
                                          ("Emissive", c, "OutGlow"), ("CoatMask", c, "Cover"))):
        g.output(name, src, pin, i)
    g.finish()


def vehicle():
    g = Graph(TO_MATS, "M_PD_VehicleCoat", dict(blend_mode=E.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.5, two_sided=False, tangent_space_normal=False,
                                             used_with_skeletal_mesh=True, used_with_instanced_static_meshes=True, used_with_static_lighting=False))
    state = "3 State (set by the game)"
    coat_z, amount, dry, ground_z = (g.scalar(n, v, state, -100000, 100000) for n, v in (("CoatZ", 150.0), ("CoatAmount", 1.0), ("Dryness", 0.0), ("GroundZ", 0.0)))
    # The first third of the clock is the player's warning: the front starts higher and the skin closes sooner than the clock says.
    early = [("CoatZ", coat_z), ("Amount", amount)]
    coat_z = g.custom("return CoatZ + EarlyCm * smoothstep(0, 0.4, Amount) * (1 - 0.5 * Amount);", F1, early + [("EarlyCm", g.scalar("EarlyCm", 60.0, "2 Shape", 0, 200))], -1200, text="Early front")
    amount = g.custom("return saturate(Amount * EarlySkin);", F1, early[1:] + [("EarlySkin", g.scalar("EarlySkin", 1.7, "2 Shape", 1, 4))], -1200, text="Early skin")
    pos = g.pos(True)
    local = g.node("LocalPosition", -1500)
    T = E.MaterialVectorCoordTransformSource, E.MaterialVectorCoordTransform
    up = g.node("VertexNormalWS", -1500)
    push = g.custom("""
// Thick at the ground, thin at the front; nothing above it.
float Below = CoatZ - Pos.z;
float Foot = saturate(1 - (Pos.z - GroundZ) / 160.0);
return N * saturate(Below / 40.0 + 0.6) * CoatAmount * lerp(ThickCm, ThickCm * 2.5, Foot) + N * 0.6;
""", F3, [("CoatZ", coat_z), ("GroundZ", ground_z), ("CoatAmount", amount), ("Pos", pos), ("N", up), ("ThickCm", g.scalar("ThickCm", 3.5, "2 Shape", 0, 20))], -900, text="Thickness")
    g.offset(push)
    below = g.custom("return CoatZ - Pos.z;", F1, [("CoatZ", coat_z), ("Pos", g.pos(False))], -700, text="Below the front")
    n_local = g.node("Transform", -900, transform_source_type=T[0].TRANSFORMSOURCE_WORLD, transform_type=T[1].TRANSFORM_LOCAL)
    g.wire(up, "", n_local, "")
    c = coat_node(g, "return Colour;", F3, local, g.custom("return normalize(N);", F3, [("N", n_local)], -700, text="Part normal"), below, amount, dry,
                  looks(g, ["RoughDull", "RoughWet", "SpecAlive", "SpecWet", "Lift", "ShadeLift", "GlowStrength"]), [],
                  g.scalar("Scale", 0.42, "2 Shape", 0.1, 2), g.scalar("Relief", 1.15, "2 Shape", 0, 3), local=True)
    world_n = g.node("Transform", 0, transform_source_type=T[0].TRANSFORMSOURCE_LOCAL, transform_type=T[1].TRANSFORM_WORLD)
    g.wire(c, "NewNormal", world_n, "")
    for src, pin, p in ((c, "return", MP.MP_BASE_COLOR), (world_n, "", MP.MP_NORMAL), (c, "Rough", MP.MP_ROUGHNESS), (c, "Spec", MP.MP_SPECULAR), (c, "Ao", MP.MP_AMBIENT_OCCLUSION),
                        (c, "Glow", MP.MP_EMISSIVE_COLOR), (c, "Cover", MP.MP_OPACITY_MASK)):
        g.prop(src, pin, p)
    g.finish()


RUBBLE = FIELD + """
// Arrival, leaving and ground height of the four cells round this vertex. State = cm below the front, how closed the coat is, dryness.
float2 G = Pos.xy / 200.0 - Grid.xy - 0.5;
int2 I = int2(floor(G)); float2 R = G - I;
float On = 0, Age = 0, Dry = 0, Gone = 0, H = 0, K = 0;
for (int N = 0; N < 4; ++N)
{
	int2 O = int2(N & 1, N >> 1);
	float4 P = F.Cell(I + O);
	float W = (O.x ? R.x : 1 - R.x) * (O.y ? R.y : 1 - R.y) + 0.0001, A = P.x * 0.1, L = P.y * 0.1;
	if (fmod(P.w, 2.0) > 0.5) { H += W * (P.z - 32768.0); K += W; }
	// A hole tears the coat off with the cover; a cover that withers leaves it behind, dry, as on the houses.
	if (P.x < 65534.5 && A <= Time) { On += W; Age += W * (Time - A); bool bDries = P.y < 65534.5 && P.y > P.x; Dry += bDries ? W * saturate((Time - L + 3.5) / 12.0) : 0;
		// Dry at L + 8.5 s; then it crumbles away down to the vessels until L + 21 s. The field forgets the cell about 40 s after L.
		Gone += bDries ? W * saturate((Time - L - 9.0) / 12.0) : 0; }
}
State = float3(-1000, 0, 0);
if (On > 0.01 && K > 0.001)
{
	Age /= On;
	if (Landed > 0.01) { Age = min(Age, WorldTime - Landed); }
	float Share = saturate(Age / Seconds);
	State = float3(H / K + 15 + (TopCm - 15) * pow(Share, 0.8) - Pos.z, smoothstep(0.1, 0.5, On) * saturate(Age / 3.0) * (1 - Gone / On), Dry / On);
}
// Stones have hard edges: a shell pushed out along the normals opens at each of them and shows the bare stone as a pale line.
// Moved towards the camera, all corners go the same way and nothing opens.
return normalize(Camera - Pos) * LiftCm;
"""


# The depth pass runs whatever the mask needs. So a mask of its own: the same front and bare tips as COAT, and a texture only while the skin is not closed.
STONE_MASK = COAT[:COAT.index("FPurpleDeathCoat K;")] + """
FPurpleDeathCoat K;
[branch] if (Amt < 0.001 || Below < -60) { return 0; }
float Rag = (K.Noise(W, (P.xy + P.z * 0.7) / 13) - 0.45) * 18;
float Near = min(Below + (K.Noise(W, P.xy / 55) - 0.5) * 70 + Rag, (0.68 - K.Noise(W, P.xy / 38 + 5)) * 160 + max(Below - 60, 0) * 2);
float Skin = 1;
[branch] if (Amt < 0.999)
{
	float3 An = abs(N0);
	float2 Uv = An.x > max(An.y, An.z) ? P.zy : An.y > An.z ? P.zx + 913.0 : P.xy;
	float4 T = Flow.SampleLevel(FlowSampler, Uv / (520.0 * Scale) + 0.37, 2);
	Skin = saturate(Amt * 1.9 - 0.9 + (T.w * 0.9 + T.z * 0.7) * saturate(Amt * 4));
}
return smoothstep(0, 9 * Scale, Near) * smoothstep(0.42, 0.55, Skin);
"""


def rubble():
    """Overlay for heaps, skirts and fallen stones (driver: pd-devour). Everything comes from the field of the cover, so one instance serves the whole map."""
    g = Graph(TO_MATS, "M_PD_RubbleCoat", dict(blend_mode=E.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.5,
                                              material_decal_response=E.MaterialDecalResponse.MDR_NONE,      # street decals (white dust) stay under the coat
                                              two_sided=False, tangent_space_normal=False,
                                              used_with_instanced_static_meshes=True, used_with_static_lighting=False))
    field, grid, time = field_nodes(g)
    n = g.node("VertexNormalWS", -1500)
    c = g.custom(RUBBLE, F3, [("Field", field), ("Grid", grid), ("Time", time), ("WorldTime", g.node("Time", -1500)), ("Pos", g.pos(True)), ("Camera", g.node("CameraPositionWS", -1500)), ("Landed", g.node("PerInstanceCustomData", -1300, data_index=0)),
                              ("Seconds", g.scalar("Seconds", 26.0, "2 Shape", 1, 120)), ("TopCm", g.scalar("TopCm", 250.0, "2 Shape", 50, 600)), ("LiftCm", g.scalar("LiftCm", 2.0, "2 Shape", 0, 10))],
                 -900, [("State", F3)], "Rises with the cover")
    g.offset(c, "return")
    b = g.interp(c, "State")
    below, amount, dry = (g.custom(t, F1, [("S", b)], -450) for t in ("return S.x;", "return S.y > 0.001 ? 3.0 + S.y : 0;", "return S.z;"))
    scale = g.scalar("Scale", 0.6, "2 Shape", 0.1, 2)
    k = coat_node(g, "return Colour;", F3, g.pos(False), n, below, amount, dry, looks(g, ["RoughDull", "RoughWet", "SpecAlive", "SpecWet", "Lift", "ShadeLift", "GlowStrength"]), [],
                  scale, g.scalar("Relief", 1.15, "2 Shape", 0, 3), stone=True)
    g.prop(g.custom(STONE_MASK, F1, [("P", g.pos(False)), ("N0", n), ("Below", below), ("Amt", g.custom("return S.y;", F1, [("S", b)], -450)), ("Scale", scale), ("Flow", g.tex("T_PD_Wet_Flow"))], -200, text="Mask"), "", MP.MP_OPACITY_MASK)
    for pin, p in (("return", MP.MP_BASE_COLOR), ("NewNormal", MP.MP_NORMAL), ("Rough", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Ao", MP.MP_AMBIENT_OCCLUSION), ("Glow", MP.MP_EMISSIVE_COLOR)):
        g.prop(k, pin, p)
    g.finish()


def coattest():
    """A plain wall that wears the coat, to judge it without the ruin materials. Trial only."""
    g = Graph(TRIAL, "M_PD_CoatTest", dict(blend_mode=E.BlendMode.BLEND_OPAQUE))
    c = g.node("MaterialFunctionCall", -300)
    c.set_material_function(E.load_asset(TO_FUN + "/MF_PurpleDeathCoat"))
    g.wire(g.custom("return FrontZ - Pos.z;", F1, [("FrontZ", g.scalar("FrontZ", 500.0, "3 State", -1000, 5000)), ("Pos", g.pos(False))], -700, text="Below"), "", c, "CoatHeightCm")
    g.wire(g.scalar("Amount", 1.0, "3 State"), "", c, "Amount"); g.wire(g.scalar("Dryness", 0.0, "3 State"), "", c, "Dryness")
    for pin, value in (("BaseColor", (0.22, 0.20, 0.17)), ("Normal", (0, 0, 1))):
        g.wire(g.node("Constant3Vector", -900, constant=E.LinearColor(*value)), "", c, pin)
    g.wire(g.node("Constant", -900, r=0.9), "", c, "Roughness"); g.wire(g.node("Constant", -900, r=1.0), "", c, "AO")
    for name, p in SKIN_PROP.items():
        g.prop(c, name, p)
    g.finish()


def spinetest():
    """Trial only: the spines' material with the trial function, to see beforehand that a save of MF_PD_Skin changes nothing on them."""
    path = TRIAL + "/M_PD_SpineTest"
    if not A.does_asset_exist(path):
        A.duplicate_asset(ORG + "/M_PD_Spine", path)
    m = E.load_asset(path)
    for c in [n for n in E.ObjectIterator(E.MaterialExpressionMaterialFunctionCall) if n.get_outer() == m]:
        f = c.get_editor_property("material_function")
        if f and f.get_name() == "MF_PD_Skin" and not f.get_path_name().startswith(TRIAL):
            wires = MEL.get_inputs_for_material_expression(m, c)
            pins = [str(n) for n in MEL.get_material_expression_input_names(c)]
            out["spinetest pins"] = "%s %s" % (pins, [str(w and w.get_name()) for w in wires])
            c.set_material_function(E.load_asset(TO_FUN + "/MF_PD_Skin"))
    MEL.recompile_material(m)
    save(path)
    target = TRIAL + "/MI_PD_TuskWet"
    if not A.does_asset_exist(target):
        A.duplicate_asset(ORG + "/MI_PD_Tusk", target)
    i = E.load_asset(target)
    MEL.set_material_instance_parent(i, m)
    MEL.update_material_instance(i)
    save(target)


def callers():
    """Materials that call the two functions must still have every wire."""
    for path in CALLERS + ([TRIAL + "/" + n for n in ("M_PD_DetailWet", "M_PD_OrganismWet", "M_PD_CoatTest", "M_PD_SpineTest")] if not LIVE else []):
        m = E.load_asset(path) if A.does_asset_exist(path) else None
        for c in [n for n in E.ObjectIterator(E.MaterialExpressionMaterialFunctionCall) if m and n.get_outer() == m]:
            f = c.get_editor_property("material_function")
            if f and f.get_name() in ("MF_PD_Skin", "MF_PurpleDeathCoat"):
                wires = MEL.get_inputs_for_material_expression(m, c)
                out["caller " + path.split("/")[-1]] = "%s: %d inputs, %d open" % (f.get_name(), len(wires), sum(w is None for w in wires))
                if any(w is None for w in wires) and (LIVE or path.startswith(TRIAL)):
                    out["errors"].append("open wire in " + path)


CALLERS = [MATS + "/M_PD_DetailWet", ORG + "/M_PD_OrganismWet", ORG + "/M_PD_Spine",
           "/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials/M_ParisRuinRelief", "/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials/M_ParisRuinRelief_WallHoles"]


def facts():
    """What decides over the cost of a body, old beside wet."""
    P = ("blend_mode", "two_sided", "tangent_space_normal", "used_with_instanced_static_meshes", "used_with_spline_meshes", "used_with_nanite", "shading_model", "dithered_lod_transition")
    for m in (MATS + "/M_PD_Ground", TO_MATS + "/M_PD_GroundWet", MATS + "/M_PD_Detail", TO_MATS + "/M_PD_DetailWet", ORG + "/M_PD_Organism", TO_ORG + "/M_PD_OrganismWet"):
        a = E.load_asset(m)
        if a:
            row = []
            for k in P:
                try:
                    row.append("%s=%s" % (k, a.get_editor_property(k)))
                except Exception:
                    pass
            out["fact " + m[len(HOME):]] = " ".join(row).replace("BlendMode.", "").replace("MaterialShadingModel.", "")
    for name in ("GroundTile", "NestBody", "HeartBody", "ArterySegment", "Small", "SmallTall"):
        a = E.load_asset(HOME + "/Meshes/SM_PD_" + name)
        if a:
            out["mesh " + name] = "nanite=%s triangles=%s lods=%s" % (a.get_editor_property("nanite_settings").get_editor_property("enabled"), a.get_num_triangles(0), a.get_num_lods())


if __name__ == "__main__":
    try:
        for step in ONLY:
            globals()[step]()
        facts()
        callers()
        save_all()
    except Exception:
        out["errors"].append(traceback.format_exc())
    json.dump(out, open(REPORT, "w"), indent=1)
    E.log("PDASSETS " + json.dumps(out))
