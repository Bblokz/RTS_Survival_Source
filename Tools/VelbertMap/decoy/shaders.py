"""HLSL of M_VEL_Decoy (custom nodes). Custom primitive data 0..7 = VelbertDecoySlots in VelbertDecoyTypes.h; 8..34 belong to the shell holes.

Vertex colour: R how free the cloth is, G phase of the piece, B tone of the piece (one value per board or sheet), A mask of the embers.
Kind: 0 timber and metal (chars, stays until it falls), 1 cloth, felt, paint (burns away), 2 charred parts and ground (no fire of their own)."""

# local offset in cm: going up, and folding in on itself
SHAPE = """
float3 P = LP;
float H = max(Height, 1.0);
float3 Q = P;
if (Raise < 0.999)
{
    float Hn = saturate(P.z / H);
    if (Kind > 1.5)
    {
        // The heap grows; what stands higher than it stays.
        Q.z -= (1.0 - Raise) * max(P.z, 0.0) * (1.0 - smoothstep(200.0, 320.0, P.z));
    }
    else
    {
        // Poles and boards piece by piece from below, then the cloth is hoisted.
        float Start = Kind < 0.5 ? 0.32 * Hn + 0.22 * VC.b : 0.44 + 0.14 * VC.b;
        float t = saturate((Raise - Start) / (Kind < 0.5 ? 0.24 : 0.38));
        t = t * t * (3.0 - 2.0 * t);
        Q.z = lerp(min(P.z, 0.0) - 6.0, P.z, t);
        Q.xy += (1.0 - t) * t * 60.0 * float2(sin(VC.b * 41.0), cos(VC.b * 41.0));
    }
}
if (Fold > 0.0 && Kind < 1.5)
{
    // Not all at once: the side at LastSide falls last.
    float Side = 0.5 + 0.5 * cos(atan2(P.y, P.x) - 1.2);
    float t = saturate(Fold * 1.9 - 0.55 * Side - 0.35 * frac(VC.b * 7.3));
    t *= t;
    float Hn = saturate(P.z / H);
    float L = max(length(P.xy), 1.0);
    float Turn = 0.55 * t * Hn;
    float2 D = P.xy / L;
    D = float2(D.x * cos(Turn) - D.y * sin(Turn), D.x * sin(Turn) + D.y * cos(Turn));
    Q.xy = D * (L - min(L, 0.72 * H * Hn) * t);
    Q.z = P.z * (1.0 - 0.95 * t);
}
return Q - P;
"""

# world offset in cm: cloth breathes in the wind, more when the fire pulls at it
WIND = """
float Ph = VC.g * 6.283 + Phase * 17.0;
float Gust = 0.55 + 0.45 * sin(T * 0.71 + LP.x * 0.0021 + LP.y * 0.0013 + Phase * 9.0);
float W = VC.r * WindAmount * Gust * (1.0 + 1.6 * saturate(Burn * 20.0));
float3 Move = N * (sin(T * 2.1 + Ph + LP.z * 0.006) * 0.62 + sin(T * 5.3 + Ph * 2.3 + LP.x * 0.011) * 0.24);
Move += float3(0.35, 0.8, 0.12) * (0.35 + 0.45 * sin(T * 1.7 + Ph));
return Move * W;
"""

# x: distance to the fire line (below 0 = burnt), y: noise
FIELD = """
float H = max(Height, 1.0);
float Noise = saturate(N1 * 0.62 + N2 * 0.38);
float Side = saturate(0.5 + dot(LP.xy, float2(0.42, 0.30)) / (2.0 * H));
float F = 0.60 * saturate(LP.z / H) + 0.20 * Side + 0.34 * (Noise - 0.5) + 0.05;
return float2(F - (Burn * 1.24 - 0.14), Noise);
"""

