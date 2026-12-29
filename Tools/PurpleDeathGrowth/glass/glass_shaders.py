"""Shader code and default values of the three glass looks. No Unreal in here: build_glass.py, check_glass.py and preview_glass.py share it, so what is previewed is what is built.
WET (slopes, Calm, low sun) comes from build_wet_look.py and is put in front by the users of this file."""

# ------------------------------------------------------------------------------------------------ skinned meshes
# On a skeletal mesh the looks work in the rest pose. A pane, a plate and a head each follow one bone, so over a triangle the way from the rest pose to the
# world is a plain turn, which the change of both places from pixel to pixel gives. Out: the three axes of the rest pose as directions in the world.
REST_FRAME = """
float3 Wx = ddx(Parameters.WorldPosition_CamRelative), Wy = ddy(Parameters.WorldPosition_CamRelative), Px = ddx(Rest), Py = ddy(Rest);
float3 Wn = cross(Wx, Wy), Pn = cross(Px, Py);
AxisX = float3(1, 0, 0); AxisY = float3(0, 1, 0); AxisZ = float3(0, 0, 1);
// Hit shaders know no neighbouring pixels.
[branch] if (dot(Wn, Wn) > 0 && dot(Pn, Pn) > 0)
{
	float3 W1 = normalize(Wx), W3 = normalize(Wn), W2 = cross(W3, W1), P1 = normalize(Px), P3 = normalize(Pn), P2 = cross(P3, P1);
	AxisX = W1 * P1.x + W2 * P2.x + W3 * P3.x;
	AxisY = W1 * P1.y + W2 * P2.y + W3 * P3.y;
	AxisZ = W1 * P1.z + W2 * P2.z + W3 * P3.z;
}
return float3(dot(Parameters.CameraVector, AxisX), dot(Parameters.CameraVector, AxisY), dot(Parameters.CameraVector, AxisZ));
"""
REST_FRAME_IN = [("Rest", 3, None)]
REST_FRAME_OUT = [("AxisX", 3), ("AxisY", 3), ("AxisZ", 3)]
TO_REST = "return float3(dot(World, AxisX), dot(World, AxisY), dot(World, AxisZ));"
FROM_REST = "return Turned.x * AxisX + Turned.y * AxisY + Turned.z * AxisZ;"

