"""Shader code and default numbers of the three units without a body: Purple Swarm (1), Rust Swarm (2), Spore Fog (3). No Unreal in here.
import_clouds.py builds the materials from it, cloud_sim.py runs the same movement code on the processor for the previews.

Each cloud is ONE still mesh of a few hundred small bodies. Every corner knows which body it belongs to (written by cloud_meshes.py):
  Uv1 = body's place x, y in the resting cloud (cm)     Uv2 = place z, order in which the bodies die (0..1)     Uv3 = kind, chance (0..1) that gives the body its own path
  kind 0 stiff body that tumbles, 1 thread that swims along its path, 2 link of a chain (dies alone, the chain keeps its path)
Everything is worked out in the world: the turn and the scale of the component are ignored."""

# ------------------------------------------------------------------------------------------------ ground under a cloud, shared by the swarms and the fog
GROUND = """
struct FCloudGround
{
	// Height of the ground, or of the wall on it, in the world. The cells lie fixed in the world and wrap round, so a cloud that moves only writes the cells that are new to it.
	float At(Texture2D Map, float2 XY, float Flat, float Known, float Cells, float CellCm, float Base, float Range)
	{
		if (Known < 0.01) { return Flat; }
		float2 G = XY / CellCm - 0.5; float2 I = floor(G), R = G - I; R = R * R * (3 - 2 * R);
		float H = 0;
		for (int N = 0; N < 4; ++N)
		{
			float2 O = float2(N & 1, N >> 1), C = I + O; C -= floor(C / Cells) * Cells;
			H += (O.x > 0.5 ? R.x : 1 - R.x) * (O.y > 0.5 ? R.y : 1 - R.y) * Map.Load(int3(int2(C + 0.5), 0)).r;
		}
		return lerp(Flat, Base + Range * H, saturate(Known));
	}
};
"""
GROUND_IN = [("GroundMap", "T", None), ("GroundKnown", 1, 0.0), ("GroundCells", 1, 16.0), ("GroundCellCm", 1, 100.0), ("GroundBase", 1, 0.0), ("GroundRange", 1, 1.0)]