LOOK = """
float3 C = Base * lerp(0.62, 1.38, VC.b) * lerp(0.45, 1.0, ORM.r);
// The fourth vertex colour outside of the char sheet: 1 plain, 1 to 0.5 how near a burning hall is (lie_kit.soot), 0 a burnt-down hall.
float Near = VC.a > 0.3 ? saturate(2.0 * (1.0 - VC.a)) : 0.0;
float Soot = saturate((Wear - 1.0) * 2.3) * smoothstep(0.30, 0.95, Near + ((Field.y - 0.5) * 1.3 + (N2 - 0.5) * 0.8) * step(0.02, Near)) * (Kind > 1.5 ? 0.95 * smoothstep(0.42, 0.62, N1 * 0.6 + N2 * 0.4) : 0.85);
C *= lerp(float3(1, 1, 1), float3(0.26, 0.225, 0.20), Soot);
float Down = EmberMul > 0.001 || VC.a < 0.2 ? 1.0 : 0.0;
float Rust = Down * smoothstep(0.54, 0.68, N1);
C = lerp(C, float3(0.150, 0.060, 0.024) * (0.45 + 1.1 * N2), Rust * 0.55);
float Ash = Down * smoothstep(0.55, 0.74, Field.y) * smoothstep(0.55, 0.95, abs(N.z));
C = lerp(C, float3(0.078, 0.074, 0.068) * (0.35 + 1.1 * N2), Ash * 0.65);
float On = step(0.001, Burn) * step(Kind, 1.5);
float Scorch = On * smoothstep(0.24, 0.0, Field.x);
C = lerp(C, C * float3(0.34, 0.21, 0.13), Scorch);
float Char = On * smoothstep(0.03, -0.06, Field.x);
// Lamps off: glass, brick and canvas lose their warm colour under the moon, pale wood does not shine. "Which hill glows?" must be one look.
float Dark = 1.0 - saturate(Glow);
float Cloth = step(0.5, Kind) * step(Kind, 1.5);
float Pane = Cloth * step(0.001, GlowMul) * saturate(ORM.a * 3.0);
float Lum = dot(C, float3(0.30, 0.59, 0.11));
C = lerp(C, float3(0.84, 1.0, 1.22) * min(Lum * 0.30, 0.060), Dark * Pane);
C = lerp(C, float3(0.90, 1.0, 1.12) * Lum, Dark * Cloth * (1.0 - Pane) * (GlowMul > 0.001 ? 0.75 : 0.55));
Lum = dot(C, float3(0.30, 0.59, 0.11));
C *= lerp(1.0, (min(Lum, 0.09) + max(Lum - 0.09, 0.0) * 0.2) / max(Lum, 0.001), Dark);
// A bulb without current is dull grey-brown glass, not amber.
float Lamp = step(Kind, 0.5) * step(0.001, GlowMul) * smoothstep(0.2, 0.5, ORM.a);
C = lerp(C, float3(0.046, 0.041, 0.035), Dark * Lamp);
return lerp(C, float3(0.021, 0.018, 0.0155) * (0.5 + Field.y), Char);
"""

GLOWS = """
float On = step(0.001, Burn) * step(Kind, 1.5);
float Breath = 0.8 + 0.2 * sin(T * 5.0 + LP.x * 0.021 + LP.z * 0.017) * sin(T * 1.7 + LP.y * 0.013);
float Rim = exp(-abs(Field.x) * (Kind < 0.5 ? 26.0 : 40.0));
float Grain = Field.x < 0.0 ? smoothstep(0.50, 0.72, Field.y) * exp(Field.x * 2.6) * (Kind < 0.5 ? 1.0 : 0.0) : 0.0;
float3 E = EmberCol * (Rim * 7.0 + Grain * 3.0) * Heat * On * Breath;
float Alive = 1.0 - On * smoothstep(0.10, 0.0, Field.x);
float Bulb = 0.93 + 0.07 * sin(T * 9.0 + VC.g * 40.0) * sin(T * 2.3 + VC.g * 11.0);
E += GlowCol * GlowMul * ORM.a * Glow * Alive * Bulb;
E += EmberCol * EmberMul * ORM.a * VC.a * Heat * (0.75 + 0.25 * sin(T * 1.3 + LP.x * 0.03 + LP.y * 0.02));
return E;
"""