# ------------------------------------------------------------------------------------------------ A specimen glass
# Lengths inside the head are counted in head radii (HeadRadii.x), so the look is the same for every size.
SPECIMEN = """
struct FGlassThread
{
	float Pitch, Tube, Tall, Wide;      // height of one winding, half thickness, half height and radius of the wound body
	// Distance to the nearest winding of one long thread. Out = away from the middle of the thread at that place.
	float Near(float3 P, out float3 Out)
	{
		// atan2 / 2 pi, good to 0.001
		float2 A = abs(P.xy) + 0.0001; float Q = min(A.x, A.y) / max(A.x, A.y), S = Q * Q;
		float Turn = Q * (0.15900 + S * (-0.05133 + S * (0.02350 - S * 0.00620)));
		Turn = A.y > A.x ? 0.25 - Turn : Turn; Turn = P.x < 0 ? 0.5 - Turn : Turn; Turn = P.y < 0 ? -Turn : Turn;
		// Whole windings only, so that the thread runs on from one to the next; ThreadTurns works best with odd whole numbers.
		float Last = floor(Tall / Pitch), Z = (clamp(round(P.z / Pitch - Turn), -Last, Last) + Turn) * Pitch;
		float R = max(length(P.xy), 0.0001), Way = Z / (Tall * 1.03);
		float Ring = Wide * sqrt(saturate(1 - Way * Way));
		float2 D = float2(R - Ring, P.z - Z); float L = max(length(D), 0.0001);
		Out = float3(P.xy / R * D.x, D.y) / L;
		return L - Tube * saturate(6 * (1.03 - abs(Z) / Tall));      // both ends run out thin
	}
};
FGlassThread K;
float Size = HeadRadii.x, Tall = HeadRadii.z / HeadRadii.x;
float3 N = normalize(LocalN), V = normalize(ToCam);
// One pixel, in head radii. The panes are flat, so a normal of the surface bends all rays of a pane alike, as in a real pane.
float Pix = min(length(ddx(Local)), length(ddy(Local))) / Size;
// The wound body lies nearly on its side. Upright, or leaning by about 35 degrees, the player's camera (56 degrees down) looks down its open middle and sees hardly any thread.
float2 Lean; sincos(radians(ThreadTilt), Lean.x, Lean.y);
K.Wide = 0.56; K.Tall = 0.60 * lerp(Tall, 1.0, Lean.x * Lean.x); K.Pitch = 2 * K.Tall / max(ThreadTurns, 1); K.Tube = ThreadThickness;
float3 P = (Local - HeadCentre) / Size, D = refract(-V, N, 1 / 1.30), Ray = D;
P.xz = float2(Lean.y * P.x - Lean.x * P.z, Lean.x * P.x + Lean.y * P.z); D.xz = float2(Lean.y * D.x - Lean.x * D.z, Lean.x * D.x + Lean.y * D.z);
// Where the ray runs through the space that the thread fills.
float3 Bound = float3(K.Wide + K.Tube, K.Wide + K.Tube, K.Tall + K.Tube) * 1.04;
float3 Pb = P / Bound, Db = D / Bound;
float Qa = dot(Db, Db), Qb = dot(Pb, Db), Qd = Qb * Qb - Qa * (dot(Pb, Pb) - 1);
float Root = sqrt(max(Qd, 0)), T = max((-Qb - Root) / Qa, 0), End = (-Qb + Root) / Qa;
// The hollow in the middle is jumped over, so that the few steps are left for the thread.
float3 Hollow = float3(K.Wide, K.Wide, K.Tall * 1.03) * (1 - 1.35 * K.Tube / K.Wide), Ph = P / Hollow, Dh = D / Hollow;
float Ha = dot(Dh, Dh), Hb = dot(Ph, Dh), Hd = Hb * Hb - Ha * (dot(Ph, Ph) - 1), Hr = sqrt(max(Hd, 0));
float2 Empty = Hd > 0 ? float2(-Hb - Hr, -Hb + Hr) / Ha : -1;
// Windings closer than about three pixels only flicker: from there on their mean is shown.
float Fine = smoothstep(2.0, 3.6, K.Pitch / Pix);
float Hit = 0, Way = max(-2 * dot(P, D), 0.2);
float3 Out = float3(0, 0, 1), Mean = normalize(Pb + Db * T);
[branch] if (Qd > 0 && End > 0)
{
	float First = T, Best = 1000, BestT = T;
	[branch] if (Fine > 0)
	{
		[loop] for (int I = 0; I < 12; ++I)
		{
			float3 O; float Gap = K.Near(P + D * T, O);
			if (Gap < Best) { Best = Gap; BestT = T; Out = O; }
			if (Gap < 0.3 * Pix || T > End) { break; }
			T += max(Gap, 0.035); T = T > Empty.x && T < Empty.y ? Empty.y : T;
		}
		// Half a pixel past the edge still shows a little of it: a soft outline without a second ray.
		Hit = saturate(1 - Best / (Pix + 0.004));
	}
	float Share = saturate(2.2 * K.Tube / K.Pitch) * smoothstep(0, 0.25, Qd);
	Hit = lerp(Share, Hit, Fine); T = lerp(First, BestT, Fine); Out = normalize(lerp(Mean, Out, Fine));
}
// Light on the thread: from above, a little from the eye, darker where two windings touch and on the inside of the far wall.
float3 At = P + D * T, Side = normalize(At / float3(1, 1, K.Tall / K.Wide)); float Outward = dot(Out, Side);
Out.xz = float2(Lean.y * Out.x + Lean.x * Out.z, Lean.y * Out.z - Lean.x * Out.x);
float Lit = 0.15 + 0.85 * saturate(Out.z * 0.5 + 0.5) + 0.25 * saturate(dot(Out, V));
Lit *= lerp(0.30, 1.0, smoothstep(-0.1, 0.7, Outward));
float Wetness = pow(saturate(dot(Out, normalize(V + float3(0, 0, 1.2)))), 22) * 0.13 * Hit * Fine;
float Clear = exp(-Smoke * T), Behind = exp(-Smoke * Way);
float3 Thread = ThreadColor * Lit + Wetness * float3(1.0, 0.55, 0.60);
// Without thread one sees the far panes: smoky, a little lighter where the ray leaves upwards.
float3 Back = GlassTint * (0.07 + 0.25 * saturate(0.5 + 0.8 * Ray.z)) * Behind;
float Rim = pow(1 - saturate(dot(N, V)), 3);
float3 Colour = lerp(Back, Thread * Clear * lerp(1.0, GlassTint * 1.6, 0.35), Hit) + GlassTint * (0.010 + 0.16 * Rim);
Glow = ThreadColor * (ThreadGlow * Hit * Clear * Lit);
// Blown glass is never quite flat: the shine bends a little.
float3 Wave = sin(Local.yzx * (6.0 / Size) + 1.7 * sin(Local.zxy * (3.7 / Size)));
Normal = normalize(WorldN + Wave * 0.035);
float Shade = W.Dusk(Normal, Parameters.CameraVector);
Roughness = W.Calm(Rough, Normal); Spec = lerp(0.60, 0.32, W.LowSun());
W.Tame(Shade, Roughness, Spec);
return Colour * lerp(1.0, 0.8, Shade);
"""
SPECIMEN_IN = [("Local", 3, None), ("ToCam", 3, None), ("LocalN", 3, None), ("WorldN", 3, None),
               ("HeadCentre", 3, (0, 0, 192.96)), ("HeadRadii", 3, (57.2, 57.2, 72.8)), ("ThreadColor", 3, (0.150, 0.0065, 0.013)), ("GlassTint", 3, (0.42, 0.36, 0.50)),
               ("ThreadTurns", 1, 5.0), ("ThreadTilt", 1, 60.0), ("ThreadThickness", 1, 0.080), ("ThreadGlow", 1, 0.03), ("Smoke", 1, 0.85), ("Rough", 1, 0.10)]