# ------------------------------------------------------------------------------------------------ movement of the bodies
SWARM = GROUND + """
struct FCloudBody
{
	float3 Rest, Origin, Vel, Target; float B, T, Flow, Bob, Swell, Tilt, Stretch, Dive, DiveShare, DiveRadius, DiveHeight, Burn, Known, Cells, CellCm, Base, Range, Seed;
	float Own(float K) { return frac(B * K + 0.37 * Seed); }
	// The place on the path of this body, Behind cm behind its head. All of it hangs on the way covered, so everything that follows on one path stays on it.
	float3 Place(Texture2D Map, float Behind)
	{
		FCloudGround G;
		float R0 = length(Rest.xy), F0 = atan2(Rest.y, Rest.x + 0.001) + 6.2832 * frac(0.618 * Seed), S = Flow * (0.7 + 0.6 * B) * T - Behind;
		float F = F0 + S / max(R0, 120), R = R0 * (1 + Swell * sin(S * 0.0045 + 40 * B)) * (1 - 0.22 * Burn);
		float Stream = floor(Own(5.0) * 5) * 1.2566;                      // five streams, each tilted and off the middle in its own way: no ball
		float3 Q;
		sincos(F, Q.y, Q.x); Q.xy *= R;
		Q.z = Rest.z + Bob * sin(S * 0.006 + 23 * B) + Tilt * R * sin(F - Stream);
		Q.z = max(Q.z, 12 + 0.12 * Q.z + 10 * Own(31.7));
		sincos(Stream + 0.8, Stream, R); Q.xy += 0.16 * R0 * float2(R, Stream);
		// On the move: narrow, long, the bodies trail behind each other
		float Speed = length(Vel.xy), Fast = saturate(Speed / 400); float2 Way = Speed > 1 ? Vel.xy / Speed : float2(1, 0), Side = float2(-Way.y, Way.x);
		Q.xy = Way * dot(Q.xy, Way) * (1 + 0.20 * Fast) + Side * dot(Q.xy, Side) * (1 - 0.38 * Fast) - Vel.xy * Stretch * pow(Own(7.13), 1.5);
		Q.xy += Origin.xy;
		Q.z += G.At(Map, Q.xy, Origin.z, Known, Cells, CellCm, Base, Range);
		// Diving: one after the other in an arc onto the victim, there round and round it
		float W = Own(13.1) < DiveShare ? smoothstep(0, 1, saturate(Dive * 1.8 - 0.8 * Own(3.7))) : 0;
		if (W > 0)
		{
			float Rd = DiveRadius * (0.62 + 0.5 * Own(17.9)), Fd = F0 + S / Rd; float3 D;
			sincos(Fd, D.y, D.x); D.xy *= Rd; D.z = DiveHeight * (0.12 + 0.85 * Own(29.3)) + 0.10 * Rd * sin(Fd + 9 * B);
			Q = lerp(Q, Target + D, W); Q.z += 480 * W * (1 - W);
		}
		return Q;
	}
};
struct FCloudTurn { float3 About(float3 P, float3 A, float2 SC) { return P * SC.y + cross(A, P) * SC.x + A * dot(A, P) * (1 - SC.y); } };
FCloudBody Y; FCloudTurn U;
Y.Rest = float3(Uv1, Uv2.x); Y.B = Uv3.y; Y.T = Time + 3.0 * Seed; Y.Origin = Origin; Y.Vel = Velocity; Y.Target = DiveTarget; Y.Flow = FlowSpeed; Y.Bob = BobCm; Y.Swell = Swell; Y.Tilt = Tilt; Y.Stretch = StretchSeconds;
Y.Dive = Dive; Y.DiveShare = DiveShare; Y.DiveRadius = max(DiveRadius, 40); Y.DiveHeight = DiveHeight; Y.Burn = saturate(Burn); Y.Known = GroundKnown; Y.Cells = GroundCells; Y.CellCm = GroundCellCm; Y.Base = GroundBase; Y.Range = GroundRange; Y.Seed = Seed;
float A = Uv2.y; float3 O = Local - Y.Rest, N = LocalN;
// Fewer bodies as it dies, and fewer while it burns: those that go shrink away one by one.
float Size = saturate((Health * 1.05 - A) / 0.05) * (1 - saturate((0.70 * Y.Burn - frac(A * 7.31)) / 0.10));
Size = Size * Size * (3 - 2 * Size);
float3 New;
if (Uv3.x < 0.5)
{
	float3 Axis = normalize(float3(Y.Own(11.3), Y.Own(19.7), Y.Own(41.1)) - 0.47); float2 SC; sincos(Y.T * SpinSpeed * (0.4 + 1.2 * Y.B) + 40 * Y.B, SC.x, SC.y);
	New = Y.Place(GroundMap, 0) + U.About(O, Axis, SC) * Size * (1 - 0.35 * Y.Burn) + BuzzCm * sin(Y.T * float3(5.1, 6.3, 5.7) + 60 * Y.B * float3(1, 2, 3));
	NormalW = U.About(N, Axis, SC);
}
else
{
	bool bLink = Uv3.x > 1.5;
	float Behind = -O.x * (bLink ? 1 : max(Size, 0.05)) * (1 - 0.40 * Y.Burn);
	float3 P0 = Y.Place(GroundMap, Behind - 4), P1 = Y.Place(GroundMap, Behind + 4);
	float3 Fwd = P0 - P1; Fwd /= max(length(Fwd), 0.001);
	float3 Right = cross(float3(0, 0, 1), Fwd); Right /= max(length(Right), 0.001); float3 Up = cross(Fwd, Right);
	float2 Curl; sincos(Behind * 0.11 + 3 * Y.T + 30 * Y.B, Curl.x, Curl.y);      // threads wriggle a little; in fire they curl up
	O.yz = O.yz * Size + Curl * (WriggleCm + 16 * Y.Burn) * (bLink ? 1 : Size);
	New = (P0 + P1) * 0.5 + Right * O.y + Up * O.z;
	NormalW = Fwd * N.x + Right * N.y + Up * N.z;
}
return New - World;
"""
SWARM_IN = [("Local", 3, None), ("LocalN", 3, None), ("Uv1", 2, None), ("Uv2", 2, None), ("Uv3", 2, None), ("Time", 1, None), ("Origin", 3, None), ("World", 3, None),
            ("Health", 1, 1.0), ("Burn", 1, 0.0), ("Velocity", 3, (0, 0, 0)), ("DiveTarget", 3, (0, 0, 0)), ("Dive", 1, 0.0), ("Seed", 1, 0.0),
            ("DiveShare", 1, 0.75), ("DiveRadius", 1, 85.0), ("DiveHeight", 1, 190.0),
            ("FlowSpeed", 1, 260.0), ("StretchSeconds", 1, 0.8), ("BobCm", 1, 35.0), ("Swell", 1, 0.16), ("Tilt", 1, 0.20), ("SpinSpeed", 1, 1.6), ("BuzzCm", 1, 5.0), ("WriggleCm", 1, 3.0)] + GROUND_IN
