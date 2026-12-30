// One moment of the Worm Well, in the vertex shader. Pose = Row, LeavingRow, LeavingShare, Wither (PDChimneyMotion.h). A row is a moment of the movement
// textures, the loop with the sleep below it; Place = UV1.x (column). The capitals are filled in by ue_well_assets.py from manifest.json.
struct FPDWell
{
	Texture2D Offset, Turn; int Column;
	int3 At(int Row) { return int3(Column % (WIDTH), Row * (BLOCKS) + Column / (WIDTH), 0); }
	void Between(float P, out int A, out int B, out float Q)
	{
		A = clamp(int(floor(P)), 0, (ROWS) - 1); Q = saturate(P - A);
		B = A + 1 == (LOOP_ROWS) ? 0 : min(A + 1, (ROWS) - 1);
	}
	float4 Moved(float P) { int A, B; float Q; Between(P, A, B, Q); return lerp(Offset.Load(At(A)), Offset.Load(At(B)), Q); }
	float4 Turned(float P) { int A, B; float Q; Between(P, A, B, Q); return lerp(Turn.Load(At(A)), Turn.Load(At(B)), Q); }
};
FPDWell C; C.Offset = OffsetMap; C.Turn = TurnMap; C.Column = int(Place.x + 0.5);
