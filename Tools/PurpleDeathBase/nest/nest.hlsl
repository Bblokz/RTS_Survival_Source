// One moment of the Nest, in the vertex shader. Pose = row of the idle clip, place in the heartbeat, row of the cut-off clip + withering; Cups = row of
// cup 0 and 1, light of cup 0 and 1 (PDNestMotion.h). The textures hold layers that are added up, so any state joins any other.
// Place = UV1 (column, delay of the beat); CupUV = UV2 (cup * 2 + share of its light, 1 - height). The capitals are filled in by ue_nest_assets.py.
struct FPDNest
{
	Texture2D Map; int Column;
	float4 At(int Row) { return Map.Load(int3(Column, Row, 0)); }
	float4 Clip(float Row, int Last, int Next) { int A = min(int(floor(Row)), Last); return lerp(At(A), At(A == Last ? Next : A + 1), saturate(Row - A)); }
	static float Ease(float A, float B, float X) { float T = saturate((X - A) / (B - A)); return T * T * (3 - 2 * T); }
	static float Beat(float X) { X = frac(X); return Ease(0, 0.22, X) * (1 - Ease(0.26, 0.85, X)); }
	static float Alive(float Cut) { return 1 - Ease(0, 9.6, Cut); }
	float4 Sum(float4 Pose, float CupRow, float Delay)
	{
		float Cut = min(Pose.z, (CUT_ROWS));
		return (Clip(Pose.x, (IDLE_LAST), 0) + At((SWELL_ROW)) * Beat(Pose.y - Delay)) * Alive(Pose.z) + Clip(CupRow, (HATCH_LAST), (HATCH_LAST)) + Clip((CUT_START) + Cut, (CUT_START) + (CUT_ROWS), (CUT_START) + (CUT_ROWS));
	}
};
int Which = CupUV.x > 1.5 ? 1 : 0;
FPDNest C; C.Column = int(Place.x + 0.5);
