// Polet ("flight"): the Il-2 Sturmovik pilot seen through the armoured windscreen, hood closed (Custom node body of
// M_UI_SturmovikPilotPolet). Owner picks 2026-12-01: setup B (through the windscreen) + motion "Polet" (engine
// vibration, propeller-shadow flicker and the sky streaming past, all together; his head stays still).
// While he talks the engine revs with his voice:
// - Engine tremor: the airframe, canopy and sky shake (fine noise + a slow buffet), harder with the revs. The pilot
//   never moves: mask R holds him (1 on him, feathered just outside him).
// - Propeller shadow: three blade shadows turn about a hub off the frame (wagon-wheel speed) and sweep across the
//   cockpit and his face, dimming only the sunlight (FG - SunOff) plus a little of the rest. Lighting only.
// - Sky: the sky layer (rendered at twice the field of view) streams away toward the vanishing point behind him, as
//   seen from an aircraft flying forward: two zoom phases crossfaded, so the flow never ends.
// Textures are sRGB, so samples are linear; the result is linear. FG and SunOff are premultiplied (sky see-through).
// Inputs: Tex (FG, premultiplied RGBA), SunOff (premultiplied RGBA), Sky (RGB), Mask (R = hold), UV, T (seconds),
// Aspect (= width / height), Anchors (float4: vanishing point uv xy, propeller hub zw in height units p = (u * Aspect, v)),
// Voice (0..1), Tremor (tremor scale), Prop (propeller shadow scale), Flow (sky streaming scale).
struct FSturmovikPolet
{
    float Hash11(float N) { return frac(sin(N * 12.9898) * 43758.5453); }
    float Noise1(float X)
    {
        float I = floor(X);
        float F = frac(X);
        F = F * F * (3.0 - 2.0 * F);
        return lerp(Hash11(I), Hash11(I + 1.0), F);
    }
    float Envelope(float Tm)
    {
        const float TAU = 6.2831853;
        float Syll = pow(saturate(sin(Tm * TAU * 3.3 + 1.7 * sin(Tm * 1.3)) * 0.5 + 0.5), 1.5);
        Syll = 0.35 + 0.65 * Syll;
        float Word = sin(Tm * 3.2) + 0.6 * sin(Tm * 1.376 + 1.0) + 0.3 * sin(Tm * 5.824 + 2.0);
        float G = saturate((Word + 1.05) / 0.45);
        G = G * G * (3.0 - 2.0 * G);
        return 0.05 + 0.95 * Syll * G;
    }
};
FSturmovikPolet H;

#define FGS(PP) Texture2DSample(Tex, TexSampler, float2((PP).x / Aspect, (PP).y))
#define OFS(PP) Texture2DSample(SunOff, SunOffSampler, float2((PP).x / Aspect, (PP).y)).rgb
#define MSK(PP) Texture2DSample(Mask, MaskSampler, float2((PP).x / Aspect, (PP).y))
#define SKY(UU) Texture2DSample(Sky, SkySampler, 0.5 + ((UU) - 0.5) * 0.5).rgb

const float TAU = 6.2831853;
float2 P = float2(UV.x * Aspect, UV.y);
float E = 0.5 * H.Envelope(T) + 0.3 * H.Envelope(T - 0.06) + 0.2 * H.Envelope(T - 0.13);
// Engine revs: cruise when silent, following the voice when he talks.
float Rev = lerp(0.35, E, Voice);

// Engine tremor on everything but the pilot.
float2 Trem = float2(H.Noise1(T * 41.0) - 0.5, H.Noise1(T * 57.0 + 9.0) - 0.5) * (0.0018 + 0.0033 * Rev);
Trem += float2(sin(T * 7.3 + 0.5 * sin(T * 1.1)), sin(T * 5.2 + 1.0)) * (0.00045 + 0.00075 * Rev);
Trem *= Tremor;
float Hold = MSK(P).r;
float2 Q = P - Trem * (1.0 - Hold);
float4 Fg = FGS(Q);
float3 Off = OFS(Q);

// Sky streaming away toward the vanishing point behind him (it rides the tremor with the airframe).
float2 Uq = float2(Q.x / Aspect, Q.y);
float2 V = Anchors.xy;
float Per = 2.4;
float3 SkyC = 0.0;
for (int K = 0; K < 2; K++)
{
    float F = frac(T / Per + 0.5 * K);
    float W = 1.0 - abs(2.0 * F - 1.0);
    SkyC += W * SKY(V + (Uq - V) * exp(0.6 * Flow * F));
}
float3 Col = Fg.rgb + (1.0 - Fg.a) * SkyC;

// Propeller shadow: three blades about the hub, turning at a steady wagon-wheel speed.
float2 D = P - Anchors.zw;
float Ang = atan2(D.y, D.x);
// Constant rate (a rate scaled by the revs would multiply the 0-600 s clock and strobe); the revs only nudge the
// phase, which stays bounded, and deepen the bands.
float Spin = T * TAU * 0.55 + 2.0 * sin(T * 0.6) + 0.5 * Rev;
float Blade = cos(3.0 * (Ang - Spin));
float Band = smoothstep(0.72, 0.93, Blade) * (0.75 + 0.25 * Rev) * Prop;
float3 Sun = max(Fg.rgb - Off, 0.0);
Col -= Band * (0.9 * Sun + 0.25 * Fg.rgb);
return max(Col, 0.0);