ROUGH = """
float On = step(0.001, Burn) * step(Kind, 1.5);
float Dark = 1.0 - saturate(Glow);
// Old tin is no mirror: bare metal starts at 0.55. Dusty panes and bulbs take less of the moon while their lamps are off.
float R = lerp(ORM.g, 0.38 + 0.55 * ORM.g, saturate(ORM.b * 1.5));
float Glass = step(0.001, GlowMul) * saturate(ORM.a * 3.0) * step(Kind, 1.5);
R = lerp(R, max(R, 0.72), Dark * Glass);
return lerp(R, 0.94, On * smoothstep(0.03, -0.06, Field.x));
"""

MASK = """
float A = Alpha + (Dither - 0.5) * DitherAmount;
if (Kind > 0.5 && Kind < 1.5 && Burn > 0.001)
{
    // A few rags hang on until the frame falls.
    float Rag = Field.y > 0.70 && Fold < 0.55 ? 1.0 : 0.0;
    A = min(A, Field.x > 0.0 || Rag > 0.5 ? 1.0 : 0.0);
}
return A;
"""

# the faint glow over a lit works: one soft additive sheet above the yard
HAZE = """
float Side = step(1.5, UV.x);                                                        // cards beside the hall: a third of the light (decoy_kit.pool)
float2 P = float2(UV.x - 2.0 * Side, UV.y) * 2.0 - 1.0;
float Rim = smoothstep(0.0, 0.42, 1.0 - dot(P, P) - 0.50 * (1.0 - Cloud) - 0.35 * (1.0 - Fine));      // gone before the card ends, and never a clean ellipse
// No two pools alike: every hall has its own size and middle, and the noise of the ground eats into the edge.
P = lerp(P, P * (1.0 + 0.45 * frac(Phase * 7.31)) + 0.22 * float2(sin(Phase * 23.0), cos(Phase * 31.0)), Pool);
float R = saturate(1.0 - dot(P, P) + Pool * ((Cloud - 0.5) * 1.5 + (Fine - 0.5) * 0.7) * Rim) * lerp(1.0, Rim, Pool);
float Facing = saturate(abs(N.z * V.z) * 1.7 - 0.25);
float Shape = R * R * (1.0 - 0.67 * Side);
// Pool: the ground below keeps its own colour and pattern, as under a lamp; a little of the cloud lies in the light.
float3 Lit = lerp(float3(1, 1, 1), max(Ground.rgb, 0.012), Pool);
float3 E = HazeCol * Lit * (Shape * (0.75 + 0.5 * Cloud) * Facing * Glow * Strength);
// The hall burns: the same card carries the light of the fire until the frame has fallen.
float Flick = 0.80 + 0.12 * sin(T * 9.1) + 0.08 * sin(T * 23.0 + 1.7);
float Fire = Pool * smoothstep(0.0, 0.22, Burn) * Heat * (1.0 - Fold) * Flick;
// Firelight falls off all the way out: hottest in the middle, no plateau that clips and then ends in a line.
float Far = saturate(1.0 - length(P) + ((Cloud - 0.5) * 0.55 + (Fine - 0.5) * 0.30) * Rim);
float Soft = Far * Far * Rim * (1.0 - 0.67 * Side) * 0.85;
return E + float3(1.0, 0.34, 0.09) * Lit * (lerp(Shape, Soft, FireSoft) * (0.6 + 0.8 * Cloud) * Fire * FireLight);
"""

# own flames: colour only from how bright and how low in the picture the flame is; bright root, orange body, dark red tips
FLAME = """
float Low = frac(UV.y * Cells);                                                        // 0 tip, 1 foot, inside one picture of the 8 x 8 sheet
float Lum = max(Tex.r, max(Tex.g, Tex.b));
float Hot = saturate(Lum * (0.30 + 0.95 * smoothstep(0.10, 0.95, Low)));
float3 C = lerp(TipCol, BodyCol, smoothstep(0.16, 0.62, Hot));
return lerp(C, RootCol, smoothstep(0.68, 1.0, Hot)) * Bright * Brightness;
"""
FLAME_MASK = """
return saturate(max(Tex.r, max(Tex.g, Tex.b)) * A * 1.9) * Life;
"""
