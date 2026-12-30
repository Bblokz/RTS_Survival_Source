// The shape of the egg from its animation textures, in the vertex shader. One column per vertex, one row per shape.
// Clip = first row, number of rows, start time, rows a second (0 = stands still); Blend = loop, row to blend from, start of the blend.
// Written by UPDEggComponent (PDEggClock.h). Returns the movement in the mesh's own space, cm.
struct FPDEgg
{
	Texture2D OffsetMap, NormalMap;
	int Column;
	void Add(int Row, float Weight, inout float4 O, inout float3 N)
	{
		O += OffsetMap.Load(int3(Column, Row, 0)) * Weight;
		N += NormalMap.Load(int3(Column, Row, 0)).xyz * Weight;
	}
};
uint Wide, High;
OffsetTexture.GetDimensions(Wide, High);
FPDEgg Egg;
Egg.OffsetMap = OffsetTexture; Egg.NormalMap = NormalTexture; Egg.Column = min(int(UV.x * Wide), int(Wide) - 1);
float4 O = 0; float3 N = 0;
float Run = max(Now - Clip.z, 0) * Clip.w, Last = max(Clip.y - 1, 0);
Run = Blend.x > 0.5 ? fmod(Run, max(Clip.y, 1)) : min(Run, Last);
float At = Clip.x + Run, Low = floor(At), High1 = Low + 1;
if (Blend.x > 0.5 && High1 > Clip.x + Last) High1 = Clip.x;
if (Blend.x <= 0.5 && Clip.w > 0) High1 = min(High1, Clip.x + Last);
float B = smoothstep(0, 1, saturate((Now - Blend.z) / max(BlendSeconds, 0.001)));
Egg.Add(int(Low), (1 - (At - Low)) * B, O, N);
Egg.Add(min(int(High1), int(High) - 1), (At - Low) * B, O, N);
if (B < 1)
{
	float From = floor(Blend.y);
	Egg.Add(int(From), (1 - (Blend.y - From)) * (1 - B), O, N);
	Egg.Add(min(int(From) + 1, int(High) - 1), (Blend.y - From) * (1 - B), O, N);
}
Ripe = O.a;
Normal = normalize(N + float3(0, 0, 0.0001));
return O.xyz + (Sag * 100 - float3(0, 0, SinkCm)) * smoothstep(0, 1, Dead);
