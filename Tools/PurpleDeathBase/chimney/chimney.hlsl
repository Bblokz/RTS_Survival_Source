// One moment of the Cloud Chimney, in the vertex shader. Pose = Row, LeavingRow, LeavingShare, Wither (PDChimneyMotion.h). A row is a moment of the
// movement textures, all clips below each other; Place = UV1 (column, how much of its light), Middle = UV2.x (light of the foot's middle).
// The capitals are filled in by ue_chimney_assets.py from manifest.json.
struct FPDChimney
{
	Texture2D Offset, Turn; int Column;
	int3 At(int C, int Row) { return int3(C % (WIDTH), Row * (BLOCKS) + C / (WIDTH), 0); }
	void Between(float P, out int A, out int B, out float Q)
	{
		A = clamp(int(floor(P)), 0, (ROWS) - 1); Q = saturate(P - A);
		B = A + 1 == (LOOP_ROWS) ? 0 : min(A + 1, (ROWS) - 1);
	}
	float4 Moved(float P, float MiddleShare)
	{
		int A, B; float Q; Between(P, A, B, Q);
		float4 M = lerp(Offset.Load(At(Column, A)), Offset.Load(At(Column, B)), Q);
		if (MiddleShare > 0.001) { M.w += MiddleShare * lerp(Offset.Load(At((LAMPS_FROM) + 7, A)).w, Offset.Load(At((LAMPS_FROM) + 7, B)).w, Q); }
		return M;
	}
	float4 Turned(float P) { int A, B; float Q; Between(P, A, B, Q); return lerp(Turn.Load(At(Column, A)), Turn.Load(At(Column, B)), Q); }
};
FPDChimney C; C.Offset = OffsetMap; C.Turn = TurnMap; C.Column = int(Place.x + 0.5);
