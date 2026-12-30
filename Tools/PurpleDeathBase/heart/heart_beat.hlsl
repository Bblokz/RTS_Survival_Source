// The beat of the Living Heart, in the vertex shader. Inputs: UV1..UV7 of the mesh (see build_heart.py), Pose = Phase, Strength,
// Clench, Sag from custom primitive data (PDHeartBeatComponent). Returns the movement in the mesh's own space, cm.
struct FPDHeart
{
	// Periodic curve through six (time, value) keys, eased between them. Times rise; the last one runs on to the first + 1.
	float Key(float T, float2 K[6])
	{
		T = frac(T);
		if (T < K[0].x) T += 1;
		float2 A = K[5], B = float2(K[0].x + 1, K[0].y);
		for (int I = 0; I < 5; ++I)
		{
			if (T < K[I + 1].x) { A = K[I]; B = K[I + 1]; break; }
		}
		float F = saturate((T - A.x) / (B.x - A.x));
		return lerp(A.y, B.y, F * F * (3 - 2 * F));
	}
	float Fore(float T)
	{
		float2 K[6] = { float2(0.02, 1), float2(0.12, 0.85), float2(0.27, -0.35), float2(0.42, -0.30), float2(0.66, 0), float2(0.90, 0) };
		return Key(T, K);
	}
	float Main(float T)
	{
		float2 K[6] = { float2(0.08, -0.15), float2(0.20, 1), float2(0.35, 0.95), float2(0.52, -0.22), float2(0.66, -0.30), float2(0.90, -0.10) };
		return Key(T, K);
	}
	float Wave(float T)
	{
		float2 K[6] = { float2(0, 0), float2(0.07, 1), float2(0.15, 0.5), float2(0.20, 0.62), float2(0.36, 0), float2(0.99, 0) };
		return Key(T, K);
	}
};
FPDHeart H;
float3 VFore = float3(U1, U2.x), VMain = float3(U2.y, U3), VWave = float3(U4, U5.x), VSag = float3(U6, U7.x);
float Alive = 1 - Pose.w;
float F = H.Fore(Pose.x) * Pose.y, M = H.Main(Pose.x) * Pose.y, W = H.Wave(Pose.x - U5.y) * Pose.y;
// The last squeeze takes the place of the beat.
F = lerp(F, 1.0, saturate(Pose.z)) + max(Pose.z - 1, 0);
M = lerp(M, 1.12, saturate(Pose.z)) + max(Pose.z - 1, 0);
W *= 1 - saturate(Pose.z);
// Full of blood where a chamber is slack and where the bulge runs.
Blood = saturate(Colour.r * 0.45 * clamp(0.4 - F, 0, 0.7) / 0.7 + Colour.g * 0.45 * clamp(0.4 - M, 0, 0.7) / 0.7 + Colour.b * saturate(W)) * Alive;
return 100 * ((VFore * F + VMain * M + VWave * W) * Alive + VSag * Pose.w) - float3(0, 0, SinkCm * smoothstep(0.1, 1, Pose.w));