SWARM_OUT = [("NormalW", 3)]
STATE = ("Health", "Burn", "Velocity", "DiveTarget", "Dive", "Seed", "GroundKnown", "GroundMap", "GroundBase", "GroundRange", "GroundCells", "GroundCellCm")      # set by the game, the rest is look

# ------------------------------------------------------------------------------------------------ surfaces.  Paint: r 0 glass / 1 solid, g red (or beads) inside, b stalk 0 .. tip 1, a chance
FIRE = """
float Ember = 0;
float Coal = saturate(Burn * 1.6 - 0.6 * Paint.a);
{
	float Lick = 0.6 + 0.4 * sin(Time * (9 + 7 * Paint.a) + 40 * Paint.a + Uv0.x * 0.15);
	Ember = Coal * Lick * (0.05 + 0.95 * pow(1 - NV, 1.6));      // the front chars, the rim glows
}
Colour = lerp(Colour, float3(0.018, 0.013, 0.011), 0.85 * Coal);
Glow = lerp(Glow, FireColor * (FireGlow * Ember), Coal);
Rough = lerp(Rough, 0.55, Coal);
"""
END = """
Normal = N;
float Shade = W.Dusk(N, V);
Roughness = W.Calm(Rough, N); Spec = lerp(SpecDay, 0.6 * SpecDay, W.LowSun());
W.Tame(Shade, Roughness, Spec);
return Colour * lerp(1.0, 0.8, Shade);
"""
GLASS = """
float3 N = normalize(WorldN), V = Parameters.CameraVector;
float NV = saturate(dot(N, V)), Edge = 1 - NV;
// Glass: dark in the middle, pale where one looks along the wall, light from behind shines through
float3 Colour = lerp(GlassDark, GlassPale, pow(Edge, 1.7)) * lerp(0.7, 1.35, Paint.a);
Colour += GlassPale * 0.20 * saturate(dot(-N, View.AtmosphereLightDirection[0].xyz) + 0.2) * Edge;
// The wound red thread of the Crawler's head, seen through the front
float Wound = 0.5 + 0.5 * sin(Uv0.y * CoreTurns * 6.2832 + 2.2 * sin(Uv0.x * 6.2832 + 5 * Paint.a) + 9 * Paint.a);
float Core = smoothstep(0.50, 0.92, NV) * Paint.g;
float3 Red = CoreColor * lerp(0.22, 1.2, Wound * Wound);
Colour = lerp(Colour, Red, Core);
Glow = CoreColor * (CoreGlow * Core * Wound);
float Solid = step(0.5, Paint.r), Rough = lerp(0.13, 0.45, Solid), SpecDay = lerp(0.62, 0.35, Solid);
Colour = lerp(Colour, lerp(StalkColor, TipColor, Paint.b) * lerp(0.8, 1.15, Paint.a), Solid); Glow *= 1 - Solid;
""" + FIRE + END
SURFACE_IN = [("WorldN", 3, None), ("Uv0", 2, None), ("Paint", 4, None), ("Time", 1, None), ("Burn", 1, 0.0)]
GLASS_IN = SURFACE_IN + [("GlassDark", 3, (0.042, 0.009, 0.070)), ("GlassPale", 3, (0.40, 0.29, 0.52)), ("CoreColor", 3, (0.150, 0.0045, 0.010)), ("CoreGlow", 1, 0.20), ("CoreTurns", 1, 2.6),
                         ("StalkColor", 3, (0.075, 0.018, 0.095)), ("TipColor", 3, (0.46, 0.33, 0.38)), ("FireColor", 3, (1.0, 0.27, 0.045)), ("FireGlow", 1, 2.0)]