SPECIMEN_OUT = [("Normal", 3), ("Glow", 3), ("Roughness", 1), ("Spec", 1)]

# ------------------------------------------------------------------------------------------------ D volcanic glass
VOLCANIC = """
float3 N = normalize(LocalN), V = normalize(ToCam);
float Pix = min(length(ddx(Local)), length(ddy(Local)));
// ---- shell-shaped chips: shallow bowls round scattered points, with a few fine rings where one is near enough to see them
float3 Q = Local / ChipSize, I0 = floor(Q - 0.5); float3 Bend = 0; float Sum = 0.0001;
float Rings = saturate(1.5 - Pix * 30.0 / ChipSize);
[loop] for (int I = 0; I < 8; ++I)
{
	float3 C = I0 + float3(I & 1, (I >> 1) & 1, I >> 2);
	float3 H = frac(C * float3(0.1031, 0.1030, 0.0973)); H += dot(H, H.yxz + 33.33); H = frac((H.xxy + H.yxx) * H.zyx);
	float3 To = Q - C - 0.25 - 0.5 * H; float L = length(To);
	float Weight = exp(-15 * L);
	// Only some of them broke; the rest of the plate stays smooth.
	float Broke = smoothstep(0.35, 0.60, H.x) * (H.y > 0.5 ? 1 : -0.7);
	Bend += Weight * To * Broke * (1.0 + Rings * 0.30 * cos(L * 38 + 5 * H.z) * smoothstep(0.15, 0.40, L) * saturate(To.x * (H.z - 0.5) * 9 + To.y * 2.5));
	Sum += Weight;
}
Bend *= Chips / Sum;
Normal = normalize(N + Bend - N * dot(Bend, N));
// ---- oil film: its colour follows the angle and a slow uneven thickness. Black, teal, violet, dull gold, teal again; never the whole rainbow.
float3 S = Local / ShimmerScale;
S += 0.9 * sin(S.yzx * 1.7 + float3(0.3, 1.9, 4.1));
float Thick = 0.5 + 0.5 * sin(S.x * 2.1 + 1.3 * sin(S.y * 1.6 + S.z)) * cos(S.z * 1.3 - S.y * 0.8);
float Turned = 1 - saturate(dot(Normal, V)), Film = 0.46 * Thick + 0.85 * Turned;
float3 Violet = float3(0.105, 0.050, 0.150), Teal = float3(0.040, 0.130, 0.135), Gold = float3(0.21, 0.155, 0.065);
// Seen straight on it is nearly black with a breath of teal, so that a plate stands out from the purple flesh round it.
float3 Oil = Teal * lerp(0.22, 1.0, smoothstep(0.12, 0.42, Film));
Oil = lerp(Oil, Violet, smoothstep(0.44, 0.60, Film)); Oil = lerp(Oil, Gold, smoothstep(0.68, 0.84, Film)); Oil = lerp(Oil, Teal, smoothstep(0.92, 1.12, Film));
// Black glass first: the film lies only in streaks, and more of it where the plate turns away.
float Streak = 0.5 + 0.5 * sin(S.y * 2.9 + 1.6 * sin(S.x * 1.3 + 2.0 * S.z));
Oil *= saturate(0.10 + 0.95 * smoothstep(0.52, 0.95, Streak) + 0.70 * smoothstep(0.35, 0.80, Turned));
"""
# The normal is turned to the world between the two parts.
VOLCANIC_END = """
Normal = normalize(TurnedN);
float Dusk = W.Dusk(Normal, Parameters.CameraVector), Low = W.LowSun();
// A part metal throws the sky back in the colour of the film; the rest is black glass.
Metal = 0.45;
float3 Colour = BaseColor + Oil * Shimmer;
Roughness = W.Calm(Rough, Normal); Spec = 0.5;
// Against a low sun a mirror turns white (Fresnel follows the green): duller there, darker, and hardly any green.
W.Tame(Dusk, Roughness, Spec);
Colour *= lerp(1.0, float3(0.40, 0.20, 0.70), Dusk) * lerp(1.0, float3(0.70, 0.75, 1.00), Low);
return Colour;
"""
VOLCANIC_IN = [("Local", 3, None), ("ToCam", 3, None), ("LocalN", 3, None),
               ("Shimmer", 1, 0.44), ("ShimmerScale", 1, 130.0), ("Chips", 1, 0.55), ("ChipSize", 1, 34.0)]
