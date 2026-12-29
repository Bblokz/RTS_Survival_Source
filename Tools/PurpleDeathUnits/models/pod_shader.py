"""Glass of the Mortar Bloom's sac: the head glass of the Crawler (glass_shaders.py) with dark red smoke and three spore pods inside instead of the thread.
Shared by build_pod_glass.py and preview_pods.py; pods.osl is the same for the Blender pictures. Lengths inside count in HeadRadii.x."""
PODS = """
float Size = HeadRadii.x;
float3 N = normalize(LocalN), V = normalize(ToCam);
float Pix = min(length(ddx(Local)), length(ddy(Local))) / Size;
float3 P = (Local - HeadCentre) / Size, D = refract(-V, N, 1 / 1.30);
float Way = max(-2 * dot(P, D), 0.2), T = Way, Hit = 0, Which = 0;
float3 Out = float3(0, 0, 1);
const float4 Pods[3] = { float4(-0.36, 0.30, 0.20, 0.42), float4(0.34, 0.12, 0.26, 0.36), float4(-0.10, -0.42, 0.16, 0.38) };
[loop] for (int I = 0; I < 3; ++I)
{
	float3 O = P - Pods[I].xyz; float B = dot(O, D), Near = sqrt(max(dot(O, O) - B * B, 0)), R = Pods[I].w * PodSize;
	float Cover = saturate((R - Near) / (Pix + 0.012) + 0.5), At = max(-B - sqrt(max(R * R - Near * Near, 0)), 0);
	[branch] if (Cover > 0 && At < T) { T = At; Hit = Cover; Out = normalize(O + D * At); Which = I; }
}
// Buds all over a pod, as on the one that flies. They fade before they are smaller than a pixel.
float3 Wave = Out * 12.0 + Which * 1.7;
float Fine = saturate(0.05 / max(Pix, 0.0001) - 1), Bud = (sin(Wave.x) * sin(Wave.y) + sin(Wave.y) * sin(Wave.z) + sin(Wave.z) * sin(Wave.x)) / 1.8;
float3 Slope = cos(Wave) * (sin(Wave.yzx) + sin(Wave.zxy));
float3 Bent = normalize(Out + 0.55 * Fine * (Slope - Out * dot(Slope, Out)));
float Lit = 0.12 + 0.95 * saturate(Bent.z * 0.6 + 0.4) + 0.30 * saturate(dot(Bent, V));
Lit *= lerp(1.0, lerp(0.12, 1.5, smoothstep(-0.75, 0.75, Bud)), Fine);
float Wetness = pow(saturate(dot(Bent, normalize(V + float3(0, 0, 1.2)))), 20) * 0.10 * Fine;
// Smoke: a few places along the ray, thick and thin clouds.
float Dense = 0;
[loop] for (int J = 0; J < 4; ++J)
{
	float3 Q = (P + D * T * (J + 0.5) / 4) * 3.1; Q += 0.9 * sin(Q.yzx * 1.3 + float3(0.4, 2.1, 4.4));
	Dense += 0.25 * smoothstep(-0.5, 0.9, sin(Q.x) * cos(Q.y) + 0.6 * sin(Q.z * 1.7));
}
float Veil = 1 - exp(-SmokeThick * T * (0.10 + 1.9 * Dense));
float Above = saturate(0.5 + 0.6 * D.z + 0.35 * P.z);
float3 Fog = SmokeColor * (0.30 + 1.1 * Dense) * lerp(0.55, 1.25, Above);
float3 Back = SmokeColor * 0.20;
float Rim = pow(1 - saturate(dot(N, V)), 3);
float3 Colour = lerp(lerp(Back, PodColor * Lit + Wetness * float3(1.0, 0.55, 0.60), Hit), Fog, Veil) + GlassTint * (0.008 + 0.08 * Rim);
Glow = SmokeColor * SmokeGlow * (0.4 + Dense) * (1 - 0.6 * Hit);
float3 Ripple = sin(Local.yzx * (6.0 / Size) + 1.7 * sin(Local.zxy * (3.7 / Size)));
Normal = normalize(WorldN + Ripple * 0.035);
float Shade = W.Dusk(Normal, Parameters.CameraVector);
Roughness = W.Calm(Rough, Normal); Spec = lerp(0.60, 0.32, W.LowSun());
W.Tame(Shade, Roughness, Spec);
return Colour * lerp(1.0, 0.8, Shade);
"""
PODS_IN = [("Local", 3, None), ("ToCam", 3, None), ("LocalN", 3, None), ("WorldN", 3, None),
           ("HeadCentre", 3, (-166, 0, 166)), ("HeadRadii", 3, (108, 108, 108)), ("PodColor", 3, (0.125, 0.026, 0.044)), ("SmokeColor", 3, (0.080, 0.0030, 0.0066)), ("GlassTint", 3, (0.42, 0.36, 0.50)),
           ("PodSize", 1, 1.0), ("SmokeThick", 1, 0.62), ("SmokeGlow", 1, 0.03), ("Rough", 1, 0.10)]
PODS_OUT = [("Normal", 3), ("Glow", 3), ("Roughness", 1), ("Spec", 1)]