RUST = """
float3 N = normalize(WorldN), V = Parameters.CameraVector;
float NV = saturate(dot(N, V)), Edge = 1 - NV;
// Dark iron with a dull film of oil; rust eats in from the hollows. Uv0.x = cm along the body, Uv0.y = once round it.
float Spots = sin(Uv0.x * 0.31 + 5 * Paint.a + 2 * sin(Uv0.y * 6.2832 + Uv0.x * 0.13)) * 0.5 + 0.5; Spots = Spots * 0.7 + 0.3 * sin(Uv0.x * 0.93 + 11 * Paint.a) * sin(Uv0.y * 12.566 + 3);
float Eaten = lerp(smoothstep(0.58, 0.80, Spots + 0.35 * (Paint.a - 0.5)), 1, step(0.5, Paint.r));
float Shell = lerp(0.6, 1.4, Paint.a);
float3 Metal = lerp(IronColor * Shell, OilColor, 0.55 * pow(Edge, 1.5) * (0.6 + 0.4 * sin(Uv0.x * 0.09 + 9 * Paint.a)));
float3 Colour = lerp(Metal, RustColor * lerp(0.7, 1.5, saturate(Spots + Paint.b)), Eaten);
Metallic = lerp(0.80, 0.10, Eaten); float Rough = lerp(0.34, 0.75, Eaten), SpecDay = 0.45;
// The magnets: a row of beads inside, along the outer side
float2 Bead = float2((frac(Uv0.x / BeadStep) - 0.5) * BeadStep, (frac(Uv0.y + 0.25) - 0.5) * 44);
float Lit = (1 - smoothstep(1.7, 3.1, length(Bead))) * Paint.g * smoothstep(0.35, 0.55, Paint.a);      // not every link has them
Colour = lerp(Colour, BeadColor * 0.8, Lit); Metallic *= 1 - Lit; Glow = BeadColor * (BeadGlow * Lit);
""" + FIRE + "Metallic *= 1 - Coal;" + END
RUST_IN = SURFACE_IN + [("IronColor", 3, (0.085, 0.052, 0.045)), ("OilColor", 3, (0.13, 0.085, 0.16)), ("RustColor", 3, (0.23, 0.075, 0.022)), ("BeadColor", 3, (0.50, 0.13, 0.025)), ("BeadGlow", 1, 0.16),
                        ("BeadStep", 1, 8.0), ("FireColor", 3, (1.0, 0.27, 0.045)), ("FireGlow", 1, 2.0)]
SURFACE_OUT = [("Normal", 3), ("Glow", 3), ("Roughness", 1), ("Spec", 1)]
RUST_OUT = SURFACE_OUT + [("Metallic", 1)]