VOLCANIC_OUT = [("Normal", 3)]
VOLCANIC_END_IN = [("TurnedN", 3, None), ("Oil", 3, None), ("Shimmer", 1, 0.44), ("BaseColor", 3, (0.006, 0.004, 0.008)), ("Rough", 1, 0.13)]
VOLCANIC_END_OUT = [("Normal", 3), ("Roughness", 1), ("Spec", 1), ("Metal", 1)]

# ------------------------------------------------------------------------------------------------ G bomb glass
# State: x = 0 alive .. 1 charred, y = 0 .. 1 glass, z = smooth crest, w = rim. Nothing is read where the growth lives.
BOMB = """
float2 XY = Local.xy, DX = ddx(XY) * View.MaterialTextureDerivativeMultiply, DY = ddy(XY) * View.MaterialTextureDerivativeMultiply;
State = 0; Bent = LocalN;
[branch] if (Burn <= 0 && BurnRadius <= 0) { return 0; }
float3 N = normalize(LocalN), V = normalize(ToCam);
float Pix = min(length(DX), length(DY));
// ---- how many cm inside the burnt ground: the whole body by Burn, a place in the world by BurnOrigin; the edge follows a large noise and the folds
float4 Wide = Fold.SampleGrad(FoldSampler, XY / 1150.0 + 0.23, DX / 1150.0, DY / 1150.0);
float Ragged = 0.65 * Wide.z + 0.35 * Wide.w;
float Reach = max(450, 5 * BurnEdge);
float Inside = -100000;
// The whole body burns in patches of some metres, from a soft copy of the folds.
[branch] if (Burn > 0) { Inside = (Burn * 1.4 - 0.2 - saturate(0.75 * smoothstep(0.32, 0.68, Fold.SampleLevel(FoldSampler, XY / 1900.0 + 0.6, 4.5).z) + 0.25 * Ragged)) * Reach; }
Inside = max(Inside, BurnRadius > 0 ? BurnRadius - length(World - BurnOrigin) + (Ragged - 0.5) * 3.2 * BurnEdge : -100000);
float E = Inside / max(BurnEdge, 1) + 0.35 * (Open - 0.5);
State.x = smoothstep(-0.45, 0.10, E);
[branch] if (State.x <= 0) { return 0; }
// ---- melted: long lazy folds that have run together, drawn out along one side
float2 Sz = float2(820, 300) * MeltSize, U = float2(0.914 * XY.x + 0.407 * XY.y, -0.407 * XY.x + 0.914 * XY.y);
float2 Ux = float2(0.914 * DX.x + 0.407 * DX.y, -0.407 * DX.x + 0.914 * DX.y) / Sz, Uy = float2(0.914 * DY.x + 0.407 * DY.y, -0.407 * DY.x + 0.914 * DY.y) / Sz;
float4 F = Fold.SampleGrad(FoldSampler, U / Sz, Ux, Uy);
State.y = smoothstep(0.50, 0.95, E + 0.5 * (F.z - 0.5));
float2 S = W.Slope(F) * float2(0.45, 1.0);
S = float2(0.914 * S.x - 0.407 * S.y, 0.407 * S.x + 0.914 * S.y) + 0.35 * W.Slope(Wide);
S *= Melt;
// Melted glass runs together: the old lumps show only faintly under it. Up is the ground's own up.
float3 Np = normalize(lerp(N, float3(0, 0, 1), Pool * State.y));
Bent = normalize(Np - (float3(S, 0) - Np * dot(float3(S, 0), Np)));
// Crests of the folds are smooth and shine; the flat rest is duller, or Lumen would trace a mirror for the whole ground.
State.z = smoothstep(0.28, 0.62, F.z);
State.w = pow(1 - saturate(dot(Bent, V)), 4);
float Crack = smoothstep(0.30, 0.10, F.w) ;
float3 Char = CharColor * lerp(0.6, 2.2, Open) + float3(0.030, 0.028, 0.027) * smoothstep(0.55, 0.85, Wide.w) * Open;
[branch] if (State.y <= 0) { return Char; }
// ---- depth: the eye looks along the bent ray at a cloudy layer 26 cm down and at bubbles 7 cm down
float3 D = refract(-V, Bent, 1 / 1.45); float2 Along = D.xy / max(-dot(D, N), 0.35);
float2 Vd = XY + Along * 26, Ud = float2(0.914 * Vd.x + 0.407 * Vd.y, -0.407 * Vd.x + 0.914 * Vd.y) / Sz * 1.7 + 0.41;
float4 Deep = Fold.SampleGrad(FoldSampler, Ud, Ux * 1.7, Uy * 1.7);
float Thin = saturate(0.82 * F.z + 0.18 * Open);
float3 Glass = BottleGreen * lerp(0.35, 1.75, Thin * Thin * lerp(0.5, 1.25, Deep.z));
// Milky veils where the melt was full of ash.
Glass = lerp(Glass, BottleGreen * 1.8 + 0.008, 0.22 * smoothstep(0.55, 0.85, Deep.z) * Thin);
// Bubbles: a dark ring, a pale spot on the side of the light. Gone before they are smaller than a pixel.
float2 B = (XY + Along * 7) / 15.0, Cell = floor(B), Dice = W.Hash(Cell + 71.0);
float Big = lerp(0.07, 0.24, Dice.x * Dice.x), See = saturate(Big * 15.0 / max(Pix, 0.01) - 0.8) * step(0.45, Dice.y) * Bubbles;
[branch] if (See > 0)
{
	float2 To = (B - Cell - 0.5 - (W.Hash(Cell + 9.0) - 0.5) * 0.5) / Big; float L = length(To), Soft = Pix / (15.0 * Big);
	float Disc = smoothstep(1 + Soft, 1 - Soft, L);
	Glass *= 1 + See * Disc * (0.9 - 1.6 * smoothstep(0.55, 1.0, L));
	Glass += See * Disc * smoothstep(0.45, 0.1, length(To - float2(-0.35, 0.35))) * float3(0.10, 0.14, 0.12);
}
Glass += (BottleGreen + 0.012) * 1.5 * State.w;
Glass *= 1 - 0.3 * Crack;
return lerp(Char, Glass, State.y);
"""
BOMB_IN = [("Local", 3, None), ("World", 3, None), ("ToCam", 3, None), ("LocalN", 3, None), ("Open", 1, None), ("Fold", "T", "T_PD_Wet_Fold"),
           ("Burn", 1, 0.0), ("BurnOrigin", 3, (0, 0, 0)), ("BurnRadius", 1, 0.0), ("BurnEdge", 1, 85.0), ("BottleGreen", 3, (0.0068, 0.0205, 0.0125)),
           ("CharColor", 3, (0.006, 0.005, 0.005)), ("Melt", 1, 0.60), ("MeltSize", 1, 1.3), ("Pool", 1, 0.55), ("Bubbles", 1, 1.0)]
