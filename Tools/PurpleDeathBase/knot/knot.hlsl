// One moment of the Nerve Knot, in the vertex shader; the same maths as sketch/vatdata.py. The capitals are filled in by ue_knot_assets.py.
// Pose = Row, LeavingRow, LeavingShare, Wither. Alarm = direction to the enemy, seconds since it rose, seconds since it began to fall (PDKnotMotion.h).
// Offset map: clips (cm, light), 8 leaning shapes, 3 rows about the vertex: (side.xy, delay, path) (away from its cord in cm, zone) (share in the alarm).
// Turn map: normals of the clips, then 5 rows for the normal of a full alarm. Zones: 0 cords in the ground, 1 tower, 2 feelers, 3 red thread.
struct FPDKnot
{
	Texture2D Offset, Turn; int Column;
	int3 At(int Row) { return int3(Column % (WIDTH), Row * (BLOCKS) + Column / (WIDTH), 0); }
	float4 Still(int Row) { return Offset.Load(At(Row)); }
	float4 Between(Texture2D Map, float P) { int A = clamp(int(floor(P)), 0, (ROWS) - 1); return lerp(Map.Load(At(A)), Map.Load(At(min(A + 1, (ROWS) - 1))), saturate(P - A)); }
	float4 Clip(Texture2D Map, float4 Pose)
	{
		float4 M = Between(Map, Pose.x);
		if (Pose.z > 0.001) { M = lerp(M, Between(Map, Pose.y), Pose.z); }
		return M;
	}
	// How far this vertex leans: it rises in a second, shoots over a little, holds, and falls.
	float Lean(float3 Alarm, float Delay)
	{
		float X = Alarm.y - Delay, Q = max(X - 0.75, 0);
		return smoothstep(0, 1, X) * (1 + 0.10 * exp(-2.5 * Q) * sin(6 * Q)) * smoothstep(1.6, 0, Alarm.z - Delay);
	}
	float3 Moved(float4 Pose, float3 Alarm, out float Light, out float Red)
	{
		float4 M = Clip(Offset, Pose); Light = M.w; Red = 0;
		if (Alarm.y <= 0) { return M.xyz; }
		float4 Side = Still(ROWS + 8), Away = Still(ROWS + 9); float Share = Still(ROWS + 10).x;
		float C, S; sincos(Alarm.x, S, C); float E = Lean(Alarm, Side.z), Calm = 1 - saturate(E);
		float3 Way = M.xyz * Calm + E * (C * Still(ROWS).xyz + S * Still(ROWS + 1).xyz + Still(ROWS + 2).xyz)
			+ E * E * (C * C * Still(ROWS + 3).xyz + S * S * Still(ROWS + 4).xyz + C * S * Still(ROWS + 5).xyz + C * Still(ROWS + 6).xyz + S * Still(ROWS + 7).xyz);
		int Zone = int(Away.w + 0.5); float After = Zone == 0 ? max(Side.w, 0) / 6 : Side.z;
		float Hold = smoothstep(0, 0.14, Alarm.y - After) * smoothstep(1.2, 0, Alarm.z - After), Wedge = smoothstep(WEDGE_FROM, WEDGE_TO, dot(Side.xy, float2(C, S)));
		float Throb = 0.62 + 0.38 * cos(6.2831853 * (min(Side.w, 9) / 2.4 - 1.35 * Alarm.y)), Gain = Zone == 0 ? 1.0 : Zone == 1 ? 0.62 : 0.55;
		float Lit = Zone == 3 ? Hold * (0.55 + 0.45 * cos(6.2831853 * 1.35 * Alarm.y)) : Hold * Wedge * Throb * Gain * Share;
		Way += Away.xyz * Hold * Wedge * (Zone == 0 ? 0.42 * (0.35 + 0.65 * Throb) : Zone == 1 ? 0.10 : 0);
		float Quiet = M.w * Calm * (1 - smoothstep(0, 0.45, Lit)); Light = Quiet + Lit;
		Red = Lit > 0.0001 ? smoothstep(0.12, 0.35, Lit / (Lit + 0.6 * Quiet + 0.0001)) : 0;
		return Way;
	}
	float3 Normal(float4 Pose, float3 Alarm)
	{
		float3 N = Clip(Turn, Pose).xyz * 2 - 1;
		if (Alarm.y <= 0) { return N; }
		float C, S; sincos(Alarm.x, S, C); float3 A = 0; float W[5] = {1, C, S, C * C - S * S, 2 * C * S};
		for (int K = 0; K < 5; ++K) { A += W[K] * (Turn.Load(At(ROWS + K)).xyz - 0.5) * 4; }
		return lerp(N, normalize(A + 0.00001), saturate(Lean(Alarm, Still(ROWS + 8).z)));
	}
};
FPDKnot K; K.Offset = OffsetMap; K.Turn = TurnMap; K.Column = int(Place.x + 0.5);
