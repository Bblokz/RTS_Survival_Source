"""The glass line in the skin of the worms: shader code and default values. No Unreal in here: build_vein.py, check_vein.py and preview_vein.py share it.
WET (Calm, low sun) comes from build_wet_look.py and is put in front by the users of this file.

Works on UV and tangent space only, so it bends with a skinned mesh. A round line of radius 1 has its middle exactly one radius under every point of its surface, along the
normal; so the whole inside is known from the tangent frame alone. Lengths are counted in line radii. UV: U once round, V in metres along the line."""

VEIN = """
float3 V = normalize(mul(Parameters.TangentToWorld, Parameters.CameraVector)), Up = Parameters.TangentToWorld._m02_m12_m22;
float Radii = 100.0 / LineRadius;                                   // radii in one metre
float2 Q = float2(Uv.x * 6.2832, Uv.y * Radii);
float Pix = min(length(ddx(Q)), length(ddy(Q)));                    // one pixel, in radii
float Fine = smoothstep(2.0, 3.6, 2 / Pix);                         // thinner than about three pixels: only the mean is left
// ---- drawn glass is never quite even: slow swellings along the line break the shine into pieces
float M = Uv.y * Radii, Slow = sin(M * 0.33);
float2 Wave = float2(sin(M * 0.47 + 1.3 * Slow), sin(M * 0.83 + 2.1));
Normal = normalize(float3(Wave * float2(0.16, 0.12) * Uneven * Fine, 1));
// ---- the ray in the glass; the middle of the line is at (0, 0, 0), the eye enters at (0, 0, 1)
float3 D = refract(-V, Normal, 1 / 1.33);
float Flat = max(dot(D.xz, D.xz), 0.02);
float End = 2 * -D.z / Flat;                                        // where it leaves again
// The strand wanders a little from side to side, fixed to the line and not to the eye
float2 Side; sincos(Q.x, Side.x, Side.y);
float2 O = float2(0, 1) - Wander * Slow * Side.yx; float Near = -dot(O, D.xz) / Flat, Miss = length(O + D.xz * Near);
// ---- drops: blunt in front, drawn out behind, each its own size, here and there one missing. Two trains of them, a calm and a quick one;
// Alarm fades from one to the other, so nothing jumps when the game changes it.
float T = Near - sqrt(max(0.12 - Miss * Miss, 0) / Flat);
float2 Way = (Uv.y + T * D.y / Radii - frac(Time * float2(Speed, AlarmSpeed) * 0.001 / DropSpacing) * 1000 * DropSpacing) / DropSpacing;
float2 Cell = floor(Way), X = Way - Cell, Size = saturate(1.6 * frac(Cell * 0.618 + 0.31) - 0.25) * 6.75;
float Even = saturate(DropSpacing * Radii / Pix * 0.15 - 0.4);      // drops too close together to be seen apart: their mean
float Thick = lerp(0.35, lerp(Size.x * X.x * X.x * (1 - X.x), Size.y * X.y * X.y * (1 - X.y), Alarm), Even);
float Lean = Even * lerp(Size.x * X.x * (2 - 3 * X.x), Size.y * X.y * (2 - 3 * X.y), Alarm) * (Drop - Strand) / (DropSpacing * Radii);
float Rad = Strand + (Drop - Strand) * Thick;
T = clamp(Near - sqrt(max(Rad * Rad - Miss * Miss, 0) / Flat), 0, End);
// Share of the pixel that the strand fills: right at every distance, so it never flickers
float Hit = saturate((Rad - Miss) / Pix + 0.5) - saturate((-Rad - Miss) / Pix + 0.5);
// ---- the strand: two cords wound round each other, wet, lit from above; the drops are fuller and redder than the thread between them
float2 At = (O + D.xz * T) / Rad; float3 Out = normalize(float3(At.x, -2 * Lean, At.y));
float Cord = sin((M + T * D.y) * Twist + 2.6 * dot(At, float2(V.z, -V.x))); Cord = lerp(0.72, 1 - 0.75 * pow(saturate(0.5 + 0.5 * Cord), 3), saturate(1.4 - Pix * Twist));
float Lit = Cord * (0.24 + 0.86 * saturate(dot(Out, Up) * 0.5 + 0.5)) * (0.30 + 0.75 * saturate(-1.4 * dot(Out, D)));
float Wet = pow(saturate(dot(Out, normalize(V + 1.2 * Up))), 18) * 0.09 * Fine;
float Clear = exp(-Smoke * T);
float3 Red = StrandColor * (Lit * lerp(0.60, 1.45, Thick) * (1 + 0.7 * Alarm));
float3 Inside = (Red + Wet * float3(1.0, 0.50, 0.55)) * Clear;
// ---- beside the strand: smoky glass over dark flesh. Light that came in from above gathers on the far wall.
float Catch = saturate(0.35 - 0.65 * (D.x * End * Up.x + (1 + D.z * End) * Up.z)); Catch *= Catch;
float Rim = 1 - saturate(dot(Normal, V)); Rim *= Rim;
float3 Back = GlassTint * (0.016 + 0.11 * Catch) * exp(-Smoke * End);
// The strand colours the glass round it
Back += StrandColor * 0.16 * saturate(1.6 - 1.6 * (Miss - Rad)) * (0.4 + Thick);
float3 Colour = lerp(Back, Inside, Hit) + GlassTint * (0.004 + 0.06 * Rim);
// Thinner than about three pixels: the mean of all this, whatever part of the line the pixel happened to hit
Colour = lerp(StrandColor * (0.13 + 0.54 * Thick) + GlassTint * 0.05, Colour, Fine);
Glow = StrandColor * (Hit * Clear * Lit * (0.4 + Thick) * lerp(StrandGlow, AlarmGlow, Alarm));
// ---- a part metal: a bright sky comes back in the glass's own colour and cannot make it milky, least of all from a low sun
float Low = W.LowSun(), Shade = W.Dusk(normalize(mul(Normal, Parameters.TangentToWorld)), Parameters.CameraVector);
Metal = lerp(0.35, 0.55, Low);
Roughness = W.Calm(lerp(0.45, Rough, Fine), Normal); Spec = lerp(0.60, 0.24, Low);
W.Tame(Shade, Roughness, Spec);
return Colour;
"""
# Group "3 State" is set by the game.
VEIN_IN = [("Uv", 2, None), ("Time", 1, None),
           ("LineRadius", 1, 8.0), ("StrandColor", 3, (0.150, 0.0065, 0.013)), ("GlassTint", 3, (0.42, 0.36, 0.50)), ("Strand", 1, 0.21), ("Drop", 1, 0.60), ("Twist", 1, 1.6), ("Wander", 1, 0.10),
           ("DropSpacing", 1, 0.90), ("Speed", 1, 0.22), ("AlarmSpeed", 1, 1.10), ("StrandGlow", 1, 0.03), ("AlarmGlow", 1, 0.12), ("Smoke", 1, 0.45), ("Rough", 1, 0.10), ("Uneven", 1, 1.0),
           ("Alarm", 1, 0.0)]
VEIN_OUT = [("Normal", 3), ("Glow", 3), ("Roughness", 1), ("Spec", 1), ("Metal", 1)]
STATE = ("Alarm",)
