// Looping rigid-piece VAT offset (Custom node body in MF_RigidPieceVAT_Loop). Returns a LOCAL-space offset.
// Same textures, UVs and maths as nomadic_deploy_vat.hlsl (vat_bake.py format), but the progress comes from time:
// LP: pre-skinned local position. U4 = (piece column u, pivot.x), U5 = (pivot.y, pivot.z) in Unreal cm.
// Clock: custom primitive data 35 (BxpVatLoopPrimitiveData::ClockIndex). >= 0: world time the loop started at row 0,
//        running; < 0: frozen at phase -1 - Clock (0..1). Unset (0) loops on world time from row 0 at time 0.
// T: world time in seconds (Time node, pauses with the game). Seconds: loop length. Frames: rows of the textures; the
// bake's last row equals its first, so frac() wraps seamlessly and there is no early-out at progress 1.
// u < 0 marks vertices that never move.
float u = U4.x;
if (u < 0.0)
{
    return float3(0, 0, 0);
}
float P = Clock < 0.0 ? saturate(-1.0 - Clock) : frac(max(T - Clock, 0.0) / max(Seconds, 0.001));
float3 pivot = float3(U4.y, U5.x, U5.y);
float v = (P * (Frames - 1.0) + 0.5) / Frames;
float4 A = OffsetTex.SampleLevel(OffsetTexSampler, float2(u, v), 0);
float4 Q = RotTex.SampleLevel(RotTexSampler, float2(u, v), 0);
float qLen = length(Q);
Q = qLen > 1e-4 ? Q / qLen : float4(0, 0, 0, 1);
float3 rel = (LP - pivot) * A.w;
float3 rotated = rel + 2.0 * cross(Q.xyz, cross(Q.xyz, rel) + Q.w * rel);
return pivot + A.xyz + rotated - LP;