BOMB_OUT = [("State", 4), ("Bent", 3)]
# The bent normal comes back in tangent space; here it meets the skin. With State 0 every value of the skin goes through unchanged.
BOMB_END = """
float3 T = normalize(BentT);
float2 Own = W.Slope(float4(NormalMap.xy * 0.5 + 0.5, 0, 0));
// What has melted lost its small relief; char keeps it.
float3 M = normalize(float3(T.xy / max(T.z, 0.25) - Own * lerp(1.0, 0.94, State.y), 1));
Normal = normalize(lerp(SkinN, M, State.x));
float3 Wn = normalize(mul(Normal, Parameters.TangentToWorld));
float R = lerp(0.88, lerp(0.26, GlassRough, State.z), State.y), S = lerp(0.12, lerp(0.40, 0.62, State.z), State.y);
R = W.Calm(R, Normal);
W.Tame(W.Dusk(Wn, Parameters.CameraVector) * State.y, R, S);
// A bright sky over dark ground made it milky: as a part metal it throws the sky back in its own green, most of all at dusk.
Metal = State.y * lerp(0.45, 0.62, W.LowSun());
S *= lerp(1.0, 0.35, W.LowSun() * State.y);
Roughness = lerp(SkinRough, R, State.x); Spec = lerp(SkinSpec, S, State.x);
Ao = lerp(SkinAo, lerp(lerp(0.45, 1.0, Open), 0.9, State.y), State.x); Glow = SkinGlow * (1 - State.x);
return lerp(Skin, Dead * lerp(1.0, 1.6, State.y), State.x);
"""
BOMB_END_IN = [("Dead", 3, None), ("State", 4, None), ("BentT", 3, None), ("NormalMap", 3, None), ("Open", 1, None), ("Skin", 3, None), ("SkinN", 3, None),
               ("SkinRough", 1, None), ("SkinSpec", 1, None), ("SkinAo", 1, None), ("SkinGlow", 3, None), ("GlassRough", 1, 0.09)]
BOMB_END_OUT = [("Normal", 3), ("Glow", 3), ("Roughness", 1), ("Spec", 1), ("Ao", 1), ("Metal", 1)]
