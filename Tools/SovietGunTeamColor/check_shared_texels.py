"""How much surface of each mesh is painted by a mask it was not meant for, or loses paint: samples the surface, looks the
baked mask up at its UV and compares with the rule. For meshes without roles (deploy leg, bunker base, hull gun) it lists
where the paint lands. Usage: check_shared_texels.py"""
import sys, numpy as np
from PIL import Image
import parts, roles, bake_masks as bm
D = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/masks/T_GunBand_%s.png"
rng = np.random.default_rng(1)
def sample(mesh, mask, n=1_000_000):
    v, f, bone = parts.read(mesh); t, ft, mat = bm.read_uv(mesh); a = np.asarray(Image.open(D % mask), float) / 255; S = len(a)
    q = v[f]; ar = np.linalg.norm(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), axis=1)
    k = rng.choice(len(f), n, p=ar / ar.sum()); r = rng.random((n, 2)); s = r.sum(1) > 1; r[s] = 1 - r[s]; b = np.c_[1 - r.sum(1), r]
    uv = (t[ft[k]] * b[:, :, None]).sum(1) % 1; px = a[(uv[:, 1] * S).astype(int), (uv[:, 0] * S).astype(int)]
    return v, f, bone, k, (q[k] * b[:, :, None]).sum(1), px[:, 0] > .3
for mesh, mask in (("SM_TW_Bofors_DeployLeg", "Bofors"), ("SM_Bofors_Base", "Bofors"), ("Zis-3_HullWeapon", "Zis3"), ("SM_B4_Crane", "B4_Trails")):
    v, f, bone, k, p, w = sample(mesh, mask); print(mesh, "painted %.2f %%" % (100 * w.mean()))
    if w.any():
        print("   where, 5-95 %%: %s .. %s of %s .. %s" % (np.percentile(p[w], 5, 0).round(), np.percentile(p[w], 95, 0).round(), v.min(0).round(), v.max(0).round()))
for mesh, mask in (("SK_TW_ML20", "ML20"), ("SK_ML20Pit_Gun", "ML20Pit")):
    v, f, bone, k, p, w = sample(mesh, mask); b = bone[f[k, 0]]
    print(mesh, "painted %.2f %%;" % (100 * w.mean()), "share of each bone's surface:", {int(x): "%.1f%% (%.2f%% of gun)" % (100 * w[b == x].mean(), 100 * (w & (b == x)).mean()) for x in np.unique(b)})
    z = (b == 0) & w
    if z.any(): print("   bone 0 paint", np.percentile(p[z], 2, 0).round(), np.percentile(p[z], 98, 0).round())