# ------------------------------------------------------------------------------------------------ the fog bank: three round cloths over the ground, a dome of haze
# Uv0 = place / radius, Uv1 = (which cloth 0..1, 1 / number of cloths).  The noise is that of the ground fog of Paris, Berlin and the world builder.
BANK_MOVE = GROUND + """
FCloudGround G;
float2 Way = Velocity.xy * (0.25 + 0.75 * Uv1.x) * StretchSeconds;           // the upper cloths lag behind
float Wide = 1 + 0.04 * smoothstep(0.6, 0.9, Veil);                            // room for the lobes of a thick bank; the same number stands in BANK
float3 New = float3(Origin.xy + Local.xy * Wide - Way, 0);
New.z = G.At(GroundMap, New.xy, Origin.z, GroundKnown, GroundCells, GroundCellCm, GroundBase, GroundRange) + Local.z * lerp(0.35, 1.0, saturate(Health)) + 14 * sin(Time * 0.5 + 5 * Uv0.x + 4 * Uv0.y + 2 * Uv1.x);
return New - World;
"""
BANK_MOVE_IN = [("Local", 3, None), ("Uv0", 2, None), ("Uv1", 2, None), ("Time", 1, None), ("Origin", 3, None), ("World", 3, None), ("Health", 1, 1.0), ("Velocity", 3, (0, 0, 0)), ("StretchSeconds", 1, 0.8), ("Veil", 1, 0.55)] + GROUND_IN
BANK = """
%s
// The same noise with its slope: x = value, yz = how it changes along the place.
struct FFogSlope
{
	FFogNoise N;
	float3 Value(float2 Q)
	{
		float2 C = floor(Q), F = frac(Q), U = F * F * (3 - 2 * F), D = 6 * F * (1 - F);
		float A = N.Hash(C), B = N.Hash(C + float2(1, 0)), E = N.Hash(C + float2(0, 1)), G = N.Hash(C + float2(1, 1)), K = A - B - E + G;
		return float3(A + (B - A) * U.x + (E - A) * U.y + K * U.x * U.y, D * float2(B - A + K * U.y, E - A + K * U.x));
	}
	float3 Soft2(float2 Q) { float3 A = Value(Q), B = Value(Q * 2.07 + 17.3); return float3(A.x * 0.64 + B.x * 0.36, A.yz * 0.64 + B.yz * (0.36 * 2.07)); }
};
FFogSlope N;
float Whole = saturate(Health) * (1 - 0.65 * saturate(Burn)), Dense = smoothstep(0.6, 0.9, Veil), Thick = Dense * Whole;      // Thick: 0 up to Veil .6, there the thin bank is as ever
float R = length(Uv0), T = Time * DriftSpeed, Lift = Uv1.x, Apart = Lift * (1 - 0.94 * Dense);      // in a thick bank the cloths share their folds, so these add up instead of blurring
float2 P = Uv0 * (1250 * (1 + 0.04 * Dense)) + 700 * Seed;                     // the clouds travel with the bank
float2 Big = (P + T * float2(1.0, 0.35) * (1 + Apart)) / CloudSize + Apart * 7.3;
float3 BankS, WispS; float2 Fine = 0;
[branch] if (Dense > 0)
{
	BankS = N.Value(Big);
	float2 Curl = Dense * 0.15 * CloudSize * float2(-BankS.z, BankS.y); Fine = float2(1, lerp(1.5, 1.15, Dense)) / (CloudSize * lerp(0.34, 0.60, Dense));      // the puffs of a thick bank are larger and roll round the big folds
	WispS = N.Soft2((P + Curl) * Fine - T * float2(0.6, 1.3) * Fine.x + Apart * 3.1 + 31.7);
}
else
{
	BankS = N.N.Soft2(Big);
	WispS = N.N.Soft2((P * float2(1, 1.5) - T * float2(0.6, 1.3)) / (CloudSize * 0.34) + Lift * 3.1 + 31.7);
}
float Bank = BankS.x, Wisp = WispS.x, Body = Bank * 0.62 + Wisp * 0.38;
// Round, but never a ring: wisps fray the edge, and at the last corner of the cloth nothing is left.
float Mask = saturate((1.02 - R + 0.62 * (Body - 0.55)) / 0.50) * smoothstep(1.0, 0.80, R);
float Low = lerp(0.62, 0.20, Whole) + 0.12 * Lift;
float Cover = Mask * Mask * (3 - 2 * Mask) * smoothstep(Low, Low + 0.42, Body) * lerp(0.65, 1.0, Wisp);
// Veil = the most that all cloths together hide.  Seen from the side a cloth would be a line: it fades.
float Each = 1 - pow(1 - min(Veil, 0.97), Uv1.y);
float Fire = saturate(Burn) * smoothstep(0.45, 0.8, Wisp) * saturate(R * 1.4 - 0.2);
Colour = lerp(lerp(FogLow, FogHigh, saturate(0.25 + 0.55 * Lift + 0.7 * (Body - 0.5))), float3(0.05, 0.04, 0.04), 0.5 * saturate(Burn));
[branch] if (Thick > 0)
{
	// No holes: its form comes from folds of colour and light. Puffs with creases between them, their sunny side pale.
	float Puff = Wisp * 2 - 1, Round = sqrt(Puff * Puff + 0.02);
	float2 Slope = FoldCm * (BankS.yz * (0.75 / CloudSize) + WispS.yz * Fine * (0.9 * Puff / Round));
	float3 Sun = View.AtmosphereLightDirection[0].xyz;
	float Side = dot(-Slope, Sun.xy) / sqrt((1 + dot(Slope, Slope)) * max(dot(Sun.xy, Sun.xy), 0.1));
	float Pale = smoothstep(0.0, 1.0, saturate((0.75 * Bank + 0.45 * Round - 0.25) * 1.4 + 0.65 * Side));
	// Lobes and torn wisps in place of a round edge; in cm. The creases cut into the rim. The cloth ends at 1300.
	float Reach = 1175 + 240 * smoothstep(0.25, 0.75, Bank) + 1000 * (Wisp - 0.5) * lerp(0.9, 1.3, Bank) - 240 * (1 - saturate(2 * Round)) + 60 * (1 - Lift);
	float Inside = smoothstep(0, lerp(520, 220, Wisp), Reach - R * 1300) * smoothstep(1.0, 0.90, R);
	Colour = lerp(Colour, lerp(lerp(ThickLow, ThickHigh, Pale), float3(0.05, 0.04, 0.04), 0.5 * saturate(Burn)), Thick);
	Cover = lerp(Cover, Inside * lerp(0.88, 1.0, Pale), Thick);
}
Glow = FireColor * (0.8 * FireGlow * Fire * Cover);
return saturate(Each * Cover * saturate(Whole * 4) * smoothstep(0.06, 0.45, abs(dot(normalize(WorldN), Parameters.CameraVector))));
"""
BANK_IN = [("Uv0", 2, None), ("WorldN", 3, None), ("Uv1", 2, None), ("Time", 1, None), ("Health", 1, 1.0), ("Burn", 1, 0.0), ("Seed", 1, 0.0), ("Veil", 1, 0.55), ("CloudSize", 1, 720.0), ("DriftSpeed", 1, 45.0),
           ("FogLow", 3, (0.205, 0.165, 0.32)), ("FogHigh", 3, (0.56, 0.49, 0.73)), ("ThickLow", 3, (0.115, 0.105, 0.165)), ("ThickHigh", 3, (0.50, 0.49, 0.64)), ("FoldCm", 1, 310.0), ("FireColor", 3, (1.0, 0.27, 0.045)), ("FireGlow", 1, 2.0)]
BANK_OUT = [("Colour", 3), ("Glow", 3)]


def fog_noise():
    source = open("D:/UE5Projects/RTS_Survival/Source/Tools/WorldBuilder/wb_fog_material.py").read()
    return source[source.index("struct FFogNoise"):source.index("FFogNoise N;")]


# Numbers of the three units, over the defaults above
UNITS = dict(
    PurpleSwarm=dict(slots=dict(Body=("M_PD_CloudGlass", {}, {}))),
    RustSwarm=dict(slots=dict(Body=("M_PD_CloudRust", dict(DiveRadius=300.0, DiveHeight=250.0, FlowSpeed=230.0, DiveShare=.85, WriggleCm=4.0, BuzzCm=2.0, Swell=.12), {}))),
    SporeFog=dict(slots=dict(Body=("M_PD_CloudGlass", dict(FlowSpeed=26.0, SpinSpeed=.22, BuzzCm=0.0, BobCm=22.0, Swell=.08, Tilt=.05, StretchSeconds=.9, CoreGlow=.25),
                                   dict(GlassDark=(.16, .085, .22), GlassPale=(.66, .55, .78), StalkColor=(.30, .20, .34), TipColor=(.62, .54, .50))), Fog=("M_PD_CloudFog", {}, {}))))
